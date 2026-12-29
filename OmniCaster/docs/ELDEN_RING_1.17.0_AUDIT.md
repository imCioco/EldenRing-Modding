# ELDEN RING 1.17.0 compatibility audit

Audit date: 2026-08-31

This is the version-sensitive surface used by OmniCaster. The audit used the
shared `GameResearch` scanners/disassembler, the installed executable and
regulation, the bundled libER/Paramdex definitions, and current elden-x
structure definitions. Runtime writes remain limited to loaded param rows.

## Target build

- Executable: `eldenring.exe`
- File/product version: `2.7.0.0` (game version 1.17.0)
- Size: `87,024,720` bytes
- PE timestamp: `0x69E9C9B9`
- PE image size: `0x5E09600`
- SHA-256: `D1A84083C6C7C7902162FF098F7D86812839AA6B3575959398857E539C488134`
- Shared record: `GameResearch/builds/elden-ring-1.17.0.md`

## Executable globals and signatures

Both patterns were scanned across the complete 1.17.0 image and each had one
match. Startup first checks the PE timestamp and mapped-image size, then
resolves the patterns and compares them with the RVAs compiled from
`external/libER/symbols/singletons.csv`. Any mismatch stops the mod before
`wait_for_params()` or a param write. libER's own target-version define was
also updated from 1.16.0 to 1.17.0.

| Global | Unique signature | Match RVA | Resolved RVA |
|---|---|---:|---:|
| `SoloParamRepository` | `48 8B 0D ?? ?? ?? ?? 48 85 C9 0F 84 ?? ?? ?? ?? 45 33 C0 BA 8E 00 00 00` | `0xD2C48C` | `0x3D85F58` |
| `WorldChrMan` | `48 8B 05 ?? ?? ?? ?? 48 85 C0 74 18 BD 01 00 00 00 89 6C 24 30 48 39 98 08 E5 01 00` | `0x3F299E` | `0x3D69FF8` |

The `WorldChrMan` match immediately reads `[WorldChrMan + 0x1E508]`, directly
confirming the current-player member. Disassembly around `0xD2C48C` and its
callee at `0xD4E990` confirms the parameter repository layout:

- parameter count `0xC2` (194);
- entry table begins at `SoloParamRepository + 0x80`;
- entry stride `0x48` (`count` followed by eight resource pointers);
- `ParamResCap + 0x80` points to the underlying `FD4ParamResCap`;
- `FD4ParamResCap + 0x80` points to the live param file;
- repository size/end access remains `0x37C8`.

## Live-player layout

| Access | Offset | 1.17.0 evidence |
|---|---:|---|
| `WorldChrMan -> main PlayerIns` | `0x1E508` | encoded in the unique signature context at `0x3F299E` |
| `PlayerIns -> PlayerGameData` | `0x580` | two current executable references (`0x653FF6`, `0x6546F5`) and elden-x layout |
| `PlayerIns -> SpecialEffect` | `0x178` | current elden-x `ChrIns` layout and retained runtime-tested path |
| base stat block | `0x3C` | current elden-x `PlayerGameData` layout |
| base INT / FAI | `0x50` / `0x54` | current elden-x layout and prior in-game dump verification |
| `SpecialEffect -> first entry` | `0x08` | current elden-x `SpecialEffect` layout |
| entry `param_data` | `0x00` | current elden-x active-effect entry layout |
| entry `next` | `0x30` | current elden-x active-effect entry layout |

Every pointer read is guarded by SEH. Base attributes must be in `1..99`, and
the active-effect walk stops on a self-link or after 1024 entries. The obsolete
GameDataMan diagnostic route and its unused `+0x08`, `+0x288`, `+0x2A0`,
`+0x2A4`, and `+0x8F0` offsets were removed in this update.

## Param layouts and write fields

