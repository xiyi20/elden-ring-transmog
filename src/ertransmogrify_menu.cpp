#include "ertransmogrify_menu.hpp"
#include "ertransmogrify_shop.hpp"

#include <spdlog/spdlog.h>
#include <elden-x/chr/world_chr_man.hpp>
#include <elden-x/task.hpp>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef WIN32_LEAN_AND_MEAN

#include <array>
#include <chrono>
#include <cstddef>
#include <cstring>

using namespace ertransmogrify;

// ChrIns::field_ins_handle sits right after the vftable pointer. Layout matches the CS::ChrIns
// class from the game (and the fromsoftware-rs bindings).
static constexpr ptrdiff_t chr_ins_field_ins_handle_offset = 0x8;

namespace {
struct field_ins_handle_st {
    int block_id;
    unsigned int selector;
};

// CS::World::Talk::NpcMenuState. The game's OpenRegularShop() handler stores the opened menu type
// at +0x10 and finds its talk instance via the owner pointer at +0x18.
struct npc_menu_state_st {
    void *finalize_callback_job;
    unsigned long long input_data_count;
    int current_open_menu;
    int padding;
    void *owner;
};
static_assert(0x10 == offsetof(npc_menu_state_st, current_open_menu));
static_assert(0x18 == offsetof(npc_menu_state_st, owner));

// CS::World::Talk::CSNpcTalkIns, with its CSTalkIns base. Field values are the defaults used by
// the game when it constructs one for a talk session.
struct cs_talk_ins_st {
    int talk_id;
    int unk4;
    int unk8;
    int unkc;
    int unk10;
    unsigned char unk14;
    int talk_interrupt_reason;
    int talk_param_id;
    int unk20;
    float unk24;
    int unk28;
    bool unk2c;
    bool unk2d;
    bool unk2e;
    bool unk2f;
    bool unk30;
    int unk34;
    bool unk38;
    bool unk39;
    bool unk3a;
    bool unk3b;
    field_ins_handle_st field_ins_handle;
    unsigned long long unk48;
    float unk50;
    int unk54;
    float unk58;
    int event_flag_id;
    unsigned char unk60;
    int unk64;
    unsigned char unk68;
    int unk6c;
};
static_assert(0x3c == offsetof(cs_talk_ins_st, field_ins_handle));
static_assert(0x70 == sizeof(cs_talk_ins_st));

struct cs_npc_talk_ins_st {
    cs_talk_ins_st base;
    unsigned long long unk70;
    int unk78;
    float unk7c;
    int unk80;
    float unk84;
    unsigned long long unk88;
    unsigned long long unk90;
    npc_menu_state_st *menu_state;
    unsigned long long unka0;
    unsigned long long talk_dynamic_chr_ctrl;
    short unkb0;
    int unkb4;
    int unkb8;
    float unkbc;
};
static_assert(0x98 == offsetof(cs_npc_talk_ins_st, menu_state));
static_assert(0xc0 == sizeof(cs_npc_talk_ins_st));

// A fake talk session bound to the local player, so the game's talk command handlers have valid
// context to open menus with while the player isn't actually talking to anyone.
npc_menu_state_st menu_state;
cs_npc_talk_ins_st npc_talk_ins;

/**
 * Update the fake talk session to point at the main player's character instance
 */
static void refresh_talk_ins() {
    auto world_chr_man = er::CS::WorldChrMan::instance();
    if (!world_chr_man || !world_chr_man->main_player) {
        return;
    }

    std::memcpy(&npc_talk_ins.base.field_ins_handle,
                reinterpret_cast<unsigned char *>(world_chr_man->main_player) +
                    chr_ins_field_ins_handle_offset,
                sizeof(field_ins_handle_st));
}

/**
 * Watch for the transmog hotkeys on the game thread and open the matching shop menu when pressed
 */
class transmog_menu_task : public er::CS::CSEzTask {
    struct hotkey {
        int vk;
        long long shop_menu_id;
        const char *name;
    };

    static constexpr hotkey hotkeys[] = {
        {VK_F2, shop::transmog_head_shop_menu_id, "head"},
        {VK_F3, shop::transmog_chest_shop_menu_id, "chest"},
        {VK_F4, shop::transmog_arms_shop_menu_id, "arms"},
        {VK_F5, shop::transmog_legs_shop_menu_id, "legs"},
        {VK_F6, shop::transmog_all_shop_menu_id, "all"},
    };

    virtual void execute(er::FD4::task_data *data,
                         er::FD4::task_group group,
                         er::FD4::task_runner runner) override {
        refresh_talk_ins();

        static std::array<bool, std::size(hotkeys)> prev_down = {};
        static auto last_open_time = std::chrono::steady_clock::time_point{};

        auto now = std::chrono::steady_clock::now();

        for (size_t i = 0; i < std::size(hotkeys); i++) {
            bool is_down = GetAsyncKeyState(hotkeys[i].vk) & 0x8000;
            bool pressed = is_down && !prev_down[i];
            prev_down[i] = is_down;

            if (!pressed) {
                continue;
            }

            // The game only resets current_open_menu for real talk sessions, so clear it after
            // opening to keep the hotkey usable. A short cooldown avoids re-opening the shop
            // while it's already up.
            if (now - last_open_time < std::chrono::seconds(1)) {
                continue;
            }

            SPDLOG_INFO("Hotkey {} pressed, opening {} transmog shop", hotkeys[i].vk,
                        hotkeys[i].name);
            shop::open_transmog_shop_menu(&menu_state, hotkeys[i].shop_menu_id);
            menu_state.current_open_menu = 0;
            last_open_time = now;
        }
    }
};
} // namespace

void menu::initialize() {
    npc_talk_ins = {};
    npc_talk_ins.base.talk_id = 1000;
    npc_talk_ins.base.unk4 = -1;
    npc_talk_ins.base.unk8 = -1;
    npc_talk_ins.base.unkc = -1;
    npc_talk_ins.base.talk_interrupt_reason = -1;
    npc_talk_ins.base.talk_param_id = -1;
    npc_talk_ins.base.unk20 = -1;
    npc_talk_ins.base.unk24 = -1.f;
    npc_talk_ins.base.unk28 = -1;
    npc_talk_ins.base.unk34 = -1;
    npc_talk_ins.base.unk38 = true;
    npc_talk_ins.base.unk50 = -1.f;
    npc_talk_ins.base.event_flag_id = -1;
    npc_talk_ins.unk7c = -1.f;
    npc_talk_ins.unk84 = -1.f;
    npc_talk_ins.unkbc = 5.f;
    npc_talk_ins.menu_state = &menu_state;

    menu_state = {};
    menu_state.owner = &npc_talk_ins;

    static auto task = transmog_menu_task{};
    er::CS::CSTask::instance()->register_task(
        er::FD4::task_group::TaskLineIdx_InGame_InGameStayStep, task);
}
