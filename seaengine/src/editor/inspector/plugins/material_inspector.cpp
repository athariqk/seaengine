#include "material_inspector.h"

#include <algorithm>
#include <cmath>

#include <imgui.h>

#include <ncore/runtime/resources/material.h>
#include <ncore/graphics/gfx_types.h>

#include <editor/inspector/property_grid.h>

namespace sea::editor {

MaterialInspectorPlugin::MaterialInspectorPlugin() {}

bool MaterialInspectorPlugin::can_handle( nc::TypedPtr p_value ) const
{
    return p_value.try_as<nc::Material>();
}

namespace {

// Material color uniforms are linear-light; the inspector presents them in sRGB.
float linear_to_srgb( float p_c )
{
    const float c = std::clamp( p_c, 0.0f, 1.0f );
    return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow( c, 1.0f / 2.4f ) - 0.055f;
}

float srgb_to_linear( float p_c )
{
    const float c = std::clamp( p_c, 0.0f, 1.0f );
    return c <= 0.04045f ? c / 12.92f : std::pow( ( c + 0.055f ) / 1.055f, 2.4f );
}

int uniform_component_count( nc::gfx::ParameterType p_type )
{
    const uint32_t t = static_cast<uint32_t>( p_type );
    if (t & static_cast<uint32_t>( nc::gfx::ParameterType::VEC4 ))
        return 4;
    if (t & static_cast<uint32_t>( nc::gfx::ParameterType::VEC3 ))
        return 3;
    if (t & static_cast<uint32_t>( nc::gfx::ParameterType::VEC2 ))
        return 2;
    return 1;
}

// TODO: reuse the default drawers????
bool draw_uniform_element( const nc::MaterialParam& p_param, uint8_t* ptr )
{
    const uint32_t type = static_cast<uint32_t>( p_param.type );
    const bool is_float = ( type & static_cast<uint32_t>( nc::gfx::ParameterType::FLOAT_32 ) ) != 0;
    const bool is_unsig = ( type & static_cast<uint32_t>( nc::gfx::ParameterType::UNSIGNED ) ) != 0;
    const int comps     = uniform_component_count( p_param.type );

    if (p_param.widget == nc::gfx::ParamWidget::COLOR && is_float && comps >= 3) {
        auto* f = reinterpret_cast<float*>( ptr );
        float ui[4] = { linear_to_srgb( f[0] ), linear_to_srgb( f[1] ), linear_to_srgb( f[2] ),
                        comps >= 4 ? f[3] : 1.0f };
        const bool changed = comps == 4 ? ImGui::ColorEdit4( "##v", ui, ImGuiColorEditFlags_Float )
                                        : ImGui::ColorEdit3( "##v", ui, ImGuiColorEditFlags_Float );
        if (changed) {
            f[0] = srgb_to_linear( ui[0] );
            f[1] = srgb_to_linear( ui[1] );
            f[2] = srgb_to_linear( ui[2] );
            if (comps >= 4)
                f[3] = ui[3];
        }
        return changed;
    }

    if (p_param.widget == nc::gfx::ParamWidget::SLIDER) {
        bool changed = false;
        if (comps == 1) {
            if (is_float)
                changed |=
                    ImGui::SliderFloat( "##v", reinterpret_cast<float*>( ptr ), p_param.range_min, p_param.range_max );
            else
                changed |= ImGui::SliderInt(
                    "##v", reinterpret_cast<int*>( ptr ), static_cast<int>( p_param.range_min ),
                    static_cast<int>( p_param.range_max )
                );
            return changed;
        }
        if (is_float) {
            auto* f             = reinterpret_cast<float*>( ptr );
            const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
            const float total   = ImGui::CalcItemWidth();
            const float cell    = ( total - spacing * static_cast<float>( comps - 1 ) ) / static_cast<float>( comps );
            for (int i = 0; i < comps; ++i) {
                if (i)
                    ImGui::SameLine( 0.0f, spacing );
                ImGui::PushID( i );
                ImGui::SetNextItemWidth( cell );
                changed |= ImGui::SliderFloat( "##c", &f[i], p_param.range_min, p_param.range_max );
                ImGui::PopID();
            }
        }
        return changed;
    }

    if (is_float) {
        auto* f = reinterpret_cast<float*>( ptr );
        switch (comps) {
            case 4:
                return ImGui::DragFloat4( "##v", f, 0.00001f, 0.0f, 0.0f, "%.5f" );
            case 3:
                return ImGui::DragFloat3( "##v", f, 0.00001f, 0.0f, 0.0f, "%.5f" );
            case 2:
                return ImGui::DragFloat2( "##v", f, 0.00001f, 0.0f, 0.0f, "%.5f" );
            default:
                return ImGui::DragFloat( "##v", f, 0.00001f, 0.0f, 0.0f, "%.5f" );
        }
    }
    if (is_unsig)
        return ImGui::DragScalar( "##v", ImGuiDataType_U32, ptr, 1.0f );
    return ImGui::DragInt( "##v", reinterpret_cast<int*>( ptr ), 1.0f );
}

} // namespace

namespace {

const char* file_part( const char* path )
{
    const char* s = std::strrchr( path, '/' );
    if (!s)
        s = std::strrchr( path, '\\' );
    return s ? s + 1 : path;
}

ImVec4 sample_material_preview_color( const nc::Material& mat )
{
    ImVec4 col{ 0.25f, 0.55f, 0.85f, 1.0f };
    const auto params = mat.get_params();
    for (const auto& p : params) {
        if (p.is_texture() || !p.element_type || !p.value.has_value())
            continue;

        std::string n( p.name.data(), p.name.size() );
        for (char& c : n)
            c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );

        if (n.find( "albedo" ) != std::string::npos || n.find( "basecolor" ) != std::string::npos ||
            n.find( "base_color" ) != std::string::npos || n.find( "diffuse" ) != std::string::npos ||
            n.find( "color" ) != std::string::npos || n.find( "tint" ) != std::string::npos) {

            if (p.value_count() >= 3) {
                const float* f = static_cast<const float*>( p.value.element_ptr( 0 ) );
                col.x          = linear_to_srgb( f[0] );
                col.y          = linear_to_srgb( f[1] );
                col.z          = linear_to_srgb( f[2] );
                if (p.value_count() >= 4)
                    col.w = f[3];
                break;
            }
        }
    }
    return col;
}

} // namespace

