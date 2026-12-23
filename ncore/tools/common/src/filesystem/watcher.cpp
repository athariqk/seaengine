// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: watcher.cpp
// Ported from https://github.com/BobbyAnguelov/Esoterica/blob/main/Code/EngineTools/FileSystem/FileSystemWatcher.cpp

#if !defined( _WIN32 )
#error "nc::tools::FileSystemWatcher is currently implemented for Windows only."
#endif

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00 // ReadDirectoryChangesExW needs NTDDI_WIN10_RS3
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <Windows.h>
#include <cstring>
#include <filesystem>
#include <system_error>
#include <vector>

#include <ncore/utils/log.h>

#include <ncore_tools/filesystem/watcher.h>

namespace nc::tools {

namespace {

// ReadDirectoryChangesW >64 KiB may fail on remote shares
constexpr size_t RESULT_BUFFER_BYTES   = 1024 * 1024;
constexpr size_t INLINE_EVENT_CAPACITY = 50;

std::filesystem::path make_event_path( const std::filesystem::path& p_root, const _FILE_NOTIFY_EXTENDED_INFORMATION& p_info )
{
    const auto length = static_cast<size_t>( p_info.FileNameLength ) / sizeof( wchar_t );
    return p_root / std::wstring( p_info.FileName, length );
}

bool is_directory_entry( const _FILE_NOTIFY_EXTENDED_INFORMATION& p_info )
{
    return ( p_info.FileAttributes & FILE_ATTRIBUTE_DIRECTORY ) != 0;
}

String win32_error( DWORD p_error )
{
    return String( std::system_category().message( static_cast<int>( p_error ) ) );
}

} // namespace

struct FileSystemWatcher::Overlapped {
    OVERLAPPED overlapped{};
    HANDLE completed = nullptr;
};

// ---------------------------------------------------------------------------

FileSystemWatcher::FileSystemWatcher()
{
    _result_buffer.resize( RESULT_BUFFER_BYTES );
    _events.reserve( INLINE_EVENT_CAPACITY );
}

FileSystemWatcher::~FileSystemWatcher()
{
    stop_watching();
}

bool FileSystemWatcher::start_watching( const std::filesystem::path& p_directory_to_watch )
{
    if (is_watching()) {
        NC_LOG_WARN_C( log::IO, "FileSystemWatcher: already watching '{}'", _directory_to_watch.string() );
        return false;
    }

    std::error_code ec;
    if (!std::filesystem::is_directory( p_directory_to_watch, ec )) {
        NC_LOG_ERROR_C(
            log::IO, "FileSystemWatcher: '{}' is not a directory ({})", p_directory_to_watch.string(),
            ec ? ec.message() : "not a directory"
        );
        return false;
    }

    _directory_to_watch = p_directory_to_watch;

    HANDLE handle = CreateFileW(
        _directory_to_watch.c_str(), FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr
    );

    if (handle == INVALID_HANDLE_VALUE) {
        NC_LOG_ERROR_C(
            log::IO, "FileSystemWatcher: failed to open '{}': {}", _directory_to_watch.string(),
            win32_error( GetLastError() )
        );
        _directory_to_watch.clear();
        return false;
    }

    _directory_handle      = handle;
    _overlapped            = std::make_unique<Overlapped>();
    _overlapped->completed = CreateEventW( nullptr, TRUE, FALSE, nullptr );

    if (_overlapped->completed == nullptr) {
        NC_LOG_ERROR_C(
            log::IO, "FileSystemWatcher: failed to create completion event: {}", win32_error( GetLastError() )
        );
        stop_watching();
        return false;
    }

    request_changes();
    return is_watching();
}

void FileSystemWatcher::stop_watching()
{
    if (!is_watching())
        return;

    HANDLE handle              = static_cast<HANDLE>( _directory_handle );
    OVERLAPPED* overlapped_ptr = _overlapped ? &_overlapped->overlapped : nullptr;

    if (_request_pending && overlapped_ptr) {
        CancelIoEx( handle, overlapped_ptr ); // CancelIo() is thread-scoped, this is not
        DWORD ignored = 0;
        GetOverlappedResult( handle, overlapped_ptr, &ignored, TRUE );
        _request_pending = false;
    }

    if (_overlapped && _overlapped->completed) {
        CloseHandle( _overlapped->completed );
        _overlapped->completed = nullptr;
    }

    CloseHandle( handle );
    _overlapped.reset();
    _directory_handle = nullptr;
    _directory_to_watch.clear();
}

void FileSystemWatcher::request_changes()
{
    NC_ASSERT_MSG( is_watching(), "request_changes() requires an open directory handle" );
    if (!is_watching() || !_overlapped || !_overlapped->completed)
        return;

    ResetEvent( _overlapped->completed );

    const BOOL issued = ReadDirectoryChangesExW(
        static_cast<HANDLE>( _directory_handle ), _result_buffer.data(), static_cast<DWORD>( _result_buffer.size() ),
        TRUE, // recursive
        FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE |
            FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_CREATION,
        nullptr, // lpBytesReturned must be null for overlapped I/O
        &_overlapped->overlapped, nullptr, ReadDirectoryNotifyExtendedInformation
    );

    if (!issued) {
        const DWORD error = GetLastError();
        if (error != ERROR_IO_PENDING) {
            NC_LOG_ERROR_C(
                log::IO, "FileSystemWatcher: ReadDirectoryChangesExW failed for '{}': {}", _directory_to_watch.string(),
                win32_error( error )
            );
            stop_watching();
            return;
        }
    }

    // Outstanding either way until GetOverlappedResult() consumes it.
    _request_pending = true;
}

bool FileSystemWatcher::update()
{
    _events.clear();

    if (!is_watching()) {
        NC_LOG_WARN_C( log::IO, "FileSystemWatcher::update() called while not watching" );
        return false;
    }

    HANDLE handle              = static_cast<HANDLE>( _directory_handle );
    OVERLAPPED* overlapped_ptr = &_overlapped->overlapped;

    DWORD bytes = 0;
    if (!GetOverlappedResult( handle, overlapped_ptr, &bytes, FALSE )) {
        const DWORD error = GetLastError();
        if (error == ERROR_IO_INCOMPLETE)
            return false; // nothing changed yet

        NC_LOG_ERROR_C(
            log::IO, "FileSystemWatcher: GetOverlappedResult failed for '{}': {}", _directory_to_watch.string(),
            win32_error( error )
        );
        stop_watching();
        return false;
    }

    _request_pending     = false;
    const bool overflow = ( bytes == 0 );

    if (overflow)
        notify_massive_change();
    else
        process_changes( bytes );

    // A massive-change callback may have stopped the watcher.
    if (is_watching())
        request_changes();

    return overflow || !_events.empty();
}

void FileSystemWatcher::process_changes( uint32_t p_bytes_returned )
{
    if (p_bytes_returned == 0)
        return;

    const auto* base  = reinterpret_cast<const uint8_t*>( _result_buffer.data() );
    size_t offset     = 0;
    const auto* entry = reinterpret_cast<const _FILE_NOTIFY_EXTENDED_INFORMATION*>( base );

    for (;;) {
        switch (entry->Action) {
            case FILE_ACTION_ADDED: {
                Event e;
                e.path = make_event_path( _directory_to_watch, *entry );
                e.type = is_directory_entry( *entry ) ? Event::Type::DirectoryCreated : Event::Type::FileCreated;
                _events.push_back( std::move( e ) );
                break;
            }
            case FILE_ACTION_REMOVED: {
                Event e;
                e.path = make_event_path( _directory_to_watch, *entry );
                e.type = is_directory_entry( *entry ) ? Event::Type::DirectoryDeleted : Event::Type::FileDeleted;
                _events.push_back( std::move( e ) );
                break;
            }
            case FILE_ACTION_MODIFIED: {
                Event e;
                e.path = make_event_path( _directory_to_watch, *entry );
                e.type = is_directory_entry( *entry ) ? Event::Type::DirectoryModified : Event::Type::FileModified;
                _events.push_back( std::move( e ) );
                break;
            }
            case FILE_ACTION_RENAMED_OLD_NAME: {
                // The matching RENAMED_NEW_NAME entry follows immediately.
                if (entry->NextEntryOffset == 0) {
                    NC_LOG_WARN_C( log::IO, "FileSystemWatcher: unterminated rename event" );
                    break;
                }

                Event e;
                e.old_path = make_event_path( _directory_to_watch, *entry );
                e.type     = is_directory_entry( *entry ) ? Event::Type::DirectoryRenamed : Event::Type::FileRenamed;

                offset += entry->NextEntryOffset;
                if (offset >= p_bytes_returned) {
                    NC_LOG_WARN_C( log::IO, "FileSystemWatcher: truncated rename event" );
                    break;
                }
                entry = reinterpret_cast<const _FILE_NOTIFY_EXTENDED_INFORMATION*>( base + offset );

                if (entry->Action != FILE_ACTION_RENAMED_NEW_NAME) {
                    NC_LOG_WARN_C( log::IO, "FileSystemWatcher: incomplete rename event pair" );
                    break;
                }
                e.path = make_event_path( _directory_to_watch, *entry );

                // Collapse the add/remove churn the OS reports around a rename.
                std::erase_if( _events, [&]( const Event& p_pending ) {
                    return p_pending.path == e.old_path ||
                           ( p_pending.path == e.path && ( p_pending.type == Event::Type::FileCreated ||
                                                           p_pending.type == Event::Type::FileDeleted ) );
                } );
                _events.push_back( std::move( e ) );
                break;
            }
            case FILE_ACTION_RENAMED_NEW_NAME:
                // Consumed by the preceding OLD_NAME entry.
                break;
            default:
                break;
        }

        if (entry->NextEntryOffset == 0)
            break;

        offset += entry->NextEntryOffset;
        entry = reinterpret_cast<const _FILE_NOTIFY_EXTENDED_INFORMATION*>( base + offset );
    }

    std::memset( _result_buffer.data(), 0, _result_buffer.size() );
}

void FileSystemWatcher::notify_massive_change()
{
    // Copy so callbacks may (un)subscribe from inside the callback.
    auto callbacks = _massive_change_callbacks;
    for (auto& [id, callback] : callbacks) {
        if (callback)
            callback();
    }
}

FileSystemWatcher::CallbackId FileSystemWatcher::on_massive_change( MassiveChangeCallback p_callback )
{
    const CallbackId id = ++_next_callback_id;
    _massive_change_callbacks.emplace_back( id, std::move( p_callback ) );
    return id;
}

void FileSystemWatcher::remove_massive_change_callback( CallbackId p_id )
{
    std::erase_if( _massive_change_callbacks, [p_id]( const auto& p_entry ) { return p_entry.first == p_id; } );
}

} // namespace nc::tools
