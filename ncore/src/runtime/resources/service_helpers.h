#pragma once

#include <ncore/services/render_device.h>

namespace nc {

/**
 * @brief Whether a previously installed handle is still alive on the current device.
 */
inline bool is_installed_alive( RenderDevice* p_device, RID p_rid, uint32_t p_service_revision )
{
    return p_rid.is_valid() && p_device && p_device->get_device_revision() == p_service_revision;
}

} // namespace nc
