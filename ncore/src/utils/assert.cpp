#include <ncore/utils/assert.h>
#include <utils/logger/logger.h>

namespace nc {

void assert_fail( const char* expr, const char* msg, const char* file, int line )
{
    if (log::Level::Fatal < log::get_min_level())
        return;
    auto channel = log::Logger::get()->channel();
    channel->write(
        log::Level::Fatal, log::SourceLoc{ file, nullptr, line }, "**assertion failed** for \"{}\": {}", expr,
        msg ? msg : "Condition is true."
    );
    log::Logger::get()->flush_all();
}

} // namespace nc
