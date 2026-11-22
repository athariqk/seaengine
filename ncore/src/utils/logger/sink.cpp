#include <filesystem>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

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
    formatter = std::move( p_formatter );
}

bool Sink::set_pattern( StringView p_pattern )
{
    auto f = PatternFormatter::create( p_pattern, supports_color() );
    if (!f)
        return false;
    formatter = f;
    return true;
}

void Sink::set_level( Level p_level )
{
    level = p_level;
}
bool Sink::should_log( Level p_level ) const
{
    return p_level >= level;
}

bool Sink::supports_color() const
{
    return false;
}

//------------------------------------------------------------------------------

ConsoleSink::ConsoleSink()
{
    color = is_tty( stderr );
    set_pattern( DEFAULT_CONSOLE_PATTERN );
}

void ConsoleSink::write( const LogMsg& msg )
{
    String out;
    formatter->format( msg, out );
    out += '\n';
    fputs( out.c_str(), stderr );
}

void ConsoleSink::flush()
{
    fflush( stderr ); // commit!
}

bool ConsoleSink::supports_color() const
{
    return color;
}

//------------------------------------------------------------------------------

FileSink::FileSink( const String& path, size_t max_bytes, size_t max_files ) :
    m_path( path ), m_max_bytes( max_bytes ), m_max_files( max_files )
{
    set_pattern( DEFAULT_FILE_PATTERN );
    if (open())
        NC_LOG_INFO( "FileSink path='{}'", std::filesystem::path( m_path ).string() );
    else
        NC_LOG_WARN( "FileSink failed to open file on path: {}", m_path );
}

void FileSink::write( const LogMsg& msg )
{
    std::lock_guard<std::mutex> lock( m_mutex );
    String line;
    formatter->format( msg, line );
    line += '\n';

    m_file << line;
    m_bytes_written += line.size();

    if (m_bytes_written >= m_max_bytes)
        rotate();
}

void FileSink::flush()
{
    std::lock_guard<std::mutex> lock( m_mutex );
    m_file.flush(); // commit!
}

void FileSink::rotate()
{
    m_file.close();
    for (int i = static_cast<int>( m_max_files ) - 1; i >= 1; --i) {
        auto src  = m_path + "." + String( std::to_string( i ) );
        auto dest = m_path + "." + String( std::to_string( i + 1 ) );
        std::rename( src.c_str(), dest.c_str() );
    }
    std::rename( m_path.c_str(), ( m_path + ".1" ).c_str() );
    if (!open())
        fputs( "FileSink: failed to reopen log file after rotation\n", stderr );
}

bool FileSink::open()
{
    if (m_file.fail())
        return false;
    m_bytes_written = m_file.tellp();
    if (m_bytes_written == 0) {
        constexpr unsigned char bom[] = { 0xEF, 0xBB, 0xBF };
        m_file.write( reinterpret_cast<const char*>( bom ), 3 );
        m_file.flush();
    }
    return true;
}

} // namespace nc::log
