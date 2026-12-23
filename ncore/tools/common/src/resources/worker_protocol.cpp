// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: worker_protocol.cpp

#include <array>
#include <cstring>

#include <ncore_tools/resources/worker_protocol.h>

namespace nc::tools {

namespace {

constexpr std::array<uint8_t, 4> MAGIC{ 'N', 'C', 'A', '1' };

void append_bytes( Blob& p_out, const void* p_data, size_t p_size )
{
    if (p_size == 0)
        return;

    const auto* bytes = static_cast<const std::byte*>( p_data );
    p_out.insert( p_out.end(), bytes, bytes + p_size );
}

void append_u8( Blob& p_out, uint8_t p_value )
{
    append_bytes( p_out, &p_value, sizeof( p_value ) );
}

void append_u32( Blob& p_out, uint32_t p_value )
{
    std::array<uint8_t, 4> bytes{};
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<uint8_t>( ( p_value >> ( i * 8 ) ) & 0xFF );
    append_bytes( p_out, bytes.data(), bytes.size() );
}

void append_u64( Blob& p_out, uint64_t p_value )
{
    std::array<uint8_t, 8> bytes{};
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<uint8_t>( ( p_value >> ( i * 8 ) ) & 0xFF );
    append_bytes( p_out, bytes.data(), bytes.size() );
}

void append_string( Blob& p_out, StringView p_value )
{
    append_u32( p_out, static_cast<uint32_t>( p_value.size() ) );
    append_bytes( p_out, p_value.data(), p_value.size() );
}

struct Reader {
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

    bool read_u64( uint64_t& p_out )
    {
        if (!remaining( 8 ))
            return false;

        p_out = 0;
        for (size_t i = 0; i < 8; ++i)
            p_out |= static_cast<uint64_t>( data[offset + i] ) << ( i * 8 );
        offset += 8;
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

} // namespace

void encode_worker_frame( const WorkerFrame& p_frame, Blob& p_out )
{
    p_out.clear();

    Blob payload;
    append_u8( payload, static_cast<uint8_t>( p_frame.type ) );

    switch (p_frame.type) {
        case WorkerMessageType::HELLO:
            append_u32( payload, p_frame.hello.version );
            append_u32( payload, static_cast<uint32_t>( p_frame.hello.status ) );
            append_string( payload, p_frame.hello.message );
            break;

        case WorkerMessageType::COMPILE:
            append_u64( payload, p_frame.compile.task_id );
            append_u8( payload, p_frame.compile.force ? 1 : 0 );
            append_string( payload, p_frame.compile.source );
            append_string( payload, p_frame.compile.source_root );
            append_string( payload, p_frame.compile.output_root );
            break;

        case WorkerMessageType::RESULT:
            append_u64( payload, p_frame.result.task_id );
            append_u8( payload, static_cast<uint8_t>( p_frame.result.result ) );
            append_u8( payload, p_frame.result.skipped ? 1 : 0 );
            append_string( payload, p_frame.result.diagnostics );
            break;

        case WorkerMessageType::QUIT:
            break;
    }

    append_bytes( p_out, MAGIC.data(), MAGIC.size() );
    append_u32( p_out, static_cast<uint32_t>( payload.size() ) );
    p_out.insert( p_out.end(), payload.begin(), payload.end() );
}

bool decode_worker_frame( const uint8_t* p_payload, size_t p_size, WorkerFrame& p_out )
{
    Reader reader{ p_payload, p_size, 0 };

    uint8_t raw_type = 0;
    if (!reader.read_u8( raw_type ))
        return false;

    p_out      = WorkerFrame{};
    p_out.type = static_cast<WorkerMessageType>( raw_type );

    switch (p_out.type) {
        case WorkerMessageType::HELLO: {
            uint32_t status = 0;
            if (!reader.read_u32( p_out.hello.version ) || !reader.read_u32( status ) ||
                !reader.read_string( p_out.hello.message ))
                return false;

            p_out.hello.status = static_cast<int32_t>( status );
            break;
        }

        case WorkerMessageType::COMPILE: {
            uint8_t force = 0;
            if (!reader.read_u64( p_out.compile.task_id ) || !reader.read_u8( force ) ||
                !reader.read_string( p_out.compile.source ) || !reader.read_string( p_out.compile.source_root ) ||
                !reader.read_string( p_out.compile.output_root ))
                return false;

            p_out.compile.force = force != 0;
            break;
        }

        case WorkerMessageType::RESULT: {
            uint8_t status  = 0;
            uint8_t skipped = 0;
            WorkerCompileResult& result = p_out.result;
            if (!reader.read_u64( result.task_id ) || !reader.read_u8( status ) || !reader.read_u8( skipped ) ||
                !reader.read_string( result.diagnostics ))
                return false;

            result.result  = static_cast<Error>( status );
            result.skipped = skipped != 0;
            break;
        }

        case WorkerMessageType::QUIT:
            break;

        default:
            return false;
    }

    return reader.done();
}

void WorkerFrameReader::append( const void* p_data, size_t p_size )
{
    const auto* bytes = static_cast<const uint8_t*>( p_data );
    _buffer.insert( _buffer.end(), bytes, bytes + p_size );
}

void WorkerFrameReader::clear()
{
    _buffer.clear();
}

bool WorkerFrameReader::next( WorkerFrame& p_out )
{
    for (;;) {
        // Resync: skip anything that is not the frame magic.
        size_t start = _buffer.size();
        for (size_t i = 0; i + MAGIC.size() <= _buffer.size(); ++i) {
            if (std::memcmp( _buffer.data() + i, MAGIC.data(), MAGIC.size() ) == 0) {
                start = i;
                break;
            }
        }

        if (start == _buffer.size()) {
            // Keep the tail: it may be the beginning of a split magic.
            const size_t keep = _buffer.size() < MAGIC.size() - 1 ? _buffer.size() : MAGIC.size() - 1;
            if (keep > 0)
                _buffer.erase( _buffer.begin(), _buffer.end() - static_cast<std::ptrdiff_t>( keep ) );
            return false;
        }

        if (start > 0)
            _buffer.erase( _buffer.begin(), _buffer.begin() + static_cast<std::ptrdiff_t>( start ) );

        if (_buffer.size() < FRAME_HEADER_SIZE)
            return false;

        const uint32_t payload_size = static_cast<uint32_t>( _buffer[4] ) |
                                      ( static_cast<uint32_t>( _buffer[5] ) << 8 ) |
                                      ( static_cast<uint32_t>( _buffer[6] ) << 16 ) |
                                      ( static_cast<uint32_t>( _buffer[7] ) << 24 );

        if (payload_size > FRAME_MAX_PAYLOAD) {
            _buffer.erase( _buffer.begin() ); // drop one magic byte and resync
            continue;
        }

        if (_buffer.size() < FRAME_HEADER_SIZE + payload_size)
            return false;

        const bool decoded = decode_worker_frame( _buffer.data() + FRAME_HEADER_SIZE, payload_size, p_out );
        _buffer.erase(
            _buffer.begin(), _buffer.begin() + static_cast<std::ptrdiff_t>( FRAME_HEADER_SIZE + payload_size )
        );

        if (decoded)
            return true;
    }
}

} // namespace nc::tools
