#include "dash14_pairing.hpp"
#include "dash14_http.hpp"

#include "cJSON.h"
#include "mbedtls/platform_util.h"
#include <cstdio>
#include <cstring>

namespace remote14::dash14 {
namespace {
struct Request {
    char body[112]{};
    ~Request() { mbedtls_platform_zeroize(body, sizeof(body)); }
};

struct JsonObject {
    cJSON *root;
    ~JsonObject()
    {
        if (root) {
            for (auto *field = root->child; field; field = field->next)
                if (field->valuestring)
                    mbedtls_platform_zeroize(field->valuestring, strlen(field->valuestring));
            cJSON_Delete(root);
        }
    }
};

template <std::size_t N>
bool read_field(cJSON *root, const char *name, std::array<char, N> &value)
{
    const auto *field = cJSON_GetObjectItemCaseSensitive(root, name);
    if (!cJSON_IsString(field) || strlen(field->valuestring) != N) return false;
    memcpy(value.data(), field->valuestring, N);
    return true;
}

JsonObject decode(const HttpResponse &response)
{
    const auto text = response.payload();
    // Dash14 sends literal ASCII hex. Reject escapes before parsing so an
    // escaped NUL cannot make a malformed field appear the right length.
    if (text.empty() || text.find('\\') != std::string_view::npos ||
        text.find('\0') != std::string_view::npos || text.size() >= sizeof(response.body))
        return {nullptr};
    return {cJSON_ParseWithLengthOpts(response.body, text.size() + 1, nullptr, true)};
}
}

int HttpsPairTransport::begin(std::string_view origin, std::string_view name,
                              PairCode &code, Credential &secret)
{
    Request request;
    snprintf(request.body, sizeof(request.body), "{\"name\":\"%.*s\",\"code_format\":\"digits\"}",
             int(name.size()), name.data());
    const auto url = std::string(origin) + "/api/v1/control/pair";
    const auto response = request_https(url.c_str(), request.body);
    if (response.status != 200) return response.status;
    const auto parsed = decode(response);
    if (!cJSON_IsObject(parsed.root) || cJSON_GetArraySize(parsed.root) != 2 ||
        !read_field(parsed.root, "code", code) || !read_field(parsed.root, "secret", secret))
        return -1;
    return 200;
}

int HttpsPairTransport::redeem(std::string_view origin, std::string_view code,
                               std::string_view secret, Credential &token)
{
    Request request;
    snprintf(request.body, sizeof(request.body), "{\"code\":\"%.*s\",\"secret\":\"%.*s\"}",
             int(code.size()), code.data(), int(secret.size()), secret.data());
    const auto url = std::string(origin) + "/api/v1/control/redeem";
    const auto response = request_https(url.c_str(), request.body);
    if (response.status != 200) return response.status;
    const auto parsed = decode(response);
    if (!cJSON_IsObject(parsed.root) || cJSON_GetArraySize(parsed.root) != 1 ||
        !read_field(parsed.root, "token", token))
        return -1;
    return 200;
}
}
