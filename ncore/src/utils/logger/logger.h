#pragma once

#include <mutex>

#include "log_channel.h"

namespace nc {

class Logger {
public:
    Logger( const Logger& )            = delete;
    Logger& operator=( const Logger& ) = delete;

    Logger( Logger&& )            = delete;
    Logger& operator=( Logger&& ) = delete;

    static Logger* get();

    /**
     * @brief Add to the global sinks for all log channels
     */
    void add_sink( const Ref<log::Sink>& p_sink );

    /**
     * @brief Set the pattern on all global sinks.
     * @return false if invalid, keeping previous pattern.
     */
    bool set_pattern( StringView p_pattern );

    /**
     * @brief Set the formatter on all global sinks.
     */
    void set_formatter( const Ref<log::Formatter>& p_formatter );

    /**
     * @brief Serializes sink writes, listener dispatch and format changes.
     */
    std::mutex& get_mutex()
    {
        return _mutex;
    }

    /**
     * @brief Get a channel to start logging messages.
     * @param p_channel Name of the channel (Default = NC).
     */
    Ref<log::LogChannel> channel( StringView p_channel = log::DEFAULT );
    /**
     * @brief Set the log level of given channel.
     */
    void set_level( StringView p_channel, log::Level p_level );

    /**
     * @brief Gets global log level.
     *
     * Does not affect individual channels.
     */
    log::Level get_level() const;
    /**
     *  @brief Sets global log level.
     *
     * Does not affect individual channels.
     */
    void set_level( log::Level p_level );

    /**
     * @brief Flush buffer from all channels.
     */
    void flush_all();

    /**
     * @brief Flush and release every sink.
     */
    void shutdown();

    log::ListenerToken add_listener( const log::LogMsgCallback& p_callback );

private:
    Logger();

    std::mutex _mutex;
    log::Level _global_level = log::Level::Trace;
    DynamicArray<Ref<log::Sink>> _global_sinks;
    HashMap<String, Ref<log::LogChannel>> _channels;
    DynamicArray<std::weak_ptr<log::LogMsgCallback>> _callbacks;
};

} // namespace nc
