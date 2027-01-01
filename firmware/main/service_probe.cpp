#include "service_probe.hpp"
#include "dash14_http.hpp"
#include "../wifi/service_probe.hpp"

namespace remote14::wifi {
Status probe_service(std::string_view paired_origin)
{
    const std::string_view origin = paired_origin.empty() ? REMOTE14_DASH14_ORIGIN : paired_origin;
    if (origin.empty()) return Status::Connected;
    const auto url = std::string(origin) + "/api/v1/control/game";
    const auto response = dash14::request_https(url.c_str());
    if (response.clock_error) return Status::ServiceClock;
    if (response.certificate_error) return Status::ServiceCertificate;
    switch (classify_probe(response.status, response.json, response.payload())) {
    case Outcome::Healthy: return Status::ServiceReady;
    case Outcome::Unauthorized: return Status::ServiceDenied;
    default: return Status::ServiceUnavailable;
    }
}
}
