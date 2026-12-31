// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: slang_compiler_base.cpp

#include <cctype>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

#include <ncore/runtime/resources/shader.h>
#include <ncore/graphics/gfx_types.h>
#include <ncore/shaders/shader_lib.h>
#include <ncore/utils/log.h>
#include <ncore_tools/resources/compiler_context.h>
#include <ncore_tools/resources/compilers/slang_compiler_base.h>

namespace nc::tools {

namespace {

Slang::ComPtr<slang::IGlobalSession> g_slang_global_session;
int g_slang_global_session_users = 0;

} // namespace

NC_IMPLEMENT_CLASS( SlangCompilerBase, IResourceCompiler )

SlangCompilerBase::SlangCompilerBase()
{
    if (g_slang_global_session_users++ == 0) {
        SlangResult r = slang::createGlobalSession( g_slang_global_session.writeRef() );
        if (SLANG_FAILED( r )) {
            NC_LOG_ERROR_C( log::IO, "failed to create Slang global session" );
            g_slang_global_session_users = 0;
        }
    }
}

SlangCompilerBase::~SlangCompilerBase()
{
    if (g_slang_global_session_users > 0 && --g_slang_global_session_users == 0) {
        g_slang_global_session = nullptr;
        slang::shutdown();
    }
}

bool SlangCompilerBase::is_handling_extension( StringView p_ext ) const
{
    if (p_ext.size() != 6)
        return false;

    String lower( p_ext );
    for (char& c : lower)
        c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
    return lower == ".slang";
}

static gfx::ParameterType translate_slang_type( slang::TypeReflection* p_type )
{
    if (!p_type)
        return gfx::ParameterType::UNKNOWN;

    // unwrap array types to get the base element type
    while (p_type && p_type->getKind() == slang::TypeReflection::Kind::Array) {
        p_type = p_type->getElementType();
    }
    if (!p_type)
        return gfx::ParameterType::UNKNOWN;

    auto kind   = p_type->getKind();
    auto scalar = p_type->getScalarType();

    // textures and samplers
    if (kind == slang::TypeReflection::Kind::Resource) {
        // NOTE: previously masked the shape with SLANG_RESOURCE_BASE_SHAPE_MASK
        // *before* testing the array flag, which lives outside that mask — this
        // meant is_array could never be true. Test the raw shape first.
        auto raw_shape = p_type->getResourceShape();
        auto is_array  = ( raw_shape & SLANG_TEXTURE_ARRAY_FLAG ) != 0;
        auto shape     = raw_shape & SLANG_RESOURCE_BASE_SHAPE_MASK;
        switch (shape) {
            case SLANG_TEXTURE_2D:
                return is_array ? gfx::ParameterType::TEXTURE_2D_ARRAY : gfx::ParameterType::TEXTURE_2D;
            case SLANG_TEXTURE_CUBE:
                return is_array ? gfx::ParameterType::TEXTURE_CUBED_ARRAY : gfx::ParameterType::TEXTURE_CUBED;
            default:
                break;
        }
    }

    if (kind == slang::TypeReflection::Kind::SamplerState) {
        return gfx::ParameterType::SAMPLER;
    }

    // matrices
    if (kind == slang::TypeReflection::Kind::Matrix) {
        size_t row_count = p_type->getRowCount();
        size_t col_count = p_type->getColumnCount();

        if (scalar == slang::TypeReflection::ScalarType::Float32 && row_count == 4 && col_count == 4)
            return gfx::ParameterType::MAT4;

        NC_LOG_WARN_C(
            log::IO, "translate_slang_type: unsupported matrix shape {}x{}, scalar={}", row_count, col_count,
            static_cast<int>( scalar )
        );
        return gfx::ParameterType::UNKNOWN;
    }

    // vectors
    if (kind == slang::TypeReflection::Kind::Vector) {
        size_t elem_count = p_type->getElementCount();
        switch (scalar) {
            case slang::TypeReflection::ScalarType::Float32:
                switch (elem_count) {
                    case 2:
                        return gfx::ParameterType::FLOAT2;
                    case 3:
                        return gfx::ParameterType::FLOAT3;
                    case 4:
                        return gfx::ParameterType::FLOAT4;
                    default:
                        break;
                }
                break;

            case slang::TypeReflection::ScalarType::Int32:
                switch (elem_count) {
                    case 2:
                        return gfx::ParameterType::INT2;
                    case 3:
                        return gfx::ParameterType::INT3;
                    case 4:
                        return gfx::ParameterType::INT4;
                    default:
                        break;
                }
                break;

            case slang::TypeReflection::ScalarType::UInt16:
                if (elem_count == 4)
                    return gfx::ParameterType::USHORT4;
                break;

            case slang::TypeReflection::ScalarType::UInt8:
                if (elem_count == 4)
                    return gfx::ParameterType::UBYTE4_NORM;
                break;

            default:
                break;
        }

        NC_LOG_WARN_C(
            log::IO, "translate_slang_type: unsupported vector element count {}, scalar={}", elem_count,
            static_cast<int>( scalar )
        );
        return gfx::ParameterType::UNKNOWN;
    }

    // pure scalars
    if (kind == slang::TypeReflection::Kind::Scalar) {
        switch (scalar) {
            case slang::TypeReflection::ScalarType::Float16:
                return gfx::ParameterType::FLOAT_16;
            case slang::TypeReflection::ScalarType::Float32:
                return gfx::ParameterType::FLOAT_32; // Or gfx::ParameterType::FLOAT
            case slang::TypeReflection::ScalarType::Float64:
                return gfx::ParameterType::FLOAT_64;
            case slang::TypeReflection::ScalarType::Int8:
                return gfx::ParameterType::INT_8;
            case slang::TypeReflection::ScalarType::Int16:
                return gfx::ParameterType::INT_16;
            case slang::TypeReflection::ScalarType::Int32:
                return gfx::ParameterType::INT_32; // Or gfx::ParameterType::INT
            case slang::TypeReflection::ScalarType::Int64:
                return gfx::ParameterType::INT_64;
            case slang::TypeReflection::ScalarType::Bool:
                return gfx::ParameterType::BOOL;
            case slang::TypeReflection::ScalarType::UInt32:
                return gfx::ParameterType::UINT;
            case slang::TypeReflection::ScalarType::UInt16:
                return gfx::ParameterType::USHORT;
            default:
                break;
        }
    }

    NC_LOG_WARN_C(
        log::IO, "translate_slang_type: unhandled Slang TypeReflection Kind={}, Scalar={}", static_cast<int>( kind ),
        static_cast<int>( scalar )
    );
    return gfx::ParameterType::UNKNOWN;
}

static gfx::ResourceType classify_resource_type( slang::TypeReflection* p_type )
{
    auto shape      = p_type->getResourceShape();
    auto base_shape = shape & SLANG_RESOURCE_BASE_SHAPE_MASK;

    switch (base_shape) {
        case SLANG_STRUCTURED_BUFFER:
            if (p_type->getResourceAccess() == SLANG_RESOURCE_ACCESS_READ_WRITE) {
                return gfx::ResourceType::BUFFER_UAV;
            }
            [[fallthrough]]; // fall to readonly buffer p_type
        case SLANG_BYTE_ADDRESS_BUFFER:
            return gfx::ResourceType::BUFFER_SRV;
        case SLANG_TEXTURE_1D:
        case SLANG_TEXTURE_2D:
        case SLANG_TEXTURE_3D:
        case SLANG_TEXTURE_CUBE:
        case SLANG_TEXTURE_BUFFER:
            if (p_type->getResourceAccess() == SLANG_RESOURCE_ACCESS_READ_WRITE) {
                return gfx::ResourceType::TEXTURE_UAV;
            }
            return gfx::ResourceType::TEXTURE_SRV;
        default:
            break;
    }
    NC_LOG_WARN_C(
        log::IO, "classify_resource_type: unhandled resource base shape {}", static_cast<int>( base_shape )
    );
    return gfx::ResourceType::UNKNOWN;
}

static String get_slang_parameter_name( slang::ParameterCategory p_category )
{
    switch (p_category) {
        case slang::ParameterCategory::None:
            return "None";
        case slang::ParameterCategory::Mixed:
            return "Mixed";
        case slang::ParameterCategory::ConstantBuffer: // Same target as MetalBuffer
            return "Constant Buffer";
        case slang::ParameterCategory::ShaderResource: // Same target as MetalTexture
            return "Shader Resource";
        case slang::ParameterCategory::UnorderedAccess:
            return "Unordered Access";
        case slang::ParameterCategory::VaryingInput:  // Same target as VertexInput
            return "Varying Input";
        case slang::ParameterCategory::VaryingOutput: // Same target as FragmentOutput
            return "Varying Output";
        case slang::ParameterCategory::SamplerState:
            return "Sampler State";
        case slang::ParameterCategory::Uniform:
            return "Uniform";
        case slang::ParameterCategory::DescriptorTableSlot:
            return "Descriptor Table Slot";
        case slang::ParameterCategory::SpecializationConstant:
            return "Specialization Constant";
        case slang::ParameterCategory::PushConstantBuffer:
            return "Push Constant Buffer";
        case slang::ParameterCategory::RegisterSpace:
            return "Register Space";
        case slang::ParameterCategory::GenericResource:
            return "Generic Resource";
        case slang::ParameterCategory::RayPayload:
            return "Ray Payload";
        case slang::ParameterCategory::HitAttributes:
            return "Hit Attributes";
        case slang::ParameterCategory::CallablePayload:
            return "Callable Payload";
        case slang::ParameterCategory::ShaderRecord:
            return "Shader Record";
        case slang::ParameterCategory::ExistentialTypeParam:
            return "Existential Type Param";
        case slang::ParameterCategory::ExistentialObjectParam:
            return "Existential Object Param";
        case slang::ParameterCategory::SubElementRegisterSpace:
            return "Sub Element Register Space";
        case slang::ParameterCategory::InputAttachmentIndex:
            return "Input Attachment Index";
        case slang::ParameterCategory::MetalArgumentBufferElement:
            return "Metal Argument Buffer Element";
        case slang::ParameterCategory::MetalAttribute:
            return "Metal Attribute";
        case slang::ParameterCategory::MetalPayload:
            return "Metal Payload";
    }
    return "Unknown";
}

Error SlangCompilerBase::compile_internal( const ResourceCompileContext& p_ctx, bool p_material ) const
{
    NC_FAIL_MSG_RETVAL(
        !p_ctx.get_input_path().empty(), Error::ERR_INVALID_PARAMETER,
        "Filepath to modules are required for compilation."
    );

    Session session( p_ctx.get_source_root() );
    NC_FAIL_COND_RETVAL( session.is_valid(), session.status );

    const auto compile_start = std::chrono::steady_clock::now();
    auto elapsed_ms          = [&]( const std::chrono::steady_clock::time_point& p_from ) {
        return std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - p_from ).count();
    };

