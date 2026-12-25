#pragma once

#include <filesystem>

namespace ertransmogrify {
namespace config {
/**
 * Load user preferences from an .ini file
 */
void load(const std::filesystem::path &ini_path);

/**
 * File next to the .ini used to persist the player's transmog choices across game restarts
 */
extern std::filesystem::path state_path;

/**
 * Don't require owning an armor piece to unlock it for transmogrification
 */
extern bool include_unobtained_armor;

/**
 * Include cut content armor as transmogrification options (e.g. Brave's Battlewear)
 */
extern bool include_cut_armor;

/**
 * Delay (in milliseconds) before enabling the mod. This can help workaround a Seamless Co-op
 * compatibility issue where Seamless overrides some hooks if it initializes after this mod.
 */
extern unsigned int initialize_delay;

/**
 * Disables networking, for PVP reasons.
 */
extern bool client_side_only;

/**
 * Enables debug console
 */
extern bool debug;
};
};
