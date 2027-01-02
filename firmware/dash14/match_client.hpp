#pragma once

#include <cstddef>
#include "match.hpp"

namespace remote14::dash14 {
struct MatchHttpResponse {
    size_t size = 0;
    int status = 0;
    bool json = false, overflow = false;
};

// One worker owns the transport and encrypted request store.
class MatchIo {
public:
    virtual ~MatchIo() = default;
    virtual bool load(MatchRequest &) = 0;
    virtual bool save(const MatchRequest &) = 0;
    virtual bool clear() = 0;
    virtual MatchStatus pairing(uint8_t (&binding)[32]) = 0;
    virtual MatchHttpResponse request(const char *path, const char *body, char *response, size_t capacity) = 0;
    virtual void random(uint8_t (&bytes)[16]) = 0;
};

void match_step(MatchResult &, MatchIo &, MatchCommand, bool storage, bool connected);
}
