// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_factory.cpp

#include <algorithm>

#include <ncore/services/io/resource_factory.h>

namespace nc {

ResourceFactory* ResourceFactory::get()
{
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wexit-time-destructors"
    static ResourceFactory inst;
#pragma clang diagnostic pop
    return &inst;
}

void ResourceFactory::register_type( ResourceTypeId p_id, Creator p_creator )
{
    _creators[p_id] = p_creator;
}

void ResourceFactory::get_registered_types( DynamicArray<ResourceTypeId>& p_out ) const
{
    p_out.clear();
    p_out.reserve( _creators.size() );
    for (const auto& [id, creator] : _creators) {
        ( void ) creator;
        p_out.push_back( id );
    }

    std::sort( p_out.begin(), p_out.end(), []( const ResourceTypeId& p_a, const ResourceTypeId& p_b ) {
        return p_a.value < p_b.value;
    } );
}

Ref<IResource> ResourceFactory::create( ResourceTypeId p_id ) const
{
    auto it = _creators.find( p_id );
    return it != _creators.end() ? it->second() : nullptr;
}

} // namespace nc
