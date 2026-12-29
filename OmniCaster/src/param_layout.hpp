#pragma once

#include <cstddef>

#include <param/param_defines.hpp>
#include <param/paramdef/ATTACK_ELEMENT_CORRECT_PARAM_ST.hpp>
#include <param/paramdef/EQUIP_PARAM_WEAPON_ST.hpp>
#include <param/paramdef/MAGIC_PARAM_ST.hpp>
#include <param/paramdef/REINFORCE_PARAM_WEAPON_ST.hpp>
#include <param/paramdef/SP_EFFECT_PARAM_ST.hpp>

// The param layout OmniCaster was compiled against, verified against the
// installed regulation.bin and Paramdex XML (last checked on ELDEN RING 1.17.1;
// unchanged since 1.16). Keeping the offsets beside the code makes a stale
// generated paramdef a build failure instead of an in-game memory-corruption
// risk. Nothing here pins a game build: params.hpp confirms every table from
// the param type string the game itself stores.
namespace omni::param_layout {

using Weapon = from::paramdef::EQUIP_PARAM_WEAPON_ST;
using Aec = from::paramdef::ATTACK_ELEMENT_CORRECT_PARAM_ST;
using Reinforce = from::paramdef::REINFORCE_PARAM_WEAPON_ST;
using Magic = from::paramdef::MAGIC_PARAM_ST;
using SpEffect = from::paramdef::SP_EFFECT_PARAM_ST;

// libER's own param list, not a check on the running game -- the table a param
// index actually holds is confirmed at runtime.
static_assert(from::param::param_count == 194);
static_assert(sizeof(Weapon) == 0x298);
static_assert(sizeof(Aec) == 0x80);
static_assert(sizeof(Reinforce) == 0x80);
static_assert(sizeof(Magic) == 0xA8);
static_assert(sizeof(SpEffect) == 0x390);

static_assert(offsetof(Weapon, correctMagic) == 0x2C);
static_assert(offsetof(Weapon, correctFaith) == 0x30);
static_assert(offsetof(Weapon, attackBaseMagic) == 0xCA);
static_assert(offsetof(Weapon, reinforceTypeId) == 0xDA);
static_assert(offsetof(Weapon, correctType_Magic) == 0x17D);
static_assert(offsetof(Weapon, attackBaseDark) == 0x18C);
static_assert(offsetof(Weapon, correctType_Dark) == 0x18E);
static_assert(offsetof(Weapon, attackElementCorrectId) == 0x22C);

static_assert(offsetof(Aec, overwriteStrengthCorrectRate_byMagic) == 0x0E);
static_assert(offsetof(Aec, overwriteDexterityCorrectRate_byMagic) == 0x10);
static_assert(offsetof(Aec, overwriteMagicCorrectRate_byMagic) == 0x12);
static_assert(offsetof(Aec, overwriteFaithCorrectRate_byMagic) == 0x14);
static_assert(offsetof(Aec, overwriteLuckCorrectRate_byMagic) == 0x16);
static_assert(offsetof(Aec, overwriteStrengthCorrectRate_byDark) == 0x2C);
static_assert(offsetof(Aec, overwriteDexterityCorrectRate_byDark) == 0x2E);
static_assert(offsetof(Aec, overwriteMagicCorrectRate_byDark) == 0x30);
static_assert(offsetof(Aec, overwriteFaithCorrectRate_byDark) == 0x32);
static_assert(offsetof(Aec, overwriteLuckCorrectRate_byDark) == 0x34);
static_assert(offsetof(Aec, InfluenceStrengthCorrectRate_byMagic) == 0x40);
static_assert(offsetof(Aec, InfluenceDexterityCorrectRate_byMagic) == 0x42);
static_assert(offsetof(Aec, InfluenceMagicCorrectRate_byMagic) == 0x44);
static_assert(offsetof(Aec, InfluenceFaithCorrectRate_byMagic) == 0x46);
static_assert(offsetof(Aec, InfluenceLuckCorrectRate_byMagic) == 0x48);
static_assert(offsetof(Aec, InfluenceStrengthCorrectRate_byDark) == 0x5E);
static_assert(offsetof(Aec, InfluenceDexterityCorrectRate_byDark) == 0x60);
static_assert(offsetof(Aec, InfluenceMagicCorrectRate_byDark) == 0x62);
static_assert(offsetof(Aec, InfluenceFaithCorrectRate_byDark) == 0x64);
static_assert(offsetof(Aec, InfluenceLuckCorrectRate_byDark) == 0x66);

static_assert(offsetof(Reinforce, magicAtkRate) == 0x04);
static_assert(offsetof(Reinforce, darkAtkRate) == 0x58);

static_assert(offsetof(Magic, requirementLuck) == 0x0E);
static_assert(offsetof(Magic, mp) == 0x10);
static_assert(offsetof(Magic, requirementIntellect) == 0x22);
static_assert(offsetof(Magic, requirementFaith) == 0x23);
static_assert(offsetof(Magic, mp_charge) == 0x5C);

static_assert(offsetof(SpEffect, addMagicStatus) == 0x324);
static_assert(offsetof(SpEffect, addFaithStatus) == 0x325);

// C++ does not permit offsetof on bit-fields, so these are checked from the
// object representation at startup by resolve_game_build().
bool verify_bit_fields();

} // namespace omni::param_layout
