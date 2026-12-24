// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: register_base_types.cpp

#include <ncore/object/object_info.h>
#include <ncore/runtime/register_base_types.h>
#include <ncore/runtime/resources/audio_clip.h>
#include <ncore/runtime/resources/environment_map.h>
#include <ncore/runtime/resources/font.h>
#include <ncore/runtime/resources/image.h>
#include <ncore/runtime/resources/material.h>
#include <ncore/runtime/resources/mesh.h>
#include <ncore/runtime/resources/shader.h>
#include <ncore/services/io/resource_factory.h>
#include <ncore/types/classinfo.h>
#include <ncore/types/typedb.h>

namespace nc {

void NCAPI register_base_types()
{
    TypeDB::get()->register_type<bool>( "bool" );
    TypeDB::get()->register_type<int>( "int" );
    TypeDB::get()->register_type<unsigned int>( "unsigned int" );
    TypeDB::get()->register_type<long>( "long" );
    TypeDB::get()->register_type<unsigned long>( "unsigned long" );
    TypeDB::get()->register_type<long long>( "long long" );
    TypeDB::get()->register_type<unsigned long long>( "unsigned long long" );
    TypeDB::get()->register_type<float>( "float" );
    TypeDB::get()->register_type<double>( "double" );
    TypeDB::get()->register_type<char>( "char" );
    TypeDB::get()->register_type<unsigned char>( "unsigned char" );
    TypeDB::get()->register_type<short>( "short" );
    TypeDB::get()->register_type<unsigned short>( "unsigned short" );
    // std::byte is an enumerator-less scoped enum. ncore-reflector skips empty
    // enums, so we register it manually so that Blob / vector<std::byte>
    // have a valid element TypeInfo for VectorClass visitation.
    // We deliberately classify it as UINT8 (not ENUM) via kind_of.
    TypeDB::get()->register_type<std::byte>( "std::byte" );
    TypeDB::get()->register_type<types::StringClass, nc::String>( "nc::String" );
    TypeDB::get()->register_type<types::ObjectClass<Object>, Object>( "nc::Object" );
    TypeDB::get()->register_type<types::ObjectClass<RefCounted>, RefCounted>( "nc::RefCounted" );
}

template<typename T>
    requires std::default_initializable<T>
Ref<IResource> create_instance()
{
    return Ref<T>::create();
}

void NCAPI register_resource_types()
{
    ResourceFactory::get()->register_type( AudioClip::get_static_resource_type(), &create_instance<AudioClip> );
    ResourceFactory::get()->register_type(
        EnvironmentMap::get_static_resource_type(), &create_instance<EnvironmentMap>
    );
    ResourceFactory::get()->register_type( Font::get_static_resource_type(), &create_instance<Font> );
    ResourceFactory::get()->register_type( Image::get_static_resource_type(), &create_instance<Image> );
    ResourceFactory::get()->register_type( Texture2d::get_static_resource_type(), &create_instance<Texture2d> );
    ResourceFactory::get()->register_type( Mesh::get_static_resource_type(), &create_instance<Mesh> );
    ResourceFactory::get()->register_type( Shader::get_static_resource_type(), &create_instance<Shader> );
    ResourceFactory::get()->register_type( Material::get_static_resource_type(), &create_instance<Material> );
    ResourceFactory::get()->register_type(
        MaterialShader::get_static_resource_type(), &create_instance<MaterialShader>
    );
}

} // namespace nc
