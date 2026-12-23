// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: serialization_common.cpp

#include <ncore/services/io/serialization_common.h>

namespace nc::serial {

String ArchiveTrace::where() const
{
    String s;
    for (auto n : scope) {
        if (!s.empty())
            s += " > ";
        s += n;
    }
    if (field)
        s += std::format( ".{}", StringView( field->name.data(), field->name.size() ) );
    if (elem >= 0)
        s += std::format( "[{}]", elem );
    return s.empty() ? "<root>" : s;
}

} // namespace nc::serial
