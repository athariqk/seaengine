// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: errors.h - list of engine error codes

#pragma once

#include "../types/typedb.h" // a bit hacky
#include "collection.h"

namespace nc {

/*
 * The trailing comment on each enumerator is the human-readable message
 * returned by get_error_string(). ncore/codegen/resbuild.py reads this enum
 * and generates the lookup, so keep exactly one comment per code (COUNT is
 * the sentinel and must stay last).
 */

/**
 * @brief Engine error codes.
 */
enum class Error : uint8_t {
    OK = 0,                 ///< Ok
    FAIL,                   ///< Generic fail
    FATAL,                  ///< Fatal error
    ERR_ABORTED,            ///< Aborted
    ERR_NOT_AVAILABLE,      ///< What is requested is unsupported/unavailable
    ERR_NOT_CONFIGURED,     ///< The object being used hasn't been properly set up yet
    ERR_NOT_SUPPORTED,      ///< Not supported
    ERR_INVALID_PARAMETER,  ///< Parameter passed is invalid
    ERR_FILE_NOT_FOUND,     ///< File not found
    ERR_FILE_BAD_PATH,      ///< File bad path
    ERR_FILE_CANT_OPEN,     ///< Can't open file
    ERR_FILE_CANT_READ,     ///< Can't read file
    ERR_FILE_CANT_WRITE,    ///< Can't write file
    ERR_FILE_CORRUPT,       ///< File corrupt
    ERR_COMPILATION_FAILED, ///< Compilation failed
    ERR_LINK_FAILED,        ///< Link failed
    ERR_OUT_OF_MEMORY,      ///< Out of memory
    COUNT
};
NENUM(
    Error, NENUM_ELEMENT( Error, OK ), NENUM_ELEMENT( Error, FAIL ), NENUM_ELEMENT( Error, FATAL ),
    NENUM_ELEMENT( Error, ERR_ABORTED ), NENUM_ELEMENT( Error, ERR_NOT_AVAILABLE ),
    NENUM_ELEMENT( Error, ERR_NOT_CONFIGURED ), NENUM_ELEMENT( Error, ERR_NOT_SUPPORTED ),
    NENUM_ELEMENT( Error, ERR_INVALID_PARAMETER ), NENUM_ELEMENT( Error, ERR_FILE_NOT_FOUND ),
    NENUM_ELEMENT( Error, ERR_FILE_BAD_PATH ), NENUM_ELEMENT( Error, ERR_FILE_CANT_OPEN ),
    NENUM_ELEMENT( Error, ERR_FILE_CANT_READ ), NENUM_ELEMENT( Error, ERR_FILE_CANT_WRITE ),
    NENUM_ELEMENT( Error, ERR_FILE_CORRUPT ), NENUM_ELEMENT( Error, ERR_COMPILATION_FAILED ),
    NENUM_ELEMENT( Error, ERR_LINK_FAILED ), NENUM_ELEMENT( Error, ERR_OUT_OF_MEMORY )
)

/**
 * @brief Human-readable message for an error code.
 */
NCAPI StringView get_error_string( Error p_error );

} // namespace nc

#define NC_FAILED( expr ) ( ( expr ) != ::nc::Error::OK )
