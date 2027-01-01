#pragma once

#include "../wifi/scan.hpp"

namespace remote14::wifi {
Status probe_service(std::string_view paired_origin);
}
