#pragma once

#include "../dash14/pairing.hpp"

namespace remote14::dash14 {
DeviceAccess request_device_access(std::string_view origin, const Credential &token, bool unpair);

class HttpsPairTransport final : public PairTransport {
public:
    int begin(std::string_view origin, std::string_view name,
              PairCode &code, Credential &secret) override;
    int redeem(std::string_view origin, std::string_view code,
               std::string_view secret, Credential &token) override;
};
}
