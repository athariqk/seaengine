// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: app_context.h

#pragma once

#include <ncore/types/typedb.h>
#include <ncore/utils/config.h>

#include "services/servicedb.h"

namespace nc {

class CommandLineParser;

/**
 * @brief A semantic version representation for the application.
 */
struct NCAPI AppVersion {
    NC_PROPERTY() int major           = 0;
    NC_PROPERTY() int minor           = 0;
    NC_PROPERTY() int patch           = 0;
    NC_PROPERTY() char identifier[32] = "n";

    // TODO: construct from string, parse, etc.

    void get_formatted( char* p_buffer, size_t p_size ) const
    {
        std::snprintf( p_buffer, p_size, "v%d.%d.%d-%s", major, minor, patch, identifier );
    }
};

/**
 * @brief AppDesc can be used to initialize an app with the given specification.
 */
struct NCAPI AppDesc {
    NC_PROPERTY() const char* name     = nullptr;    // Name of the application.
    NC_PROPERTY() const char* org_name = nullptr;    // Name of company (optional).
    NC_PROPERTY() const char* user_dir = nullptr;    // Absolute/relative path to a writable user directory (optional).
    NC_PROPERTY() AppVersion version;                // Semantic version of the application.
    NC_PROPERTY() const char* config_file = nullptr; // Virtual path (data/ or user/) to the app's config file.
    NC_PROPERTY() int argc;
    NC_PROPERTY() char** argv;                       // Raw command-line argument strings.
    NC_PROPERTY() Span<const std::byte> splash_bmp;
    NC_PROPERTY() Span<const std::byte> icon_png;    // Optional default window icon (PNG RGBA).
};

/**
 * @brief State of an Application object.
 */
struct NCAPI AppContext {
    NC_PROPERTY() AppDesc app_desc;                // Descriptor used to init this application.
    NC_PROPERTY() Ref<ConfigFile> config;          // Parsed application config (loaded once in Application::init).
    NC_PROPERTY() ServiceDB services;              // Registry of all registered engine services.
    NC_PROPERTY() bool is_running         = false; // Whether game loop is still looping.
    NC_PROPERTY() uint64_t ticks          = 0;     // Ticks since first run() frame.
    NC_PROPERTY() double delta_time       = 0.0;
    NC_PROPERTY() int exit_code           = EXIT_FAILURE;
    NC_PROPERTY() CommandLineParser* args = nullptr; // Parsed command-line arguments.
};

} // namespace nc
