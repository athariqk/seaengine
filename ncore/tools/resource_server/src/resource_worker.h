// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_worker.h
//
// Adapted from Esoterica's ResourceServerWorker:
// https://github.com/BobbyAnguelov/Esoterica/blob/main/Code/Applications/ResourceServer/ResourceServerWorker.h
//
// Each worker keeps one `ncore-resourcec --worker` process alive and talks to it
// over framed stdin/stdout (see worker_protocol.h). The compiler owns the
// up-to-date check and the SQLite database, so the daemon no longer spawns a
// process per file.

#pragma once

#include <cstdint>
#include <filesystem>

#include <ncore/foundation/collection.h>
#include <ncore_tools/external/subprocess/subprocess.h>
#include <ncore_tools/resources/worker_protocol.h>

#include "resource_server.h"

namespace nc {

class ResourceWorker {
public:
    enum class State : uint8_t {
        STOPPED,
        STARTING,
        IDLE,
        BUSY,
    };

    struct LaunchOptions {
        std::filesystem::path compiler_path;
        std::filesystem::path db_path;
        String compiler_fingerprint;
    };

    struct PollResult {
        bool ready    = false; // worker completed its handshake
        bool finished = false; // the active request produced a result (or crashed)
        bool crashed  = false;
        int exit_code = -1;
        tools::WorkerCompileResult result;
    };

    ResourceWorker();
    ~ResourceWorker();

    ResourceWorker( const ResourceWorker& )            = delete;
    ResourceWorker& operator=( const ResourceWorker& ) = delete;

    /**
     * @brief Spawn the persistent compiler process. It becomes idle after Hello.
     */
    bool start( const LaunchOptions& p_options );

    /**
     * @brief Ask the worker to quit, wait briefly, then terminate if needed.
     */
    void stop();

    /**
     * @brief Send a compile request. Requires State::IDLE.
     */
    bool dispatch( CompileRequest p_request );

    /**
     * @brief Drain stdout frames/stderr logs and detect unexpected exits.
     */
    PollResult poll();

    /**
     * @brief Release the finished request.
     */
    void finish();

    State get_state() const
    {
        return _state;
    }

    bool is_idle() const
    {
        return _state == State::IDLE;
    }

    bool is_busy() const
    {
        return _state == State::BUSY;
    }

    bool is_alive() const
    {
        return _process_alive;
    }

    CompileRequest& get_request()
    {
        return _request;
    }

    const CompileRequest& get_request() const
    {
        return _request;
    }

    const String& get_output() const
    {
        return _output;
    }

private:
    bool spawn();
    void kill_process();
    void drain_stdout( PollResult& p_result );
    void drain_stderr();
    void handle_frame( const tools::WorkerFrame& p_frame, PollResult& p_result );

private:
    static constexpr size_t MAX_OUTPUT_BYTES = 64 * 1024;
    static constexpr int MAX_RESTARTS        = 5;

    LaunchOptions _options;
    subprocess_s _process{};
    bool _process_alive = false;
    bool _keep_alive    = false;

    State _state = State::STOPPED;
    tools::WorkerFrameReader _reader;

    CompileRequest _request;
    String _output;

    int _restarts = 0;
};

} // namespace nc
