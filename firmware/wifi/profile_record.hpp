#pragma once

#include "profiles.hpp"

namespace remote14::wifi {
// Open records have a zero-length key. Old v1 writers zeroed its unused
// bytes, so their automatic flag alone cannot authorize unattended joins.
// A legacy reader ignores the marker and a legacy rewrite clears it.
inline constexpr char open_auto_approval = 'A';

constexpr bool stored_automatic(Security security, unsigned flags, char first_key_byte)
{
    return (flags & 2) && (security != Security::Open || first_key_byte == open_auto_approval);
}
}
