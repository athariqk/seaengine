#pragma once

#include <fstream>
#include <mutex>

#include "formatter.h"

namespace nc::log {

/**
* @brief Output target for log messages.
*/
class Sink : public RefCounted {
    NCLASS( Sink, RefCounted )

public:
    virtual ~Sink() override;

    /**
	* @brief Push a new log message, respecting log level.
	*/
    virtual void write( const LogMsg& msg ) = 0;
    virtual void flush()                    = 0;

    void set_formatter( Ref<Formatter> p_formatter );
    bool set_pattern( StringView p_pattern );

    void set_level( Level p_level );
    bool should_log( Level p_level ) const;

protected:
    virtual bool supports_color() const;

protected:
    Ref<Formatter> formatter;

private:
    Level level = Level::Trace;
};

class ConsoleSink : public Sink {
    NCLASS( ConsoleSink, Sink )

public:
    ConsoleSink();

    void write( const LogMsg& msg ) override;
    void flush() override;

protected:
    bool supports_color() const override;

private:
    bool color = false;
};

class FileSink : public Sink {
    NCLASS( FileSink, Sink )

public:
    FileSink( const String& path, size_t max_bytes = 1024 * 1024 * 5, size_t max_files = 3 );

    void write( const LogMsg& msg ) override;
    void flush() override;

private:
    void rotate();
    bool open();

    std::ofstream m_file;
    String m_path;
    std::mutex m_mutex;
    size_t m_max_bytes;
    size_t m_max_files;
    size_t m_bytes_written = 0;
};

} // namespace nc::log
