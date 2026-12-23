// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: file.cpp

#include <physfs.h>

#include <backends/physfs/physfs_utils.h>

#include <ncore/filesystem/file.h>

namespace nc::fs {

namespace {

class FileStreamBuf : public std::streambuf {
public:
    explicit FileStreamBuf( File& p_file ) : _file( &p_file ) {}

protected:
    int_type overflow( int_type p_ch ) override
    {
        if (traits_type::eq_int_type( p_ch, traits_type::eof() ))
            return traits_type::not_eof( p_ch );
        return _file->put( traits_type::to_char_type( p_ch ) ) ? p_ch : traits_type::eof();
    }

    std::streamsize xsputn( const char* p_data, std::streamsize p_count ) override
    {
        if (p_count <= 0)
            return 0;
        return _file->write( p_data, static_cast<uint64_t>( p_count ) ) ? p_count : 0;
    }

    int sync() override
    {
        return _file->flush() ? 0 : -1;
    }

    pos_type seekoff( off_type p_offset, std::ios_base::seekdir p_dir, std::ios_base::openmode ) override
    {
        const File::SeekOrigin origin = p_dir == std::ios_base::beg   ? File::SeekOrigin::BEGIN
                                        : p_dir == std::ios_base::cur ? File::SeekOrigin::CURRENT
                                                                      : File::SeekOrigin::END;
        if (!_file->seek( static_cast<int64_t>( p_offset ), origin ))
            return pos_type( off_type( -1 ) );
        return pos_type( off_type( _file->tell() ) );
    }