    auto fullpath_str = p_ctx.get_input_path().string();
    auto path_key     = p_ctx.get_input_path().filename().string();

    slang::IModule* module = nullptr;
    {
        const auto parse_start = std::chrono::steady_clock::now();
        Slang::ComPtr<slang::IBlob> diags;
        module = session.slang_session->loadModule( fullpath_str.c_str(), diags.writeRef() );
        if (diags && diags->getBufferSize() > 0) {
            auto diags_str = static_cast<const char*>( diags->getBufferPointer() );
            NC_LOG_DEBUG_C( log::IO, "{}", diags_str );
        }

        if (!module) {
            return Error::ERR_COMPILATION_FAILED;
        }

        NC_LOG_INFO_C(
            log::IO, "Shader '{}' parsed (module + includes) in {:.1f} ms", path_key, elapsed_ms( parse_start )
        );
    }

    // See also https://docs.shader-slang.org/en/latest/compilation-api.html#get-target-kernel-code

    MaterialShaderDesc mat_shader_desc;
    if (p_material) {
        reflect_material_attributes( module, mat_shader_desc );
        if (!mat_shader_desc.is_material || !mat_shader_desc.material_type) {
            NC_LOG_ERROR_C( log::IO, "Material shader '{}' defines no material struct", path_key );
            return Error::ERR_COMPILATION_FAILED;
        }
    }

    DynamicArray<Slang::ComPtr<slang::IEntryPoint>> entry_points;

    for (SlangInt32 i = 0; i < module->getDefinedEntryPointCount(); i++) {
        Slang::ComPtr<slang::IEntryPoint> ep;
        if (SLANG_FAILED( module->getDefinedEntryPoint( i, ep.writeRef() ) )) {
            NC_LOG_ERROR_C( log::IO, "Getting entry point at idx '{}' failed", i );
            continue;
        }
        entry_points.push_back( std::move( ep ) );
    }

