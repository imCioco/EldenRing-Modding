// Param table access that is not tied to one game build.
//
// libER reaches SoloParamRepository through an RVA compiled from
// external/libER/symbols/singletons.csv, so every patch that relocates that
// global silently invalidates it. OmniCaster instead resolves the address of
// the same pointer variable at startup (game_build.cpp) and reads params
// through it, and it confirms every table from the param type string the game
// itself stores in the param file. A patch therefore has to break the signature
// AND move the global, or actually change the param structures, before anything
// here needs a rebuild.
#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX // this header can be the first to reach Windows.h; std::max stays std::max
#include <Windows.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>

#include <coresystem/cs_param.hpp>
#include <param/param_defines.hpp>
#include <param/param_file.hpp>
#include <param/param_iterator.hpp>

#include "param_layout.hpp"
#include "scan.hpp"

namespace omni {

// Address of the game's SoloParamRepository pointer variable -- not the object
// it points at. Zero until a candidate is confirmed in wait_for_params().
inline uintptr_t g_solo_param_repository_variable = 0;

// The largest .param file the game ships is well under this; it only has to
// reject a wild param_type_offset while a candidate address is being probed.
inline constexpr uint64_t kLargestPlausibleParamFile = 64ull * 1024 * 1024;

// Every hop from the repository pointer to a param file is guarded, so probing
// a candidate address that turns out to be wrong cannot take the game down.
inline from::param::param_file* param_file_at(int table_index) {
    if (table_index < 0 ||
        table_index >= static_cast<int>(from::param::param_count))
        return nullptr;

    from::CS::SoloParamRepository* repository = nullptr;
    if (!mem::safe_read(g_solo_param_repository_variable, repository) ||
        !repository)
        return nullptr;

    __try {
        auto file =
            repository->get_param_file(from::param::param_index(table_index));
        return file ? file.reference() : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Compare a param file's own type string ("EQUIP_PARAM_WEAPON_ST", ...) with
// the paramdef this build was compiled against. Guarded for the same reason.
inline bool param_file_holds(const from::param::param_file* file,
                             const char* param_type) {
    uint64_t type_offset = 0;
    if (!file ||
        !mem::safe_read(reinterpret_cast<uintptr_t>(file) +
                            offsetof(from::param::param_file,
                                     param_type_offset),
                        type_offset) ||
        !type_offset || type_offset > kLargestPlausibleParamFile)
        return false;

    const uintptr_t text = reinterpret_cast<uintptr_t>(file) + type_offset;
    for (size_t position = 0;; ++position) {
        char character = 0;
        if (!mem::safe_read(text + position, character) ||
            character != param_type[position])
            return false;
        if (!character) return true;
    }
}

// One param table, located by the type name the game stores in the param file.
// libER's compiled index is only the first guess, so a build that reorders the
// param table still resolves.
template <typename Row>
class ParamTable {
public:
    using iterator = from::param::param_iterator<Row>;

    constexpr ParamTable(from::param::param_index compiled_index,
                         const char* param_type) noexcept
        : compiled_index(static_cast<int>(compiled_index)),
          param_type(param_type) {}

    // True once the running game has published this table. Cheap to re-call,
    // which is how wait_for_params() polls. The search is capped at libER's
    // param_count, the same bound libER's own repository struct assumes.
    bool resolve() {
        if (holds_this_table(resolved_index)) return true;
        if (holds_this_table(compiled_index)) {
            resolved_index = compiled_index;
            return true;
        }
        for (int index = 0;
             index < static_cast<int>(from::param::param_count); ++index) {
            if (holds_this_table(index)) {
                resolved_index = index;
                return true;
            }
        }
        resolved_index = -1;
        return false;
    }

    const char* type_name() const noexcept { return param_type; }
    int table_index() const noexcept { return resolved_index; }
    bool moved() const noexcept {
        return resolved_index >= 0 && resolved_index != compiled_index;
    }

    int row_count() const { return row_count_of(param_file_at(resolved_index)); }
    iterator begin() const { return rows_begin(param_file_at(resolved_index)); }
    iterator end() const { return rows_end(param_file_at(resolved_index)); }

    // Same contract as libER's param_table: the bool says whether the row
    // exists, and a missing row hands back a shared throwaway that callers are
    // expected to ignore.
    std::pair<Row&, bool> operator[](int row_id) const {
        return find_row(param_file_at(resolved_index), row_id);
    }

    // The file-level half, so the offline tests can drive it from a .param file
    // read off disk instead of a running game.
    static int row_count_of(const from::param::param_file* file) {
        return file ? file->row_count : 0;
    }

    static iterator rows_begin(const from::param::param_file* file) {
        return file ? iterator(*file, 0) : iterator{};
    }

    static iterator rows_end(const from::param::param_file* file) {
        return file ? iterator(*file, file->row_count) : iterator{};
    }

    static std::pair<Row&, bool> find_row(const from::param::param_file* file,
                                          int row_id) {
        const iterator last = rows_end(file);
        const iterator found = std::lower_bound(
            rows_begin(file), last, row_id,
            [](const auto& entry, int wanted) { return entry.first < wanted; });
        if (found == last || (*found).first != row_id)
            return {missing_row, false};
        return {(*found).second, true};
    }

private:
    bool holds_this_table(int table_index) const {
        return param_file_holds(param_file_at(table_index), param_type);
    }

    int compiled_index;
    const char* param_type;
    int resolved_index = -1;
    inline static Row missing_row{};
};

// The four tables OmniCaster edits.
namespace param {

inline ParamTable<param_layout::Weapon> EquipParamWeapon{
    from::param::param_index::EquipParamWeapon, "EQUIP_PARAM_WEAPON_ST"};
inline ParamTable<param_layout::Aec> AttackElementCorrectParam{
    from::param::param_index::AttackElementCorrectParam,
    "ATTACK_ELEMENT_CORRECT_PARAM_ST"};
inline ParamTable<param_layout::Reinforce> ReinforceParamWeapon{
    from::param::param_index::ReinforceParamWeapon,
    "REINFORCE_PARAM_WEAPON_ST"};
inline ParamTable<param_layout::Magic> Magic{from::param::param_index::Magic,
                                             "MAGIC_PARAM_ST"};

} // namespace param
} // namespace omni
