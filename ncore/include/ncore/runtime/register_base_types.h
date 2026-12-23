// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: register_base_types.h - functions for explicit engine types registration

#pragma once

#include <ncore/foundation/typedefs.h>

namespace nc {

void NCAPI register_base_types();

/**
 * @brief Register common IResource types to the factory.
 */
void NCAPI register_resource_types();

} // namespace nc
