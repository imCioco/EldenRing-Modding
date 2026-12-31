#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include <param/param_defines.hpp>
#include <param/param_file.hpp>
#include <param/param_iterator.hpp>

#include "scan.hpp"

namespace cte {

// ---- game access -------------------------------------------------------
extern mem::Module g_mod;

// The live param table whose file carries `param_type`, libER's index tried first.
// Every read is guarded, so this is null (never a crash) until the game publishes it.
from::param::param_file* find_param_file(from::param::param_index compiled_index,
                                         const char* param_type);

template <typename Row>
struct ParamRows {
    from::param::param_file* file;
    from::param::param_iterator<Row> begin() const {
        return file ? from::param::param_iterator<Row>(*file, 0) : from::param::param_iterator<Row>{};
    }
    from::param::param_iterator<Row> end() const {
        return file ? from::param::param_iterator<Row>(*file, file->row_count)
                    : from::param::param_iterator<Row>{};
    }
};

template <typename Row>
Row* find_param_row(from::param::param_file* file, int row_id) {
    const ParamRows<Row> rows{file};
    const auto found = std::lower_bound(rows.begin(), rows.end(), row_id,
        [](const auto& entry, int wanted) { return entry.first < wanted; });
    return found != rows.end() && (*found).first == row_id ? &(*found).second : nullptr;
}

// Resolve the local player ChrIns via WorldChrMan. Returns 0 if not in-game.
uintptr_t get_player_ins();

// Walk the player's active SpEffect linked list, collecting effect ids.
//   player + 0x178      -> SpEffect manager
//   manager + 0x8       -> first slot (the list head is one indirection below)
//   slot + 0x8 (int)    -> effect id
//   slot + 0x30 (ptr)   -> next slot
void enumerate_speffects(uintptr_t player, std::vector<int>& out);

// HP, FP and the 7 ailment resistances as current/max int addresses.
constexpr int kStatCount = 9;
constexpr const char* kStatNames[kStatCount] = {
    "HP", "FP", "poison", "rot", "bleed", "blight", "frost", "sleep", "madness"};
struct StatAddrs { uintptr_t cur, max; };
bool get_stat_addrs(uintptr_t player, StatAddrs (&out)[kStatCount]);

// Resolve PlayerGameData via the GameDataMan global. Returns 0 if unavailable
// (GameDataMan AOB unresolved, or not yet in a game).
uintptr_t get_player_game_data();

// Read the loaded character's display name (PlayerGameData + kCharNameOffset,
// UTF-16, <=16 chars). Empty string when unavailable: GameDataMan unresolved,
// no character loaded (main menu), or the read tripped a control char (wrong
// offset for this build). Used to key per-character presets. ⚠ the offset is
// UNVERIFIED -- see offsets.hpp / the `characters: key=` log line.
std::wstring get_character_name();

// Collect the EquipParamAccessory ids of the talismans the player currently
// POSSESSES (walking the normal-item inventory; equipped talismans still count).
// Returns false on any bad read so the caller can keep its previous set rather
// than wrongly clearing it; on success `out` is the possessed accessory-id list.
bool enumerate_inventory_accessories(std::vector<int>& out);

} // namespace cte
