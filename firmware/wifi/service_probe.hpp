#pragma once

#include "failover.hpp"
#include <string_view>

namespace remote14::wifi {
inline Outcome classify_probe(int status, bool json, std::string_view body)
{
    while (!body.empty() && (body.back() == '\n' || body.back() == '\r')) body.remove_suffix(1);
    // The unauthenticated GET /game response identifies the deployed control API.
    if (status == 401 && json && body == R"({"error":"invalid_credentials"})")
        return Outcome::Healthy;
    if (status == 401 || status == 403) return Outcome::Unauthorized;
    return Outcome::Outage;
}
}
