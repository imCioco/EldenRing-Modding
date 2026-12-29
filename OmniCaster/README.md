# OmniCaster

Cast **any spell with any catalyst** in ELDEN RING — staffs cast incantations,
seals cast sorceries — and make spell damage **scale with whatever you're
holding** (or, optionally, with your highest casting stat).

A native DLL that patches the game's param tables in memory after they load.
No `regulation.bin` edits are required. An optional loose-file model patch
restores sorcery casting VFX on seals; remove the DLL and that optional folder
to return to vanilla. **Offline use only** (EasyAntiCheat must be disabled; the
usual mod loaders handle that).

**Compatibility:** the DLL is **not pinned to one game build**. It finds what it
needs in the running executable by code signature, and it identifies each param
table by the type name the game itself stores in the param file, so a patch that
only relocates data leaves it working. Nothing is written until those lookups
succeed, and every one of them is logged. Verified on ELDEN RING **1.17.0** and
**1.17.1**; see the
[1.17.1 compatibility audit](docs/ELDEN_RING_1.17.1_AUDIT.md) for the complete
signature, offset, param-layout, and VFX evidence.

## Features

- **Cross-casting** (`cast_anything = 1`): every staff and seal can cast both
  sorceries and incantations.
- **Seal sorcery VFX fix** (optional): adds the missing sorcery-effect
  attachments to every vanilla base-game and DLC seal model, for both hands.
- **Unified scaling** (`scaling_mode = equipped`, the default): a spell's
  power comes from the catalyst in your hand. Incantations cast with a staff
  use that staff's sorcery scaling; sorceries cast with a seal use that
  seal's incant scaling. Upgrade levels count (a +25 staff empowers incants
  just as much as sorceries).
- **Highest-stat mode** (`scaling_mode = highest_stat`): every catalyst
  scales *both* spell types off the higher of your INT and FAI. Uses your
  **effective** stats — talismans, the physick, and buffs that raise INT/FAI
  count. It follows the currently loaded character rather than the
  character-select/menu copy. Tracked live: load another character, level up,
  respec, or swap a stat talisman and the scaling stat flips within ~1 second.
- **Highest-stat requirements** (`requirement_swap = 1`, off by default): a
  spell's INT/FAI requirement is checked against whichever of the two is
  higher for you. The number never changes — Meteorite still asks for 30, a
  faith character just meets it with 30 FAI instead of 30 INT, so it casts
  instead of fizzling. Spells needing both stats collapse onto the larger of
  the two requirements; Arcane requirements are left alone. Tracked live on
  the same ~1 second poll, and independent of `scaling_mode` (you can enable
  either one without the other).

## What is deliberately NOT changed

- **Catalyst wield requirements**: staffs and seals keep their own stat
  requirements, so a pure-faith build still takes the wield penalty holding a
  staff. Only *spell* requirements are remapped, and only with
  `requirement_swap = 1`.
- **School boost passives** stay type-bound: Gravel Stone Seal still boosts
  only dragon incants, the Academy Glintstone Staff only full-moon
  sorceries, etc.
