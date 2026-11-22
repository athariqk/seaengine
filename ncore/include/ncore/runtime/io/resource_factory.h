// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_factory.h

#pragma once

#include <ncore/object/reference.h>

#include "resource.h"

namespace nc {

class NCAPI ResourceFactory {
public:
    using Creator = Ref<IResource> ( * )();

    static ResourceFactory& get();

    ResourceFactory( const ResourceFactory& )            = delete;
    ResourceFactory& operator=( const ResourceFactory& ) = delete;
    ResourceFactory( ResourceFactory&& )                 = delete;
    ResourceFactory& operator=( ResourceFactory&& )      = delete;

    void register_type( ResourceFormatId p_id, Creator p_creator );

    Ref<IResource> create( ResourceFormatId p_id ) const;

private:
    ResourceFactory()  = default;
    ~ResourceFactory() = default;

private:
    HashMap<ResourceFormatId, Creator> creators;
};

} // namespace nc
