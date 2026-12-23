// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: worker_protocol.h
//
// Framed binary protocol between ncore-resourced and its persistent ncore-resourcec
// workers. stdout carries frames only; compiler logs stay on stderr.
//
// Frame:  'N' 'C' 'A' '1' | u32 payload_size | payload
// Payload: u8 type | type-specific fields (little-endian, strings are
//          u32 length + UTF-8 bytes).

#pragma once

#include <cstdint>

#include <ncore/foundation/collection.h>
#include <ncore/foundation/errors.h>
#include <ncore_tools/export.h>

namespace nc::tools {

constexpr uint32_t WORKER_PROTOCOL_VERSION = 1;
constexpr size_t FRAME_HEADER_SIZE         = 8;
constexpr uint32_t FRAME_MAX_PAYLOAD       = 16 * 1024 * 1024;

enum class WorkerMessageType : uint8_t {
    HELLO   = 1,
    COMPILE = 2,
    RESULT  = 3,
    QUIT    = 4,
};

struct WorkerHello {
    uint32_t version = WORKER_PROTOCOL_VERSION;
    int32_t status   = 0;
    String message;
};

struct WorkerCompileRequest {
    uint64_t task_id = 0;
    bool force       = false;
    String source;
    String source_root;
    String output_root;
};

struct WorkerCompileResult {
    uint64_t task_id = 0;
    Error result     = Error::OK;
    bool skipped     = false;
    String diagnostics;
};

struct WorkerFrame {
    WorkerMessageType type = WorkerMessageType::HELLO;
    WorkerHello hello;
    WorkerCompileRequest compile;
    WorkerCompileResult result;
};

/**
 * @brief Serialize a frame into a self-contained byte buffer.
 */
NCTOOLS_API void encode_worker_frame( const WorkerFrame& p_frame, Blob& p_out );

/**
 * @brief Decode one payload. Returns false on malformed input.
 */
NCTOOLS_API bool decode_worker_frame( const uint8_t* p_payload, size_t p_size, WorkerFrame& p_out );

/**
 * @brief Incremental frame parser that tolerates partial reads and resyncs on
 *        stray output before the magic bytes.
 */
class NCTOOLS_API WorkerFrameReader {
public:
    void append( const void* p_data, size_t p_size );
    void clear();

    /**
     * @brief Pop the next complete frame.
     * @return False when no complete frame is buffered.
     */
    bool next( WorkerFrame& p_out );

private:
    DynamicArray<uint8_t> _buffer;
};

} // namespace nc::tools
