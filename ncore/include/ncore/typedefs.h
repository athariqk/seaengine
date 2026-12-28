// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: typedefs.h - C++ macro definitions

#pragma once

#ifdef WIN32
#ifdef ncore_EXPORTS
#define NCAPI __declspec( dllexport )
#else
#define NCAPI __declspec( dllimport )
#endif

#else
#define NCAPI __attribute__( ( visibility( "default" ) ) )
#endif // WIN32

#ifdef __cplusplus
extern "C" {
#endif

NCAPI void ncore_init();

#ifdef __cplusplus
}
#endif

#define UNUSED( X ) ( void ) X

#if __has_cpp_attribute( clang::lifetimebound )
#define NC_LIFETIME_BOUND [[clang::lifetimebound]]
#else
#define NC_LIFETIME_BOUND
#endif
