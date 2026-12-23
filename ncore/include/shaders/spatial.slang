// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: spatial.slang

module spatial;

type_param Material : ISpatialMaterial;

__exported import utils;
__exported import common;

__include "spatial/lighting";
__include "spatial/types";
__include "spatial/entrypoint";
