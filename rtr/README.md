# Our work on top of pre:burst

Everything of ours is in this folder or in `override/`. The decompilation in `decomp/` is never edited.
No game files are ever committed. Packages made from a disc live outside the repository, in `..\rtr-pc-run`.

## Pins

| What | Where | Commit |
|---|---|---|
| pre:burst | this repository, branch `rtr` | `0ba8b3b63a12e4bfc5928b96aac95923ac08e16d` |
| pso-decomp | `decomp/` | `f6105a0e168564716390be6d03b651ec9d7ebe92` |
| sonarlib, `staging` | `..\rtr-pc-sonarlib` | `5d32c6ba0885cce87b45c624e70418d40af7164b` |

Always build with `SONARLIB_DIR` set. Without it the build takes whatever sonarlib release is newest that day.
The newest release on 2026-12-26, v0.4.0, does not build this pre:burst: `seam/camera_mouse.cpp` needs
`sl_window_set_pointer_hook`, which was only on sonarlib's `staging` branch.

## Build (Windows)

MSYS2 at `C:\msys64` with the CLANG64 packages from the main README. Then, in PowerShell, from this repository:

```powershell
$env:SONARLIB_DIR = (Resolve-Path ..\rtr-pc-sonarlib).Path
.\preburst build
.\preburst test
```

## Import a disc

```powershell
.\build\preburst-import.exe <disc.iso> ..\rtr-pc-run\<name>.pkg ..\rtr-pc-run\import-cache
```

## Run

`rtr\run.ps1 -Profile <name>` uses `..\rtr-pc-run\<name>.pkg` and keeps settings and saves in `..\rtr-pc-run\<name>`.
Everything after that goes to the game, for example `--backend sdlgpu` or `--set port.input.free_camera=true`.