    // Support "just the struct" materials using the ncore shader library.
    // The user .slang defines only the concrete material struct (no entry points) and does:
    //   import spatial;   // or "import canvas;"
    //   public struct MyMat : ISpatialMaterial { ... }   // (or ICanvasMaterial)
    //
    // The library declares `type_param Material : ISpatialMaterial;` (at module global scope)
    // and owns the [shader] entry points written against it.
    // We preload the library, use its entry points, include the user module (so the concrete
    // type is visible), and specialize using the concrete type found via reflection.
    // Preloading is kept deliberate (only inside this branch).
    // ------------------------------------------------------------------
    slang::IModule* effective_module = module; // may switch to library for "just the struct" case
    bool using_library_entry_points  = false;

    if (p_material && entry_points.empty()) {
        NC_LOG_INFO_C(
            log::IO,
            "Shader '{}' has no entry points but looks like a material struct - using ncore library entry points + "
            "specialization",
            path_key
        );

        // Load the specific submodule that defines the entry points for this material kind.
        // Materials do `import spatial;` or `import canvas;`.
        const char* lib_name = ( mat_shader_desc.material_kind == RenderType::SPATIAL ) ? "spatial" : "canvas";

        auto lib_it = session.lib_modules.find( lib_name );
        if (lib_it == session.lib_modules.end() || !lib_it->second) {
            NC_LOG_ERROR_C( log::IO, "Library module '{}' was not preloaded", lib_name );
            return Error::ERR_COMPILATION_FAILED;
        }
        slang::IModule* lib_module = lib_it->second;

        // Collect the entry points from the library module (they are parameterized by the type_param)
        entry_points.clear();
        for (SlangInt32 i = 0; i < lib_module->getDefinedEntryPointCount(); i++) {
            Slang::ComPtr<slang::IEntryPoint> ep;
            if (SLANG_FAILED( lib_module->getDefinedEntryPoint( i, ep.writeRef() ) )) {
                continue;
            }
            entry_points.push_back( std::move( ep ) );
        }

        if (entry_points.empty()) {
            NC_LOG_ERROR_C( log::IO, "Library module '{}' provided no entry points", lib_name );
            return Error::ERR_COMPILATION_FAILED;
        }

        effective_module           = lib_module;
        using_library_entry_points = true;
    }

    if (entry_points.empty()) {
        NC_LOG_ERROR_C( log::IO, "Shader '{}' defines no entry points", path_key );
        return Error::ERR_COMPILATION_FAILED;
    }

    DynamicArray<ShaderModuleDesc> programs;

    for (auto& entry_point : entry_points) {
        slang::IEntryPoint* ep = entry_point.get();
        const auto stage_start = std::chrono::steady_clock::now();

        // Composition for just-the-struct case:
        // - effective_module (the library module that owns the entry points + `type_param Material`)
        // - user module (defines the concrete struct implementing ISpatialMaterial / ICanvasMaterial)
        // - the entry point from the library
        //
        // The concrete type becomes visible for specialization via the user module in the composite.
        DynamicArray<slang::IComponentType*> comps;
        comps.push_back( effective_module );
        if (using_library_entry_points) {
            comps.push_back( module ); // original user .slang that defined the concrete material struct
        }
        comps.push_back( ep );

        Slang::ComPtr<slang::IComponentType> composed;
        {
            Slang::ComPtr<slang::IBlob> diags;
            auto r = session.slang_session->createCompositeComponentType(
                comps.data(), ( int ) comps.size(), composed.writeRef(), diags.writeRef()
            );
            if (diags && diags->getBufferSize() > 0)
                NC_LOG_DEBUG_C( log::IO, "{}", static_cast<const char*>( diags->getBufferPointer() ) );
            if (SLANG_FAILED( r ))
                continue;
        }
        // The library entry points declare `type_param Material : ISpatialMaterial` (or ICanvasMaterial).
        // Specialization binds the concrete material struct found in the user module.
        const auto spec_count                        = composed->getSpecializationParamCount();
        Slang::ComPtr<slang::IComponentType> to_link = composed;
        if (spec_count > 0) {
            if (!mat_shader_desc.material_type || spec_count != 1) {
                NC_LOG_ERROR_C(
                    log::IO, "Shader '{}' has {} specialization parameter(s) that cannot be bound to the material type",
                    path_key, spec_count
                );
                continue;
            }

            slang::SpecializationArg arg = slang::SpecializationArg::fromType( mat_shader_desc.material_type );

            Slang::ComPtr<slang::IComponentType> specialized;
            Slang::ComPtr<slang::IBlob> diags;
            auto r = composed->specialize( &arg, 1, specialized.writeRef(), diags.writeRef() );
            if (diags && diags->getBufferSize() > 0)
                NC_LOG_DEBUG_C( log::IO, "{}", static_cast<const char*>( diags->getBufferPointer() ) );
            if (SLANG_FAILED( r ) || !specialized) {
                NC_LOG_ERROR_C(
                    log::IO, "Specializing shader '{}' with material type '{}' failed", path_key,
                    mat_shader_desc.material_type->getName()
                );
                continue;
            }
            to_link = specialized;
        }

        Slang::ComPtr<slang::IComponentType> linked;
        {
            Slang::ComPtr<slang::IBlob> diags;
            auto r = to_link->link( linked.writeRef(), diags.writeRef() );
            if (diags && diags->getBufferSize() > 0)
                NC_LOG_DEBUG_C( log::IO, "{}", static_cast<const char*>( diags->getBufferPointer() ) );
            if (SLANG_FAILED( r ))
                continue;
        }

        Slang::ComPtr<slang::IBlob> spirv_code;
        {
            Slang::ComPtr<slang::IBlob> diags;
            auto r = linked->getEntryPointCode( 0, 0, spirv_code.writeRef(), diags.writeRef() );
            if (diags && diags->getBufferSize() > 0)
                NC_LOG_DEBUG_C( log::IO, "{}", static_cast<const char*>( diags->getBufferPointer() ) );
            if (SLANG_FAILED( r ) || !spirv_code) {
                NC_LOG_ERROR_C(
                    log::IO, "Generating target code for '{}' failed (0x{:08X})", path_key, static_cast<uint32_t>( r )
                );
                continue;
            }
        }

        auto* prog_layout = linked->getLayout();
        if (!prog_layout) {
            NC_LOG_ERROR_C( log::IO, "Failed to get program layout for '{}'", path_key );
            continue;
        }
        auto* linked_ep_layout = prog_layout->getEntryPointByIndex( 0 );
        if (!linked_ep_layout) {
            NC_LOG_ERROR_C( log::IO, "Linked component for '{}' has no entry point layout", path_key );
            continue;
        }
        const auto stage = linked_ep_layout->getStage();

        NC_LOG_INFO_C(
            log::IO, "Shader '{}' entry point '{}' compiled (stage={}, {} bytes, {:.1f} ms)", path_key,
            ep->getFunctionReflection()->getName(),
            stage == SLANG_STAGE_VERTEX     ? "VS"
            : stage == SLANG_STAGE_FRAGMENT ? "PS"
            : stage == SLANG_STAGE_COMPUTE  ? "CS"
                                            : "?",
            spirv_code->getBufferSize(), elapsed_ms( stage_start )
        );
        ShaderModuleDesc entry_out;
        entry_out.entrypoint = ep->getFunctionReflection()->getName();

        //-----------------------------
        // REFLECTION PHASE

        switch (stage) {
            case SLANG_STAGE_VERTEX:
                entry_out.stage = gfx::ShaderStage::VERTEX;
                break;
            case SLANG_STAGE_FRAGMENT:
                entry_out.stage = gfx::ShaderStage::PIXEL;
                break;
            case SLANG_STAGE_COMPUTE:
                entry_out.stage = gfx::ShaderStage::COMPUTE;
                break;
            default:
                entry_out.stage = gfx::ShaderStage::NONE;
                break;
        }

        auto words   = static_cast<const uint32_t*>( spirv_code->getBufferPointer() );
        size_t count = spirv_code->getBufferSize() / sizeof( uint32_t );
        entry_out.bytecode.assign( words, words + count );

        auto entry_ep_layout = linked_ep_layout;
        if (entry_out.stage == gfx::ShaderStage::COMPUTE && entry_ep_layout) {
            SlangUInt thread_group_sizes[3] = {};
            entry_ep_layout->getComputeThreadGroupSize( 3, thread_group_sizes );
            entry_out.num_threads_x = static_cast<uint32_t>( thread_group_sizes[0] );
            entry_out.num_threads_y = static_cast<uint32_t>( thread_group_sizes[1] );
            entry_out.num_threads_z = static_cast<uint32_t>( thread_group_sizes[2] );
            NC_LOG_INFO_C(
                log::IO, "Compute shader '{}' compiled - numthreads=({}, {}, {})", entry_out.entrypoint,
                entry_out.num_threads_x, entry_out.num_threads_y, entry_out.num_threads_z
            );
        }

        reflect_module_params( prog_layout, entry_out );
        reflect_entry_point_params( linked_ep_layout, entry_out.stage, entry_out.params, entry_out.vert_layout );

        programs.push_back( std::move( entry_out ) );
    }