    pos_type seekpos( pos_type p_pos, std::ios_base::openmode p_which ) override
    {
        return seekoff( off_type( p_pos ), std::ios_base::beg, p_which );
    }

private:
    File* _file;
};

} // namespace

File::File() = default;

File::~File()
{
    close();
}

bool File::open( const Path& p_path, Mode p_mode )
{
    NC_FAIL_COND_RETVAL( PHYSFS_isInit(), false );

    if (!close())
        return false;
    clear();

    if (!p_path.is_valid()) {
        _error = Error::ERR_INVALID_PARAMETER;
        _state |= FAIL_BIT;
        return false;
    }

    // data/ is a read-only mount; only user/ is writable. PhysicsFS uses the
    // write dir as the root of the writable tree, so writes take the path
    // relative to the "user/" mount while reads use the virtual path.
    const bool is_write = p_mode != Mode::READ;
    if (is_write && p_path.scheme() != Path::Scheme::USER) {
        _error = Error::ERR_FILE_CANT_WRITE;
        _state |= FAIL_BIT;
        return false;
    }

    String path = is_write ? p_path.get_flattened_relative_path() : p_path.get_flattened_path();

    // PHYSFS_openWrite/Append create the file but not its parent directories.
    if (is_write) {
        const size_t slash = path.find_last_of( Path::PATH_DELIMITER );
        if (slash != String::npos) {
            String parent( path.data(), slash );
            if (!PHYSFS_mkdir( parent.c_str() )) {
                _error = backends::physfs::report_physfs_fail( "mkdir", p_path );
                if (_error == Error::OK)
                    _error = Error::ERR_FILE_CANT_WRITE;
                _state |= FAIL_BIT;
                return false;
            }
        }
    }

    PHYSFS_File* handle   = nullptr;
    const char* operation = "openRead";
    switch (p_mode) {
        case Mode::READ:
            handle = PHYSFS_openRead( path.c_str() );
            break;
        case Mode::WRITE:
            operation = "openWrite";
            handle    = PHYSFS_openWrite( path.c_str() );
            break;
        case Mode::APPEND:
            operation = "openAppend";
            handle    = PHYSFS_openAppend( path.c_str() );
            break;
    }

    if (!handle) {
        _error = backends::physfs::report_physfs_fail( operation, p_path );
        if (_error == Error::OK) // PhysicsFS named no reason
            _error = p_mode == Mode::READ ? Error::ERR_FILE_CANT_READ : Error::ERR_FILE_CANT_WRITE;
        _state |= FAIL_BIT;
        return false;
    }

    _handle = handle;
    _mode   = p_mode;

    // if this fails the file simply stays unbuffered.
    if (p_mode != Mode::READ)
        PHYSFS_setBuffer( _handle, DEFAULT_WRITE_BUFFER_SIZE );

    return true;
}

bool File::is_open() const
{
    return _handle ? PHYSFS_tell( _handle ) != -1 : false;
}

bool File::close()
{
    if (!_handle)
        return true;

    // the filesystem may already be shut down.
    if (!PHYSFS_isInit()) {
        _handle = nullptr;
        return true;
    }

    if (!PHYSFS_close( _handle )) {
        record_failure( BAD_BIT );
        return false;
    }
    _handle = nullptr;
    return true;
}

int64_t File::read( void* p_out, uint64_t p_bytes )
{
    NC_FAIL_COND_RETVAL( is_open(), -1 );
    const PHYSFS_sint64 count = PHYSFS_readBytes( _handle, p_out, p_bytes );
    if (count < 0)
        record_failure( 0 );
    return static_cast<int64_t>( count );
}

bool File::read( Blob& p_out )
{
    NC_FAIL_COND_RETVAL( is_open(), false );
    NC_FAIL_COND_RETVAL( _mode == Mode::READ, false );

    const int64_t position     = tell();
    const PHYSFS_sint64 length = PHYSFS_fileLength( _handle );
    if (position < 0 || length < 0 || position > length) {
        record_failure( 0 );
        return false;
    }

    const auto expected = static_cast<uint64_t>( length - position );
    p_out.resize( static_cast<size_t>( expected ) );

    auto* destination = reinterpret_cast<char*>( p_out.data() );
    uint64_t total    = 0;
    while (total < expected) {
        const int64_t count = read( destination + total, expected - total );
        if (count <= 0) {
            if (count == 0)
                _error = Error::ERR_FILE_CANT_READ; // the file shrank underneath us
            p_out.clear();
            return false;
        }
        total += static_cast<uint64_t>( count );
    }
    return true;
}

int64_t File::write( const void* p_data, uint64_t p_bytes )
{
    if (!begin_write())
        return -1;

    if (!p_data && p_bytes > 0) {
        _error = Error::ERR_INVALID_PARAMETER;
        _state |= FAIL_BIT;
        return -1;
    }

    const PHYSFS_sint64 count = PHYSFS_writeBytes( _handle, p_data, static_cast<PHYSFS_uint64>( p_bytes ) );
    if (count < 0)
        record_failure( BAD_BIT );
    return static_cast<int64_t>( count );
}

int64_t File::write( BlobView p_data )
{
    return write( p_data.data(), static_cast<uint64_t>( p_data.size() ) );
}

int64_t File::write( StringView p_text )
{
    return write( p_text.data(), static_cast<uint64_t>( p_text.size() ) );
}

bool File::put( char p_ch )
{
    return write( &p_ch, 1 );
}

int File::flush()
{
    NC_FAIL_COND_RETVAL( is_open(), false );
    if (!PHYSFS_flush( _handle )) {
        record_failure( BAD_BIT );
        return false;
    }
    return true;
}

bool File::set_buffer( uint64_t p_bytes )
{
    NC_FAIL_COND_RETVAL( is_open(), false );
    if (!PHYSFS_setBuffer( _handle, static_cast<PHYSFS_uint64>( p_bytes ) )) {
        record_failure( 0 ); // the stream is still usable, just not resized.
        return false;
    }
    return true;
}

File& File::operator<<( StringView p_text )
{
    write( p_text );
    return *this;
}

File& File::operator<<( const char* p_text )
{
    if (p_text)
        write( p_text, std::strlen( p_text ) );
    else
        _state |= BAD_BIT; // following std::ostream behavior.
    return *this;
}

File& File::operator<<( char p_ch )
{
    put( p_ch );
    return *this;
}

File& File::operator<<( bool p_value )
{
    put( p_value ? '1' : '0' );
    return *this;
}

File& File::operator<<( std::ostream& ( *p_manip )( std::ostream& ) )
{
    FileStreamBuf buffer( *this );
    std::ostream stream( &buffer );
    p_manip( stream );
    return *this;
}

uint64_t File::length() const
{
    NC_FAIL_COND_RETVAL( is_open(), 0 );
    const PHYSFS_sint64 length = PHYSFS_fileLength( _handle );
    return length > 0 ? static_cast<uint64_t>( length ) : 0;
}

uint64_t File::tell() const
{
    NC_FAIL_COND_RETVAL( is_open(), 0 );
    const PHYSFS_sint64 position = PHYSFS_tell( _handle );
    return position > 0 ? static_cast<uint64_t>( position ) : 0;
}

bool File::seek( uint64_t p_offset )
{
    NC_FAIL_COND_RETVAL( is_open(), false );
    if (!PHYSFS_seek( _handle, static_cast<PHYSFS_uint64>( p_offset ) )) {
        record_failure( FAIL_BIT );
        return false;
    }
    return true;
}

bool File::seek( int64_t p_offset, SeekOrigin p_origin )
{
    NC_FAIL_COND_RETVAL( is_open(), false );

    if (p_origin == SeekOrigin::CURRENT && p_offset == 0)
        return true;

    if (p_origin == SeekOrigin::END && _mode != Mode::READ && !flush())
        return false;

    PHYSFS_sint64 base = 0;
    if (p_origin == SeekOrigin::CURRENT)
        base = PHYSFS_tell( _handle );
    else if (p_origin == SeekOrigin::END)
        base = PHYSFS_fileLength( _handle );

    if (base < 0) {
        record_failure( FAIL_BIT );
        return false;
    }

    const uint64_t origin = static_cast<uint64_t>( base );
    uint64_t target       = 0;
    bool in_range         = true;
    if (p_offset >= 0) {
        const uint64_t delta = static_cast<uint64_t>( p_offset );
        in_range             = delta <= std::numeric_limits<uint64_t>::max() - origin;
        target               = origin + delta;
    } else {
        const uint64_t delta = static_cast<uint64_t>( -( p_offset + 1 ) ) + 1;
        in_range             = delta <= origin;
        target               = origin - delta;
    }

    if (!in_range) {
        _error = Error::ERR_INVALID_PARAMETER;
        _state |= FAIL_BIT;
        return false;
    }

    return seek( target );
}

bool File::eof() const
{
    NC_FAIL_COND_RETVAL( is_open(), true );
    return PHYSFS_eof( _handle ) != 0;
}

bool File::good() const
{
    return _state == 0;
}

bool File::fail() const
{
    return ( _state & ( FAIL_BIT | BAD_BIT ) ) != 0;
}

bool File::bad() const
{
    return ( _state & BAD_BIT ) != 0;
}

File::operator bool() const
{
    return !fail();
}

bool File::operator!() const
{
    return fail();
}

void File::clear()
{
    _state = 0;
    _error = Error::OK;
}

Error File::error() const
{
    return _error;
}

void File::record_failure( uint32_t p_state_bit )
{
    PHYSFS_ErrorCode code = PHYSFS_getLastErrorCode();
    if (code == PHYSFS_ERR_OK)
        code = PHYSFS_ERR_IO;
    _error = backends::physfs::map_physfs_error( code );
    _state |= p_state_bit;
}

bool File::begin_write()
{
    if (!_handle)
        _state |= BAD_BIT;
    return _handle && !fail();
}

} // namespace nc::fs
