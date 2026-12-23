#include <algorithm>

#include <utils/logger/logger.h>

#ifdef _WIN32
#include <Windows.h>
#endif

namespace nc {

Logger::Logger()
{
#ifdef _WIN32
    SetConsoleOutputCP( CP_UTF8 );
#endif

    add_sink( Ref<log::ConsoleSink>::create() );
}

Logger* Logger::get()
{
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wexit-time-destructors"
    static Logger instance;
#pragma clang diagnostic pop
    return &instance;
}

void Logger::add_sink( const Ref<log::Sink>& p_sink )
{
    // Channels copy the global sink list when they are created, so a sink added
    // later (e.g. the file sink, installed after the first log lines) must also
    // be pushed into the channels that already exist.
    const std::lock_guard<std::mutex> lock( _mutex );
    _global_sinks.push_back( p_sink );
    for (auto& [name, ch] : _channels)
        ch->add_sink( p_sink );
}

bool Logger::set_pattern( StringView p_pattern )
{
    // validate first so a bad pattern can't leave sinks half-updated.
    if (!log::PatternFormatter::create( p_pattern, false ))
        return false;
    const std::lock_guard<std::mutex> lock( _mutex );
    for (auto& sink : _global_sinks)
        sink->set_pattern( p_pattern );
    return true;
}

void Logger::set_formatter( const Ref<log::Formatter>& p_formatter )
{
    const std::lock_guard<std::mutex> lock( _mutex );
    for (auto& sink : _global_sinks)
        sink->set_formatter( p_formatter );
}

Ref<log::LogChannel> Logger::channel( StringView p_channel )
{
    auto key = String( p_channel );
    std::transform( key.begin(), key.end(), key.begin(), []( unsigned char c ) { return std::toupper( c ); } );
    auto it = _channels.find( key );
    if (it != _channels.end())
        return it->second;

    auto logger = Ref<log::LogChannel>::create( key, _global_sinks );
    logger->set_level( _global_level );
    _channels[key] = logger;

    // forward message to listeners.
    logger->set_callback( []( const log::LogMsg& p_msg ) {
        auto& cbs = Logger::get()->_callbacks;
        auto iter = cbs.begin();
        while (iter != cbs.end()) {
            if (auto fn = iter->lock()) {
                ( *fn )( p_msg );
                ++iter;
            } else {
                iter = cbs.erase( iter );
            }
        }
    } );

    return logger;
}

void Logger::set_level( StringView p_channel, log::Level p_level )
{
    auto c = channel( p_channel );
    c->set_level( p_level );
    NC_LOG_TRACE( "Log level for channel '{}' set to: {}", p_channel, int( p_level ) );
}

log::Level Logger::get_level() const
{
    return _global_level;
}

void Logger::set_level( log::Level p_level )
{
    _global_level = p_level;
    for (auto& [name, ch] : _channels)
        ch->set_level( p_level );
    NC_LOG_TRACE( "Global log level set to: {}", int( _global_level ) );
}

void Logger::flush_all()
{
    for (auto& [name, ch] : _channels)
        ch->flush();
}

void Logger::shutdown()
{
    const std::lock_guard<std::mutex> lock( _mutex );
    for (auto& [name, ch] : _channels) {
        ch->flush();
        ch->clear_sinks();
    }
    _channels.clear();
    _global_sinks.clear();
    _callbacks.clear();
}

log::ListenerToken Logger::add_listener( const log::LogMsgCallback& p_callback )
{
    auto token = std::make_shared<log::LogMsgCallback>( p_callback );
    _callbacks.push_back( token );
    return token;
}

} // namespace nc
