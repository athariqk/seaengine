// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: pch.h - ncore precompiled headers

#pragma once

// === STL ===
#include <algorithm>
#include <array>
#include <bitset>
#include <chrono>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <random>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// === External libraries ===
#include <SDL3/SDL.h>
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_video.h>

// === Engine core ===
#include "ncore/collection.h"
#include "ncore/errors.h"
#include "ncore/memory.h"
#include "ncore/random.h"
#include "ncore/string.h"
#include "ncore/typedefs.h"
#include "ncore/structs/vector.h"
#include "ncore/types/typeinfo.h"
#include "ncore/types/types.h"

// === Utilities ==
#include "ncore/utils/assert.h"
#include "ncore/utils/log.h"
#include "utils/logger/logger.h"
