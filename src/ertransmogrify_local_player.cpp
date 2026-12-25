#include "ertransmogrify_local_player.hpp"
#include "ertransmogrify_config.hpp"
#include "ertransmogrify_shop.hpp"
#include "utils/players.hpp"

#include <spdlog/spdlog.h>

#include <elden-x/params.hpp>

#include <fstream>
#include <utility>

using namespace std;

static constexpr int transmog_sfx_id = 8020;

/**
 * Get the player's displayed armor before transmog is applied
 */
static pair<ertransmogrify::vfx::player_state_st, bool> get_default_player_state(
    er::CS::PlayerIns *player) {
    bool ignore_arms_transmog = false;

    auto &gear_param_ids = player->game_data->equip_game_data.chr_asm.gear_param_ids;

    // If the player isn't using transmog, default to their actual armor.
    auto state = ertransmogrify::vfx::player_state_st{
        .head_protector_id = gear_param_ids.head_protector_id,
        .chest_protector_id = gear_param_ids.chest_protector_id,
        .arms_protector_id = gear_param_ids.arms_protector_id,
        .legs_protector_id = gear_param_ids.legs_protector_id};

    // If any other transform effects are present other than transmog (e.g. the DLC transformation
    // items), override the armor.
    for (auto entry = player->special_effects->head; entry; entry = entry->next) {
        if (entry->param_id >= ertransmogrify::vfx::transmog_vfx_speffect_start_id &&
            entry->param_id < ertransmogrify::vfx::transmog_vfx_speffect_end_id) {
            continue;
        }

        if (entry->param->vfxId != -1) {
            auto &vfx = er::param::SpEffectVfxParam[entry->param->vfxId].first;
            if (vfx.transformProtectorId != -1) {
                if (vfx.isFullBodyTransformProtectorId) {
                    state.chest_protector_id =
                        vfx.transformProtectorId + ertransmogrify::vfx::chest_protector_offset;
                    state.arms_protector_id =
                        vfx.transformProtectorId + ertransmogrify::vfx::arms_protector_offset;
                    state.legs_protector_id =
                        vfx.transformProtectorId + ertransmogrify::vfx::legs_protector_offset;
                } else if (vfx.isArmsTransformProtectorId) {
                    state.arms_protector_id =
                        vfx.transformProtectorId + ertransmogrify::vfx::arms_protector_offset;

                    // Super special case: arm transforms are used for the singular purpose of
                    // hiding armor while beast claws or DLC fists are equipped, and should take
                    // priority over transmog selections.
                    ignore_arms_transmog = true;
                } else {
                    state.head_protector_id =
                        vfx.transformProtectorId + ertransmogrify::vfx::head_protector_offset;
                }
            }
        }
    }

    return {state, ignore_arms_transmog};
}

ertransmogrify::vfx::player_state_st ertransmogrify::local_player::get_local_player_state(
    er::CS::PlayerIns *player) {
    if (!player) {
        return ertransmogrify::vfx::player_state_st{};
    }

    auto [state, ignore_arms_transmog] = get_default_player_state(player);

    // When the local player is given this speffect, remove any transmogs
    if (players::has_speffect(player, ertransmogrify::vfx::undo_transmog_speffect_id)) {
        players::clear_speffect(player, ertransmogrify::vfx::undo_transmog_speffect_id);
        ertransmogrify::shop::remove_transmog_goods();

        // Play a cool effect when a player dispels transmog
        players::spawn_one_shot_sfx_on_chr(player, 905, transmog_sfx_id, nullptr);
    }
    // Otherwise, check which dummy transmog items they have in their inventory
    else {
        for (auto [protector_id, protector] : er::param::EquipParamProtector) {
            int transmog_item_id =
                ertransmogrify::shop::item_type_goods_begin +
                ertransmogrify::shop::get_transmog_goods_id_for_protector(protector_id);

            if (players::has_item_in_inventory(player, transmog_item_id)) {
                switch (protector.protectorCategory) {
                    case shop::protector_category_head:
                        state.head_protector_id = protector_id;
                        break;
                    case shop::protector_category_chest:
                        state.chest_protector_id = protector_id;
                        break;
                    case shop::protector_category_arms:
                        if (!ignore_arms_transmog) {
                            state.arms_protector_id = protector_id;
                        }
                        break;
                    case shop::protector_category_legs:
                        state.legs_protector_id = protector_id;
                        break;
                }
            }
        }
    }

    return state;
}

