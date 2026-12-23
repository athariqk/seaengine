// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: server_protocol.h
//
// Framed binary protocol between the editor's AssetPipeline and an owned
// ncore-resourced child process. stdout carries frames only; daemon logs stay on
// stderr (the default console sink).
//
// Frame:  'N' 'C' 'D' '1' | u32 payload_size | payload
// Payload: u8 type | type-specific fields (little-endian, strings are
//          u32 length + UTF-8 bytes).
//
// Header-only so the editor can speak the protocol without linking
// ncore-tools (which pulls in the compiler stack).

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include <ncore/foundation/collection.h>
#include <ncore/foundation/errors.h>
#include <ncore/foundation/string.h>

namespace nc::tools {

constexpr uint32_t SERVER_PROTOCOL_VERSION = 1;
constexpr size_t SERVER_FRAME_HEADER_SIZE  = 8;
constexpr uint32_t SERVER_FRAME_MAX_PAYLOAD = 16 * 1024 * 1024;

enum class ServerMessageType : uint8_t {
    HELLO            = 1, // server -> client
    SOURCES          = 2, // server -> client
    COMPILE_STARTED  = 3, // server -> client
    COMPILE_FINISHED = 4, // server -> client
    FATAL            = 5, // server -> client
    COMPILE          = 6, // client -> server
    COMPILE_ALL      = 7, // client -> server
    QUIT             = 8, // client -> server
};

struct ServerHello {
    uint32_t version = SERVER_PROTOCOL_VERSION;
};

struct ServerSources {
    DynamicArray<String> keys;
};

struct ServerCompileStarted {
    String key;
};

struct ServerCompileFinished {
    String key;
    String output;
    String diagnostics;
    bool success = false;
    bool skipped = false;
};

struct ServerFatal {
    String message;
};

struct ServerCompileCommand {
    String key;
    bool force = false;
};

struct ServerCompileAllCommand {
    bool force = false;
};

struct ServerFrame {
    ServerMessageType type = ServerMessageType::HELLO;
    ServerHello hello;
    ServerSources sources;
    ServerCompileStarted started;
    ServerCompileFinished finished;
    ServerFatal fatal;
    ServerCompileCommand compile;
    ServerCompileAllCommand compile_all;
};

namespace server_protocol_detail {

inline constexpr std::array<uint8_t, 4> SERVER_FRAME_MAGIC{ 'N', 'C', 'D', '1' };

inline void append_bytes( Blob& p_out, const void* p_data, size_t p_size )
{
    if (p_size == 0)
        return;

    const auto* bytes = static_cast<const std::byte*>( p_data );
    p_out.insert( p_out.end(), bytes, bytes + p_size );
}

inline void append_u8( Blob& p_out, uint8_t p_value )
{
    append_bytes( p_out, &p_value, sizeof( p_value ) );
}

inline void append_u32( Blob& p_out, uint32_t p_value )
{
    std::array<uint8_t, 4> bytes{};
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<uint8_t>( ( p_value >> ( i * 8 ) ) & 0xFF );
    append_bytes( p_out, bytes.data(), bytes.size() );
}

inline void append_string( Blob& p_out, StringView p_value )
{
    append_u32( p_out, static_cast<uint32_t>( p_value.size() ) );
    append_bytes( p_out, p_value.data(), p_value.size() );
}

struct ServerReader {
    const uint8_t* data = nullptr;
    size_t size         = 0;
    size_t offset       = 0;

    bool remaining( size_t p_count ) const
    {
        return offset + p_count <= size;
    }

    bool read_u8( uint8_t& p_out )
    {
        if (!remaining( 1 ))
            return false;
        p_out = data[offset++];
        return true;
    }

    bool read_u32( uint32_t& p_out )
    {
        if (!remaining( 4 ))
            return false;

        p_out = 0;
        for (size_t i = 0; i < 4; ++i)
            p_out |= static_cast<uint32_t>( data[offset + i] ) << ( i * 8 );
        offset += 4;
        return true;
    }

    bool read_string( String& p_out )
    {
        uint32_t length = 0;
        if (!read_u32( length ) || !remaining( length ))
            return false;

        p_out.assign( reinterpret_cast<const char*>( data + offset ), length );
        offset += length;
        return true;
    }

