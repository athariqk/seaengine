// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: export.h

#pragma once

#ifdef WIN32
#ifdef NCTOOLS_EXPORTS
#define NCTOOLS_API __declspec( dllexport )
#else
#define NCTOOLS_API __declspec( dllimport )
#endif
#else
#define NCTOOLS_API __attribute__( ( visibility( "default" ) ) )
#endif
