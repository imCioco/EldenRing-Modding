#pragma once

#include <cstdint>

namespace cte {

// ============================================================
//  VERSION-SPECIFIC OFFSETS / SIGNATURES -- VERIFY before trusting!
//  Trimmed copy of PersistentBuffs/src/offsets.hpp: we only need to reach the
//  local player, walk its active SpEffect list, and call the game's
//  "apply SpEffect" function. All values are seeded from libER's symbol table +
//  The Grand Archives CT; they WILL drift across game patches. Confirm in-game
//  via the enumeration log (debug_console = 1) before trusting them.
// ============================================================

// The global pointers are found by signature (rip-relative at +3, length 7), so no
// game build is hardcoded; each is unique in every build from 1.16 through 1.17.2.
// The WorldChrMan one ends in `cmp [rax+1E508h],rbx`, so a match also proves kPlayerInsOffset.
constexpr const char* kWorldChrManAob =
    "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 18 BD 01 00 00 00 89 6C 24 30 48 39 98 08 E5 01 00";
constexpr const char* kSoloParamRepositoryAob =
    "48 8B 0D ?? ?? ?? ?? 48 85 C9 0F 84 ?? ?? ?? ?? 45 33 C0 BA 8E 00 00 00";
extern uintptr_t g_worldchrman_variable;
extern uintptr_t g_solo_param_repository_variable;
// WorldChrMan + this -> local PlayerIns (ChrIns*). Confirmed (TGA CT getPlayerIns).
constexpr uintptr_t kPlayerInsOffset   = 0x1E508;

// ChrIns + this -> SpecialEffect manager (the SpEffect list owner).
constexpr uintptr_t kSpEffectManagerOffset = 0x178;
// ChrIns + this -> module container; container +0x0 -> CSChrDataModule (HP
// 0x138 / max 0x13C, FP 0x148 / max 0x14C), +0x20 -> CSChrResistModule (7
// current resistances at 0x10, their maxima at 0x2C). Sources: vswarte/
// fromsoftware-rs, vawser/Smithbox, samjviana/souls_vision.
constexpr uintptr_t kModulesOffset      = 0x190;
constexpr uintptr_t kDataModuleOffset   = 0x0;
constexpr uintptr_t kResistModuleOffset = 0x20;
constexpr uintptr_t kHpOffset = 0x138, kMaxHpOffset = 0x13C;
constexpr uintptr_t kFpOffset = 0x148, kMaxFpOffset = 0x14C;
constexpr uintptr_t kResistOffset = 0x10, kMaxResistOffset = 0x2C;

// SpEffect manager + this -> first list slot (pointer). NOTE: the active-effect
// list lives one indirection BELOW the manager -- the manager holds a pointer to
// the head slot, it is not the head itself. (Confirmed: TGA CT SpEffect.eraseAll.)
constexpr uintptr_t kSpEffectFirstSlotOffset = 0x8;
// Within a SpEffect list slot:
constexpr uintptr_t kSpEffectIdOffset   = 0x8;   // int  effect id
constexpr uintptr_t kSpEffectNextOffset = 0x30;  // ptr  next slot

// "Apply SpEffect" function: void ApplySpEffect(ChrIns* chr, int id, char unk).
// Resolved by AOB scan; the scanned instruction sits INSIDE the function, so the
// real entry point is `match - kApplySpEffectFuncBackset`. Called with unk=1
// (== "self"), matching TGA CT's SpEffect.addForSelf.
using ApplySpEffect_t = void(*)(void* chr_ins, int sp_effect_id, char unk);
extern ApplySpEffect_t g_apply;
// Source: The Grand Archives CT, Global Functions/SpEffect_code.cea (add_call).
constexpr const char* kApplySpEffectAob =
    "0f 28 0d ?? ?? ?? ?? ?? 8d ?? ?? 0f 29 ?? ?? ?? 0f b6 d8";
constexpr uintptr_t kApplySpEffectFuncBackset = 0x1D;

// "Remove SpEffect" function: void RemoveSpEffect(SpecialEffect* mgr, int id).
// NOTE: unlike apply, this takes the SpEffect MANAGER (chr + kSpEffectManagerOffset),
// NOT the ChrIns. The AOB lands on the function prologue (sub rsp,28), so there is
// NO backset. Called RCX=manager, RDX=id, matching TGA CT's SpEffect.remove
// (executeCodeEx(..., remove_call, SpecialEffect, id)).
using RemoveSpEffect_t = void(*)(void* special_effect_mgr, int sp_effect_id);
extern RemoveSpEffect_t g_remove;
// Source: The Grand Archives CT, Global Functions/SpEffect_code.cea (remove_call).
constexpr const char* kRemoveSpEffectAob =
    "48 83 EC 28 8B C2 48 8B 51 08 48 85 D2 ?? ?? 90";

// ---- inventory possession (for Progression Mode) -----------------------
// GameDataMan singleton, resolved by AOB (the `mov rax,[rip+gdm]` lands at the
// match; the global pointer var = rip-relative @ off 3, len 7). Then walk the
// player's normal-item inventory and keep the accessory (== talisman) entries.
//   GameDataMan      + 0x08  -> PlayerGameData
//   PlayerGameData   + 0x5D0 -> EquipInventoryData (the item bag)
//   EquipInventoryData+ 0x0C -> NormalInventory (inline InventoryItemList, 16 bytes)
//       list + 0x00 = capacity (u32), + 0x04 = entry-array ptr, + 0x0C = live count (u32)
//   entry stride 0x18; entry + 0x04 = ItemID (i32) = (category << 28) | paramId
// Accessory category == 0x20000000; paramId (low 28 bits) == EquipParamAccessory row id.
// Source: Nordgaren/Erd-Tools (Offsets.cs, EquipInventoryData/InventoryItemList/
// InventoryEntry/Item.cs); GameDataman+0x08 cross-checked against PersistentBuffs.
// SEED + VERIFY in-game (debug_console = 1) before trusting -- offsets drift across patches.
constexpr const char* kGameDataManAob =
    "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 05 48 8B 40 58 C3 C3";
constexpr uintptr_t kPlayerGameDataOffset     = 0x08;
constexpr uintptr_t kEquipInventoryDataOffset = 0x5D0;

// PlayerGameData + this -> the character's display name (UTF-16, <=16 chars).
// Used to key per-character presets (session_store). ⚠ UNVERIFIED (from the
// TGA CT community RE, same value PersistentBuffs uses): verify in-game via the
// `characters: key='<Name>_xxxx'` log line. A wrong offset yields garbage/empty
// -> get_character_name() returns "" -> the mod falls back to the global .ini
// (no per-character section is written), so a bad value degrades safely.
constexpr uintptr_t kCharNameOffset = 0x9C;
constexpr uintptr_t kNormalInventoryOffset    = 0x0C;
constexpr uintptr_t kInvListCapOffset     = 0x00; // within InventoryItemList
constexpr uintptr_t kInvListPointerOffset = 0x04;
constexpr uintptr_t kInvListEntriesOffset = 0x0C;
constexpr uintptr_t kInvEntryStride       = 0x18;
constexpr uintptr_t kInvEntryItemIdOffset = 0x04;
constexpr uint32_t  kItemCategoryMask  = 0xF0000000u;
constexpr uint32_t  kItemParamIdMask   = 0x0FFFFFFFu;
constexpr uint32_t  kCategoryAccessory = 0x20000000u;
constexpr int       kInvMaxEntriesGuard = 4096; // sanity cap on the slot walk
// Address of the GameDataMan global pointer (resolved at startup; 0 == unresolved,
// Progression Mode then safely no-ops). Defined in offsets.cpp.
extern uintptr_t g_gamedataman_var;

} // namespace cte
