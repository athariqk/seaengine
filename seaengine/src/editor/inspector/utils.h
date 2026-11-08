// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: utils.h

#pragma once

#include <cctype>

#include <ncore/core/collection.h>

namespace sea::editor::utils {

inline void pretty_name( nc::StringView p_raw, char* p_out, size_t p_cap )
{
    if (!p_out || p_cap == 0)
        return;

    if (p_cap == 1) {
        p_out[0] = '\0';
        return;
    }

    size_t start = 0;

    // 1. Strip namespace qualifier if present
    const size_t ns = p_raw.rfind( "::" );
    if (ns != nc::StringView::npos)
        start = ns + 2;

    // 2. Strip common member/parameter prefixes (m_, p_, s_)
    if (p_raw.size() - start > 2 && p_raw[start + 1] == '_') {
        char prefix = p_raw[start];
        if (prefix == 'm' || prefix == 'p' || prefix == 's' || prefix == '_') {
            start += 2;
        }
    } else if (p_raw.size() - start > 1 && p_raw[start] == '_') {
        start += 1;
    }

    size_t o      = 0;
    bool cap_next = true;
    char prev     = 0;

    for (size_t i = start; i < p_raw.size() && o + 1 < p_cap; ++i) {
        const char c    = p_raw[i];
        const char next = ( i + 1 < p_raw.size() ) ? p_raw[i + 1] : '\0';

        // Treat underscores and spaces as word breaks
        if (c == '_' || c == ' ') {
            if (o > 0 && p_out[o - 1] != ' ') {
                if (o + 1 < p_cap) {
                    p_out[o++] = ' ';
                }
            }
            cap_next = true;
            prev     = c;
            continue;
        }

        const bool is_curr_upper = std::isupper( static_cast<unsigned char>( c ) );
        const bool is_curr_digit = std::isdigit( static_cast<unsigned char>( c ) );
        const bool is_prev_lower = std::islower( static_cast<unsigned char>( prev ) );
        const bool is_prev_digit = std::isdigit( static_cast<unsigned char>( prev ) );
        const bool is_prev_upper = std::isupper( static_cast<unsigned char>( prev ) );

        // Determine if we need a space separator:
        // - CamelCase boundary: lowercase -> UPPER (e.g., 'm' -> 'C')
        // - Letter-to-digit boundary: letter -> DIGIT (e.g., 'm' -> '3'), UNLESS it's a digit followed by a letter
        // forming a code like '3D'
        bool need_space = false;
        if (o > 0) {
            if (is_curr_upper && is_prev_lower) {
                need_space = true;
            } else if (is_curr_digit && is_prev_lower) {
                need_space = true;
            } else if (is_curr_upper && is_prev_digit && !std::isdigit( static_cast<unsigned char>( prev ) )) {
                // e.g. "3D": '3' is digit, 'D' is upper. Do NOT split between digit and 'D' if next is lowercase (like
                // Component in 3DComponent) Actually, let's keep '3D' together if it looks like a version block (Digit
                // + Upper + Lower/End) If current is 'D' and previous was a digit, check if it's part of a label like
                // "3DComponent"
            }
        }

        // Special check to keep tokens like "3D" intact before a word like "Component"
        // If we have Digit -> Upper -> Lower (e.g. '3', 'D', 'C'), do NOT put a space between '3' and 'D'.
        if (is_curr_upper && is_prev_digit) {
            // Check if this uppercase letter is starting a new word (e.g. 3DBox -> 3D Box vs 3DComponent -> 3D
            // Component) Usually, a capital letter followed by lowercase means it's a word starting (e.g., 'D' followed
            // by 'o', 'n', etc.) If prev was a digit (e.g. '3DComp'), we DO want a space before the new word 'Comp', so
            // it becomes "3D Comp" or "3D Component". Wait, "3DComponent" -> "3D Component". This means we DO want a
            // space *before* the uppercase letter if it's followed by lowercase letters!
            if (std::islower( static_cast<unsigned char>( next ) )) {
                need_space = true;
            }
        }

        if (need_space) {
            if (o + 1 < p_cap && p_out[o - 1] != ' ') {
                p_out[o++] = ' ';
            }
            cap_next = true;
        }

        char written_char = c;
        if (cap_next && std::islower( static_cast<unsigned char>( c ) )) {
            written_char = static_cast<char>( std::toupper( static_cast<unsigned char>( c ) ) );
        } else if (!cap_next && o == 0 && std::islower( static_cast<unsigned char>( c ) )) {
            written_char = static_cast<char>( std::toupper( static_cast<unsigned char>( c ) ) );
        }

        p_out[o++] = written_char;
        cap_next   = false;
        prev       = c;
    }

    p_out[o < p_cap ? o : p_cap - 1] = '\0';
}

} // namespace sea::editor::utils
