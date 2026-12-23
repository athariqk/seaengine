// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: watcher.h
// Ported from https://github.com/BobbyAnguelov/Esoterica/blob/main/Code/EngineTools/FileSystem/FileSystemWatcher.h

#pragma once

#include <filesystem>
#include <cstdint>
#include <functional>
#include <utility>

#include <ncore/foundation/collection.h>
#include <ncore/foundation/memory.h>

#include <ncore_tools/export.h>

namespace nc::tools {

/**
 * @brief Recursively watches one directory for file system changes.
 *
 * Implementation will try to batch file modification notification to
 * prevent sending multiple events for the same operation. The OS level
 * function will trigger a modification event for multiple operations
 * that are part of a logical operation
 *
 * TODO: make this cross-platform compatible
 */
class NCTOOLS_API FileSystemWatcher {
public:
    struct Event {
        enum class Type : uint8_t {
            Unknown = 0,

            FileCreated,
            FileDeleted,
            FileRenamed,
            FileModified,

            DirectoryCreated,
            DirectoryDeleted,
            DirectoryRenamed,
            DirectoryModified,
        };

        Type type = Type::Unknown;
        std::filesystem::path path;
        std::filesystem::path old_path; // Only set for rename events

        bool is_file_event() const
        {
            return type >= Type::FileCreated && type <= Type::FileModified;
        }

        bool is_directory_event() const
        {
            return type >= Type::DirectoryCreated && type <= Type::DirectoryModified;
        }
    };

    using MassiveChangeCallback = std::function<void()>;
    using CallbackId            = size_t;

    FileSystemWatcher();
    ~FileSystemWatcher();

    FileSystemWatcher( const FileSystemWatcher& )            = delete;
    FileSystemWatcher& operator=( const FileSystemWatcher& ) = delete;
    FileSystemWatcher( FileSystemWatcher&& )                 = delete;
    FileSystemWatcher& operator=( FileSystemWatcher&& )      = delete;

    bool start_watching( const std::filesystem::path& p_directory_to_watch );

    bool is_watching() const
    {
        return _directory_handle != nullptr;
    }

    void stop_watching();

    /**
     * @brief Returns true if any filesystem changes detected!
     */
    bool update();

    /**
     * @brief Did any filesystem changes occur?
     */
    bool has_events() const
    {
        return !_events.empty();
    }

    /**
     * @brief Get all the file system changes since the last update.
     *
     * NOTE: the event buffer is cleared on each update.
     */
    const DynamicArray<Event>& get_events() const
    {
        return _events;
    }

    /**
     * @brief Event that fires whenever we've detected too many changes to fit in our allocated buffer.
     *
     * NOTE: user is expected to rescan the watched folder manually!
     */
    CallbackId on_massive_change( MassiveChangeCallback p_callback );

    void remove_massive_change_callback( CallbackId p_id );

private:
    struct Overlapped;

    void request_changes();
    void process_changes( uint32_t p_bytes_returned );
    void notify_massive_change();

private:
    std::filesystem::path _directory_to_watch;
    void* _directory_handle = nullptr;
    Ptr<Overlapped> _overlapped;
    Blob _result_buffer;
    bool _request_pending = false;

    DynamicArray<Event> _events;

    DynamicArray<std::pair<CallbackId, MassiveChangeCallback>> _massive_change_callbacks;
    CallbackId _next_callback_id = 0;
};

} // namespace nc::tools
