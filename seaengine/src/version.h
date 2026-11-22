// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: version.h

#pragma once

#include <generated/version.h>

#define STRINGIFY_IMPL( x ) #x
#define STRINGIFY( x )      STRINGIFY_IMPL( x )

#define SEAENGINE_VERSION_NUMBER                                                                                       \
    STRINGIFY( SEAENGINE_VERSION_MAJOR )                                                                               \
    "." STRINGIFY( SEAENGINE_VERSION_MINOR ) "." STRINGIFY( SEAENGINE_VERSION_PATCH )

#define SEAENGINE_VERSION_HEX                                                                                          \
    0x10000 * SEAENGINE_VERSION_MAJOR + 0x100 * SEAENGINE_VERSION_MINOR + SEAENGINE_VERSION_PATCH

#define SEAENGINE_VERSION_FULL_BUILD                                                                                   \
    SEAENGINE_VERSION_NUMBER "." SEAENGINE_VERSION_IDENTIFIER "." SEAENGINE_VERSION_BUILD_NAME

#define SEAENGINE_VERSION_FULL_NAME SEAENGINE_VERSION_NAME " v" SEAENGINE_VERSION_FULL_BUILD
