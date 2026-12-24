// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: _renderer.cpp

#include "renderer.h"

#include <ncore/services/video/gfx_interface.h>

namespace nc {

IRenderer::IRenderer( GfxInterface* p_gfx_api, RenderStorage* p_storage, RenderStats* p_stats ) :
    storage( p_storage ),
    gfx_api( p_gfx_api ),
    stats( p_stats )
{}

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
        rs.gfx_api->designate_timestamp_slot( slot, p_name );
        st->pass_name[slot] = p_name;
    }
    rs.gfx_api->timestamp_begin( slot );
}

IRenderer::GpuTimerScope::~GpuTimerScope()
{
    if (!active)
        return;
    const double ms = rs.gfx_api->timestamp_end( slot );
    if (ms >= 0.0) // negative means not resolved yet, so keep the last good value
        rs.stats->pass_duration_ms[slot] = ms;
}

} // namespace nc