    if (programs.empty()) {
        NC_LOG_ERROR_C( log::IO, "Shader '{}' produced no entry points", path_key );
        return Error::ERR_COMPILATION_FAILED;
    }

    Ref<IResource> resource;
    if (p_material) {
        auto ms               = Ref<MaterialShader>::create( programs );
        ms->cull_mode         = mat_shader_desc.cull_mode;
        ms->depth_test        = mat_shader_desc.depth_test;
        ms->depth_write       = mat_shader_desc.depth_write;
        ms->blend             = mat_shader_desc.blend;
        ms->multisample_state = mat_shader_desc.multisample_state;
        ms->color_format      = mat_shader_desc.color_format;
        ms->material_type     = mat_shader_desc.material_kind;
        resource              = ms;
    } else {
        resource = Ref<Shader>::create( programs );
    }

    ResourceHeader header( resource->get_version(), resource->get_resource_type(), p_ctx.get_resource_hash() );
    p_ctx.get_descriptor()->get_install_dependencies( header.install_dependencies );

    if (auto err = save_resource( resource, p_ctx, header ); NC_FAILED( err ))
        return err;

    NC_LOG_INFO_C( log::IO, "Shader '{}' fully compiled in {:.1f} ms", path_key, elapsed_ms( compile_start ) );
    return Error::OK;
}

// ---------------------------------------------------------------------------

namespace {

/**
 * @brief Recursively collect a source file and every quoted `#include` it reaches.
 *
 * Resolution mirrors the shader compiler: the including file's own directory
 * first, then p_search_paths in order. p_out receives p_file first; p_seen
 * dedupes across calls. Only quoted includes create file dependencies; module
 * imports resolve from the embedded shader library and are not reported.
 */
void scan_quoted_includes(
    const PlatformPath& p_file, Span<const PlatformPath> p_search_paths, DynamicArray<PlatformPath>& p_out,
    HashSet<String>& p_seen, const PlatformPath& p_original_file
)
{
    const PlatformPath normalized = p_file.lexically_normal();
    if (!p_seen.insert( String( normalized.generic_string().c_str() ) ).second)
        return;

    if (normalized != p_original_file) // skip own file.
        p_out.push_back( normalized );

    std::ifstream in( normalized );
    if (!in.is_open())
        return;

    std::string line;
    while (std::getline( in, line )) {
        const auto directive = line.find( "#include" );
        if (directive == std::string::npos)
            continue;

        const auto first_quote = line.find( '"', directive );
        if (first_quote == std::string::npos)
            continue;

        const auto second_quote = line.find( '"', first_quote + 1 );
        if (second_quote == std::string::npos)
            continue;

        const std::string include = line.substr( first_quote + 1, second_quote - first_quote - 1 );
        if (include.empty())
            continue;

        std::error_code ec;

        const PlatformPath relative = normalized.parent_path() / include;
        if (std::filesystem::is_regular_file( relative, ec )) {
            scan_quoted_includes( relative, p_search_paths, p_out, p_seen, p_original_file );
            continue;
        }

        for (const auto& base : p_search_paths) {
            const PlatformPath candidate = base / include;
            if (std::filesystem::is_regular_file( candidate, ec )) {
                scan_quoted_includes( candidate, p_search_paths, p_out, p_seen, p_original_file );
                break;
            }
        }
    }
}

} // namespace

void SlangCompilerBase::get_additional_dependencies(
    const PlatformPath& p_source_root, const PlatformPath& p_source_file, DynamicArray<PlatformPath>& p_out
) const
{
    const PlatformPath& root = p_source_root;
    PlatformPath paths[DEFAULT_SEARCH_PATH_COUNT];
    for (size_t i = 0; i < DEFAULT_SEARCH_PATH_COUNT; ++i)
        paths[i] = root / DEFAULT_SEARCH_PATHS[i];

    HashSet<String> seen;
    scan_quoted_includes( p_source_file, paths, p_out, seen, p_source_file.lexically_normal() );
}

