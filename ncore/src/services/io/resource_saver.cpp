// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_saver.cpp

#include <ncore/services/io/resource_format_binary.h>
#include <ncore/services/io/resource_saver.h>
#include <ncore/utils/log.h>

namespace nc {

Error ResourceSaver::init( const Ref<ConfigFile>& p_cfg_file )
{
    register_saver<ResourceFormatSaverBinary>();
    return Error::OK;
}

void ResourceSaver::shutdown() {}

Error ResourceSaver::save(
    const Ref<IResource>& p_resource, const fs::Path& p_output_path, const ResourceHeader* p_meta
)
{
    if (!p_resource) {
        NC_LOG_ERROR_C( log::IO, "cannot serialize a null resource" );
        return Error::ERR_INVALID_PARAMETER;
    }

    if (!p_output_path.is_valid()) {
        NC_LOG_ERROR_C( log::IO, "'{}' is not a valid data/ path", p_output_path );
        return Error::ERR_INVALID_PARAMETER;
    }

    Ref<IResourceFormatSaver> handler = find_handler( p_resource->get_resource_type() );
    if (!handler) {
        NC_LOG_ERROR_C( log::IO, "no saver registered for format id '{}'", p_resource->get_resource_type().to_string() );
        return Error::ERR_NOT_SUPPORTED;
    }

    return handler->save( p_resource, p_output_path, p_meta );
}

void ResourceSaver::register_saver( const Ref<IResourceFormatSaver>& p_saver )
{
    NC_FAIL_MSG_RET( _num_savers < MAX_SAVERS, "Reached number of max savers, won't register" );
    _savers[_num_savers++] = p_saver;
}

Ref<IResourceFormatSaver> ResourceSaver::find_handler( const ResourceTypeId& p_format_id ) const
{
    for (int i = 0; i < _num_savers; ++i) {
        if (_savers[i] && _savers[i]->is_handling_format( p_format_id ))
            return _savers[i];
    }
    return nullptr;
}

} // namespace nc
