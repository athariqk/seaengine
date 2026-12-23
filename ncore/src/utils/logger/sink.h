#pragma once

#include <mutex>

#include <ncore/filesystem/file.h>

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
    virtual void write( const LogMsg& p_msg ) = 0;
    virtual void flush()                      = 0;

    void set_formatter( Ref<Formatter> p_formatter );
    bool set_pattern( StringView p_pattern );

    void set_level( Level p_level );
    bool should_log( Level p_level ) const;

protected:
    virtual bool supports_color() const;

protected:
    Ref<Formatter> _formatter;

private:
    Level _level = Level::Trace;
};

class ConsoleSink : public Sink {
    NCLASS( ConsoleSink, Sink )

public:
    ConsoleSink();

    void write( const LogMsg& p_msg ) override;
    void flush() override;

protected:
    bool supports_color() const override;

private:
    bool _color = false;
};

class FileSink : public Sink {
    NCLASS( FileSink, Sink )

public:
    FileSink( const fs::Path& p_path, size_t p_max_bytes = 1024 * 1024 * 5, size_t p_max_files = 3 );

    void write( const LogMsg& p_msg ) override;
    void flush() override;
    bool is_open() const;

private:
    void rotate();
    bool open();

    Ref<fs::File> _file;
    fs::Path _path;
    std::mutex _mutex;
    size_t _max_bytes;
    size_t _max_files;
    size_t _bytes_written = 0;
};

} // namespace nc::log
