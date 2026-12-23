// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: filesystem.cpp

#include <filesystem>
#include <physfs.h>
#include <string>

#include <backends/physfs/physfs_utils.h>

#include <ncore/filesystem/filesystem.h>
#include <ncore/filesystem/path.h>
#include <ncore/foundation/string.h>

namespace nc {

FileSystem* FileSystem::get()
{
    static FileSystem* instance = new FileSystem();
    return instance;
}

static void log_search_path_entry( void*, const char* p_entry )
{
    const char* mount_point = PHYSFS_getMountPoint( p_entry );
    NC_LOG_DEBUG_C( log::IO, "search path: '{}' mounted at '{}'.", p_entry, str::or_null( mount_point ) );
}

Error FileSystem::init( const char* p_argv0, const char* p_data_dir, const char* p_user_dir )
{
    if (_initialized)
        return Error::OK;

    if (!PHYSFS_init( p_argv0 ))
        return backends::physfs::report_physfs_fail( "init", {} );

    if (!PHYSFS_setWriteDir( p_user_dir )) {
        auto err = backends::physfs::report_physfs_fail( "setWriteDir", p_user_dir );
        PHYSFS_deinit();
        return err;
    }
    NC_LOG_DEBUG_C( log::IO, "write dir set to '{}'.", str::or_null( p_user_dir ) );

    _initialized = true; // set this early because mount() requires the flag to be true

    if (Error err = mount( p_data_dir, fs::Path::DATA_PREFIX, true ); NC_FAILED( err )) {
        NC_LOG_WARN_C( log::IO, "could not mount the data directory '{}'.", p_data_dir );
        shutdown();
        return err;
    }

    if (Error err = mount( p_user_dir, fs::Path::USER_PREFIX, true ); NC_FAILED( err )) {
        NC_LOG_ERROR_C( log::IO, "could not mount the user directory '{}'.", p_user_dir );
        shutdown();
        return err;
    }

    PHYSFS_getSearchPathCallback( log_search_path_entry, nullptr );

    return Error::OK;
}

void FileSystem::shutdown()
{
    if (!_initialized)
        return;

    PHYSFS_deinit();
    _initialized = false;
}

bool FileSystem::is_initialized() const
{
    return _initialized;
}

Error FileSystem::mount( const String& p_dir, StringView p_mount_point, bool p_prepend )
{
    if (!_initialized)
        return Error::ERR_NOT_CONFIGURED;

    if (!PHYSFS_mount( p_dir.c_str(), p_mount_point.empty() ? nullptr : p_mount_point.data(), p_prepend ? 0 : 1 )) {
        return backends::physfs::report_physfs_fail( "mount", p_dir );
    }

    return Error::OK;
}

Error FileSystem::unmount( const String& p_dir )
{
    if (!_initialized)
        return Error::ERR_NOT_CONFIGURED;

    if (!PHYSFS_unmount( p_dir.c_str() ))
        return backends::physfs::report_physfs_fail( "unmount", p_dir );

    return Error::OK;
}

Error FileSystem::unmount_all()
{
    if (!_initialized)
        return Error::ERR_NOT_CONFIGURED;

    auto paths        = get_search_paths();
    Error first_error = Error::OK;

    for (const String& entry : paths) {
        if (Error err = unmount( entry ); NC_FAILED( err ) && first_error == Error::OK)
            first_error = err;
    }

    return first_error;
}

bool FileSystem::exists( const fs::Path& p_path ) const
{
    if (!_initialized || !p_path.is_valid())
        return false;

    return PHYSFS_exists( p_path.get_main().data() ) != 0;
}

bool FileSystem::is_directory( const fs::Path& p_path ) const
{
    Stat info;
    if (Error err = stat( p_path, &info ); NC_FAILED( err ))
        return false;
    return info.type == fs::File::Type::DIRECTORY;
}

Error FileSystem::stat( const fs::Path& p_path, Stat* p_out ) const
{
    if (!_initialized)
        return Error::ERR_NOT_CONFIGURED;
    if (!p_out || !p_path.is_valid())
        return Error::ERR_INVALID_PARAMETER;

    PHYSFS_Stat info{};
    if (!PHYSFS_stat( p_path.get_main().data(), &info ))
        return backends::physfs::report_physfs_fail( "stat", p_path.get_main().data() );

    switch (info.filetype) {
        case PHYSFS_FILETYPE_REGULAR:
            p_out->type = fs::File::Type::FILE;
            break;
        case PHYSFS_FILETYPE_DIRECTORY:
            p_out->type = fs::File::Type::DIRECTORY;
            break;
        case PHYSFS_FILETYPE_SYMLINK:
            p_out->type = fs::File::Type::SYMLINK;
            break;
        default:
            p_out->type = fs::File::Type::OTHER;
            break;
    }

    p_out->size     = info.filesize > 0 ? static_cast<uint64_t>( info.filesize ) : 0;
    p_out->mod_time = info.modtime;
    return Error::OK;
}

String FileSystem::globalize_path( const fs::Path& p_path ) const
{
    const char* real_dir = PHYSFS_getRealDir( p_path.get_main().data() );
    if (!real_dir) {
        return String();
    }
    auto real_path = std::filesystem::path( real_dir ) / p_path.get_relative_path();
    return real_path.lexically_normal().string().c_str();
}

DynamicArray<String> FileSystem::enumerate( const fs::Path& p_dir_path ) const
{
    DynamicArray<String> out;
    if (!_initialized || !p_dir_path.is_directory_path())
        return out;

    char** entries = PHYSFS_enumerateFiles( p_dir_path.c_str() );
    if (!entries)
        return out;

    for (char** entry = entries; *entry; ++entry)
        out.emplace_back( *entry );

    PHYSFS_freeList( entries );
    return out;
}

Error FileSystem::read( const fs::Path& p_path, Blob& p_out ) const
{
    if (!_initialized)
        return Error::ERR_NOT_CONFIGURED;
    if (!p_path.is_valid())
        return Error::ERR_INVALID_PARAMETER;

    auto file = Ref<fs::File>::create();
    if (!file->open( p_path, fs::File::Mode::READ ))
        return file->error(); // already logged by File

    if (!file->read( p_out )) {
        const Error err = file->error();
        NC_LOG_WARN_C( log::IO, "read '{}' failed: {}.", p_path, get_error_string( err ) );
        return err;
    }

    const char* real_dir = PHYSFS_getRealDir( p_path.get_main().data() );
    NC_LOG_DEBUG_C(
        log::IO, "read '{}': {} bytes from '{}'.", p_path, p_out.size(), real_dir ? real_dir : "<virtual>"
    );
    return Error::OK;
}

Error FileSystem::write( const fs::Path& p_path, BlobView p_data ) const
{
    if (!_initialized)
        return Error::ERR_NOT_CONFIGURED;

    if (p_path.scheme() != fs::Path::Scheme::USER) {
        NC_LOG_WARN_C( log::IO, "write denied for read-only path '{}'.", p_path );
        return Error::ERR_FILE_CANT_WRITE;
    }

    auto file = Ref<fs::File>::create();
    if (!file->open( p_path, fs::File::Mode::WRITE ))
        return file->error(); // already logged by File

    if (!file->write( p_data )) {
        const Error err = file->error() == Error::OK ? Error::ERR_FILE_CANT_WRITE : file->error();
        NC_LOG_ERROR_C( log::IO, "write '{}' failed: {}.", p_path, get_error_string( err ) );
        file->close(); // best effort
        return err;
    }

    if (!file->close()) {
        const Error err = file->error() == Error::OK ? Error::ERR_FILE_CANT_WRITE : file->error();
        NC_LOG_ERROR_C( log::IO, "write '{}': flush on close failed: {}.", p_path, get_error_string( err ) );
        return err;
    }

    NC_LOG_DEBUG_C( log::IO, "write '{}': {} bytes.", p_path, p_data.size() );
    return Error::OK;
}

Ref<fs::File> FileSystem::open( const fs::Path& p_path, fs::File::Mode p_mode ) const
{
    if (!_initialized)
        return nullptr;

    if (p_mode != fs::File::Mode::READ && p_path.scheme() != fs::Path::Scheme::USER) {
        return nullptr;
    }

    auto file = Ref<fs::File>::create();
    return file->open( p_path, p_mode ) ? file : nullptr;
}

String FileSystem::get_last_error() const
{
    const PHYSFS_ErrorCode code = PHYSFS_getLastErrorCode();
    const char* message         = PHYSFS_getErrorByCode( code );
    return message ? String( message ) : String();
}

DynamicArray<String> FileSystem::get_search_paths() const
{
    DynamicArray<String> out;
    if (!_initialized)
        return out;

    char** search_path = PHYSFS_getSearchPath();
    if (!search_path)
        return out;

    for (char** entry = search_path; *entry; ++entry)
        out.emplace_back( *entry );

    PHYSFS_freeList( search_path );
    return out;
}

} // namespace nc