The installed 1.17.0 regulation contains 194 params. Current row sizes are
checked at compile time: EquipParamWeapon `0x298`, AttackElementCorrectParam
`0x80`, ReinforceParamWeapon `0x80`, Magic `0xA8`, and SpEffectParam `0x390`.
Every non-bit field below has a central `offsetof` assertion in
`src/param_layout.hpp`; all bit masks are checked from the C++ object
representation at startup.

| Param | Fields and verified byte offsets/masks |
|---|---|
| EquipParamWeapon | `correctMagic 0x2C`, `correctFaith 0x30`, `attackBaseMagic 0xCA`, `reinforceTypeId 0xDA`, `correctType_Magic 0x17D`, `attackBaseDark 0x18C`, `correctType_Dark 0x18E`, `attackElementCorrectId 0x22C`; `enableMagic 0x105/0x80`, `enableMiracle 0x106/0x02`, `enableVowMagic 0x106/0x04` |
| AttackElementCorrectParam | Magic enable bits: STR `0x00/0x20`, DEX `0x00/0x40`, INT `0x00/0x80`, FAI `0x01/0x01`, ARC `0x01/0x02`; Dark: STR `0x02/0x10`, DEX `0x02/0x20`, INT `0x02/0x40`, FAI `0x02/0x80`, ARC `0x03/0x01`; Magic overwrite `0x0E,0x10,0x12,0x14,0x16`; Dark overwrite `0x2C,0x2E,0x30,0x32,0x34`; Magic influence `0x40,0x42,0x44,0x46,0x48`; Dark influence `0x5E,0x60,0x62,0x64,0x66` |
| ReinforceParamWeapon | `magicAtkRate 0x04`, `darkAtkRate 0x58` |
| Magic | `requirementLuck 0x0E`, `mp 0x10`, `requirementIntellect 0x22`, `requirementFaith 0x23`, `mp_charge 0x5C` |
| SpEffectParam | `addMagicStatus 0x324`, `addFaithStatus 0x325` |

## Hooks, patches, virtual methods, and game functions

- Code hooks: none.
- Executable patch bytes: none.
- Vtable calls or replacements: none on OmniCaster's reachable code path.
- Hardcoded callable game functions: none.
- `SoloParamRepository::wait_for_params()` is libER C++ polling code. It only
  follows the verified repository structures and yields the worker CPU; it does
  not call a game function.

The stat poll and param iterators likewise perform guarded reads or direct
param-row access. Other libER facilities present in the static library are not
referenced by OmniCaster and are not linked into its reachable behavior.

## VFXFix audit

The current Data0 weapon binders were extracted for model IDs 1330, 1331,
1332, 1333, 1334, 1336, 1337, 1343, and 1345, in both right- and left-hand
variants (18 files), and compared with `release/VFXFix/parts`.

- Every non-FLVER binder entry is SHA-256 identical to 1.17.0 vanilla.
- Every vanilla FLVER dummy record remains byte-identical and in the same order.
- Models other than 1336 add exactly dummy IDs 122, 181, and 301.
- Model 1336 already has vanilla dummy 301 and therefore adds only 122 and 181.
- After aligning for the added 64-byte dummy records, the rest of each FLVER is
  byte-identical except expected relocated offsets and SoulsFormats-writer
  header metadata (`dataOffset`, `dummyCount`, and recalculated true-face count).

The shipped VFX model binaries are therefore already based on the current
1.17.0 vanilla assets and do not need replacement. Their README was versioned
to record this audit.

## Verification boundary

Static verification and a clean Release build are complete. Final gameplay
smoke testing still requires an offline launch: load a character, cross-cast in
both directions, flip the higher INT/FAI stat, and test seal-cast sorcery VFX
(including Shatter Earth/Rock Blaster attachment points 122 and 301).

Release artifact: `release/OmniCaster.dll`, 215,552 bytes, SHA-256
`528F54226DEF2F2E22F7364D7044673B0193697BB564F5EE265FAA17E3C8262A`.
Both current ZIP packages pass a full 7-Zip archive test.
