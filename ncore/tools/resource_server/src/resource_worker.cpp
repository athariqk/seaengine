// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_worker.cpp

#include "resource_worker.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <utility>

#include <ncore/utils/log.h>

namespace nc {

namespace {

std::atomic<uint64_t> g_next_task_id{ 1 };

} // namespace

ResourceWorker::ResourceWorker() = default;

ResourceWorker::~ResourceWorker()
{
    stop();
}

bool ResourceWorker::start( const LaunchOptions& p_options )
{
    if (_process_alive)
        return true;

    _options      = p_options;
    _keep_alive   = true;
    _restarts     = 0;

    return spawn();
}

bool ResourceWorker::spawn()
{
    kill_process();

    _reader.clear();
    _output.clear();
    _state = State::STARTING;

    const std::string compiler    = _options.compiler_path.string();
    const std::string db          = _options.db_path.string();
    const std::string fingerprint = _options.compiler_fingerprint.c_str();

    DynamicArray<const char*> argv;
    argv.push_back( compiler.c_str() );
    argv.push_back( "--worker" );
    argv.push_back( "--db" );
    argv.push_back( db.c_str() );

    if (!fingerprint.empty()) {
        argv.push_back( "--compiler-fingerprint" );
        argv.push_back( fingerprint.c_str() );
    }

    argv.push_back( nullptr );

    constexpr int process_options = subprocess_option_inherit_environment | subprocess_option_enable_async |
                                    subprocess_option_no_window | subprocess_option_enable_async_no_wait;

    if (subprocess_create( argv.data(), process_options, &_process ) != 0) {
        _state = State::STOPPED;
        NC_LOG_ERROR_C( log::IO, "failed to start compiler worker '{}'", compiler.c_str() );
        return false;
    }

    _process_alive = true;
    return true;
}

void ResourceWorker::stop()
{
    _keep_alive = false;

    if (!_process_alive) {
        _state = State::STOPPED;
        return;
    }

    tools::WorkerFrame quit;
    quit.type = tools::WorkerMessageType::QUIT;

    Blob bytes;
    tools::encode_worker_frame( quit, bytes );

    if (FILE* in = subprocess_stdin( &_process )) {
        std::fwrite( bytes.data(), 1, bytes.size(), in );
        std::fflush( in );
    }

    for (int i = 0; i < 100 && subprocess_alive( &_process ) != 0; ++i)
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );

    kill_process();

    _state = State::STOPPED;
    _request = {};
    _output.clear();
}

bool ResourceWorker::dispatch( CompileRequest p_request )
{
    if (_state != State::IDLE || !_process_alive)
        return false;

    _request         = std::move( p_request );
    _request.task_id = g_next_task_id.fetch_add( 1, std::memory_order_relaxed );
    _state           = State::BUSY;
    _output.clear();

    tools::WorkerFrame frame;
    frame.type                = tools::WorkerMessageType::COMPILE;
    frame.compile.task_id     = _request.task_id;
    frame.compile.force       = _request.force;
    frame.compile.source      = _request.source.string().c_str();
    frame.compile.source_root = _request.source_root.string().c_str();
    frame.compile.output_root = _request.output_root.string().c_str();

    Blob bytes;
    tools::encode_worker_frame( frame, bytes );

    FILE* in = subprocess_stdin( &_process );
    if (!in || std::fwrite( bytes.data(), 1, bytes.size(), in ) != bytes.size() || std::fflush( in ) != 0) {
        NC_LOG_ERROR_C( log::IO, "failed to send compile request to '{}'", _request.source.string() );
        kill_process();
        _state   = State::STOPPED;
        _request = {};
        return false;
    }

    return true;
}

ResourceWorker::PollResult ResourceWorker::poll()
{
    PollResult result;

    if (!_process_alive)
        return result;

    drain_stdout( result );
    drain_stderr();

    if (_process_alive && subprocess_alive( &_process ) == 0) {
        int code = -1;
        if (subprocess_join( &_process, &code ) != 0)
            code = -1;
        subprocess_destroy( &_process );

        _process_alive = false;
        _state         = State::STOPPED;

        if (_request.status == RequestStatus::COMPILING) {
            _request.status                  = RequestStatus::FAILED;
            result.finished                  = true;
            result.crashed                   = true;
            result.exit_code                 = code;
            result.result.task_id            = _request.task_id;
            result.result.result             = Error::FAIL;
            result.result.diagnostics        = "compiler worker exited";
        }

        if (_keep_alive && _restarts < MAX_RESTARTS) {
            ++_restarts;
            NC_LOG_WARN_C(
                log::IO, "compiler worker exited ({}); restarting ({}/{})", code, _restarts, MAX_RESTARTS
            );
            spawn();
        } else if (_keep_alive) {
            NC_LOG_ERROR_C( log::IO, "compiler worker exited repeatedly; giving up" );
        }
    }

    return result;
}

void ResourceWorker::finish()
{
    _request = {};
    _output.clear();

    if (_state == State::BUSY)
        _state = State::IDLE;
}

void ResourceWorker::kill_process()
{
    if (!_process_alive)
        return;

    subprocess_terminate( &_process );

    int code = -1;
    subprocess_join( &_process, &code );
    subprocess_destroy( &_process );

    _process_alive = false;
    _state         = State::STOPPED;
}

void ResourceWorker::drain_stdout( PollResult& p_result )
{
    char buffer[4096];

    for (;;) {
        const unsigned read = subprocess_read_stdout( &_process, buffer, static_cast<unsigned>( sizeof( buffer ) ) );
        if (read == 0)
            break;

        _reader.append( buffer, read );
    }

    tools::WorkerFrame frame;
    while (_reader.next( frame ))
        handle_frame( frame, p_result );
}

void ResourceWorker::drain_stderr()
{
    char buffer[4096];

    for (;;) {
        const unsigned read = subprocess_read_stderr( &_process, buffer, static_cast<unsigned>( sizeof( buffer ) ) );
        if (read == 0)
            break;

        _output.append( buffer, read );

        if (_output.size() > MAX_OUTPUT_BYTES)
            _output.erase( 0, _output.size() - MAX_OUTPUT_BYTES );
    }
}

void ResourceWorker::handle_frame( const tools::WorkerFrame& p_frame, PollResult& p_result )
{
    switch (p_frame.type) {
        case tools::WorkerMessageType::HELLO:
            if (p_frame.hello.version != tools::WORKER_PROTOCOL_VERSION) {
                NC_LOG_ERROR_C(
                    log::IO, "compiler worker speaks protocol {} (expected {})", p_frame.hello.version,
                    tools::WORKER_PROTOCOL_VERSION
                );
                return;
            }

            _restarts       = 0;
            _state          = State::IDLE;
            p_result.ready  = true;
            NC_LOG_DEBUG_C( log::IO, "compiler worker ready" );
            break;

        case tools::WorkerMessageType::RESULT:
            if (_state != State::BUSY || p_frame.result.task_id != _request.task_id)
                return;

            _state            = State::IDLE;
            p_result.finished = true;
            p_result.result   = p_frame.result;
            break;

        case tools::WorkerMessageType::COMPILE:
        case tools::WorkerMessageType::QUIT:
            break;
    }
}

} // namespace nc
