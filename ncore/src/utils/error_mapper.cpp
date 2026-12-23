#include <ncore/utils/error_mapper.h>

namespace nc {

Error normalize_error( const std::error_code& p_ec ) noexcept
{
    if (!p_ec) {
        return Error::OK;
    }

    const std::error_condition cond = p_ec.default_error_condition();
    if (cond.category() != std::generic_category()) {
        return Error::FAIL;
    }

    switch (static_cast<std::errc>( cond.value() )) {
        case std::errc::no_such_file_or_directory:
            return Error::ERR_FILE_NOT_FOUND;

        case std::errc::filename_too_long:
        case std::errc::not_a_directory:
        case std::errc::is_a_directory:
        case std::errc::illegal_byte_sequence:
            return Error::ERR_FILE_BAD_PATH;

        case std::errc::permission_denied:
        case std::errc::too_many_files_open:
        case std::errc::too_many_files_open_in_system:
        case std::errc::device_or_resource_busy:
        case std::errc::file_exists:
            return Error::ERR_FILE_CANT_OPEN;

        case std::errc::io_error:
        case std::errc::bad_file_descriptor:
            return Error::ERR_FILE_CANT_READ;

        case std::errc::no_space_on_device:
        case std::errc::read_only_file_system:
        case std::errc::file_too_large:
            return Error::ERR_FILE_CANT_WRITE;

        case std::errc::not_enough_memory:
            return Error::ERR_OUT_OF_MEMORY;

        case std::errc::invalid_argument:
        case std::errc::result_out_of_range:
            return Error::ERR_INVALID_PARAMETER;

        case std::errc::not_supported:
        case std::errc::function_not_supported:
        case std::errc::operation_not_supported:
            return Error::ERR_NOT_SUPPORTED;

        case std::errc::operation_canceled:
        case std::errc::interrupted:
            return Error::ERR_ABORTED;

        case std::errc::resource_unavailable_try_again:
        case std::errc::no_such_device:
        case std::errc::no_such_device_or_address:
            return Error::ERR_NOT_AVAILABLE;

        default:
            return Error::FAIL;
    }
}

} // namespace nc
