// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: version.h - wrapper for generated version header

#pragma once

#include <generated/version.h>

#define STRINGIFY_IMPL( x ) #x
#define STRINGIFY( x )      STRINGIFY_IMPL( x )

#define NCORE_VERSION_NUMBER                                                                                           \
    STRINGIFY( NCORE_VERSION_MAJOR ) "." STRINGIFY( NCORE_VERSION_MINOR ) "." STRINGIFY( NCORE_VERSION_PATCH )

#define NCORE_VERSION_HEX 0x10000 * NCORE_VERSION_MAJOR + 0x100 * NCORE_VERSION_MINOR + NCORE_VERSION_PATCH

#define NCORE_VERSION_FULL_BUILD NCORE_VERSION_NUMBER "." NCORE_VERSION_BUILD_NAME

#define NCORE_VERSION_FULL_NAME NCORE_VERSION_NAME " v" NCORE_VERSION_FULL_BUILD