// ---------------------------------------------------------------------------

// Reads editor presentation hints ([Color], [Range(min,max)], [Header("...")]) off a
// uniform variable into the reflected field. No session needed: user attributes are
// enumerated directly on the VariableReflection.
static void read_field_ui_attrs( slang::VariableReflection* p_var, ShaderParamField& p_out )
{
    if (!p_var)
        return;

    const unsigned count = p_var->getUserAttributeCount();
    for (unsigned i = 0; i < count; ++i) {
        auto* attr = p_var->getUserAttributeByIndex( i );
        if (!attr || !attr->getName())
            continue;

        const char* name = attr->getName();
        if (std::strcmp( name, "Color" ) == 0) {
            p_out.widget = gfx::ParamWidget::COLOR;
        } else if (std::strcmp( name, "Range" ) == 0) {
            p_out.widget = gfx::ParamWidget::SLIDER;
            float mn   = 0.0f;
            float mx   = 0.0f;
            if (attr->getArgumentCount() >= 2) {
                attr->getArgumentValueFloat( 0, &mn );
                attr->getArgumentValueFloat( 1, &mx );
            }
            p_out.range_min = mn;
            p_out.range_max = mx;
        } else if (std::strcmp( name, "Header" ) == 0) {
            size_t len = 0;
            if (const char* text = attr->getArgumentValueString( 0, &len ); text && len > 0)
                p_out.header = String( text, len );
        }
    }
}

void SlangCompilerBase::reflect_fields(
    slang::TypeLayoutReflection* p_type_layout, uint32_t p_base_offset, const String& p_name_prefix, uint32_t p_binding_space,
    gfx::ShaderStage p_stage, DynamicArray<ShaderParamField>& p_out_fields, DynamicArray<ShaderParamDesc>& p_out_params
) const
{
    if (!p_type_layout)
        return;

    for (unsigned f = 0; f < p_type_layout->getFieldCount(); f++) {
        auto field = p_type_layout->getFieldByIndex( f );
        if (!field)
            continue;

        auto field_type = field->getTypeLayout();
        if (!field_type)
            continue;

        String raw_name   = field->getName() ? String( field->getName() ) : String();
        String field_name = p_name_prefix.empty() ? raw_name : p_name_prefix + "." + raw_name;

        auto field_kind = field_type->getKind();

        // unwrap arrays to inspect the element kind, but remember we saw one
        auto element_type_layout = field_type;
        uint32_t array_size      = 1;
        size_t stride            = field_type->getStride();
        if (field_kind == slang::TypeReflection::Kind::Array) {
            array_size = static_cast<uint32_t>( field_type->getElementCount() );
            stride     = field_type->getElementStride( SlangParameterCategory::SLANG_PARAMETER_CATEGORY_UNIFORM );
            element_type_layout = field_type->getElementTypeLayout();
            field_kind          = element_type_layout ? element_type_layout->getKind() : field_kind;
        }

        // nested uniform struct -> recurse, keep accumulating byte offset
        if (field_kind == slang::TypeReflection::Kind::Struct) {
            reflect_fields(
                element_type_layout, p_base_offset + static_cast<uint32_t>( field->getOffset() ), field_name,
                p_binding_space, p_stage, p_out_fields, p_out_params
            );
            continue;
        }

        // resource/sampler nested inside a ParameterBlock -> its own descriptor
        // binding, not byte-offset uniform data
        if (field_kind == slang::TypeReflection::Kind::Resource ||
            field_kind == slang::TypeReflection::Kind::SamplerState) {
            ShaderParamDesc info;
            info.qualified_name = field_name;
            info.base_name      = raw_name;
            info.binding_space    = static_cast<gfx::BindingSet>( p_binding_space );
            info.binding_idx    = field->getBindingIndex();
            info.stage_mask     = p_stage;
            info.resource_type  = field_kind == slang::TypeReflection::Kind::SamplerState
                                      ? gfx::ResourceType::SAMPLER
                                      : classify_resource_type( element_type_layout->getType() );
            info.param_type     = translate_slang_type( element_type_layout->getType() );
            if (field_kind != slang::TypeReflection::Kind::SamplerState) {
                auto access     = element_type_layout->getType()->getResourceAccess();
                info.cpu_access = ( access == SLANG_RESOURCE_ACCESS_READ_WRITE )
                                      ? gfx::ResourceCpuAccessFlags::READ_WRITE
                                      : gfx::ResourceCpuAccessFlags::READ;
            }
            NC_LOG_DEBUG_C(
                log::IO, "param='{}' type='{}' space={} idx={}", info.qualified_name,
                TypeDB::get()->get_enum_name( &info.resource_type ), info.binding_space, info.binding_idx
            );
            p_out_params.push_back( std::move( info ) );
            continue;
        }

        // plain uniform data: scalar/vector/matrix, possibly arrayed
        ShaderParamField out;
        out.qualified_name = field_name;
        out.base_name      = raw_name;
        out.offset         = p_base_offset + static_cast<uint32_t>( field->getOffset() );
        out.size           = static_cast<uint32_t>( field_type->getSize() );
        out.stride         = stride;
        out.type           = translate_slang_type( field_type->getType() );
        out.array_size     = array_size;
        read_field_ui_attrs( field->getVariable(), out );
        p_out_fields.push_back( out );

        NC_LOG_DEBUG_C(
            log::IO,
            "  field '{}' type='{}' offset={} size={} stride={} array_size={} widget={} range=[{},{}] header='{}'",
            out.qualified_name, TypeDB::get()->get_enum_name( &out.type ), out.offset, out.size, out.stride, out.array_size,
            TypeDB::get()->get_enum_name( &out.widget ), out.range_min, out.range_max, out.header.c_str()
        );
    }
}

