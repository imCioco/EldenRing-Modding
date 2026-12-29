#include "game_build.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include <detail/symbols.hpp>

#include "param_layout.hpp"
#include "params.hpp"
#include "scan.hpp"
#include "utils.hpp"

namespace {

// The singleton accessor that loads SoloParamRepository into rcx before the
// param-count-sized initialisation call. Whole-image unique on every build
// checked so far (1.16 through 1.17.1); the RIP displacement it carries is what
// gives the global's address on the build actually running.
constexpr const char* kSoloParamRepositoryAob =
    "48 8B 0D ?? ?? ?? ?? 48 85 C9 0F 84 ?? ?? ?? ?? "
    "45 33 C0 BA 8E 00 00 00";

constexpr uint32_t kFixedFileInfoSignature = 0xFEEF04BD;
constexpr unsigned kParamPollMilliseconds = 50;

// Addresses that may hold the SoloParamRepository pointer, best first: what the
// signature resolved, then the RVA libER compiled in. Which one is real is
// settled by the param type strings, so a patch has to invalidate both before
// the mod stops working.
uintptr_t g_repository_candidates[2]{};

template <typename T, typename SetBit>
bool bit_is_at(size_t expected_offset, uint8_t expected_mask, SetBit set_bit) {
    T row;
    std::memset(&row, 0, sizeof(row));
    set_bit(row);

    const auto* bytes = reinterpret_cast<const uint8_t*>(&row);
    for (size_t i = 0; i < sizeof(row); ++i) {
        const uint8_t expected = i == expected_offset ? expected_mask : 0;
        if (bytes[i] != expected) return false;
    }
    return true;
}

bool bind_param_tables() {
    return omni::param::EquipParamWeapon.resolve() &&
           omni::param::AttackElementCorrectParam.resolve() &&
           omni::param::ReinforceParamWeapon.resolve() &&
           omni::param::Magic.resolve();
}

template <typename Table>
void log_table(const Table& table) {
    omni::flog("  %-31s param table %3d, %d rows%s", table.type_name(),
               table.table_index(), table.row_count(),
               table.moved() ? "  [moved -- libER's index was wrong]" : "");
}

} // namespace

namespace omni::param_layout {

bool verify_bit_fields() {
    // EquipParamWeapon cast flags.
    if (!bit_is_at<Weapon>(0x105, 0x80,
                           [](Weapon& row) { row.enableMagic = true; }) ||
        !bit_is_at<Weapon>(0x106, 0x02,
                           [](Weapon& row) { row.enableMiracle = true; }) ||
        !bit_is_at<Weapon>(0x106, 0x04,
                           [](Weapon& row) { row.enableVowMagic = true; }))
        return false;

    // AttackElementCorrectParam Magic and Dark correction flags.
    return
        bit_is_at<Aec>(0x00, 0x20, [](Aec& r) { r.isStrengthCorrect_byMagic = true; }) &&
        bit_is_at<Aec>(0x00, 0x40, [](Aec& r) { r.isDexterityCorrect_byMagic = true; }) &&
        bit_is_at<Aec>(0x00, 0x80, [](Aec& r) { r.isMagicCorrect_byMagic = true; }) &&
        bit_is_at<Aec>(0x01, 0x01, [](Aec& r) { r.isFaithCorrect_byMagic = true; }) &&
        bit_is_at<Aec>(0x01, 0x02, [](Aec& r) { r.isLuckCorrect_byMagic = true; }) &&
        bit_is_at<Aec>(0x02, 0x10, [](Aec& r) { r.isStrengthCorrect_byDark = true; }) &&
        bit_is_at<Aec>(0x02, 0x20, [](Aec& r) { r.isDexterityCorrect_byDark = true; }) &&
        bit_is_at<Aec>(0x02, 0x40, [](Aec& r) { r.isMagicCorrect_byDark = true; }) &&
        bit_is_at<Aec>(0x02, 0x80, [](Aec& r) { r.isFaithCorrect_byDark = true; }) &&
        bit_is_at<Aec>(0x03, 0x01, [](Aec& r) { r.isLuckCorrect_byDark = true; });
}

} // namespace omni::param_layout

