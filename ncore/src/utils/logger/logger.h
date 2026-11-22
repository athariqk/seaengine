#pragma once

#include <mutex>

#include "log_channel.h"

namespace nc::log {

class Logger {
public:
    Logger( const Logger& )            = delete;
    Logger& operator=( const Logger& ) = delete;

    Logger( Logger&& )            = delete;
    Logger& operator=( Logger&& ) = delete;

    static Logger& get()
    {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wexit-time-destructors"
        static Logger instance;
#pragma clang diagnostic pop
        return instance;
    }

    /**
     * @brief Add to the global sinks for all log channels
     */
    void add_sink( const Ref<Sink>& p_sink );

    /**
     * @brief Set the pattern on all global sinks.
     * @return false if invalid, keeping previous pattern.
     */
    bool set_pattern( StringView p_pattern );

    /**
     * @brief Set the formatter on all global sinks.
     */
    void set_formatter( const Ref<Formatter>& p_formatter );

    /**
     * @brief Serializes sink writes, listener dispatch and format changes.
     */
    std::mutex& get_mutex()
    {
        return mutex;
    }

    /**
     * @brief Get a channel to start logging messages.
     * @param p_channel Name of the channel (Default = NC).
     */
    Ref<LogChannel> channel( StringView p_channel = DEFAULT );
    /**
     * @brief Set the log level of given channel.
     */
    void set_level( StringView p_channel, log::Level level );

    /**
     * @brief Gets global log level.
     *
     * Does not affect individual channels.
     */
    Level get_level() const;
    /**
     *  @brief Sets global log level.
     *
     * Does not affect individual channels.
     */
    void set_level( log::Level level );

    /**
     * @brief Flush buffer from all channels.
     */
    void flush_all();

    ListenerToken add_listener( const LogMsgCallback& callback );

private:
    Logger();

    std::mutex mutex;
    Level global_level = Level::Trace;
    DynamicArray<Ref<Sink>> global_sinks{};
    HashMap<String, Ref<LogChannel>> channels{};
    DynamicArray<std::weak_ptr<LogMsgCallback>> callbacks;
};

} // namespace nc::log