void SlangCompilerBase::reflect_module_params( slang::ProgramLayout* p_module_layout, ShaderModuleDesc& p_module ) const
{
    for (unsigned j = 0; j < p_module_layout->getParameterCount(); j++) {
        auto param = p_module_layout->getParameterByIndex( j );
        if (!param)
            continue;

        auto type_layout = param->getTypeLayout();
        if (!type_layout)
            continue;

        auto original_kind = type_layout->getKind();

        if (original_kind == slang::TypeReflection::Kind::ConstantBuffer ||
            original_kind == slang::TypeReflection::Kind::ParameterBlock) {
            type_layout = type_layout->getElementTypeLayout();
        }

        NC_LOG_DEBUG_C(
            log::IO, "param='{}' category='{}' kind={} field_count={} space={} idx={}", param->getName(),
            get_slang_parameter_name( param->getCategory() ), static_cast<int>( original_kind ),
            type_layout->getFieldCount(), param->getBindingSpace(), param->getBindingIndex()
        );

        ShaderParamDesc info;
        info.qualified_name   = param->getName() ? param->getName() : ""; // avoid std::string ctor(nullptr_t) crash
        info.base_name        = info.qualified_name;
        info.total_size_bytes = type_layout->getSize();
        info.stage_mask       = p_module.stage;
        info.binding_space    = static_cast<gfx::BindingSet>( param->getBindingSpace() );
        info.binding_idx      = param->getBindingIndex();

        switch (original_kind) {
            case slang::TypeReflection::Kind::ConstantBuffer:
                info.resource_type = gfx::ResourceType::CONSTANT_BUFFER;
                info.element_stride =
                    type_layout->getElementStride( SlangParameterCategory::SLANG_PARAMETER_CATEGORY_CONSTANT_BUFFER );
                if (param->getCategory() == slang::ParameterCategory::PushConstantBuffer) {
                    info.flags = gfx::ResourceFlags::INLINE_CONSTANTS;
                }
                break;
            case slang::TypeReflection::Kind::ParameterBlock:
                // ParameterBlock<T> is its own descriptor set, distinct from a
                // plain ConstantBuffer<T>. It may contain a mix of uniform data
                // and resources/samplers — those are pulled out into their own
                // ShaderParamDesc entries by reflect_fields below rather than
                // living in `fields`.
                info.resource_type = gfx::ResourceType::CONSTANT_BUFFER;

                // In the case of SubElementRegisterSpace category, Slang got the definition
                // of D3D12's "space" and "index" term in reverse??
                info.binding_space = static_cast<gfx::BindingSet>( param->getBindingIndex() );
                info.binding_idx   = param->getBindingSpace();
                break;
            case slang::TypeReflection::Kind::Resource:
                info.resource_type = classify_resource_type( type_layout->getType() );
                // param_type drives descriptor wiring (which fallback texture a material binds
                // for an unset slot) — without it the slot defaults to UNKNOWN, whose all-ones
                // mask makes every texture-dimension test match.
                info.param_type = translate_slang_type( type_layout->getType() );
                {
                    auto access     = type_layout->getType()->getResourceAccess();
                    info.cpu_access = ( access == SLANG_RESOURCE_ACCESS_READ_WRITE )
                                          ? gfx::ResourceCpuAccessFlags::READ_WRITE
                                          : gfx::ResourceCpuAccessFlags::READ;
                }
                break;
            case slang::TypeReflection::Kind::SamplerState:
                info.resource_type = gfx::ResourceType::SAMPLER;
                info.param_type    = gfx::ParameterType::SAMPLER;
                break;
            default:
                info.resource_type = gfx::ResourceType::CONSTANT_BUFFER;
                info.element_stride =
                    type_layout->getElementStride( SlangParameterCategory::SLANG_PARAMETER_CATEGORY_CONSTANT_BUFFER );
                break;
        }

        // Binding space/index come from Slang's own reflection. For ParameterBlock the
        // terms are reversed (see the switch above), and the concrete material block now
        // carries an explicit [[vk::binding]], so the values are authoritative without
        // consulting SPIR-V.

        NC_LOG_DEBUG_C(
            log::IO, "  binding '{}' -> set={} idx={}", info.qualified_name,
            static_cast<uint32_t>( info.binding_space ), info.binding_idx
        );

        // Recursively reflect fields for anything struct-shaped (plain struct,
        // ConstantBuffer<T>, or ParameterBlock<T>). Resource/sampler params
        // themselves have no fields to walk (getFieldCount() == 0), so this is
        // a no-op for those and safe to call unconditionally.
        reflect_fields(
            type_layout, 0, info.qualified_name, info.binding_space, p_module.stage, info.fields, p_module.params
        );

        p_module.params.push_back( std::move( info ) );
    }
}

