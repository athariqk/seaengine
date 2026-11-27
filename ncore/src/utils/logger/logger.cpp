#include <algorithm>

#include <utils/logger/logger.h>

#ifdef _WIN32
#include <Windows.h>
#endif

namespace nc::log {

Logger::Logger()
{
#ifdef _WIN32
    SetConsoleOutputCP( CP_UTF8 );
#endif

    add_sink( Ref<ConsoleSink>::create() );
}

Logger* Logger::get()
{
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wexit-time-destructors"
    static Logger instance;
#pragma clang diagnostic pop
    return &instance;
}

void Logger::add_sink( const Ref<Sink>& p_sink )
{
    // Channels copy the global sink list when they are created, so a sink added
    // later (e.g. the file sink, installed after the first log lines) must also
    // be pushed into the channels that already exist.
    const std::lock_guard<std::mutex> lock( mutex );
    global_sinks.push_back( p_sink );
    for (auto& [name, ch] : channels)
        ch->add_sink( p_sink );
}

bool Logger::set_pattern( StringView p_pattern )
{
    // validate first so a bad pattern can't leave sinks half-updated.
    if (!PatternFormatter::create( p_pattern, false ))
        return false;
    const std::lock_guard<std::mutex> lock( mutex );
    for (auto& sink : global_sinks)
        sink->set_pattern( p_pattern );
    return true;
}

void Logger::set_formatter( const Ref<Formatter>& p_formatter )
{
    const std::lock_guard<std::mutex> lock( mutex );
    for (auto& sink : global_sinks)
        sink->set_formatter( p_formatter );
}

Ref<LogChannel> Logger::channel( StringView p_channel )
{
    auto key = String( p_channel );
    std::transform( key.begin(), key.end(), key.begin(), []( unsigned char c ) { return std::toupper( c ); } );
    auto it = channels.find( key );
    if (it != channels.end())
        return it->second;

    auto logger = Ref<LogChannel>::create( key, global_sinks );
    logger->set_level( global_level );
    channels[key] = logger;

    // forward message to listeners.
    logger->set_callback( []( const LogMsg& msg ) {
        auto& cbs = Logger::get()->callbacks;
        auto iter = cbs.begin();
        while (iter != cbs.end()) {
            if (auto fn = iter->lock()) {
                ( *fn )( msg );
                ++iter;
            } else {
                iter = cbs.erase( iter );
            }
        }
    } );

    return logger;
}

void Logger::set_level( StringView p_channel, log::Level level )
{
    auto c = channel( p_channel );
    c->set_level( level );
    NC_LOG_TRACE( "Log level for channel '{}' set to: {}", p_channel, int( level ) );
}

Level Logger::get_level() const
{
    return global_level;
}

void Logger::set_level( log::Level level )
{
    global_level = level;
    for (auto& [name, ch] : channels)
        ch->set_level( level );
    NC_LOG_TRACE( "Global log level set to: {}", int( global_level ) );
}

void Logger::flush_all()
{
    for (auto& [name, ch] : channels)
        ch->flush();
}

ListenerToken Logger::add_listener( const LogMsgCallback& callback )
{
    auto token = std::make_shared<LogMsgCallback>( callback );
    callbacks.push_back( token );
    return token;
}

} // namespace nc::log
