# War Thunder External — ESP + Aimbot

External, read-only ESP + mouse aimbot for War Thunder (`aces.exe`, x64).
No DLL injection, no code patching, no memory writes.

```
┌──────────────┐   IOCTL (driver) or RPM (fallback)   ┌──────────────────┐
│  aces.exe    │◄──────────────────────────────────────│    wt_cheat.exe  │
│  (game)      │   read-only entity / view data        │  ESP + aimbot    │
└──────────────┘                                       └────────┬─────────┘
                                                               │ transparent
                                                               │ topmost overlay
                                                       ┌───────▼──────────┐
                                                       │  D3D11 + ImGui   │
                                                       └──────────────────┘
```

## Features

- **ESP** — 2D boxes (AABB projected when bounds are configured), names,
  distance, health bars, snaplines, team filter, distance cull.
- **Aimbot** — screen-space FOV targeting, team filter, velocity prediction,
  smooth mouse movement (SendInput only, no angle writes), randomized jitter,
  sticky target, configurable key, keybind list.
- **Overlay** — separate D3D11 window, click-through by default, follows the
  game client area, randomized window class, no ImGui ini files on disk.
- **Memory** — pluggable backend, chosen automatically in this order:
  1. **BYOVD** — GIGABYTE `gdrv.sys` (`\\.\GIO`, CVE-2018-19320 kernel
     memcpy + CVE-2018-19321 physical map): signed driver, no test signing,
     no handle to the game. See [BYOVD](#byovd-gigabyte-gdrvsys).
  2. **WTCore** kernel driver (IOCTL, no process handle, needs signing).
  3. **ReadProcessMemory** fallback (zero setup, more detectable).
- **Offset system** — nothing hard-coded. `offsets.ini` supports RVA, pointer
  chains, and IDA-style signature scans with RIP resolution, so it survives
  game patches by editing one text file.
- **`wt_scan.exe`** — console validator: prints resolved addresses and a live
  entity snapshot, so you can test offsets without running the overlay.

## Layout

```
CMakeLists.txt
offsets.ini               # address expressions + entity layout (fill this in)
src/
  shared.h                # IOCTL ABI shared with the driver
  main.cpp                # entry, overlay loop, hotkeys
  mem/backend.*           # RpmBackend + DriverBackend
  mem/process.*           # process/module/window lookup
  mem/pattern.*           # signature scanner + expression resolver
  config/config.*         # offsets.ini + settings.ini
  game/sdk.*              # entity model, snapshot, WorldToScreen
  features/esp.*          # ESP renderer (ImGui draw list)
  features/aimbot.*       # target selection + mouse movement
  overlay/overlay.*       # D3D11 + ImGui transparent window
  menu/menu.*             # settings UI
  tools/scanner.cpp       # wt_scan
driver/
  WTCore.c                # read-only kernel driver (WDM)
```

## Build

Requirements: Visual Studio 2022 Build Tools (MSVC x64), Windows 10/11 SDK,
CMake 3.20+, internet access on first configure (ImGui is fetched by CMake).

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
```

Outputs: `build/Release/wt_cheat.exe`, `build/Release/wt_scan.exe`,
`build/Release/offsets.ini`.

### Driver (optional but recommended)

1. Install the WDK for your VS version.
2. Create an "Empty WDM Driver" project (x64), add `driver/WTCore.c` and
   `src/shared.h` keeping the relative path.
3. Build Release, sign the `.sys`:
   - test signing: `bcdedit /set testsigning on`, then `signtool sign /fd sha256 /a WTCore.sys`
   - or sign with your own code-signing certificate.
4. Install and start:
   ```powershell
   sc.exe create WTCore type= kernel binPath= C:\wt\WTCore.sys
   sc.exe start WTCore
   ```

If the device `\\.\WTCore` is present, the cheat uses it automatically and the
menu shows `| driver: WTCore driver`; otherwise it falls back to RPM.

## BYOVD (GIGABYTE gdrv.sys)

`src/mem/byovd.cpp` abuses the GIGABYTE GIO driver (`gdrv.sys`, device
`\\.\GIO`, exposed by GIGABYTE APP Center ≤ 1.05.21, AORUS Graphics Engine
≤ 1.33, XTREME GAMING ENGINE ≤ 1.25, OC GURU II ≤ 2.08). The driver binary is
**not** shipped — bring your own signed copy.

Install once from an elevated prompt:

```powershell
copy gdrv.sys C:\Windows\System32\drivers\gdrv.sys
sc.exe create gdrv type= kernel start= demand binPath= C:\Windows\System32\drivers\gdrv.sys
sc.exe start gdrv
```

The menu then shows `| driver: GIO BYOVD (gdrv.sys)`. If the background
download/toolchain check is skipped, the cheat silently falls back to WTCore
or RPM.

How the backend works:

1. **Kernel read** — CVE-2018-19320, IOCTL `0xC3502808` (packed
   `{dest, src, size}` memcpy). Used only during bootstrap, 4 KB chunks copied
   into user buffers.
2. **Locating the game's page tables without build offsets**
   - `EnumDeviceDrivers` → `ntoskrnl` base, parse its PE sections in memory.
   - Scan writable sections for a pointer whose target looks like the System
     `EPROCESS` (`"System"` name, valid `DirectoryTableBase` at `KPROCESS+0x28`,
     and a `LIST_ENTRY` whose `Blink` points back into the same object).
     That list entry is `ActiveProcessLinks`; its offset is learned at runtime.
   - Walk `ActiveProcessLinks` until an `EPROCESS` contains `aces.exe`, read
     its `DirectoryTableBase`.
3. **Process memory read** — CVE-2018-19321, IOCTL `0xC3502004` maps any
   physical page into user space (IOCTL `0xC3502008` unmaps it). A 4-level
   page-table walk (with 2 MB / 1 GB page support and a small TLB cache)
   translates entity addresses, and each page is mapped, copied and unmapped
   per read. Nothing is ever written to the game or the kernel.

Caveats:

- Old `gdrv.sys` hashes are on Microsoft's vulnerable driver blocklist; on
  Windows 11 with HVCI / blocklist enabled (or updated Defender), loading the
  service may fail (`sc start` error 577 / 1275). Newer Gigabyte variants
  (e.g. `\\.\GIOV3`) differ — the code tries that device name too, but only
  the classic GIO IOCTL ABI is implemented.
- BattlEye/Viking can also flag the driver service or device handle itself;
  run the driver only while cheating and stop/delete it afterwards
  (`sc stop gdrv`, `sc delete gdrv`).
- Loading a kernel service requires administrator rights once.

## Running

1. Start War Thunder and enter a match (offsets are resolved at startup, but
   entity pointers only become valid in a battle).
2. Run `wt_scan.exe` from the build folder to verify `offsets.ini`.
   - `0` = valid offsets and snapshot
   - `1` / `2` = resolve or snapshot failure (fix offsets)
3. Start `wt_cheat.exe`.
4. Hotkeys: `INSERT` toggles the menu, `END` panic-exits and saves settings.
5. Aimbot is off by default; enable it in the Aimbot tab, pick an aim key,
   calibrate `Sensitivity` so the crosshair converges without overshoot, then
   raise `Smoothing` until motion looks natural.

## Finding offsets (after a patch)

The cheat ships without offsets because War Thunder updates weekly. Fill in
`offsets.ini` using ReClass.NET or Cheat Engine on `aces.exe`:

| Key            | What to find                                                        |
| -------------- | ------------------------------------------------------------------- |
| `local_player` | pointer chain to your own vehicle/player object                    |
| `entity_list`  | pointer to array of entity pointers/structs (element 0)             |
| `entity_count` | int32 count of that array                                           |
| `view_matrix`  | float[16] view-projection matrix used by the renderer               |
| `entity_stride`| size of one entity in the array                                     |
| `ent_pos`      | Vec3 world position inside an entity                                |
| `ent_team`     | int32 team id (compare against your own entity's value)             |
| `ent_health` / `ent_max_health` | floats, optional                                   |
| `ent_name`     | inline `char[32]` or `char*` (`ent_name_ptr = 1`), optional         |
| `ent_velocity` | Vec3 m/s for aim prediction, optional                               |
| `ent_bbox_min` / `ent_bbox_max` | world AABB corners, optional                        |
| `ent_dead`     | non-zero byte when dead, optional                                   |

Write chains as `[0xBASE_OFFSET, 0x10, 0x28]` or reference earlier keys as
`[@local_player, 0x18]`. If you find a code reference instead (for example
`mov rax, [rip+disp]` at the instruction that accesses the local player
pointer), use the signature form:

```ini
local_player = sig:"48 8B 05 ? ? ? ? 48 85 C0" rip
```

Pattern bytes 3..6 are the `disp32` and the instruction length is 7, so
`sig:... rip` yields the **address of the global** the instruction touches
(like a bare `0xRVA`, not dereferenced). To follow it as a pointer, put the
signature at the head of a chain: `[sig:"48 8B 05 ? ? ? ?" rip, 0x0, 0x10]`
dereferences the global, then reads `+0x10` from the resulting object.

`wt_scan.exe` prints each resolved address and the first entities, which makes
it fast to iterate.

Common pitfalls:

- World-to-screen needs a clip matrix with `w` in row 4 (`m[3], m[7], m[11],
  m[15]`). If boxes appear in the wrong place, the matrix is transposed or
  column-major — transpose it where you found it or in `sdk.cpp`.
- Unit scale: distances are printed in game units; if War Thunder uses meters
  in the entity struct you're done, otherwise adjust the prints only.
- If `entity_count` reads as 0 in the hangar, that's expected — test in a
  battle.

## Anti-cheat notes

What BattlEye / Viking do (simplified):

- kernel driver that scans process list, loaded modules, handles open to the
  game (`PROCESS_VM_READ` / `PROCESS_VM_WRITE`), thread starts, suspicious
  drivers and known cheat signatures;
- periodic heartbeats to the server; the client can delay or fake results, the
  server side is what actually bans.

What this project does to minimise exposure:

- **No handle in the default path.** With WTCore loaded, the cheat never calls
  `OpenProcess` on the game for reading; the driver resolves the PID per IOCTL.
- **Read-only, no writes.** No hooking, no VMT patching, no thread injection.
- **External overlay.** Nothing is injected into `aces.exe`; the overlay is a
  topmost layered window with a random class name and no persisted ImGui ini.
- **Humanised aim.** Mouse movement goes through `SendInput` with smoothing,
  step clamping, jitter and sticky targeting; the cheat never touches view
  angles or aim-assist fields.
- **Signature-based config.** After a patch, refresh `offsets.ini` without
  recompiling, or build your own binary from source (never share the exe).

Limitations / honest caveats:

- No bypass is guaranteed. If the driver is loaded on a machine with a
  blocklisted/test-signed kernel, or the account gets manually reviewed, a ban
  is still possible. Read-only external is the lowest-risk *software* setup; a
  DMA card + second PC is the next step up (not implemented here).
- The driver is unsigned by default and will not load on retail Windows
  without test signing or your own certificate.
- The fallback RPM backend opens a `PROCESS_VM_READ` handle; BattlEye's handle
  sweeps can see it. Use it for testing only.
- Memory access on a live game is best-effort: addresses can change between
  patches and even between game modes.

## Disclaimer

Use only on accounts and machines you are allowed to modify. Game bans are
permanent and enforced server-side. This is educational / reverse-engineering
tooling; you accept the risk of using it online.
"# exanthos3mk" 
"# exanthos3mk" 
