#pragma once

#include <ncore/types/typedb.h>

namespace nc {

enum class RenderType : uint8_t {
    SPATIAL,
    CANVAS,
    POST
};
NENUM(
    RenderType, NENUM_ELEMENT( RenderType, SPATIAL ), NENUM_ELEMENT( RenderType, CANVAS ),
    NENUM_ELEMENT( RenderType, POST )
)

} // namespace nc