void SlangCompilerBase::reflect_entry_point_params(
    slang::EntryPointLayout* p_ep_layout, gfx::ShaderStage p_stage, DynamicArray<ShaderParamDesc>& p_out_params,
    gfx::VertexLayout& p_out_vert_layout
) const
{
    if (!p_ep_layout)
        return;

    DynamicArray<ShaderParamDesc> varying_inputs;

    for (unsigned j = 0; j < p_ep_layout->getParameterCount(); j++) {
        auto param = p_ep_layout->getParameterByIndex( j );
        if (!param)
            continue;

        auto type_layout = param->getTypeLayout();
        if (!type_layout)
            continue;

        // Classify the parameter by its binding category.
        bool has_varying_input       = false;
        bool has_constant_buffer     = false;
        bool has_push_constant       = false;
        bool has_resource_or_sampler = false;

        for (unsigned c = 0; c < param->getCategoryCount(); c++) {
            switch (param->getCategoryByIndex( c )) {
                case slang::ParameterCategory::VaryingInput:
                    has_varying_input = true;
                    break;
                case slang::ParameterCategory::ConstantBuffer:
                    has_constant_buffer = true;
                    break;
                case slang::ParameterCategory::PushConstantBuffer:
                    has_push_constant = true;
                    break;
                case slang::ParameterCategory::SamplerState:
                case slang::ParameterCategory::ShaderResource:
                case slang::ParameterCategory::UnorderedAccess:
                    has_resource_or_sampler = true;
                    break;
                default:
                    break;
            }
        }

        // --- Varying inputs (vertex attributes) ---
        if (has_varying_input) {
            if (type_layout->getKind() == slang::TypeReflection::Kind::Struct) {
                uint32_t running_offset = 0;

                for (unsigned f = 0; f < type_layout->getFieldCount(); f++) {
                    auto field = type_layout->getFieldByIndex( f );
                    if (!field)
                        continue;
                    auto field_type = field->getTypeLayout();
                    if (!field_type)
                        continue;

                    auto* sem = field->getSemanticName();
                    if (sem && _strnicmp( sem, "SV_", 3 ) == 0)
                        continue;

                    ShaderParamDesc info;
                    info.qualified_name = field->getName() ? field->getName() : "";
                    info.base_name      = info.qualified_name;
                    info.semantic_name  = sem ? sem : "";
                    info.resource_type  = gfx::ResourceType::VARYING_INPUT;
                    info.param_type     = translate_slang_type( field_type->getType() );
                    info.location       = static_cast<uint32_t>( field->getBindingIndex() );
                    info.offset         = running_offset;
                    info.binding_idx    = 0;
                    varying_inputs.push_back( std::move( info ) );

                    running_offset += static_cast<uint32_t>( field_type->getSize() );
                }

                uint32_t vertex_stride = static_cast<uint32_t>( type_layout->getSize() );
                for (auto& p : varying_inputs)
                    p.element_stride = vertex_stride;

            } else {
                auto* sem = param->getSemanticName();
                if (sem && _strnicmp( sem, "SV_", 3 ) == 0)
                    continue;

                ShaderParamDesc info;
                info.qualified_name = param->getName() ? param->getName() : "";
                info.base_name      = info.qualified_name;
                info.semantic_name  = sem ? sem : "";
                info.resource_type  = gfx::ResourceType::VARYING_INPUT;
                info.param_type     = translate_slang_type( type_layout->getType() );
                info.location       = static_cast<uint32_t>( param->getBindingIndex() );
                info.offset         = 0;
                info.binding_idx    = 0;
                info.element_stride = static_cast<uint32_t>( type_layout->getSize() );
                varying_inputs.push_back( std::move( info ) );
            }
            continue;
        }

        // --- Push constants / uniform constant buffers ---
        if (has_push_constant || has_constant_buffer) {
            auto kind = type_layout->getKind();

            // Unwrap ConstantBuffer / ParameterBlock to get the element type
            if (kind == slang::TypeReflection::Kind::ConstantBuffer ||
                kind == slang::TypeReflection::Kind::ParameterBlock) {
                type_layout = type_layout->getElementTypeLayout();
            }

            ShaderParamDesc info;
            info.qualified_name = param->getName() ? param->getName() : "";
            info.base_name      = info.qualified_name;
            info.stage_mask     = p_stage;

            if (has_push_constant) {
                info.resource_type = gfx::ResourceType::CONSTANT_BUFFER;
                info.flags         = gfx::ResourceFlags::INLINE_CONSTANTS;
                info.binding_space = static_cast<gfx::BindingSet>( param->getBindingSpace() );
                info.binding_idx   = param->getBindingIndex();
            } else {
                info.resource_type = gfx::ResourceType::CONSTANT_BUFFER;
                info.element_stride =
                    type_layout->getElementStride( SlangParameterCategory::SLANG_PARAMETER_CATEGORY_CONSTANT_BUFFER );
                info.total_size_bytes = type_layout->getSize();
                info.binding_space    = static_cast<gfx::BindingSet>( param->getBindingSpace() );
                info.binding_idx      = param->getBindingIndex();
            }

            NC_LOG_DEBUG_C(
                log::IO, "EP param '{}' category='{}' push={} flags={}", info.qualified_name,
                has_push_constant ? "PushConstant" : "ConstantBuffer", has_push_constant,
                static_cast<uint32_t>( info.flags )
            );

            reflect_fields( type_layout, 0, info.qualified_name, info.binding_space, p_stage, info.fields, p_out_params );

            p_out_params.push_back( std::move( info ) );
            continue;
        }

        // --- Resources / samplers nested in the EP scope ---
        if (has_resource_or_sampler) {
            ShaderParamDesc info;
            info.qualified_name = param->getName() ? param->getName() : "";
            info.base_name      = info.qualified_name;
            info.binding_space  = static_cast<gfx::BindingSet>( param->getBindingSpace() );
            info.binding_idx    = param->getBindingIndex();
            info.stage_mask     = p_stage;

            auto kind = type_layout->getKind();
            if (kind == slang::TypeReflection::Kind::Resource) {
                info.resource_type = classify_resource_type( type_layout->getType() );
                info.param_type    = translate_slang_type( type_layout->getType() );
                auto slang_access  = type_layout->getType()->getResourceAccess();
                info.cpu_access    = ( slang_access == SLANG_RESOURCE_ACCESS_READ_WRITE )
                                         ? gfx::ResourceCpuAccessFlags::READ_WRITE
                                         : gfx::ResourceCpuAccessFlags::READ;
            } else if (kind == slang::TypeReflection::Kind::SamplerState) {
                info.resource_type = gfx::ResourceType::SAMPLER;
            } else {
                info.resource_type = gfx::ResourceType::CONSTANT_BUFFER;
            }

            NC_LOG_DEBUG_C(
                log::IO, "EP resource '{}' type='{}' space={} idx={}", info.qualified_name,
                TypeDB::get()->get_enum_name( &info.resource_type ), info.binding_space, info.binding_idx
            );

            p_out_params.push_back( std::move( info ) );
            continue;
        }

        NC_LOG_DEBUG_C(
            log::IO, "EP param '{}' skipped (unrecognized category count={})", param->getName(),
            param->getCategoryCount()
        );
    }

    // Build vertex p_module_layout from varying inputs
    p_out_vert_layout.reserve( p_out_vert_layout.size() + varying_inputs.size() );
    for (const auto& p : varying_inputs) {
        gfx::VertexLayoutElement elem;
        elem.location        = p.location;
        elem.type            = p.param_type;
        elem.buffer_slot     = p.binding_idx;
        elem.stride          = static_cast<uint32_t>( p.element_stride );
        elem.relative_offset = static_cast<uint32_t>( p.offset );
        elem.normalized      = false;
        elem.frequency       = gfx::VertexFrequency::PER_VERTEX;
        p_out_vert_layout.push_back( elem );
    }

    NC_LOG_DEBUG_C( log::IO, "vertex layout (reflected, {} elements):", p_out_vert_layout.size() );
    for (auto& ve : p_out_vert_layout) {
        NC_LOG_DEBUG_C(
            log::IO, "   slot={} loc={} type={} rel_offset={} stride={} semantic='{}'", ve.buffer_slot, ve.location,
            TypeDB::get()->get_enum_name( &ve.type ), ve.relative_offset, ve.stride,
            ve.hlsl_semantic.data() ? ve.hlsl_semantic : "N/A"
        );
    }

    for (auto& p : varying_inputs)
        p_out_params.push_back( std::move( p ) );
}

