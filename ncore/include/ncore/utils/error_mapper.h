#pragma once

#include <system_error>

#include <ncore/foundation/errors.h>

namespace nc {

/**
 * @brief Translate a std::error_code into nc::Error.
 */
NCAPI Error normalize_error( const std::error_code& p_ec ) noexcept;

} // namespace nc
