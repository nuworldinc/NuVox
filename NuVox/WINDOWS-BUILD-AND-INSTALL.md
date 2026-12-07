# NuVox on Windows — build & install note

**Status (Dec 6, 2026): the Windows build is READY to build, but no Windows
binary exists yet.** Victor tried two genuine ways to build it from the
team's Linux machine and both are blocked by the machine, not by the plugin
code (details at the bottom). The project in
`pro-tools-plugin-src/NuVox` is fully set up for Windows — the moment it is
built on a Windows machine (or a Windows cloud build), you get a working
`NuVox.vst3` and a standalone `NuVox.exe`. Nothing about the sound changes:
it is the exact same v1.0.1 code Duke verified on Linux, including the
startup learning fix.

## Build it on Windows (about 10 minutes)

You need: a Windows PC with **Visual Studio 2022** and its
"Desktop development with C++" workload installed (free Community edition
is fine — it provides the compiler and the Windows SDK).

1. Copy the `pro-tools-plugin-src` folder to the Windows PC (it contains
   both `NuVox` and the `JUCE` folder next to it — keep them side by side).
2. Open PowerShell in the `NuVox` folder and run:

   ```powershell
   .\build-windows.ps1
   ```

   (That script is in the project. It configures with Visual Studio and
   builds the Release VST3 + standalone.)
3. The build produces:
   - `build-windows\NuVox_artefacts\Release\VST3\NuVox.vst3`
   - `build-windows\NuVox_artefacts\Release\Standalone\NuVox.exe`

## Install the VST3 on Windows

Copy the **whole `NuVox.vst3` folder** to:

```
C:\Program Files\Common Files\VST3
```

Then rescan plugins in your DAW. The standalone `NuVox.exe` needs no
install — just run it.

## Use it inside Pro Tools (the PatchWork wrapper)

Pro Tools only loads AAX plugins, and NuVox is VST3 — so inside Pro Tools
it runs inside **Blue Cat's PatchWork** (an AAX plugin that hosts VST3
plugins). Once PatchWork is installed in Pro Tools:

1. Open your session and pick the vocal track.
2. Click an empty insert slot → **plug-in → Other → Blue Cat PatchWork**.
3. In PatchWork, click an empty slot in its grid → **Load VST3 Plug-in…**
   and choose `NuVox` (it scans the standard VST3 folder above).
4. NuVox opens inside PatchWork. Set Attenuation ~50, Ambience ~25 to
   start, and dial by ear.
5. Save the PatchWork preset if you want the same setup every session.

In any other Windows DAW (Reaper, Ableton, FL Studio, Cubase…) the VST3
loads directly — no wrapper needed.

## Why there is no Windows .vst3 in this folder yet (the honest version)

Victor attempted the cross-build from the team's Linux machine two ways:

1. **MinGW-w64 cross-compiler** — blocked by JUCE itself: JUCE 8 (the
   framework version this project uses) has **removed MinGW support**
   (its headers say so outright: "Support for MinGW has been removed"),
   and its Windows code no longer compiles under MinGW. Two smaller gaps
   were fixed along the way (a missing `<cstring>` include and the
   Direct2D 1.3 headers Ubuntu's MinGW package lacks — unmodified upstream
   copies are in `pro-tools-plugin-src/mingw-headers-overlay`), but the
   remaining errors are inside JUCE's own Windows/MinGW code paths.
2. **clang-cl + Microsoft's own headers/libraries (the route JUCE 8
   supports)** — clang-cl itself is installed and working here, but the
   Microsoft CRT + Windows SDK files can only be fetched from Microsoft's
   servers, and this machine's network proxy breaks the secure download
   the fetch tool (xwin) needs. The files cannot be pulled down from here.

**What unblocks it, any one of these:**
- Run the build on any Windows machine with Visual Studio 2022
  (steps above — the project is ready, `build-windows.ps1` does it), or
- A cloud Windows build (e.g. a GitHub Actions `windows-latest` run of the
  same commands), or
- Give this Linux machine a network route that can download from
  Microsoft's servers, and Victor finishes the clang-cl cross-build
  (toolchain file already written: `NuVox/cmake/clang-cl-x64.cmake`).

**Verification note:** because no Windows binary was produced, there is
nothing Windows-side for Duke to run or test yet. When one is built, the
DSP is the identical v1.0.1 source Duke verified on Linux (all 8 bench
checks + the silent-head startup test); a Windows build should still get a
load-and-listen check in PatchWork/Pro Tools before it's trusted, since
that step can't be done from here.
