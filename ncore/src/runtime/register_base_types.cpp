// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: register_base_types.cpp

#include <ncore/object/object_info.h>
#include <ncore/runtime/io/resource_factory.h>
#include <ncore/runtime/register_base_types.h>
#include <ncore/runtime/resources/audio_clip.h>
#include <ncore/runtime/resources/cubemap.h>
#include <ncore/runtime/resources/font.h>
#include <ncore/runtime/resources/image.h>
#include <ncore/runtime/resources/material.h>
#include <ncore/runtime/resources/mesh.h>
#include <ncore/runtime/resources/shader.h>
#include <ncore/types/classinfo.h>
#include <ncore/types/typedb.h>

namespace nc {

void NCAPI register_base_types()
{
    TypeDB::register_type<bool>( "bool" );
    TypeDB::register_type<int>( "int" );
    TypeDB::register_type<unsigned int>( "unsigned int" );
    TypeDB::register_type<long>( "long" );
    TypeDB::register_type<unsigned long>( "unsigned long" );
    TypeDB::register_type<long long>( "long long" );
    TypeDB::register_type<unsigned long long>( "unsigned long long" );
    TypeDB::register_type<float>( "float" );
    TypeDB::register_type<double>( "double" );
    TypeDB::register_type<char>( "char" );
    TypeDB::register_type<unsigned char>( "unsigned char" );
    TypeDB::register_type<short>( "short" );
    TypeDB::register_type<unsigned short>( "unsigned short" );
    // std::byte is an enumerator-less scoped enum. cppreflector skips empty
    // enums, so we register it manually so that Blob / vector<std::byte>
    // have a valid element TypeInfo for VectorClass visitation.
    // We deliberately classify it as UINT8 (not ENUM) via kind_of.
    TypeDB::register_type<std::byte>( "std::byte" );
    TypeDB::register_type<types::StringClass, nc::String>( "nc::String" );
    TypeDB::register_type<types::ObjectClass<Object>, Object>( "nc::Object" );
    TypeDB::register_type<types::ObjectClass<RefCounted>, RefCounted>( "nc::RefCounted" );
}

template<typename T>
    requires std::default_initializable<T>
Ref<IResource> create_instance()
{
    return Ref<T>::create();
}

void NCAPI register_resource_types()
{
    ResourceFactory::get().register_type( AudioClip::get_static_format_id(), &create_instance<AudioClip> );
    ResourceFactory::get().register_type( CubeMap::get_static_format_id(), &create_instance<CubeMap> );
    ResourceFactory::get().register_type( Font::get_static_format_id(), &create_instance<Font> );
    ResourceFactory::get().register_type( Image::get_static_format_id(), &create_instance<Image> );
    ResourceFactory::get().register_type( Mesh::get_static_format_id(), &create_instance<Mesh> );
    ResourceFactory::get().register_type( Shader::get_static_format_id(), &create_instance<Shader> );
    ResourceFactory::get().register_type( Material::get_static_format_id(), &create_instance<Material> );
    ResourceFactory::get().register_type( MaterialShader::get_static_format_id(), &create_instance<MaterialShader> );
}

} // namespace nc
