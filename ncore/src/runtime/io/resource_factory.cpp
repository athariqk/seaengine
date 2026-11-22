// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_factory.cpp

#include <ncore/runtime/io/resource_factory.h>

namespace nc {

ResourceFactory& ResourceFactory::get()
{
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wexit-time-destructors"
    static ResourceFactory inst;
#pragma clang diagnostic pop
    return inst;
}

void ResourceFactory::register_type( ResourceFormatId p_id, Creator p_creator )
{
    creators[p_id] = p_creator;
}

Ref<IResource> ResourceFactory::create( ResourceFormatId p_id ) const
{
    auto it = creators.find( p_id );
    return it != creators.end() ? it->second() : nullptr;
}

} // namespace nc