namespace omni {

std::string game_build_name() {
    HMODULE image = GetModuleHandleW(nullptr);
    HRSRC resource =
        FindResourceW(image, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(16));
    HGLOBAL loaded = resource ? LoadResource(image, resource) : nullptr;
    const auto* bytes =
        loaded ? static_cast<const uint8_t*>(LockResource(loaded)) : nullptr;
    const DWORD size = resource ? SizeofResource(image, resource) : 0;

    // VS_FIXEDFILEINFO: signature, struct version, then the file version as
    // two DWORDs (major:minor, build:revision).
    for (DWORD offset = 0; bytes && offset + 16 <= size; offset += 4) {
        uint32_t signature = 0, version_high = 0, version_low = 0;
        std::memcpy(&signature, bytes + offset, sizeof(signature));
        if (signature != kFixedFileInfoSignature) continue;
        std::memcpy(&version_high, bytes + offset + 8, sizeof(version_high));
        std::memcpy(&version_low, bytes + offset + 12, sizeof(version_low));

        const unsigned major = version_high >> 16;
        const unsigned minor = version_high & 0xFFFF;
        const unsigned build = version_low >> 16;
        const unsigned revision = version_low & 0xFFFF;
        // ELDEN RING's app version is the exe's version with the major counted
        // in tens: 2.7.1 is the game everyone calls 1.17.1.
        const unsigned app_minor = minor + (major > 1 ? (major - 1) * 10 : 0);

        char text[96];
        std::snprintf(text, sizeof(text),
                      "1.%u.%u (eldenring.exe %u.%u.%u.%u)", app_minor, build,
                      major, minor, build, revision);
        return text;
    }
    return "unrecognised build (no version resource)";
}

bool resolve_game_build() {
    if (!param_layout::verify_bit_fields()) {
        flog("[ERROR] the compiled paramdef bit layout is not the one this "
             "libER describes -- refusing to write params");
        return false;
    }

    const mem::Module image = mem::main_module();
    if (!image.base || !image.size) {
        flog("[ERROR] eldenring.exe module could not be inspected");
        return false;
    }

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image.base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(
        image.base + static_cast<uintptr_t>(dos->e_lfanew));
    flog("ELDEN RING %s -- image 0x%llX bytes, PE timestamp %08lX",
         game_build_name().c_str(),
         static_cast<unsigned long long>(image.size),
         nt->FileHeader.TimeDateStamp);

    bool multiple = false;
    const uintptr_t hit =
        mem::aob_scan_unique(image, kSoloParamRepositoryAob, &multiple);
    const uintptr_t scanned =
        hit && !multiple ? mem::rip_relative(hit, 3, 7) : 0;
    const bool scanned_in_image =
        scanned >= image.base && scanned < image.base + image.size;

    const uintptr_t compiled = reinterpret_cast<uintptr_t>(
        &liber::symbol<"GLOBAL_SoloParamRepository">::as<uintptr_t>());

    if (scanned && scanned_in_image) {
        flog("SoloParamRepository signature at RVA 0x%llX resolves the global "
             "at RVA 0x%llX",
             static_cast<unsigned long long>(hit - image.base),
             static_cast<unsigned long long>(scanned - image.base));
        g_repository_candidates[0] = scanned;
        if (scanned != compiled) {
            flog("[WARN] libER's compiled SoloParamRepository RVA 0x%llX is "
                 "stale for this build",
                 static_cast<unsigned long long>(compiled - image.base));
            g_repository_candidates[1] = compiled;
        }
    } else {
        flog("[WARN] the SoloParamRepository signature %s on this build -- "
             "falling back to libER's compiled RVA 0x%llX",
             multiple ? "is not unique" : "was not found",
             static_cast<unsigned long long>(compiled - image.base));
        g_repository_candidates[0] = compiled;
    }
    return true;
}

bool wait_for_params(unsigned timeout_milliseconds) {
    const unsigned long long deadline =
        GetTickCount64() + timeout_milliseconds;

    for (;;) {
        for (uintptr_t candidate : g_repository_candidates) {
            if (!candidate) continue;
            g_solo_param_repository_variable = candidate;
            if (!bind_param_tables()) continue;

            flog("params ready via the SoloParamRepository at RVA 0x%llX:",
                 static_cast<unsigned long long>(candidate -
                                                 mem::main_module().base));
            log_table(param::EquipParamWeapon);
            log_table(param::AttackElementCorrectParam);
            log_table(param::ReinforceParamWeapon);
            log_table(param::Magic);
            return true;
        }

        g_solo_param_repository_variable = 0;
        if (GetTickCount64() >= deadline) {
            flog("[ERROR] the param tables were never published at any known "
                 "SoloParamRepository address (%u ms)", timeout_milliseconds);
            return false;
        }
        Sleep(kParamPollMilliseconds);
    }
}

} // namespace omni
