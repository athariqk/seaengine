#include "formatter.h"

#include <charconv>
#include <ctime>
#include <sstream>
#include <thread>

namespace nc::log {

namespace {

constexpr size_t NO_INDEX = static_cast<size_t>( -1 );

struct TimeParts {
    std::tm tm{};
    int millis = 0;
};

void local_tm( std::time_t p_secs, std::tm& p_out )
{
#ifdef _WIN32
    localtime_s( &p_out, &p_secs );
#else
    localtime_r( &p_secs, &p_out );
#endif
}

TimeParts split_time( std::chrono::system_clock::time_point p_tp )
{
    using namespace std::chrono;
    const auto since = p_tp.time_since_epoch();
    const auto secs  = duration_cast<seconds>( since );

    TimeParts r;
    r.millis = static_cast<int>( duration_cast<milliseconds>( since - secs ).count() );

    // localtime is comparatively slow; cache per thread and recompute once per second.
    thread_local std::time_t cached_secs = -1;
    thread_local std::tm cached_tm{};
    const auto s = static_cast<std::time_t>( secs.count() );
    if (s != cached_secs) {
        local_tm( s, cached_tm );
        cached_secs = s;
    }
    r.tm = cached_tm;
    return r;
}

void append_sv( String& p_out, StringView p_sv )
{
    p_out.append( p_sv.data(), p_sv.size() );
}

// Zero-padded, at least p_width digits.
void append_int( String& p_out, int p_value, int p_width )
{
    char buf[16];
    auto res      = std::to_chars( buf, buf + sizeof( buf ), p_value );
    const int len = static_cast<int>( res.ptr - buf );
    for (int i = len; i < p_width; ++i)
        p_out.push_back( '0' );
    p_out.append( buf, static_cast<size_t>( len ) );
}

void append_thread_id( String& p_out )
{
    thread_local char buf[32];
    thread_local size_t len = 0;
    if (len == 0) {
        std::ostringstream ss;
        ss << std::this_thread::get_id();
        const std::string s = ss.str();
        len                 = std::min( s.size(), sizeof( buf ) );
        std::memcpy( buf, s.data(), len );
    }
    p_out.append( buf, len );
}

} // namespace

//------------------------------------------------------------------------------

PatternFormatter::PatternFormatter( bool p_color ) : color( p_color ) {}

Ref<PatternFormatter> PatternFormatter::create( StringView p_pattern, bool p_color, String* out_error )
{
    auto f = Ref<PatternFormatter>::create( p_color );
    if (!f->compile( p_pattern, out_error ))
        return {};
    return f;
}

bool PatternFormatter::compile( StringView p, String* out_error )
{
    items.clear();

    String lit;
    size_t cond_open = NO_INDEX;

    auto flush_lit = [&] {
        if (!lit.empty()) {
            items.push_back( Item{ Op::Literal, lit, 0 } );
            lit.clear();
        }
    };
    auto fail = [&]( const String& p_msg ) {
        if (out_error)
            *out_error = p_msg;
        items.clear();
        return false;
    };

    for (size_t i = 0; i < p.size(); ++i) {
        const char c = p[i];

        // Close a %?( group.
        if (c == ')' && cond_open != NO_INDEX) {
            flush_lit();
            items.push_back( Item{ Op::CondEnd, {}, 0 } );
            items[cond_open].jump = items.size();
            cond_open             = NO_INDEX;
            continue;
        }

        if (c != '%') {
            lit.push_back( c );
            continue;
        }

        if (++i >= p.size())
            return fail( "pattern ends with a lone '%'" );

        const char t = p[i];
        Op op;
        switch (t) {
            case '%':
                lit.push_back( '%' );
                continue;
            case ')':
                lit.push_back( ')' );
                continue;
            case '?':
                if (cond_open != NO_INDEX)
                    return fail( "nested %?( groups are not supported" );
                if (i + 1 >= p.size() || p[i + 1] != '(')
                    return fail( "'%?' must be followed by '('" );
                ++i;
                flush_lit();
                cond_open = items.size();
                items.push_back( Item{ Op::CondBegin, {}, 0 } );
                continue;
            case 'c':
                op = Op::Channel;
                break;
            case 'l':
                op = Op::LevelName;
                break;
            case 'L':
                op = Op::LevelTriplet;
                break;
            case 'v':
                op = Op::Payload;
                break;
            case 'T':
                op = Op::Time;
                break;
            case 'D':
                op = Op::Date;
                break;
            case 'e':
                op = Op::Millis;
                break;
            case 's':
                op = Op::File;
                break;
            case '#':
                op = Op::Line;
                break;
            case '!':
                op = Op::Func;
                break;
            case 't':
                op = Op::Thread;
                break;
            case '^':
                op = Op::ColorOn;
                break;
            case '$':
                op = Op::ColorOff;
                break;
            default:
                return fail( String( "unknown token '%" ) + t + "'" );
        }

        flush_lit();
        items.push_back( Item{ op, {}, 0 } );
    }

    if (cond_open != NO_INDEX)
        return fail( "unterminated %?( group, missing ')'" );

    flush_lit();
    return true;
}

void PatternFormatter::format( const LogMsg& msg, String& out )
{
    // Time is split lazily, at most once per message.
    TimeParts time;
    bool have_time = false;
    auto get_time  = [&]() -> const TimeParts& {
        if (!have_time) {
            time      = split_time( msg.time );
            have_time = true;
        }
        return time;
    };

    const size_t count = items.size();
    for (size_t i = 0; i < count; ++i) {
        const Item& it = items[i];
        switch (it.op) {
            case Op::Literal:
                out += it.text;
                break;
            case Op::Channel:
                append_sv( out, msg.channel );
                break;
            case Op::LevelName:
                append_sv( out, level_name( msg.level ) );
                break;
            case Op::LevelTriplet:
                append_sv( out, level_triplet( msg.level ) );
                break;
            case Op::Payload:
                out += msg.payload;
                break;
            case Op::Time: {
                const auto& t = get_time().tm;
                append_int( out, t.tm_hour, 2 );
                out.push_back( ':' );
                append_int( out, t.tm_min, 2 );
                out.push_back( ':' );
                append_int( out, t.tm_sec, 2 );
                break;
            }
            case Op::Date: {
                const auto& t = get_time().tm;
                append_int( out, t.tm_year + 1900, 4 );
                out.push_back( '-' );
                append_int( out, t.tm_mon + 1, 2 );
                out.push_back( '-' );
                append_int( out, t.tm_mday, 2 );
                break;
            }
            case Op::Millis:
                append_int( out, get_time().millis, 3 );
                break;
            case Op::File:
                if (msg.loc.file)
                    out += msg.loc.file;
                break;
            case Op::Line:
                append_int( out, msg.loc.line, 1 );
                break;
            case Op::Func:
                if (msg.loc.func)
                    out += msg.loc.func;
                break;
            case Op::Thread:
                append_thread_id( out );
                break;
            case Op::ColorOn:
                if (color)
                    append_sv( out, level_color( msg.level ) );
                break;
            case Op::ColorOff:
                if (color)
                    out += "\x1b[0m";
                break;
            case Op::CondBegin:
                if (msg.loc.empty())
                    i = it.jump - 1; // loop's ++i lands on the item after CondEnd
                break;
            case Op::CondEnd:
                break;
        }
    }
}

} // namespace nc::log
