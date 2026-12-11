# StemForge

StemForge is a free Windows and macOS VST® plugin (VST3) and standalone app that separates a local song into synchronized vocals, drums, bass, guitar, piano, and other stems. The UI stays inside JUCE while a separate Python process runs Demucs, so model loading and inference never happen on the DAW audio thread.

## Install

Download the installer, run it, then rescan plugins in your DAW.

- **[Windows](https://github.com/pluginsbydom/stemforge/releases/latest/download/StemForge-Setup.exe)**: 64-bit Windows 10 or 11. The installer is not code-signed, so Windows may warn about an unknown publisher.
- **[macOS](https://github.com/pluginsbydom/stemforge/releases/latest/download/StemForge-macOS.pkg)**: macOS 14 or newer on Apple Silicon. The installer is not signed with an Apple Developer ID, so macOS blocks it at first: open it once, then go to **System Settings > Privacy & Security** and click **Open Anyway**.

Older versions and SHA256 checksums are on the [Releases](https://github.com/pluginsbydom/stemforge/releases) page.

The first separation downloads the AI model, so it needs an internet connection. After that, your audio never leaves your computer.

## Current workflow

1. Drop a WAV, FLAC, or MP3 file onto the plugin.
2. StemForge fingerprints the file and reuses an existing compatible cache entry when possible.
3. The local worker selects CUDA when available and otherwise uses the CPU.
4. Preview the six stems with gain, mute, and solo controls.
5. Export aligned 32-bit float WAV files and drag them into FL Studio.

The preview transport is intentionally independent of the FL Studio timeline. Guitar and piano separation are experimental limitations of `htdemucs_6s`, not post-processing defects in StemForge.

## Prerequisites

- Windows 10/11 x64
- Visual Studio 2022 with **Desktop development with C++**
- CMake 3.24 or newer
- Python 3.11 x64
- Git

JUCE 9.0.2 is fetched by CMake. Run all commands from this folder.

## Set up the worker

From PowerShell:

```powershell
./scripts/bootstrap-worker.ps1
```

This creates `.venv`, installs the exact worker dependencies in `worker/requirements.lock.txt`, and records the interpreter in the `STEMFORGE_PYTHON` environment variable for the current shell. Model weights are downloaded by Demucs on the first separation.

Development builds also recognize a portable interpreter at `../.tools/python311/python.exe`; this workspace uses that fallback so no global Python installation is required.

The installed worker stores downloaded model data under `%APPDATA%/StemForge/models` and completed stem caches under `%APPDATA%/StemForge/cache`.

## Build

```powershell
./scripts/build.ps1
```

The standalone executable and VST3 bundle are placed under `build-ninja/StemForge_artefacts/Release`. Install to the standard per-user VST3 folder with:

```powershell
./scripts/install-vst3.ps1
```

For a system-wide installation, run an elevated PowerShell and add `-SystemWide`.

A normal build only runs an installed worker. To run the worker script from this checkout instead, use `./scripts/build.ps1 -DevWorker`. Never share that build.

For a local installation, build the worker executable and install both artifacts:

```powershell
./scripts/package-worker.ps1
./scripts/install-vst3.ps1 -InstallWorker
```

## Build the installer

Needs [Inno Setup 6](https://jrsoftware.org/isinfo.php) (`winget install JRSoftware.InnoSetup`) and a worker environment made by `bootstrap-worker.ps1`:

```powershell
./scripts/build-installer.ps1
```

The result is in `installer/build/out`.

## Release a version

Every push is built and tested, but nothing is released until someone starts it:

1. Raise the version in `CMakeLists.txt` and push it to `master`.
2. Run the **Release** workflow from the Actions tab, or `gh workflow run release.yml`. It builds both installers into a draft release.
3. Try the installers in a DAW, then publish the draft.

## Tests

```powershell
./scripts/test.ps1
```

The Python tests cover request validation, cache identity, safe output names, manifests, and incomplete-job cleanup. The native tests cover stem naming, the mixer and waveform reading. The build also makes `StemForgeUiSnapshot`, which draws the window in each of its states to the folder you pass it. A real Demucs smoke test is opt-in because it downloads a large model and may take several minutes:

```powershell
./scripts/test.ps1 -RunModelSmokeTest -AudioFile "C:\path\to\licensed-test.wav"
```

## macOS

Needs an Apple Silicon Mac with macOS 14 or newer, the Xcode command line tools, and `brew install cmake ninja python@3.11`. Each PowerShell script has a shell version:

```sh
./scripts/bootstrap-worker.sh
./scripts/build.sh               # add --dev-worker to run the worker from this checkout
./scripts/test.sh
./scripts/package-worker.sh
./scripts/install-vst3.sh --worker
./scripts/build-installer.sh     # makes installer/build/out/StemForge-macOS.pkg
```

The per-user VST3 goes to `~/Library/Audio/Plug-Ins/VST3`, and the worker and cache below `~/Library/Application Support/StemForge`. To remove what the installer added:

```sh
sudo rm -rf /Applications/StemForge.app /Library/Audio/Plug-Ins/VST3/StemForge.vst3 "/Library/Application Support/Plugins by Dom/StemForge"
```

## Worker protocol

The worker reads one newline-delimited JSON request from standard input and emits NDJSON events on standard output. Logs go to standard error.

Request:

```json
{"jobId":"...","inputPath":"C:/song.wav","outputDir":"C:/cache","model":"htdemucs_6s","device":"auto"}
```

Events are `progress`, `complete`, or `error`. A complete event includes `manifestPath`, cache status, sample rate, duration, and the six stem paths. Killing the worker cancels a job; all writes occur under `.partial/<jobId>` until the cache entry is complete.

## License

StemForge's source code is under the [MIT license](LICENSE). It builds with JUCE under the AGPLv3, so the built plugin, app and installer are distributed under the [AGPLv3](installer/AGPL-3.0.txt). If you want to ship a closed-source build, you need your own [JUCE license](https://juce.com/get-juce/).

**The AI model is not covered by these licenses and is for non-commercial use.** StemForge downloads `htdemucs_6s` from Hugging Face; no clear license for it has been published. [Demucs' author says](https://github.com/adefossez/demucs#license) it was trained on Meta's internal data, "which likely means CC-NC-BY".

The Familjen Grotesk font is under the [SIL Open Font License](assets/fonts/OFL.txt).

The installer includes every third-party license. VST is a registered trademark of Steinberg Media Technologies GmbH.
