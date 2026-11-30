// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: app_context.h

#pragma once

#include <ncore/types/typedb.h>
#include <ncore/utils/command_line_parser.h>
#include <ncore/utils/config.h>

#include "services/servicedb.h"

namespace nc {

/**
 * @brief A semantic version representation for the application.
 */
struct NCAPI AppVersion {
    NC_PROPERTY() int major           = 0;
    NC_PROPERTY() int minor           = 0;
    NC_PROPERTY() int patch           = 0;
    NC_PROPERTY() char identifier[32] = "n";

    void get_formatted( char* p_buffer, size_t p_size ) const
    {
        std::snprintf( p_buffer, p_size, "v%d.%d.%d-%s", major, minor, patch, identifier );
    }
};

/**
 * @brief AppDesc can be used to initialize an app with the given specification.
 */
struct NCAPI AppDesc {
    NC_PROPERTY() StringView name;                 // Name of the application.
    NC_PROPERTY() AppVersion version;              // Semantic version of the application.
    NC_PROPERTY() StringView config_file;          // Relative path to the application's config file.
    NC_PROPERTY() CommandLineParser* cmdline_args; // The command-line arguments provided to the application.
    NC_PROPERTY() Span<const std::byte> splash_bmp;
};

/**
 * @brief State of an Application object.
 */
struct NCAPI AppContext {
    NC_PROPERTY() AppDesc app_desc;          // Descriptor used to init this application.
    NC_PROPERTY() Ref<CfgFile> config;       // Parsed application config (loaded once in Application::init).
    NC_PROPERTY() ServiceDB services;        // Registry of all registered engine services.
    NC_PROPERTY() bool is_running   = false; // Whether game loop is still looping.
    NC_PROPERTY() uint64_t ticks    = 0;     // Ticks since first run() frame.
    NC_PROPERTY() double delta_time = 0.0;
};

} // namespace nc
