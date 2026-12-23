// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: variant_parser.cpp

#include <backends/nflibs/sjson_document.h>

#include <ncore/types/variant_parser.h>

namespace nc {

bool parse_var( StringView p_text, Var& p_out, ParseDiagnostics* p_diag )
{
    ParseDiagnostics local;
    ParseDiagnostics& diagnostics = p_diag ? *p_diag : local;
    return backends::nflibs::parse_sjson( p_text, p_out, diagnostics );
}

String write_var( const Var& p_value, const WriteOptions& p_options )
{
    return backends::nflibs::write_sjson( p_value, p_options );
}

} // namespace nc
