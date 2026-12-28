#pragma once
#include "profiles.hpp"
#include "nvs_flash.h"

namespace remote14::wifi {
// Owned by one storage worker. The caller supplies the platform's NVS keys.
class NvsStore final : public Store {
public:
    bool open(nvs_sec_cfg_t &keys);
    bool read(Slot, std::optional<Profile> &) override;
    bool write(Slot, const Profile &, std::string_view) override;
    bool erase(Slot) override;
    bool read_key(Slot, std::string &) override;
    bool seeded(bool &done);
    bool mark_seeded();

private:
    bool fetch(Slot, std::optional<Profile> &, std::string *);
    nvs_handle_t handle_ = 0;
};
}
