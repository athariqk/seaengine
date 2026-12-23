// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.

#pragma once

#include <string>
#include <vector>

#include "ast_visitor.h" // for ReflectionResult

// Generates the content of a single reflection header for one source file.
// Constructs TypeInfo as a static in this TU and register_type() at CRT.
// Intended to be #included from exactly one translation unit (the generated impl).
std::string generate_reflection_header(
    const ReflectionResult& result, const std::string& source_path, const std::string& guard_macro
);

// Generates the content of the single implementation .cpp that #includes every
// generated reflection header.
std::string generate_reflection_impl( const std::vector<std::string>& relative_header_paths );
