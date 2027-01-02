#pragma once
#include "profiles.hpp"
#include "../dash14/pairing.hpp"
#include "../dash14/match.hpp"
#include "nvs_flash.h"

namespace remote14::wifi {
// Owned by one storage worker. The caller supplies the platform's NVS keys.
class NvsStore final : public Store, public dash14::PairStore {
public:
    bool open(nvs_sec_cfg_t &keys);
    bool read(Slot, std::optional<Profile> &) override;
    bool write(Slot, const Profile &, std::string_view) override;
    bool erase(Slot) override;
    bool read_key(Slot, std::string &) override;
    bool save(std::string_view origin, std::string_view name, std::string_view token) override;
    bool paired_settings(dash14::PairSettings &, dash14::Credential *token = nullptr);
    bool clear_pairing();
    bool load_match(dash14::MatchRequest &);
    bool save_match(const dash14::MatchRequest &);
    bool clear_match();
    bool seeded(bool &done);
    bool mark_seeded();

private:
    bool fetch(Slot, std::optional<Profile> &, std::string *);
    nvs_handle_t handle_ = 0;
};
}
