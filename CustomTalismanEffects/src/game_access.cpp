#include "game_access.hpp"
#include "offsets.hpp"

#include <cstring>

#include <coresystem/cs_param.hpp>

namespace cte {

mem::Module g_mod;

namespace {

from::param::param_file* param_file_at(int table_index, const char* param_type) {
    __try {
        auto* repository =
            *reinterpret_cast<from::CS::SoloParamRepository**>(g_solo_param_repository_variable);
        if (!repository) return nullptr;
        auto file = repository->get_param_file(from::param::param_index(table_index));
        if (!file || std::strcmp(file.reference()->get_param_type(), param_type) != 0) return nullptr;
        return file.reference();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

} // namespace

from::param::param_file* find_param_file(from::param::param_index compiled_index,
                                         const char* param_type) {
    if (!g_solo_param_repository_variable) return nullptr;
    if (auto* file = param_file_at(static_cast<int>(compiled_index), param_type)) return file;
    for (int table_index = 0; table_index < static_cast<int>(from::param::param_count); ++table_index)
        if (auto* file = param_file_at(table_index, param_type)) return file;
    return nullptr;
}

uintptr_t get_player_ins() {
    const uintptr_t wcm = mem::deref(g_worldchrman_variable);
    if (!wcm) return 0;
    return mem::deref(wcm + kPlayerInsOffset);
}

void enumerate_speffects(uintptr_t player, std::vector<int>& out) {
    out.clear();
    if (!player) return;
    const uintptr_t manager = mem::deref(player + kSpEffectManagerOffset);
    if (!manager) return;
    uintptr_t slot = mem::deref(manager + kSpEffectFirstSlotOffset);
    int guard = 0;
    while (slot && guard++ < 512) {
        int id = -1;
        if (mem::safe_read(slot + kSpEffectIdOffset, id) && id > 0)
            out.push_back(id);
        slot = mem::deref(slot + kSpEffectNextOffset);
    }
}

bool get_stat_addrs(uintptr_t player, StatAddrs (&out)[kStatCount]) {
    const uintptr_t modules = mem::deref(player + kModulesOffset);
    if (!modules) return false;
    const uintptr_t data = mem::deref(modules + kDataModuleOffset);
    const uintptr_t resist = mem::deref(modules + kResistModuleOffset);
    if (!data || !resist) return false;
    out[0] = {data + kHpOffset, data + kMaxHpOffset};
    out[1] = {data + kFpOffset, data + kMaxFpOffset};
    for (int i = 0; i < 7; ++i)
        out[2 + i] = {resist + kResistOffset + i * 4, resist + kMaxResistOffset + i * 4};
    return true;
}

uintptr_t get_player_game_data() {
    if (!g_gamedataman_var) return 0;
    const uintptr_t gdm = mem::deref(g_gamedataman_var);
    if (!gdm) return 0;
    return mem::deref(gdm + kPlayerGameDataOffset);
}

std::wstring get_character_name() {
    const uintptr_t pgd = get_player_game_data();
    if (!pgd) return std::wstring();
    struct NameRaw { wchar_t c[17]; };
    NameRaw raw{};
    if (!mem::safe_read(pgd + kCharNameOffset, raw)) return std::wstring();
    std::wstring name;
    for (int i = 0; i < 16; ++i) {
        const wchar_t ch = raw.c[i];
        if (ch == L'\0') break;
        if (ch < 0x20) return std::wstring(); // control char => wrong offset / garbage
        name.push_back(ch);
    }
    return name;
}

bool enumerate_inventory_accessories(std::vector<int>& out) {
    out.clear();
    const uintptr_t pgd = get_player_game_data();
    if (!pgd) return false;
    const uintptr_t bag = mem::deref(pgd + kEquipInventoryDataOffset);
    if (!bag) return false;

    // NormalInventory is an inline InventoryItemList, not a pointer.
    const uintptr_t list = bag + kNormalInventoryOffset;
    uint32_t cap = 0, entries = 0;
    if (!mem::safe_read(list + kInvListCapOffset, cap)) return false;
    if (!mem::safe_read(list + kInvListEntriesOffset, entries)) return false;
    const uintptr_t arr = mem::deref(list + kInvListPointerOffset);
    if (!arr || cap == 0 || cap > static_cast<uint32_t>(kInvMaxEntriesGuard))
        return false;
    if (entries > cap) entries = cap;

    // The array is sparse: walk slots, skip empties, stop once every live entry
    // has been seen (or the guard trips).
    uint32_t seen = 0;
    for (uint32_t i = 0; i < cap && seen < entries; ++i) {
        int32_t raw = 0;
        if (!mem::safe_read(arr + i * kInvEntryStride + kInvEntryItemIdOffset, raw))
            continue;
        if (raw == 0 || raw == -1) continue; // empty slot -- not a live entry
        ++seen;
        const uint32_t u = static_cast<uint32_t>(raw);
        if ((u & kItemCategoryMask) != kCategoryAccessory) continue;
        out.push_back(static_cast<int>(u & kItemParamIdMask));
    }
    return true;
}

} // namespace cte
