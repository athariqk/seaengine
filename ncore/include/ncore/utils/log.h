#pragma once

#include <chrono>
#include <format>
#include <functional>

#include <ncore/foundation/collection.h>
#include <ncore/foundation/string.h>
#include <ncore/foundation/typedefs.h>

#ifndef NC_LOG_CHANNEL_NAME
#define NC_LOG_CHANNEL_NAME "NCE"
#endif

namespace nc::log {

enum class Level : uint8_t {
    Trace = 0, // Log level Trace
    Debug,     // Log level Debug
    Info,      // Log level Info
    Warn,      // Log level Warn
    Error,     // Log level Error
    Fatal,     // Log level Fatal
    Off        // Log level Off
};

NCAPI StringView level_triplet( Level p_level );
NCAPI StringView level_name( Level p_level );
NCAPI StringView level_color( Level p_level );

struct NCAPI SourceLoc {
    const char* file = nullptr;
    const char* func = nullptr;
    int line         = 0;
    bool empty() const
    {
        return file == nullptr;
    }
};

struct NCAPI LogMsg {
    StringView channel;
    Level level = Level::Off;
    SourceLoc loc;
    String payload;
    std::chrono::system_clock::time_point time = std::chrono::system_clock::now();
};

/**
 * @brief Set the output pattern of all global sinks (see @see PatternFormatter).
 * @return false if the pattern is invalid, keeping previous format.
 */
NCAPI bool set_pattern( StringView p_pattern );

NCAPI void set_min_level( Level p_level );
NCAPI Level get_min_level();

inline void silence()
{
    set_min_level( Level::Off );
}
inline void unsilence()
{
    set_min_level( Level::Trace );
}

// Engine modules
inline constexpr const char* DEFAULT  = NC_LOG_CHANNEL_NAME;
inline constexpr const char* AUDIO    = "SFX";
inline constexpr const char* ECS      = "ECS";
inline constexpr const char* GRAPHICS = "GFX";
inline constexpr const char* GUI      = "GUI";
inline constexpr const char* PHYSICS  = "PHX";
inline constexpr const char* IO       = "I/O";

NCAPI void log_message( const LogMsg& msg );

/**
 * @brief Print basic INFO message to default channel and sink (stdout).
 */
NCAPI void print( const String& msg );
/**
 * @brief Print basic ERROR message to default channel and sink (stdout).
 */
NCAPI void print_error( const String& msg );

/**
 * @brief Flush every sink. Call before exiting on a fatal path so buffered
 * file output is committed.
 */
NCAPI void flush();

/**
 * @brief Print formatted INFO message to default channel and sink (stdout).
 */
template<typename... Args>
void printf( StringView fmt, Args&&... args )
{
    print( String( std::vformat( fmt, std::make_format_args( args... ) ) ) );
}

using LogMsgCallback = std::function<void( const LogMsg& )>;
using ListenerToken  = std::shared_ptr<LogMsgCallback>;

/**
 * @brief Push new listener for any log messages.
 * @param callback The function that will get called back when log message happens.
 * @return Lifecycle-bound token.
 */
NCAPI ListenerToken add_listener( const LogMsgCallback& callback );

} // namespace nc::log

//------------------------------------------------------------------------------

#define NC_LOG( p_cat, p_level, p_file, p_func, p_line, ... )                                                          \
    do {                                                                                                               \
        if (p_level >= nc::log::get_min_level()) {                                                                     \
            nc::log::LogMsg msg{};                                                                                     \
            msg.channel = p_cat;                                                                                       \
            msg.level   = p_level;                                                                                     \
            msg.loc     = nc::log::SourceLoc{ p_file, p_func, p_line };                                                \
            msg.payload = std::format( __VA_ARGS__ );                                                                  \
            nc::log::log_message( msg );                                                                               \
        }                                                                                                              \
    } while (0)

#define NC_LOG_TRACE_C( cat, ... ) NC_LOG( cat, nc::log::Level::Trace, __FILE__, __func__, __LINE__, __VA_ARGS__ )
#define NC_LOG_DEBUG_C( cat, ... ) NC_LOG( cat, nc::log::Level::Debug, nullptr, nullptr, 0, __VA_ARGS__ )
#define NC_LOG_INFO_C( cat, ... )  NC_LOG( cat, nc::log::Level::Info, nullptr, nullptr, 0, __VA_ARGS__ )
#define NC_LOG_WARN_C( cat, ... )  NC_LOG( cat, nc::log::Level::Warn, nullptr, nullptr, 0, __VA_ARGS__ )
#define NC_LOG_ERROR_C( cat, ... ) NC_LOG( cat, nc::log::Level::Error, __FILE__, __func__, __LINE__, __VA_ARGS__ )
#define NC_LOG_FATAL_C( cat, ... ) NC_LOG( cat, nc::log::Level::Fatal, __FILE__, __func__, __LINE__, __VA_ARGS__ )

#define NC_LOG_TRACE( ... ) NC_LOG_TRACE_C( NC_LOG_CHANNEL_NAME, __VA_ARGS__ )
#define NC_LOG_DEBUG( ... ) NC_LOG_DEBUG_C( NC_LOG_CHANNEL_NAME, __VA_ARGS__ )
#define NC_LOG_INFO( ... )  NC_LOG_INFO_C( NC_LOG_CHANNEL_NAME, __VA_ARGS__ )
#define NC_LOG_WARN( ... )  NC_LOG_WARN_C( NC_LOG_CHANNEL_NAME, __VA_ARGS__ )
#define NC_LOG_ERROR( ... ) NC_LOG_ERROR_C( NC_LOG_CHANNEL_NAME, __VA_ARGS__ )
#define NC_LOG_FATAL( ... ) NC_LOG_FATAL_C( NC_LOG_CHANNEL_NAME, __VA_ARGS__ )
