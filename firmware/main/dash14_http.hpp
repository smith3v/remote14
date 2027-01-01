#pragma once

#include <cstddef>
#include <string_view>

namespace remote14::dash14 {
struct HttpResponse {
    char body[160]{};
    std::size_t size = 0;
    int status = 0;
    bool overflow = false, json = false, clock_error = false, certificate_error = false;
    ~HttpResponse();

    std::string_view payload() const {
        return !overflow && json ? std::string_view(body, size) : std::string_view{};
    }
};

// Run on the network worker after IPv4 is available.
HttpResponse request_https(const char *url, const char *json = nullptr,
                           const char *authorization = nullptr);
}
