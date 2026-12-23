#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

#include <ncore/filesystem/filesystem.h>
#include <utils/logger/sink.h>

namespace {
bool is_tty( FILE* p_file )
{
#ifdef _WIN32
    return _isatty( _fileno( p_file ) ) != 0;
#else
    return isatty( fileno( p_file ) ) != 0;
#endif
}
} // namespace

namespace nc::log {

Sink::~Sink() {}

void Sink::set_formatter( Ref<Formatter> p_formatter )
{
    _formatter = std::move( p_formatter );
}

bool Sink::set_pattern( StringView p_pattern )
{
    auto f = PatternFormatter::create( p_pattern, supports_color() );
    if (!f)
        return false;
    _formatter = f;
    return true;
}

void Sink::set_level( Level p_level )
{
    _level = p_level;
}
bool Sink::should_log( Level p_level ) const
{
    return p_level >= _level;
}

bool Sink::supports_color() const
{
    return false;
}

//------------------------------------------------------------------------------

ConsoleSink::ConsoleSink()
{
    _color = is_tty( stderr );
    set_pattern( DEFAULT_CONSOLE_PATTERN );
}

void ConsoleSink::write( const LogMsg& p_msg )
{
    String out;
    _formatter->format( p_msg, out );
    out += '\n';
    fputs( out.c_str(), stderr );
}

void ConsoleSink::flush()
{
    fflush( stderr ); // commit!
}

bool ConsoleSink::supports_color() const
{
    return _color;
}

//------------------------------------------------------------------------------

FileSink::FileSink( const fs::Path& p_path, size_t p_max_bytes, size_t p_max_files ) :
    _path( p_path ),
    _max_bytes( p_max_bytes ),
    _max_files( p_max_files )
{
    set_pattern( DEFAULT_FILE_PATTERN );
    open();
}

void FileSink::write( const LogMsg& p_msg )
{
    NC_FAIL_COND_RET( is_open() );

    std::lock_guard<std::mutex> lock( _mutex );
    String line;
    _formatter->format( p_msg, line );
    line += '\n';

    *_file << line;
    _bytes_written += line.size();

    if (_bytes_written >= _max_bytes)
        rotate();
}

void FileSink::flush()
{
    NC_FAIL_COND_RET( is_open() );
    std::lock_guard<std::mutex> lock( _mutex );
    _file->flush(); // commit!
}

bool nc::log::FileSink::is_open() const
{
    return _file && _file->is_open();
}

void FileSink::rotate()
{
    NC_FAIL_COND_RET( is_open() );
    _file->close();
    String path_str = _path.string();
    for (int i = static_cast<int>( _max_files ) - 1; i >= 1; --i) {
        auto src  = path_str + "." + String( std::to_string( i ) );
        auto dest = path_str + "." + String( std::to_string( i + 1 ) );
        std::rename( src.c_str(), dest.c_str() );
    }
    std::rename( path_str.c_str(), ( path_str + ".1" ).c_str() );
    if (!open())
        fputs( "FileSink: failed to reopen log file after rotation\n", stderr );
}

bool FileSink::open()
{
    if (!_path.is_valid())
        return false;
    _file = FileSystem::get()->open( _path, fs::File::Mode::APPEND );
    if (!_file)
        return false;
    _bytes_written = _file->tell();
    if (_bytes_written == 0) {
        constexpr unsigned char bom[] = { 0xEF, 0xBB, 0xBF };
        _file->write( bom, 3 );
        _file->flush();
    }
    return true;
}

} // namespace nc::log
