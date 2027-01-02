#pragma once

#include <cstddef>
#include <string_view>

namespace remote14::dash14 {
struct HttpResult {
    std::size_t size = 0;
    int status = 0;
    bool overflow = false, json = false, clock_error = false, certificate_error = false;
};

struct HttpResponse : HttpResult {
    char body[160]{};
    ~HttpResponse();

    std::string_view payload() const {
        return !overflow && json ? std::string_view(body, size) : std::string_view{};
    }
};

HttpResult request_https_into(const char *url, const char *json, const char *authorization,
                              char *buffer, std::size_t capacity);

// Run on the network worker after IPv4 is available.
HttpResponse request_https(const char *url, const char *json = nullptr,
                           const char *authorization = nullptr);
}