void MaterialInspectorPlugin::parse_begin( nc::Scene& p_scene, PropertyGrid& grid, nc::TypedPtr p_value, int p_depth )
{
    auto mat = p_value.try_as<nc::Material>();
    if (!mat)
        return;

    auto shader = mat->get_shader();

    if (shader && !shader->get_path().is_valid()) {
        grid.begin_prop_row( "Shader", p_depth );
        ImGui::Text( "custom" );
        ImGui::SameLine();
        if (ImGui::SmallButton( "Reload" )) {
            // The import driver + refresh_materials_using_shader will pick it up
        }
        ImGui::SetItemTooltip( "Reload shader and refresh materials using it" );
    } else {
        grid.begin_prop_row( "Shader", p_depth );
        ImGui::TextDisabled( "default/none" );
    }

    grid.begin_prop_row( "Preview", p_depth );
    const ImVec4 preview_col = sample_material_preview_color( *mat );
    ImGui::ColorButton(
        "##matprev", preview_col, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoBorder, ImVec2( 28, 28 )
    );
}

void MaterialInspectorPlugin::parse_end( nc::Scene& p_scene, PropertyGrid& grid, nc::TypedPtr p_value, int p_depth )
{
    ( void ) p_scene;

    auto mat = p_value.try_as<nc::Material>();
    if (!mat)
        return;

    auto shader = mat->get_shader();
    if (!shader) {
        grid.begin_prop_row( "Shader Parameters", p_depth );
        ImGui::TextDisabled( "No MaterialShader" );
        return;
    }

    const auto params = mat->get_params();
    if (params.empty()) {
        grid.begin_prop_row( "Shader Parameters", p_depth );
        ImGui::TextDisabled( "Shader has no exposed parameters" );
        return;
    }

    std::string current_header;

    for (const auto& param : params) {
        if (!param.element_type && !param.is_texture())
            continue;

        const std::string full( param.name.data(), param.name.size() );
        const auto dot         = full.rfind( '.' );
        const std::string leaf = ( dot == std::string::npos ) ? full : full.substr( dot + 1 );
        char pretty_name[1024]{};
        nc::types::prettify_var_name( leaf, pretty_name, sizeof( pretty_name ) );

        const std::string header( param.header.data(), param.header.size() );
        if (!header.empty() && header != current_header) {
            current_header = header;
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex( 0 );
            ImGui::SeparatorText( header.c_str() );
            ImGui::TableSetColumnIndex( 1 );
        }

        ImGui::PushID( full.c_str() );

        bool field_changed = false;
        nc::TypedVar edited;
        uint32_t array_size = 1;
        if (!param.is_texture()) {
            array_size = param.array_size > 0 ? param.array_size : 1;
            edited     = param.value;
            if (edited.count() != array_size)
                edited = nc::TypedVar::array_of( param.element_type, array_size );
        }
        const bool is_array = !param.is_texture() && array_size > 1;

        if (is_array) {
            bool open = grid.begin_tree_row( pretty_name, p_depth, ImGuiTreeNodeFlags_DefaultOpen );
            ImGui::TextDisabled( "[%u items]", array_size );
            if (open) {
                for (uint32_t i = 0; i < array_size; ++i) {
                    ImGui::PushID( static_cast<int>( i ) );
                    char elem_label[32];
                    std::snprintf( elem_label, sizeof elem_label, "[%u]", i );
                    grid.begin_prop_row( elem_label, p_depth + 1 );
                    field_changed |= draw_uniform_element( param, static_cast<uint8_t*>( edited.element_ptr( i ) ) );
                    ImGui::PopID();
                }
            }
        } else if (param.is_texture()) {
            grid.begin_prop_row( pretty_name, p_depth );
            nc::RID current = param.texture_rid;

            if (current.is_valid()) {
                ImGui::SameLine();
            }

            if (ImGui::Button( current.is_valid() ? "..." : "(none)" )) {
                // Asset picker trigger point
            }

            if (ImGui::BeginDragDropTarget()) {
                if (auto payload = ImGui::AcceptDragDropPayload( PropertyGrid::ASSET_PAYLOAD )) {
                    const char* path = static_cast<const char*>( payload->Data );
                }
                ImGui::EndDragDropTarget();
            }

            if (ImGui::BeginPopupContextItem( "##texctx" )) {
                if (ImGui::MenuItem( "Clear" )) {
                    mat->set_param( nc::StringView( full ), nc::TypedVar() );
                    field_changed = true;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        } else {
            // scalar uniform
            grid.begin_prop_row( pretty_name, p_depth );
            field_changed |= draw_uniform_element( param, static_cast<uint8_t*>( edited.element_ptr( 0 ) ) );
        }

        if (!param.is_texture() && field_changed) {
            mat->set_param( nc::StringView( full ), edited );
            field_changed = true;
        }

        ImGui::PopID();
    }
}

} // namespace sea::editor
