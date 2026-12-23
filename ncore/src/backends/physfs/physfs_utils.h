// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: physfs_utils.h

#pragma once

#include <physfs.h>

#include <ncore/foundation/errors.h>
#include <ncore/utils/log.h>

namespace nc::backends::physfs {

inline Error map_physfs_error( PHYSFS_ErrorCode p_code )
{
    switch (p_code) {
        case PHYSFS_ERR_OK:
            return Error::OK;
        case PHYSFS_ERR_OUT_OF_MEMORY:
            return Error::ERR_OUT_OF_MEMORY;
        case PHYSFS_ERR_NOT_INITIALIZED:
        case PHYSFS_ERR_NO_WRITE_DIR:
            return Error::ERR_NOT_CONFIGURED;
        case PHYSFS_ERR_UNSUPPORTED:
            return Error::ERR_NOT_SUPPORTED;
        case PHYSFS_ERR_INVALID_ARGUMENT:
        case PHYSFS_ERR_BAD_FILENAME:
            return Error::ERR_INVALID_PARAMETER;
        case PHYSFS_ERR_NOT_FOUND:
        case PHYSFS_ERR_NOT_MOUNTED:
            return Error::ERR_FILE_NOT_FOUND;
        case PHYSFS_ERR_CORRUPT:
            return Error::ERR_FILE_CORRUPT;
        case PHYSFS_ERR_PERMISSION:
            return Error::ERR_FILE_CANT_OPEN;
        case PHYSFS_ERR_READ_ONLY:
            return Error::ERR_FILE_CANT_WRITE;
        case PHYSFS_ERR_IO:
        case PHYSFS_ERR_OS_ERROR:
            return Error::ERR_FILE_CANT_READ;
        default:
            return Error::FAIL;
    }
}

inline Error report_physfs_fail( const char* p_what, StringView p_path )
{
    const PHYSFS_ErrorCode code = PHYSFS_getLastErrorCode();
    const Error err             = map_physfs_error( code );
    const char* message         = PHYSFS_getErrorByCode( code );

    NC_LOG_DEBUG_C(
        log::IO, "VFS {} '{}' failed: {} ({})", p_what, str::or_null( p_path.data() ), get_error_string( err ),
        message ? message : "unknown error"
    );
    return err;
}

} // namespace nc::backends::physfs