- **Hybrid catalysts** (Prince of Death's Staff, Golden Order Seal, …) work
  naturally in `equipped` mode — their dual-stat scaling is mirrored as-is.
  In `highest_stat` mode they become single-stat like everything else
  (that's what "highest stat" means); secondary non-casting stats such as
  the Dragon Communion Seal's arcane keep working.

## Install

The current package is `release\OmniCaster.zip`.

1. Copy `release\OmniCaster.dll` and `release\OmniCaster.ini` (or extract the
   current ZIP) into your DLL mod loader's mods directory (me3 / ModEngine2 /
   elden_mod_loader).
2. To restore sorcery VFX when casting with a seal, copy the contents of
   `release\VFXFix` into your loose-file mod directory. The resulting layout
   must contain `parts\wp_a_1330.partsbnd.dcx`, alongside the other patched
   seal models. This requires me3, ModEngine2, or another loader that supports
   loose game files; Elden Mod Loader by itself can load the DLL but not this
   optional model patch.
3. Edit `OmniCaster.ini` if you want a different scaling mode.
4. Play offline.

A log is written to `logs\OmniCaster.log` next to the DLL. Set
`[debugging] dump = 1` to log every catalyst that gets patched, by name.

## Build

Requirements: Visual Studio 2022 (Desktop C++), CMake 3.15+.

```
git submodule update --init --recursive
build.bat
```

Output lands in `release\OmniCaster.dll`. [libER](https://github.com/Dasaav-dsv/libER)
is statically linked; weapon names from
[Paramdex](https://github.com/soulsmods/Paramdex) are embedded at build time.

## When a game patch lands

Try it first — most patches need nothing. The DLL locates the game's parameter
repository by code signature rather than by a stored address, and it recognises
each param table by the type name stored inside the param file itself, so a
patch that only shuffles data around leaves it working. The log says exactly
what it found:

```
ELDEN RING 1.17.1 (eldenring.exe 2.7.1.0) -- image 0x5E0DA00 bytes, PE timestamp 6A96B418
SoloParamRepository signature at RVA 0xD2C4FC resolves the global at RVA 0x3D85F58
params ready via the SoloParamRepository at RVA 0x3D85F58:
  EQUIP_PARAM_WEAPON_ST           param table   0, 3636 rows
  ATTACK_ELEMENT_CORRECT_PARAM_ST param table  72, 186 rows
  REINFORCE_PARAM_WEAPON_ST       param table   4, 939 rows
  MAGIC_PARAM_ST                  param table  14, 317 rows
```

If a patch does change something the mod depends on, it says so and changes no
params at all. Two lines matter:

- `the SoloParamRepository signature was not found / is not unique` — the game's
  code changed shape. The mod falls back to the address libER was built with;
  if that one is stale too, it reports `the param tables were never published`
  and stops.
- `the compiled paramdef bit layout is not the one this libER describes` — the
  param row format itself changed and the mod refuses to write anything.

A warning about a table that `[moved -- libER's index was wrong]`, or about a
stale libER RVA, is informational: the mod worked around it and carried on.

## How it works

Spell power in ELDEN RING is the catalyst's hidden elemental attack rating:
sorceries multiply by the weapon's **magic** attack power, incantations by
its **holy** attack power. OmniCaster mirrors each catalyst's real side onto
the other across the three tables that produce that rating:

| Param table | What's mirrored |
|---|---|
| `EquipParamWeapon` | `attackBaseMagic` ↔ `attackBaseDark`, scaling curve ids, plus the `enableMagic`/`enableMiracle` cast-permission flags |
| `AttackElementCorrectParam` | which stats (INT/FAI/…) feed each element, with their influence rates |
| `ReinforceParamWeapon` | per-upgrade-level growth of the mirrored element |

Correction rows shared with non-catalyst weapons are detected and skipped
(logged) so melee scaling can't be corrupted. `highest_stat` mode
additionally reads your **effective** INT/FAI (the exact numbers the status
screen shows, gear and buffs included) from the current in-world `PlayerIns`.
The mod reads that character's base stats and the INT/FAI corrections on its
active game effects, then polls the result once a second. This is necessary
because `PlayerGameData`'s stored “effective” block does not include every
live correction (Godrick's Great Rune is one observed example).

`requirement_swap` uses that same poll and a fourth table, `Magic`: each
spell's `requirementIntellect`/`requirementFaith` pair is snapshotted at
startup, and every rewrite comes from that snapshot — so the requirement is
never compounded, only moved.

### Why the seal VFX fix uses model files

Most sorcery casting animations place their catalyst effects on weapon dummy
poly `181`. Special animations use additional points: Shatter Earth and Rock
Blaster use `122`, and their alternate catalyst animation also uses `301`.
Those IDs appear as `10122`/`20122`, etc. in animation events, where the prefix
selects the equipped hand.

A complete scan of the base-game and DLC sorcery animation types found weapon
dummy IDs `100`, `110`, `120`, `122`, `130`, `181`, and `301`. Vanilla seals
already have `100`, `110`, `120`, and `130`; the optional pack therefore adds
`122`, `181`, and `301` wherever each is missing. It places them at each seal's
existing casting anchor and does not change its meshes, materials, textures,
or existing dummy polys.

The pack covers all nine unique vanilla seal models (several seals share one
model), in both right- and left-hand variants. This is intentionally separate
from the DLL: the DLL remains an in-memory param patch, while model replacement
is the only reliable way to supply a missing model attachment. The approach is
also documented by
[Weapon Catalysts](https://www.nexusmods.com/eldenring/mods/7222), and the
[FLVER format documentation](https://soulsmodding.com/doku.php?id=format:flver)
describes dummy polys as model-relative attachment points.

**Compatibility with [AdjustableSpellCost](../AdjustableSpellCost)**: both mods
write those same two fields from their own threads, with no way to order each
other. OmniCaster therefore remembers exactly what it wrote and re-checks the
rows once a second: anything it finds there that it didn't put there (i.e.
AdjustableSpellCost's `stat_requirements` divider) is adopted as the new
baseline, and the swap is re-applied on top of it. Whichever mod's pass runs
first, within a second you get the **divided** requirement, sitting on your
**higher** casting stat. Hybrid INT+FAI spells collapse to the larger of the
two before division, which is the same number either way. AdjustableSpellCost's
FP costs and catalyst requirements are untouched by OmniCaster, so those always
apply. The adoption is logged once per event (`adopted an outside edit on N
spell row(s)`).

## Overhaul mods (Convergence, Reforged, …)

Should broadly work: nothing is hardcoded to vanilla weapon ids. Catalysts
are found by their cast-permission flags, so an overhaul's new staffs/seals
are picked up automatically (they show as `#<id>` in the log — names come
from the vanilla list). Catalysts that natively cast both spell types (like
the vanilla Staff of the Great Beyond, or overhaul hybrids) are deliberately
left untouched — their scaling is the overhaul designer's. Two caveats:

- If the overhaul ships its own DLL that rewrites the same catalyst params at
  runtime, last-writer wins; OmniCaster applies once at startup and doesn't
  fight back (except `highest_stat`'s stat flips).
- Correction rows an overhaul shares between catalysts and melee weapons are
  skipped for safety (check the log for `shared with non-catalyst` warnings —
  those weapons keep their overhaul scaling for cross-cast spells).
- The optional VFX pack covers vanilla seal models only. An overhaul's new
  seal model also needs dummy polys `122`, `181`, and `301`; a model
  replacement for one of the same vanilla seals conflicts with OmniCaster's
  version and must be merged.

## Known caveats

- **Menu display**: the equipment screen shows a single "Sorcery Scaling"
  line on every catalyst (the UI picks one label; it can't be changed via
  params). Cosmetic only — the number shown applies to both spell types,
  since both sides are mirrored to the same value.
- `scaling_mode = off` + `cast_anything = 1` lets you cast cross-type spells,
  but they'll hit like wet noodles (the catalyst has ~0 attack rating for the
  foreign element). Use `equipped` unless you know what you're doing.
- Casting animations still come from the catalyst you're holding (staff
  animations for incants, chime animations for sorceries). The optional model
  pack supplies the missing VFX attachment but does not replace animations.
- The Carian Sorcery Sword shares its stat-correction row with regular melee
  weapons, so it's skipped there (see the log): incantations cast with it get
  its flat holy rating but won't gain INT scaling. Every dedicated staff/seal
  is unaffected.
- The DLL's param changes are in-memory only and must be re-applied by the
  loader every launch (automatic). The optional VFX model files remain active
  for as long as their loose-file mod folder is enabled.