// ---------------------------------------------------------------------------
// Material attribute reflection
// ---------------------------------------------------------------------------

static int get_int_attr( slang::TypeReflection* p_type, const char* p_name, int p_fallback = 0 )
{
    auto* attr = p_type->findUserAttributeByName( p_name );
    if (!attr)
        return p_fallback;
    int val = p_fallback;
    if (attr->getArgumentCount() > 0)
        attr->getArgumentValueInt( 0, &val );
    return val;
}

void SlangCompilerBase::reflect_material_attributes( slang::IModule* p_module, MaterialShaderDesc& p_out_desc ) const
{
    if (!p_module)
        return;

    auto* module_reflection = p_module->getModuleReflection();
    if (!module_reflection)
        return;

    for (unsigned i = 0; i < module_reflection->getChildrenCount(); i++) {
        auto* child = module_reflection->getChild( i );
        if (!child || child->getKind() != slang::DeclReflection::Kind::Struct)
            continue;

        auto* type = child->getType();
        if (!type)
            continue;

        // Check for any material attribute — if found, this is a material struct
        bool has_any = type->findUserAttributeByName( "CullMode" ) || type->findUserAttributeByName( "FillMode" ) ||
                       type->findUserAttributeByName( "DepthTest" ) || type->findUserAttributeByName( "DepthWrite" ) ||
                       type->findUserAttributeByName( "Blend" ) || type->findUserAttributeByName( "ColorFormat" );
        if (!has_any)
            continue;

        p_out_desc.is_material   = true;
        p_out_desc.material_type = type;
        p_out_desc.cull_mode     = static_cast<gfx::CullMode>( get_int_attr( type, "CullMode", 0 ) );
        p_out_desc.depth_test    = get_int_attr( type, "DepthTest", 0 ) != 0;
        p_out_desc.depth_write   = get_int_attr( type, "DepthWrite", 0 ) != 0;
        p_out_desc.blend         = static_cast<gfx::BlendPreset>( get_int_attr( type, "Blend", 1 ) );
        p_out_desc.color_format  = static_cast<gfx::TextureFormat>(
            get_int_attr( type, "ColorFormat", static_cast<int>( gfx::TextureFormat::RGBA8_UNORM_SRGB ) )
        );

        // ISpatialMaterial's fragment() returns SurfaceOutput (a struct),
        // ICanvasMaterial's returns float4 (a vector).
        p_out_desc.material_kind = RenderType::SPATIAL;
        for (unsigned c = 0; c < child->getChildrenCount(); ++c) {
            auto* member = child->getChild( c );
            if (!member || member->getKind() != slang::DeclReflection::Kind::Func)
                continue;
            auto* fn = member->asFunction();
            if (!fn || !fn->getName() || std::strcmp( fn->getName(), "fragment" ) != 0)
                continue;
            auto* ret = fn->getReturnType();
            if (ret && ret->getKind() == slang::TypeReflection::Kind::Vector)
                p_out_desc.material_kind = RenderType::CANVAS;
            break;
        }

        NC_LOG_DEBUG_C(
            log::IO,
            "reflect_material_attributes: struct '{}' cull={} depth_test={} depth_write={} blend={} color_format={} kind={}",
            child->getName(), static_cast<int>( p_out_desc.cull_mode ), p_out_desc.depth_test, p_out_desc.depth_write,
            static_cast<int>( p_out_desc.blend ), static_cast<int>( p_out_desc.color_format ),
            static_cast<int>( p_out_desc.material_kind )
        );
        break; // take the first material struct found
    }
}

SlangCompilerBase::Session::Session( const PlatformPath& p_source_path )
{
    if (!g_slang_global_session) {
        NC_LOG_ERROR_C( log::IO, "No global session available" );
        status = Error::ERR_NOT_CONFIGURED;
        return;
    }

    std::string search_path_strings[DEFAULT_SEARCH_PATH_COUNT];
    for (size_t i = 0; i < DEFAULT_SEARCH_PATH_COUNT; i++) {
        PlatformPath full_path = p_source_path / DEFAULT_SEARCH_PATHS[i];
        search_path_strings[i] = full_path.string();
        NC_LOG_INFO_C( log::IO, "Shader search path #{} at {}", i, search_path_strings[i] );
    }

    const char* search_path_ptrs[DEFAULT_SEARCH_PATH_COUNT]{};
    for (size_t i = 0; i < DEFAULT_SEARCH_PATH_COUNT; i++) {
        search_path_ptrs[i] = search_path_strings[i].c_str();
    }

    slang::SessionDesc sd;
    slang::TargetDesc target;
    target.format              = SLANG_SPIRV;
    target.profile             = g_slang_global_session->findProfile( "spirv_1_5" );
    sd.targets                 = &target;
    sd.targetCount             = 1;
    sd.defaultMatrixLayoutMode = SlangMatrixLayoutMode::SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;
    sd.searchPaths             = search_path_ptrs;
    sd.searchPathCount         = static_cast<SlangInt>( DEFAULT_SEARCH_PATH_COUNT );

    const auto session_start = std::chrono::steady_clock::now();
    if (SLANG_FAILED( g_slang_global_session->createSession( sd, slang_session.writeRef() ) )) {
        NC_LOG_ERROR_C( log::IO, "Failed to create compile session" );
        status = Error::FAIL;
        return;
    }

    NC_LOG_INFO_C(
        log::IO, "Slang compile session created in {:.1f} ms",
        std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - session_start ).count()
    );

    // Modules loaded into the previous session are no longer valid.
    lib_modules.clear();

    // preload the ncore shader library.
    for (const auto& lib : ShaderLib::get_modules()) {
        Slang::ComPtr<slang::IBlob> diags;
        auto lib_blob = slang_createBlob( lib.ir.data(), lib.ir.size() );
        auto module =
            slang_session->loadModuleFromIRBlob( lib.name.data(), lib.name.data(), lib_blob, diags.writeRef() );
        if (!module) {
            NC_LOG_ERROR_C(
                log::IO, "Failed to load embedded module '{}':\n{}", lib.name.data(),
                diags ? static_cast<const char*>( diags->getBufferPointer() ) : ""
            );
            status = Error::ERR_FILE_CANT_READ;
            return;
        }
        lib_modules[lib.name] = module;
    }

	status = Error::OK;
}

bool SlangCompilerBase::Session::is_valid() const
{
    return status == Error::OK;
}

} // namespace nc::tools
