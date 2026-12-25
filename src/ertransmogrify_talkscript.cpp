#include "ertransmogrify_talkscript.hpp"
#include "ertransmogrify_vfx.hpp"
#include "utils/hook_utils.hpp"

#include <elden-x/ezstate/ezstate.hpp>
#include <elden-x/ezstate/talk_commands.hpp>
#include <elden-x/utils/modutils.hpp>

#include <spdlog/spdlog.h>

using namespace ertransmogrify;

static void (*ezstate_enter_state)(er::ezstate::state *state,
                                   er::ezstate::machine *machine,
                                   void *unk);

/**
 * Watch talk script states so the transmog VFX can be hidden while the character creation menu
 * is open. The menu itself is opened with a hotkey (see ertransmogrify_menu.cpp), so no grace
 * talk script patching is needed.
 */
static void ezstate_enter_state_detour(er::ezstate::state *state,
                                       er::ezstate::machine *machine,
                                       void *unk) {
    for (auto &event : state->entry_events) {
        if (event.command == er::talk_command::open_chara_make_menu) {
            vfx::is_in_chr_make_menu = true;
            break;
        } else if (event.command == er::talk_command::clear_talk_list_data) {
            vfx::is_in_chr_make_menu = false;
            break;
        }
    }

    ezstate_enter_state(state, machine, unk);
}

void talkscript::initialize() {
    hookutils::hook(
        "ezstate_enter_state",
        {
            .aob = "80 7e 18 00"      // cmp byte ptr [rsi + 0x18], 0x0
                   "74 15"            // jz end_label
                   "4c 8d 44 24 40"   // lea r8=>local_4c8, [rsp + 0x40]
                   "48 8b d6"         // mov rdx,rsi
                   "48 8b 4e 20"      // mov rcx,qword ptr [rsi + 0x20]
                   "e8 ?? ?? ?? ??",  // call EzState::EnterState
            .offset = 18,
            .relative_offsets = {{1, 5}},
        },
        ezstate_enter_state_detour, ezstate_enter_state, 0x208a582);
}