    bool done() const
    {
        return offset == size;
    }
};

} // namespace server_protocol_detail

/**
 * @brief Serialize a frame into a self-contained byte buffer.
 */
inline void encode_server_frame( const ServerFrame& p_frame, Blob& p_out )
{
    using namespace server_protocol_detail;

    p_out.clear();

    Blob payload;
    append_u8( payload, static_cast<uint8_t>( p_frame.type ) );

    switch (p_frame.type) {
        case ServerMessageType::HELLO:
            append_u32( payload, p_frame.hello.version );
            break;

        case ServerMessageType::SOURCES:
            append_u32( payload, static_cast<uint32_t>( p_frame.sources.keys.size() ) );
            for (const String& key : p_frame.sources.keys)
                append_string( payload, key );
            break;

        case ServerMessageType::COMPILE_STARTED:
            append_string( payload, p_frame.started.key );
            break;

        case ServerMessageType::COMPILE_FINISHED:
            append_string( payload, p_frame.finished.key );
            append_u8( payload, p_frame.finished.success ? 1 : 0 );
            append_u8( payload, p_frame.finished.skipped ? 1 : 0 );
            append_string( payload, p_frame.finished.output );
            append_string( payload, p_frame.finished.diagnostics );
            break;

        case ServerMessageType::FATAL:
            append_string( payload, p_frame.fatal.message );
            break;

        case ServerMessageType::COMPILE:
            append_string( payload, p_frame.compile.key );
            append_u8( payload, p_frame.compile.force ? 1 : 0 );
            break;

        case ServerMessageType::COMPILE_ALL:
            append_u8( payload, p_frame.compile_all.force ? 1 : 0 );
            break;

        case ServerMessageType::QUIT:
            break;
    }

    append_bytes( p_out, SERVER_FRAME_MAGIC.data(), SERVER_FRAME_MAGIC.size() );
    append_u32( p_out, static_cast<uint32_t>( payload.size() ) );
    p_out.insert( p_out.end(), payload.begin(), payload.end() );
}

/**
 * @brief Decode one payload. Returns false on malformed input.
 */
inline bool decode_server_frame( const uint8_t* p_payload, size_t p_size, ServerFrame& p_out )
{
    using namespace server_protocol_detail;

    ServerReader reader{ p_payload, p_size, 0 };

    uint8_t raw_type = 0;
    if (!reader.read_u8( raw_type ))
        return false;

    p_out      = ServerFrame{};
    p_out.type = static_cast<ServerMessageType>( raw_type );

    switch (p_out.type) {
        case ServerMessageType::HELLO:
            if (!reader.read_u32( p_out.hello.version ))
                return false;
            break;

        case ServerMessageType::SOURCES: {
            uint32_t count = 0;
            if (!reader.read_u32( count ))
                return false;

            p_out.sources.keys.clear();
            p_out.sources.keys.reserve( count );
            for (uint32_t i = 0; i < count; ++i) {
                String key;
                if (!reader.read_string( key ))
                    return false;
                p_out.sources.keys.emplace_back( std::move( key ) );
            }
            break;
        }

        case ServerMessageType::COMPILE_STARTED:
            if (!reader.read_string( p_out.started.key ))
                return false;
            break;

        case ServerMessageType::COMPILE_FINISHED: {
            uint8_t success = 0;
            uint8_t skipped = 0;
            ServerCompileFinished& finished = p_out.finished;
            if (!reader.read_string( finished.key ) || !reader.read_u8( success ) ||
                !reader.read_u8( skipped ) || !reader.read_string( finished.output ) ||
                !reader.read_string( finished.diagnostics ))
                return false;

            finished.success = success != 0;
            finished.skipped = skipped != 0;
            break;
        }

        case ServerMessageType::FATAL:
            if (!reader.read_string( p_out.fatal.message ))
                return false;
            break;

        case ServerMessageType::COMPILE: {
            uint8_t force = 0;
            if (!reader.read_string( p_out.compile.key ) || !reader.read_u8( force ))
                return false;
            p_out.compile.force = force != 0;
            break;
        }

        case ServerMessageType::COMPILE_ALL: {
            uint8_t force = 0;
            if (!reader.read_u8( force ))
                return false;
            p_out.compile_all.force = force != 0;
            break;
        }

        case ServerMessageType::QUIT:
            break;

        default:
            return false;
    }

    return reader.done();
}

/**
 * @brief Incremental frame parser that tolerates partial reads and resyncs on
 *        stray output before the magic bytes.
 */
class ServerFrameReader {
public:
    inline void append( const void* p_data, size_t p_size )
    {
        const auto* bytes = static_cast<const uint8_t*>( p_data );
        _buffer.insert( _buffer.end(), bytes, bytes + p_size );
    }

    inline void clear()
    {
        _buffer.clear();
    }

    /**
     * @brief Pop the next complete frame.
     * @return False when no complete frame is buffered.
     */
    inline bool next( ServerFrame& p_out )
    {
        using namespace server_protocol_detail;

        for (;;) {
            // Resync: skip anything that is not the frame magic.
            size_t start = _buffer.size();
            for (size_t i = 0; i + SERVER_FRAME_MAGIC.size() <= _buffer.size(); ++i) {
                if (std::memcmp( _buffer.data() + i, SERVER_FRAME_MAGIC.data(), SERVER_FRAME_MAGIC.size() ) == 0) {
                    start = i;
                    break;
                }
            }

            if (start == _buffer.size()) {
                // Keep the tail: it may be the beginning of a split magic.
                const size_t keep =
                    _buffer.size() < SERVER_FRAME_MAGIC.size() - 1 ? _buffer.size() : SERVER_FRAME_MAGIC.size() - 1;
                if (keep > 0)
                    _buffer.erase( _buffer.begin(), _buffer.end() - static_cast<std::ptrdiff_t>( keep ) );
                return false;
            }

            if (start > 0)
                _buffer.erase( _buffer.begin(), _buffer.begin() + static_cast<std::ptrdiff_t>( start ) );

            if (_buffer.size() < SERVER_FRAME_HEADER_SIZE)
                return false;

            const uint32_t payload_size =
                static_cast<uint32_t>( _buffer[4] ) | ( static_cast<uint32_t>( _buffer[5] ) << 8 ) |
                ( static_cast<uint32_t>( _buffer[6] ) << 16 ) | ( static_cast<uint32_t>( _buffer[7] ) << 24 );

            if (payload_size > SERVER_FRAME_MAX_PAYLOAD) {
                _buffer.erase( _buffer.begin() ); // drop one magic byte and resync
                continue;
            }

            if (_buffer.size() < SERVER_FRAME_HEADER_SIZE + payload_size)
                return false;

            const bool decoded =
                decode_server_frame( _buffer.data() + SERVER_FRAME_HEADER_SIZE, payload_size, p_out );
            _buffer.erase(
                _buffer.begin(),
                _buffer.begin() + static_cast<std::ptrdiff_t>( SERVER_FRAME_HEADER_SIZE + payload_size )
            );

            if (decoded)
                return true;
        }
    }

private:
    DynamicArray<uint8_t> _buffer;
};

} // namespace nc::tools