/**
 * Get only the armor pieces the player chose via the transmog shops (from the fake goods in their
 * inventory), with -1 for slots that have no transmog applied
 */
static ertransmogrify::vfx::player_state_st get_chosen_transmog_state(
    er::CS::PlayerIns *player) {
    ertransmogrify::vfx::player_state_st state;

    for (auto [protector_id, protector] : er::param::EquipParamProtector) {
        int transmog_item_id =
            ertransmogrify::shop::item_type_goods_begin +
            ertransmogrify::shop::get_transmog_goods_id_for_protector(protector_id);

        if (players::has_item_in_inventory(player, transmog_item_id)) {
            switch (protector.protectorCategory) {
                case ertransmogrify::shop::protector_category_head:
                    state.head_protector_id = protector_id;
                    break;
                case ertransmogrify::shop::protector_category_chest:
                    state.chest_protector_id = protector_id;
                    break;
                case ertransmogrify::shop::protector_category_arms:
                    state.arms_protector_id = protector_id;
                    break;
                case ertransmogrify::shop::protector_category_legs:
                    state.legs_protector_id = protector_id;
                    break;
            }
        }
    }

    return state;
}

static ertransmogrify::vfx::player_state_st read_state_file() {
    ertransmogrify::vfx::player_state_st state;

    std::ifstream file(ertransmogrify::config::state_path);
    std::string line;
    while (std::getline(file, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        auto key = line.substr(0, eq);
        int value = -1;
        try {
            value = std::stoi(line.substr(eq + 1));
        } catch (...) {
            continue;
        }

        if (key == "head")
            state.head_protector_id = value;
        else if (key == "chest")
            state.chest_protector_id = value;
        else if (key == "arms")
            state.arms_protector_id = value;
        else if (key == "legs")
            state.legs_protector_id = value;
    }

    return state;
}

static void write_state_file(const ertransmogrify::vfx::player_state_st &state) {
    std::ofstream file(ertransmogrify::config::state_path, std::ios::trunc);
    file << "head=" << state.head_protector_id << "\n"
         << "chest=" << state.chest_protector_id << "\n"
         << "arms=" << state.arms_protector_id << "\n"
         << "legs=" << state.legs_protector_id << "\n";
}

void ertransmogrify::local_player::persist_transmog_state(er::CS::PlayerIns *player) {
    static bool in_session = false;
    static ertransmogrify::vfx::player_state_st last_chosen;

    if (!player) {
        in_session = false;
        return;
    }

    auto chosen = get_chosen_transmog_state(player);

    if (!in_session) {
        // Just loaded into a save. The game may have dropped the fake shop goods from the
        // inventory on load, so restore them from the state file.
        in_session = true;
        auto saved = read_state_file();

        auto restore = [&](long long protector_id) {
            if (protector_id > 0) {
                ertransmogrify::shop::add_transmog_good(protector_id);
            }
        };
        if (chosen.head_protector_id == -1)
            restore(saved.head_protector_id);
        if (chosen.chest_protector_id == -1)
            restore(saved.chest_protector_id);
        if (chosen.arms_protector_id == -1)
            restore(saved.arms_protector_id);
        if (chosen.legs_protector_id == -1)
            restore(saved.legs_protector_id);

        last_chosen = get_chosen_transmog_state(player);
        if (!(last_chosen == saved)) {
            write_state_file(last_chosen);
        }
        return;
    }

    if (!(chosen == last_chosen)) {
        last_chosen = chosen;
        write_state_file(chosen);
        SPDLOG_INFO("Saved transmog state to {}",
                     ertransmogrify::config::state_path.string());
    }
}
