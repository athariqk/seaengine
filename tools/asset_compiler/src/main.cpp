// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: main.cpp - entry point for asset compiler CLI tool

#include <filesystem>

#include <ncore/runtime/register_base_types.h>
#include <ncore/types/typedb.h>
#include <ncore/utils/command_line_parser.h>
#include <ncore/utils/log.h>

#include "asset_compiler.h"
#include "backends/slang/slang_module_compiler.h"
#include "backends/stb/stb_cubemap_compiler.h"
#include "backends/stb/stb_image_compiler.h"
#include "backends/truetype/truetype_font_compiler.h"

constexpr const char* TOOL_NAME     = "Asset Compiler Tool - NCORE Engine";
constexpr const char* TOOL_CMD_NAME = "assetc";

int main( int argc, char* argv[] )
{
    nc::register_base_types();
    nc::TypeDB::initialize();
    nc::register_resource_types();

    nc::CommandLineParser args;
    args.add_required_string( "pack", "output .pak filename (e.g. shaders.pak)" );
    args.add_required_string( "root", "source folder to compile into the pack" );
    args.add_required_string( "outdir", "directory to write the .pak into" );
    args.add_optional_bool( "quiet", "sets minimum log level to Error" );

    nc::log::set_pattern( "%v" );

    if (!args.parse( argc, argv )) {
        nc::log::print_error( "Failed parsing arguments: " + args.get_error_message() );
        args.print_help( TOOL_CMD_NAME );
        return 1;
    }

    auto pack_name = nc::String( args.get_string( "pack" ) );
    auto root      = nc::String( args.get_string( "root" ) );
    auto out_dir   = nc::String( args.get_string( "outdir" ) );
    auto quiet     = args.get_bool( "quiet" );

    nc::log::set_min_level( quiet ? nc::log::Level::Error : nc::log::Level::Info );

    nc::log::print( TOOL_NAME );
    nc::log::print( "Copyright (c) SeaWorks Interactive. All rights reserved" );
    nc::log::print( "Version: \t 0.1.0" );

    nc::AssetCompiler assets( root );
    assets.register_compiler<nc::StbImageCompiler>();
    assets.register_compiler<nc::StbCubemapCompiler>();
    assets.register_compiler<nc::SlangModuleCompiler>();
    assets.register_compiler<nc::TrueTypeFontCompiler>();

    nc::FileSystemPath pak_path = nc::FileSystemPath( out_dir ) / pack_name;
    nc::log::printf( "Compiling {}...", pack_name );

    if (assets.compile_pack( root, pak_path.string() ) == nc::Error::OK) {
        nc::log::printf( "OK" );
        return 0;
    }

    nc::log::print_error( "FAILED" );
    return 1;
}
