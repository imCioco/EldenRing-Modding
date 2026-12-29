#include "apply.hpp"
#include "speffect_lookup.hpp"
#include "buff_filters.hpp"
#include "horse_protection.hpp"
#include "dual_wield.hpp"
#include "names.hpp"
#include "utils.hpp"

#include <cstdio>

#include <param/param.hpp>

namespace iwb {

// Dual-wield mirror re-application cadence. rr->cycleOccurrenceSpEffectId
// makes the engine re-apply (and reset the countdown of) the Left SpEffect
// every rr->motionInterval seconds while Right is active, so Left only needs
// a short bridge duration that's continuously topped up, not the main hand's
// full duration -- see the mirror-wiring block below.
constexpr float kDualWieldCycleInterval  = 1.0f;   // rr->motionInterval, seconds
constexpr float kDualWieldBridgeDuration = 2.0f;   // ll->effectEndurance, seconds

// Human-readable duration for the log: "infinite" for the permanent sentinel
// (-1), otherwise "<n>s".
static std::string fmt_dur(float dur) {
    if (dur < 0.0f) return "infinite";
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%.0fs", dur);
    return buf;
}

// Record a per-effect note against the current source (deduped by id).
static void note_affected(AffectLog* a, int id, float dur) {
    if (!a || !a->enabled || !a->seen.insert(id).second) return;
    a->affected.emplace_back(
        named_speffect(id) + " extended to " + fmt_dur(dur) +
        " (via " + a->category + " " + a->source + ")");
}
static void note_skipped(AffectLog* a, int id, const char* reason) {
    if (!a || !a->enabled || !a->seen.insert(id).second) return;
    a->skipped.emplace_back(
        named_speffect(id) + " not extended: " + reason +
        " (via " + a->category + " " + a->source + ")");
}

// Turn the field-based debuff decision into a useful log explanation. This is
// intentionally diagnostic only; is_debuff() remains the single source of
// truth for the actual keep/drop decision.
static const char* debuff_reason(const from::paramdef::SP_EFFECT_PARAM_ST* r) {
    if (!r) return "invalid effect";
    const bool hpLoss = r->changeHpRate > 0.f || r->changeHpPoint > 0;
    const bool fpLoss = r->changeMpRate > 0.f || r->changeMpPoint > 0;
    const bool staminaLoss =
        r->changeStaminaRate > 0.f || r->changeStaminaPoint > 0;
    const bool statusBuildup =
        r->poizonAttackPower > 0 || r->diseaseAttackPower > 0 ||
        r->bloodAttackPower > 0 || r->curseAttackPower > 0 ||
        r->freezeAttackPower > 0 || r->sleepAttackPower > 0 ||
        r->madnessAttackPower > 0;
    if ((hpLoss || fpLoss || staminaLoss) && statusBuildup)
        return "damage/resource loss + status buildup";
    if (hpLoss)      return "HP loss/damage";
    if (fpLoss)      return "FP loss/drain";
    if (staminaLoss) return "stamina loss/drain";
    if (r->maxHpRate < 1.f || r->maxMpRate < 1.f || r->maxStaminaRate < 1.f)
        return "maximum resource reduction";
    if (r->hpRecoverRate < 0.f || r->mpRecoverChangeSpeed < 0 ||
        r->staminaRecoverChangeSpeed < 0)
        return "recovery-speed penalty";
    if (r->physicsAttackPowerRate < 1.f || r->magicAttackPowerRate < 1.f ||
        r->fireAttackPowerRate < 1.f || r->thunderAttackPowerRate < 1.f ||
        r->darkAttackPowerRate < 1.f || r->physicsAttackPower < 0 ||
        r->magicAttackPower < 0 || r->fireAttackPower < 0 ||
        r->thunderAttackPower < 0 || r->darkAttackPower < 0)
        return "attack-power penalty";
    if (r->physicsDiffenceRate < 1.f || r->magicDiffenceRate < 1.f ||
        r->fireDiffenceRate < 1.f || r->thunderDiffenceRate < 1.f ||
        r->darkDiffenceRate < 1.f || r->physicsDiffence < 0 ||
        r->magicDiffence < 0 || r->fireDiffence < 0 ||
        r->thunderDiffence < 0 || r->darkDiffence < 0)
        return "defence penalty";
    if (r->slashDamageCutRate > 1.f || r->blowDamageCutRate > 1.f ||
        r->thrustDamageCutRate > 1.f || r->neutralDamageCutRate > 1.f ||
        r->magicDamageCutRate > 1.f || r->fireDamageCutRate > 1.f ||
        r->thunderDamageCutRate > 1.f || r->darkDamageCutRate > 1.f)
        return "increased damage taken";
    if (statusBuildup) return "status buildup";
    if (r->registPoizonChangeRate < 1.f || r->registDiseaseChangeRate < 1.f ||
        r->registBloodChangeRate < 1.f || r->registCurseChangeRate < 1.f ||
        r->registFreezeChangeRate < 1.f || r->registSleepChangeRate < 1.f ||
        r->registMadnessChangeRate < 1.f ||
        r->changePoisonResistPoint < 0 || r->changeDiseaseResistPoint < 0 ||
        r->changeBloodResistPoint < 0 || r->changeCurseResistPoint < 0 ||
        r->changeFreezeResistPoint < 0 || r->changeSleepResistPoint < 0 ||
        r->changeMadnessResistPoint < 0)
        return "status-resistance penalty";
    return "stat penalty/debuff";
}

int add_buffs(const std::vector<int>& entries, float dur,
              bool followChain, bool applyBuffFilter,
              const std::unordered_set<int>& protectedSp,
              std::unordered_map<int, float>& target,
              int* skippedNonBuff,
              AffectLog* alog) {
    int added = 0;
    for (int e : entries) {
        std::vector<int> timed;
        if (followChain) {
            std::unordered_set<int> visited;
            collect_timed_chain(e, timed, visited);
        } else {
            auto* r = sp_row(e);
            if (r && r->effectEndurance > 0.0f) timed.push_back(e);
        }
        for (int t : timed) {
            if (protectedSp.count(t)) { note_skipped(alog, t, "horse-protected"); continue; }
            if (is_system_effect(t)) { note_skipped(alog, t, "system effect"); continue; }
            auto* r = sp_row(t);
            // "Extend everything except debuffs": drop only effects that harm
            // the bearer or target enemies only. Neutral/utility and self/ally
            // buffs pass. (Trusted sources skip this entirely.)
            if (applyBuffFilter && (is_debuff(r) || is_foe_only(r))) {
                if (skippedNonBuff) ++*skippedNonBuff;
                // Log the near-misses worth a human's attention -- effects that
                // harm the BEARER (a self debuff / self-cost rider on something
                // that might otherwise look like a buff). The enemy-only hit
                // effects reached through an offensive spell's bullets are
                // obviously not your buffs, and logging all of them would bury
                // the useful lines -- so those are counted but not listed.
                if (is_debuff(r)) note_skipped(alog, t, debuff_reason(r));
                continue;
            }
            if (target.emplace(t, dur).second) { ++added; note_affected(alog, t, dur); }
        }
    }
    return added;
}

// Flush an AffectLog's collected notes to the log file, most useful first
// (affected buffs, then the near-miss "not extended" lines).
static void flush_affect_log(const AffectLog& a) {
    if (!a.enabled) return;
    flog("---- AFFECTED buffs (%zu SpEffect(s) extended) ----",
         a.affected.size());
    for (const std::string& s : a.affected) log_line(s);
    if (!a.skipped.empty()) {
        flog("---- NOT affected (%zu buff-like SpEffect(s) the mod deliberately "
             "left alone) ----", a.skipped.size());
        for (const std::string& s : a.skipped) log_line(s);
    }
    flog("---- (any spell/item/ash NOT listed above is not affected by this mod) ----");
}

void apply(const Ini& ini, const std::unordered_set<int>& extraGoods,
           const std::unordered_set<int>& horseGoods,
           const std::unordered_set<int>& ashIds,
           const std::unordered_set<int>& extraSpeffects,
           const std::vector<HandPair>& artPairs) {
    // Pass 1: make every weapon buffable.
    if (ini.get_bool("general", "all_weapons_buffable", true)) {
        int n = 0;
        for (auto [id, row] : from::param::EquipParamWeapon) {
            row.isEnhance = true;
            ++n;
        }
        flog("all_weapons_buffable: isEnhance set on %d weapon rows", n);
    } else {
        flog("all_weapons_buffable: disabled in config");
    }

    // Fence off everything a horse-summon item can reach.
    std::unordered_set<int> protectedSp;
    build_protected_set(horseGoods, protectedSp);
    flog("protected: %zu SpEffect(s) fenced off from horse-summon items",
         protectedSp.size());

    const bool stackingBonuses = ini.get_bool("stacking", "stacking_bonuses", false);

    // Per-effect readable logging (default on): one line per affected SpEffect
    // (Paramdex name + new duration + which item/spell/ash reached it), plus the
    // buff-like effects deliberately left alone (with the reason). Lets the user
    // grep the log for a buff by name/id and confirm what the mod did to it.
    AffectLog alog;
    alog.enabled = ini.get_bool("logging", "log_affected", true);

    // speffect id -> target duration. Priority (first writer wins on overlap):
    // greases, then spell buffs, then consumables, then Physick, then ashes,
    // then extras.
    std::unordered_map<int, float> target;

    if (ini.get_bool("greases", "enabled", true)) {
        const float d = ini.get_float("greases", "duration", -1.0f);
        int added = 0;
        for (auto [id, row] : from::param::EquipParamGoods) {
            if (!is_grease(row)) continue;
            alog.category = "grease";
            alog.source   = named_goods(static_cast<int>(id));
            std::vector<int> entries = { row.refId_default, row.refId_1 };
            added += add_buffs(entries, d, /*followChain*/false,
                               /*applyBuffFilter*/false,
                               protectedSp, target, nullptr, &alog);
        }
        flog("greases: %d effect(s) (duration=%.1f)", added, d);
    }
    if (ini.get_bool("spell_buffs", "enabled", true)) {
        const float d = ini.get_float("spell_buffs", "duration", -1.0f);
        int added = 0, skippedNonBuff = 0;
        for (auto [id, row] : from::param::Magic) {
            std::vector<int> entries;
            gather_magic_entries(row, entries);
            alog.category = "spell";
            alog.source   = named_magic(static_cast<int>(id));
            // Follow the chain (self+ally buffs land via a bullet -> chain) and
            // filter: keep self/ally, non-debuff, timed -- so offensive spell
            // payloads (enemy-only hit effects reached through the same bullets)
            // are left alone.
            added += add_buffs(entries, d, /*followChain*/true,
                               /*applyBuffFilter*/true,
                               protectedSp, target, &skippedNonBuff, &alog);
        }
        flog("spell_buffs: %d effect(s) (duration=%.1f), %d non-buff skipped "
             "(debuffs/enemy-targeted)", added, d, skippedNonBuff);
    }
    if (ini.get_bool("consumables", "enabled", true)) {
        const float d = ini.get_float("consumables", "duration", 300.0f);
        int added = 0, skippedHorse = 0, skippedNonBuff = 0;
        for (auto [id, row] : from::param::EquipParamGoods) {
            const bool inScope =
                static_cast<int>(row.sortGroupId) == kSortGroupConsumable ||
                extraGoods.count(static_cast<int>(id));
            if (!inScope) continue;
            // Wondrous Physick tears have their own section and duration
            // controls. Never let the broad consumables timer override them,
            // even when an overhaul happens to place a tear in sort group 20.
            if (static_cast<int>(row.goodsType) == kGoodsTypePhysickTear)
                continue;
            if (row.isSummonHorse || horseGoods.count(static_cast<int>(id))) {
                ++skippedHorse;
                continue;
            }
            // Spirit summon ashes sort in group 20 but resolve to summon STATE,
            // not a player buff -- never extend them. (extra_goods can still
            // force one if a user really wants to.)
            if (static_cast<int>(row.goodsType) == kGoodsTypeSpiritSummon &&
                !extraGoods.count(static_cast<int>(id)))
                continue;
            std::vector<int> entries;
            gather_goods_entry_speffects(row, entries);
            alog.category = "consumable";
            alog.source   = named_goods(static_cast<int>(id));
            const int before = added;
            added += add_buffs(entries, d, /*followChain*/true,
                               /*applyBuffFilter*/true,
                               protectedSp, target, &skippedNonBuff, &alog);
            // For items the user EXPLICITLY allowlisted (extra_goods / the
            // built-in extras like Starlight Shards 1290): if nothing timed came
            // out, say so plainly -- an instant item (vanilla Starlight Shards ->
            // instant FP) has no duration to extend. Only for the curated set, so
            // the broad sort-group-20 scan doesn't flood the log with these.
            if (alog.enabled && added == before &&
                extraGoods.count(static_cast<int>(id)))
                flog("consumable %s: no timed buff to extend (instant/no-duration "
                     "item, or its buff was filtered) -- left unchanged",
                     named_goods(static_cast<int>(id)).c_str());
        }
        flog("consumables: %d effect(s) (duration=%.1f), %d horse-summon skipped, "
             "%d non-buff skipped (debuffs/enemy-targeted)",
             added, d, skippedHorse, skippedNonBuff);
    }
    if (ini.get_bool("physick", "enabled", true)) {
        const float generalDur = ini.get_float("physick", "duration", -1.0f);
        const float leadenDur = ini.get_float(
            "physick", "leaden_hardtear_duration", 10.0f);
        const float ceruleanDur = ini.get_float(
            "physick", "cerulean_hidden_tear_duration", 10.0f);
        const float viridianDur = ini.get_float(
            "physick", "viridian_hidden_tear_duration", 15.0f);
        int added = 0, skippedNonBuff = 0, tearGoods = 0;
        for (auto [id, row] : from::param::EquipParamGoods) {
            if (static_cast<int>(row.goodsType) != kGoodsTypePhysickTear)
                continue;
            ++tearGoods;
            std::vector<int> entries;
            gather_goods_entry_speffects(row, entries);
            alog.category = "physick";
            alog.source   = named_goods(static_cast<int>(id));
            for (int entry : entries) {
                float d = generalDur;
                if (entry == kLeadenHardtearSpEffect)      d = leadenDur;
                if (entry == kCeruleanHiddenTearSpEffect) d = ceruleanDur;
                if (entry == kViridianHiddenTearSpEffect) d = viridianDur;

                // A tear's direct ref is its main lifetime. Do NOT extend its
                // replace/cycle children: Cerulean and Viridian Hidden Tears
                // use 0.1-0.3s helper pulses internally, and stretching those
                // changes their mechanics rather than merely their duration.
                // Tears are a trusted player-buff source. Some intentionally
                // combine a benefit with its balancing drawback in one row
                // (Windy Crystal Tear: better dodge rolls + 15% more damage
                // taken). Filtering that row as a generic debuff drops the
                // actual tear benefit too, so preserve and extend the complete
                // effect, tradeoff included.
                added += add_buffs({ entry }, d, /*followChain*/false,
                                   /*applyBuffFilter*/false,
                                   protectedSp, target, &skippedNonBuff, &alog);
            }
        }
        flog("physick: %d effect(s) from %d tear goods (general=%.1f, "
             "Leaden=%.1f, Cerulean=%.1f, Viridian=%.1f), %d non-buff skipped",
             added, tearGoods, generalDur, leadenDur, ceruleanDur, viridianDur,
             skippedNonBuff);
    }
    if (ini.get_bool("ashes_of_war", "enabled", true)) {
        const float d = ini.get_float("ashes_of_war", "duration", -1.0f);
        // Curated allowlist (built-in + .ini): a trusted id/source-curated set,
        // so like greases it skips the debuff/target filter (which misreads
        // these effects -- their timer row often carries no stat field) -- only
        // the id's own finite timer is required, and system/protected effects
        // are still excluded.
        std::vector<int> entries(ashIds.begin(), ashIds.end());
        alog.category = "ash-of-war";
        alog.source   = "allowlist";
        const int added = add_buffs(entries, d, /*followChain*/false,
                                    /*applyBuffFilter*/false,
                                    protectedSp, target, nullptr, &alog);
        flog("ashes_of_war: %d effect(s) (duration=%.1f) from %d allowlisted id(s)",
             added, d, static_cast<int>(ashIds.size()));
    }
    // Extra raw SpEffect ids (any category). This is the escape hatch for a buff
    // whose SpEffect id you know but which the automatic discovery doesn't reach
    // (or which sorts outside the tracked groups). NB: this takes SPEFFECT ids,
    // NOT goods ids -- that distinction is the fix for "I put a speffect id in
    // extra_goods and nothing happened" (extra_goods is a GOODS-id allowlist).
    // Uses the consumables duration. Trusted (id-curated): only a finite timer
    // is required; system/protected effects are still excluded.
    if (!extraSpeffects.empty()) {
        const float d = ini.get_float("consumables", "duration", 300.0f);
        std::vector<int> entries(extraSpeffects.begin(), extraSpeffects.end());
        alog.category = "extra";
        alog.source   = "extra_speffect_ids";
        const int added = add_buffs(entries, d, /*followChain*/true,
                                    /*applyBuffFilter*/false,
                                    protectedSp, target, nullptr, &alog);
        flog("extra_speffect_ids: %d effect(s) (duration=%.1f) from %d id(s)",
             added, d, static_cast<int>(extraSpeffects.size()));
    }

    // Decide the dual-wield pairs BEFORE rewriting durations: the off-hand match
    // disambiguates full vs. drawstring variants by nearest duration, which must
    // be read while the rows still hold their vanilla effectEndurance.
    const bool mirrorOn = ini.get_bool("dual_wield", "mirror_to_offhand", false);
    std::unordered_map<int, int> mirror;
    if (mirrorOn) build_dualwield_mirror(artPairs, protectedSp, mirror);

    // Apply durations. `target` already excludes protected/non-timed effects, so
    // every entry here is a buff we mean to change.
    if (!target.empty()) {
        int patched = 0, stackCategoriesPatched = 0;
        std::unordered_set<int> stackingChain;
        if (stackingBonuses) {
            // Include helper/replacement rows only for visual discovery. Their
            // short gameplay categories/timers are deliberately left intact;
            // the managed timed buff row is what controls mutual exclusion.
            for (const auto& [id, duration] : target)
                collect_all_chain(id, stackingChain);
        }
        for (auto [id, row] : from::param::SpEffectParam) {
            const auto it = target.find(static_cast<int>(id));
            if (it == target.end()) continue;
            row.effectEndurance = it->second;
            if (stackingBonuses) {
                row.spCategory = 0;
                ++stackCategoriesPatched;
            }
            ++patched;
        }
        flog("durations: patched %d SpEffect(s)", patched);
        if (stackingBonuses) {
            // Gameplay stacking and visual stacking are separate in Elden Ring.
            // Example: Barrier of Gold's blue aura uses VFX playCategory 3, so
            // clearing only SpEffect.spCategory lets the buff coexist but its
            // aura can still lose to an earlier visual. Clear the playback
            // category for every VFX reachable from a managed buff chain too.
            std::unordered_set<int> vfxIds;
            for (int id : stackingChain) {
                if (protectedSp.count(id) || is_system_effect(id)) continue;
                auto* r = sp_row(id);
                if (r && r->vfxId >= 0) vfxIds.insert(r->vfxId);
            }
            int vfxCategoriesPatched = 0;
            for (auto [id, row] : from::param::SpEffectVfxParam) {
                if (!vfxIds.count(static_cast<int>(id))) continue;
                if (row.playCategory != 0) {
                    row.playCategory = 0;
                    ++vfxCategoriesPatched;
                }
            }
            flog("stacking: ON -- cleared mutual exclusion on %d gameplay "
                 "buff(s) and %d visual-effect row(s)",
                 stackCategoriesPatched, vfxCategoriesPatched);
        }
    } else {
        flog("durations: nothing to do (all categories disabled)");
    }

    // Per-effect readable summary (named). Printed after the counts above so the
    // detail sits next to the totals it explains.
    flush_affect_log(alog);

    // Dual-wield: wire the off-hand mirror. Opt-in.
    // The off-hand no longer "inherits" the main hand's duration: reapplying
    // Left every motionInterval seconds RESETS its countdown, so giving it a
    // long/matching effectEndurance made it outlive the main hand by a full
    // extra duration once cycling stopped (reported bug: off-hand buff never
    // expiring with the main hand). Instead: cycle fast and give the off-hand
    // only a short bridge duration that's continuously topped up -- it then
    // lags the main hand's expiry by at most the bridge duration, not a full
    // extra one. Applies uniformly to finite and infinite (-1) right-hand
    // durations (infinite right never stops cycling, so left stays
    // effectively infinite too -- no special case needed). Unconditionally
    // overwrites ll->effectEndurance even for greases, whose Left id was
    // already set to the full grease duration by the pass above -- that
    // earlier write isn't final.
    if (mirrorOn) {
        int wired = 0;
        for (const auto& [r, l] : mirror) {
            auto* rr = sp_row(r);
            auto* ll = sp_row(l);
            if (!rr || !ll) continue;
            rr->cycleOccurrenceSpEffectId = l;
            rr->motionInterval = kDualWieldCycleInterval;
            ll->effectEndurance = kDualWieldBridgeDuration;
            ++wired;
        }
        flog("dual_wield: wired %d offhand mirror(s) (right->left), cycle=%.1fs bridge=%.1fs",
             wired, kDualWieldCycleInterval, kDualWieldBridgeDuration);
    }
}

} // namespace iwb
