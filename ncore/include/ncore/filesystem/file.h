// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: file.h

#pragma once

#include "../foundation/errors.h"
#include "../object/reference.h"
#include "path.h"

struct PHYSFS_File;

namespace nc::fs {

namespace {

template<typename T>
concept ToCharsNumber =
    requires( char* p_first, char* p_last, T p_value ) { std::to_chars( p_first, p_last, p_value ); };

} // namespace

/**
 * @brief RAII handle over a file open in the FileSystem.
 *
 * The file is closed when the handle is destroyed or when close() is called.
 */
class NCAPI File : public RefCounted {
public:
    /**
     * @brief Kind of entry reported by FileSystem::stat().
     */
    enum class Type : uint8_t {
        FILE = 0,
        DIRECTORY,
        SYMLINK,
        OTHER,
    };

    enum class Mode : uint8_t {
        READ = 0,
        WRITE,
        APPEND,
    };

    enum class SeekOrigin : uint8_t {
        BEGIN = 0,
        CURRENT,
        END,
    };

    static constexpr uint64_t DEFAULT_WRITE_BUFFER_SIZE = 64 * 1024;

public:
    File();
    ~File() override;

    /**
     * @brief Close the current file (if any) and open another on this object.
     * @return false on failure, use error() for the reason.
     */
    bool open( const Path& p_path, Mode p_mode );

    bool is_open() const;
    bool close();

    /**
     * @brief Read up to p_bytes bytes.
     * @return Bytes read, or -1 on error. Short reads are possible.
     */
    int64_t read( void* p_out, uint64_t p_bytes );
    /**
     * @brief Read from the current position to the end of the file into p_out.
     * READ handles only.
     * @return false on failure.
     */
    bool read( Blob& p_out );

    /**
     * @brief Buffered write of data/bytes to file.
     * @return Bytes written, or -1 on error.
     */
    int64_t write( const void* p_data, uint64_t p_bytes );
    int64_t write( BlobView p_data );
    int64_t write( StringView p_text );

    bool put( char p_ch );

    int flush();

    /**
     * @brief Resize the I/O buffer. Flushes pending writes first
     *
     * @param p_bytes a value of 0 removes it.
     */
    bool set_buffer( uint64_t p_bytes );

    File& operator<<( StringView p_text );
    File& operator<<( const char* p_text );
    File& operator<<( char p_ch );
    File& operator<<( bool p_value );
    File& operator<<( std::ostream& ( *p_manip )( std::ostream& ) );
    template<ToCharsNumber T>
    File& operator<<( T p_value )
    {
        char buffer[64];
        const auto result = std::to_chars( buffer, buffer + sizeof( buffer ), p_value );
        if (result.ec == std::errc{})
            write( buffer, static_cast<uint64_t>( result.ptr - buffer ) );
        else
            _state |= FAIL_BIT;
        return *this;
    }

    uint64_t length() const;
    uint64_t tell() const;
    bool seek( uint64_t p_offset );
    bool seek( int64_t p_offset, SeekOrigin p_origin );

    bool eof() const;
    bool good() const;
    bool fail() const;
    bool bad() const;
    explicit operator bool() const;
    bool operator!() const;

    /**
     * @brief Reset the failure state so writes are accepted again.
     */
    void clear();
    /**
     * @brief Last error recorded by this handle, or Error::OK.
     */
    Error error() const;

private:
    static constexpr uint32_t FAIL_BIT = 1;
    static constexpr uint32_t BAD_BIT  = 2;

    void record_failure( uint32_t p_state_bit );
    bool begin_write();

private:
    PHYSFS_File* _handle = nullptr;
    Mode _mode           = Mode::READ;
    uint32_t _state      = 0;
    Error _error         = Error::OK;
};

} // namespace nc::fs
