# nvforever switch (experimental)

An experimental build of the NVForever Switch port, kept apart from the main port so the two can
be tested side by side. It lives in the **`nvforever-switch`** branch of
[Lau5555/NVForever-NX](https://github.com/Lau5555/NVForever-NX) and installs to its own SD folder,
`sdmc:/switch/nvforever-switch/`, with the title **«nvforever switch»**.

> **Status: experimental, nothing is drawn yet.** This build is for measuring and debugging, not
> for playing. For the port that reaches the main menu, see [`../README.md`](../README.md)
> (branch `switch-deko3d`).

> No game data is included. To run it you need your own legal copy of Fallout: New Vegas, read
> from `sdmc:/switch/fnv-game-link/Data`.

## The goal

The main port (`switch-deko3d`) draws through Bevy's renderer, wgpu and the `wgpu_deko3d`
backend. On the console it runs at about 3–4 FPS after loading. The GPU takes only 13–17 ms per
frame, so the CPU is what limits it:
- extracting the world to the render world;
- binning;
- wgpu's per-entity command queue (924 mesh entities in Goodsprings);
- shaders compiled on the console.

**nvforever switch** keeps NVForever's simulation on Bevy's ECS exactly as it is. It replaces the
drawing with **its own renderer on deko3d**:
- no `bevy_render`, no wgpu, no naga;
- shaders compiled to `.dksh` on the PC at build time, never on the console;
- the world read directly from the ECS (`Mesh3d`, `GlobalTransform`, `ViewVisibility` and the
  materials).

The plan goes one change and one measurement at a time. It is in [`PLAN.md`](PLAN.md), in
Spanish:

| Block | What | Status |
|---|---|---|
| 1 | **Simulation only** (`NVF_SWITCH_HEADLESS=1`): the `RenderPlugin` starts with no backend, to measure what a frame costs without drawing | 🔴 in progress: the process ends about 80 s after launch (see below) |
| 2 | **Present**: open deko3d and a swapchain, clear to a color each frame | ⛔ |
| 3 | **Static world, one texture**: meshes + transforms + base texture, one fixed shader, the game's camera | ⛔ |
| 4 | **Per-cell batches**: a cell's static geometry merged per texture and alpha mode | ⛔ |
| 5 | Actors (skinning), terrain, trees and grass | ⛔ |
| 6+ | Water, sky, glow, UI (`bevy_ui`, egui) | ⛔ |

## What changes compared with `switch-deko3d`

The commits on top of `switch-deko3d` (`git log fork/switch-deko3d..nvforever-switch`):

| Commit | Change |
|---|---|
| `02e594502` | `NVF_SWITCH_HEADLESS=1`: `RenderPlugin` with `WgpuSettings { backends: None }`, so there is no render world and nothing is drawn |
| `e26dc29c6` | `PLAN.md`: the block plan and the table of materials the renderer has to read |
| `5d6565424` | The headless notice goes through `bevy::log` |
| `6f90d52e2` | Revert of the C `malloc`/`free` small-block cache (`--wrap _malloc_r/_free_r`): it ran out of memory on the console |
| `857fb141b`, `9e484a523`, `f7ac87552` | Block 1 diagnostics: each `AppExit`, what `app.run` and `run_with_args` return, the end of `Startup`, and a frame heartbeat, all written to `salida.txt` |

The CI workflow (`.github/workflows/switch.yml`) builds this branch too. It names the NRO
«nvforever switch» (`nacptool`).

## Getting the NRO

- **From CI:** open the `switch` workflow in Actions and pick the run for the `nvforever-switch`
  commit you want. Download the `nvforever-nro-<sha>` artifact. `nvforever-elf-<sha>` has the ELF
  with symbols, for crash addresses and the CPU profiler.
- **Building it yourself:** use the same steps as the main port ([`../README.md`](../README.md),
  «How to rebuild»), on a checkout of `nvforever-switch`.

## Installing it on the SD

```
sdmc:/switch/nvforever-switch/
├── nvforever.nro
├── schemas/            NVForever's schemas/ folder (same as the main port)
├── args.txt            the command line, one argument per line
├── entorno.txt         environment variables, KEY=VALUE per line (# for comments)
└── home/               created from the PC: saves/, logs/, cache/, mods/
sdmc:/switch/fnv-game-link/Data/   your game data
```

The NRO takes its folder from `argv[0]`. Each copy in another folder keeps its own home,
`args.txt`, `entorno.txt` and logs, so it does not touch the main port's
`sdmc:/switch/nvforever-dk3d/`.

`args.txt` example (loads a save directly):

```
--data
sdmc:/switch/fnv-game-link/Data
--play
--load
sdmc:/switch/nvforever-switch/home/saves/autosave.nvfsave
```

`entorno.txt` for block 1:

```
NVF_SWITCH_HEADLESS=1
NVF_PLAY_TEST_PROFILE=10
```

Remove `NVF_SWITCH_HEADLESS=1` to get the usual Bevy/wgpu renderer back in the same NRO.

**Launch it as an application**, not from the album applet: the engine needs about 3 GiB. One way
is a forwarder made with sphaira: Homebrew, X on the entry, «Install Forwarder». We used
**Address Space 39-bit** and left the other options at their defaults (3 CPU cores). Holding R on
a game also works.

## Logs and diagnostics

| File | What |
|---|---|
| `log.txt` | The whole run: `entorno.txt` and arguments, engine log, and the `[Exit]` report on the heap when the process ends |
| `home/logs/nvforever-*.log`, `events-*.jsonl` | NVForever's own run log and events, one pair per run |
| `salida.txt` | Block 1 only: how far the headless run gets (`Startup` finished, frames, `AppExit`, return values) |

## Measurements so far (main port, same console)

- About **321–359 ms per frame** in Goodsprings with the cache off: 924 meshes, 337 visible. The
  GPU takes **16.7 ms**.
- **newlib's allocator is the CPU hot spot.** Of the main thread's running time, 33 % is in
  `_free_r` and 15 % in `_malloc_r`. One worker thread spends 54 % in `_free_r`.
- The main thread is busy only about 13.5 % of the time. The rest it waits:
  - `parking::park` 51 %
  - `svcArbitrateLock` 13 %
  - thread join 11 %
  - rayon 8 %
- **Fixed:** with HDR off, Bevy tonemaps in each material's shader and binds a 17th fragment
  sampler. deko3d allows 16. The port now keeps the `Hdr` camera on Horizon (`494ef2402` in
  `switch-deko3d`).
- **Tried and reverted:** a cache for C's `malloc`/`free` (`--wrap`). It ran out of memory,
  probably because aligned blocks from deko3d's `memalign` end up in the cache and are never
  merged back.

## Known issues

- **Block 1 ends early.** About 80 s after launch, right after
  `memory budget: … no render device`, `main` returns and the app goes back to HOME. There is no
  panic, no error and no `AppExit` in the log. Commit `f7ac87552` adds the `salida.txt` heartbeat
  to find where it stops.
- With `NVF_SWITCH_HEADLESS=1` the screen stays black even while the simulation runs. That is
  expected.
- Bevy logs `Sub app did not exist when trying to add extract_resource for ClearColor`. This is
  harmless with no render world.

## Credits and license

- [NVForever](https://github.com/LootJunkieAzza/NVForever) is GPL-3, and so is everything in this
  branch.
- [bevy-horizon](https://github.com/JohnUzoka/bevy-horizon) is MIT/Apache-2.0 and keeps its own
  licenses.
- The per-cell batching idea (block 4) comes from
  [New Vitas](https://github.com/elpepi21/NVForever) (GPL-3), NVForever's PS Vita port with its own
  renderer.

---

## Resumen en español

**nvforever switch** es un build experimental del port de NVForever a la Switch, en la rama
`nvforever-switch` y en su propia carpeta de la SD, `sdmc:/switch/nvforever-switch/`. La
simulación de NVForever queda igual, sobre el ECS de Bevy. El dibujo pasa de Bevy, wgpu y
`wgpu_deko3d` a un renderer propio sobre deko3d, con los shaders compilados en la PC.

En el port principal la CPU es el cuello de botella: unos 320–360 ms por frame contra 16,7 ms de
GPU, y el allocator de newlib es lo más caro.

Todavía no dibuja nada. El bloque 1 (`NVF_SWITCH_HEADLESS=1`, la simulación sola) termina a los
~80 s sin error, y se está investigando con `salida.txt`. El plan completo está en
[`PLAN.md`](PLAN.md).
