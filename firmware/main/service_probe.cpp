#include "service_probe.hpp"
#include "dash14_http.hpp"
#include "../wifi/service_probe.hpp"

namespace remote14::wifi {
Status probe_service()
{
    if (!REMOTE14_DASH14_ORIGIN[0]) return Status::Connected;
    const auto response = dash14::request_https(REMOTE14_DASH14_ORIGIN "/api/v1/control/game");
    if (response.clock_error) return Status::ServiceClock;
    if (response.certificate_error) return Status::ServiceCertificate;
    switch (classify_probe(response.status, response.json, response.payload())) {
    case Outcome::Healthy: return Status::ServiceReady;
    case Outcome::Unauthorized: return Status::ServiceDenied;
    default: return Status::ServiceUnavailable;
    }
}
}
