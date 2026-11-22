#pragma once

#include <ncore/object/object_info.h>
#include <ncore/utils/log.h>

namespace nc::log {

/**
 * @brief Turns a LogMsg into text.
 */
class Formatter : public RefCounted {
    NCLASS( Formatter, RefCounted )

public:
    /**
     * @brief Append the formatted message to `out`.
     */
    virtual void format( const LogMsg& msg, String& out ) = 0;
};

/**
 * @brief Formatter driven by a pattern string, compiled once.
 *
 * | Token       | Description |
 * | :---------- | :---------- |
 * | `%c`        | Channel     |
 * | `%v`        | Payload     |
 * | `%l`        | Level name (`INFO`) |
 * | `%L`        | Level triplet (`INF`) |
 * | `%T`        | `HH:MM:SS` |
 * | `%D`        | `YYYY-MM-DD` |
 * | `%e`        | Milliseconds (`000-999`) |
 * | `%s`        | Source file |
 * | `%#`        | Source line |
 * | `%!`        | Function name |
 * | `%t`        | Thread ID |
 * | `%^`        | Start level color |
 * | `%$`        | Reset color (no-ops when `color == false`) |
 * | `%?( ... )` | Group printed only when the message has a source location |
 * | `%%`        | Literal `%` |
 * | `%)`        | Literal `)` |
 *
 * @note Time is local time. A `)` closes a `%?(` group; use `%)` for a literal
 * one inside it. Groups cannot be nested.
 */
class PatternFormatter : public Formatter {
    NCLASS( PatternFormatter, Formatter )

public:
    PatternFormatter( bool p_color );

    /**
     * @brief Compile a pattern.
     * @param out_error (optional) receives a human-readable reason on failure.
     * @return Formatter, or a null Ref if the pattern is invalid.
     */
    static Ref<PatternFormatter> create( StringView p_pattern, bool p_color, String* out_error = nullptr );

    void format( const LogMsg& msg, String& out ) override;

private:
    enum class Op : uint8_t {
        Literal,
        Channel,
        LevelName,
        LevelTriplet,
        Payload,
        Time,
        Date,
        Millis,
        File,
        Line,
        Func,
        Thread,
        ColorOn,
        ColorOff,
        CondBegin,
        CondEnd
    };

    struct Item {
        Op op;
        String text;
        size_t jump = 0;
    };

    bool compile( StringView p_pattern, String* out_error );

private:
    DynamicArray<Item> items;
    bool color = true;
};

inline constexpr const char* DEFAULT_CONSOLE_PATTERN = "[%c] %T - %^%l%$: %v%?(\n  source: %s:%#\n)";
inline constexpr const char* DEFAULT_FILE_PATTERN    = "[%c] %T - %l: %v%?(\nloc: %s:%#)";

} // namespace nc::log
