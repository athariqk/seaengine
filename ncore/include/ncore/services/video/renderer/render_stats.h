// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: render_stats.h

#pragma once

#include <cstdint>

namespace nc {

struct RenderStats {
    static constexpr int MAX_PASS_TIMESTAMPS = 8;

    // Per-frame render-pass durations (one entry per _renderer pass) in ms.
    // Only pass_count entries are valid.
    uint32_t pass_count                          = 0;
    const char* pass_name[MAX_PASS_TIMESTAMPS]   = {};
    double pass_duration_ms[MAX_PASS_TIMESTAMPS] = {};
};

} // namespace nc
