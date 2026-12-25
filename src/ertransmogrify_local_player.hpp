#pragma once

#include "ertransmogrify_vfx.hpp"

#include <elden-x/chr/player.hpp>

namespace ertransmogrify {
namespace local_player {

/**
 * Get the transmog state selected by the local player
 */
ertransmogrify::vfx::player_state_st get_local_player_state(er::CS::PlayerIns *);

/**
 * Restore the local player's transmog choices from the state file after loading a save, and write
 * the file back whenever the choices change. The fake shop goods can be dropped by the game on
 * save load, so a file is used as the source of truth.
 */
void persist_transmog_state(er::CS::PlayerIns *player);

}
}
