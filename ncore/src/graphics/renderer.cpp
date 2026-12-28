// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: renderer.cpp

#include <ncore/graphics/gfx_interface.h>
#include <ncore/graphics/renderer.h>

namespace nc {

IRenderer::IRenderer( RenderDevice* p_device, RenderStats* p_stats ) : _device( p_device ), stats( p_stats ) {}

bool IRenderer::free( RID p_rid )
{
    return false;
}

IRenderer::GpuTimerScope::GpuTimerScope( IRenderer& p_rs, const char* p_name ) : rs( p_rs )
{
    auto st = rs.stats;
    if (st->pass_count >= RenderStats::MAX_PASS_TIMESTAMPS)
        return;

    slot   = st->pass_count++;
    active = true;

    if (st->pass_name[slot] != p_name) {
        rs._device->get_graphics_api()->designate_timestamp_slot( slot, p_name );
        st->pass_name[slot] = p_name;
    }
    rs._device->get_graphics_api()->timestamp_begin( slot );
}

IRenderer::GpuTimerScope::~GpuTimerScope()
{
    if (!active)
        return;
    const double ms = rs._device->get_graphics_api()->timestamp_end( slot );
    if (ms >= 0.0) // negative means not resolved yet, so keep the last good value
        rs.stats->pass_duration_ms[slot] = ms;
}

} // namespace nc
