// Read the live player's current INT / FAI for highest-stat mode.
//
// WorldChrMan + 0x1E508 is the current in-world PlayerIns; PlayerIns + 0x580
// points at that character's PlayerGameData. Status-screen attributes are
// derived from its base values plus addMagicStatus/addFaithStatus on the live
// SpecialEffect list. There is no hardcoded list of buffs or equipment.
#pragma once

#include <cstdint>

namespace omni {

// Whole-image unique on 1.16 through 1.17.1, where it sits at RVA 0x3F299E and
// resolves the WorldChrMan global at RVA 0x3D69FF8. The `cmp [rax+1E508h],rbx`
// tail is the current-player read itself, so a build that still matches this
// signature also still uses kWorldChrManMainPlayerOffset.
constexpr const char* kWorldChrManAob =
    "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 18 BD 01 00 00 00 "
    "89 6C 24 30 48 39 98 08 E5 01 00";

// Current in-world character chain, cross-checked against fromsoftware-rs and
// TGA's Current Session table.
constexpr uintptr_t kWorldChrManMainPlayerOffset = 0x1E508;
constexpr uintptr_t kPlayerInsPlayerDataOffset   = 0x580;
constexpr uintptr_t kPlayerInsSpecialEffectOffset = 0x178;

// PlayerGameData fields.
constexpr uintptr_t kBaseStatBlockOffset   = 0x3C;  // 8 u32: VIG..ARC
constexpr uintptr_t kBaseIntOffset         = 0x50;
constexpr uintptr_t kBaseFaithOffset       = 0x54;

// Active SpecialEffect linked list.
constexpr uintptr_t kSpecialEffectHeadOffset      = 0x08;
constexpr uintptr_t kSpEffectEntryParamDataOffset = 0x00;
constexpr uintptr_t kSpEffectEntryNextOffset      = 0x30;

struct CasterStats {
    int eff_int = 0, eff_fai = 0;       // status-screen values used for the choice
    int base_int = 0, base_fai = 0;     // level-up values
    int bonus_int = 0, bonus_fai = 0;   // sum from current active effects
    uintptr_t player_ins = 0;
    uintptr_t player_game_data = 0;
};

// Resolve and cross-check the global used to find the current player.
bool player_stats_init();

// Read the current in-world character and all active attribute corrections.
// Returns false in menus/loading screens or if a pointer/read is inconsistent.
bool read_caster_stats(CasterStats& out);

// Log the live base and computed current attributes for verification.
void dump_stat_block();

} // namespace omni
