# StemForge

StemForge is a Windows VST3 and standalone prototype that separates a local song into synchronized vocals, drums, bass, guitar, piano, and other stems. The UI stays inside JUCE while a separate Python process runs Demucs, so model loading and inference never happen on the DAW audio thread.

This folder is the independent StemForge repository. Run the commands below from this folder. The sibling TrackLens project has its own repository and build.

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

JUCE 9.0.2 is fetched by CMake. JUCE licensing and the Demucs/model/data licenses must be reviewed before distributing this project; this repository is configured only as a personal prototype.

## Set up the worker

From PowerShell:

```powershell
./scripts/bootstrap-worker.ps1
```

This creates `.venv`, installs the pinned worker dependencies, and records the interpreter in the `STEMFORGE_PYTHON` environment variable for the current shell. Model weights are downloaded by Demucs on the first separation.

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

For development, StemForge uses the worker script in this checkout. For a portable local installation, build the worker executable and install both artifacts:

```powershell
./scripts/package-worker.ps1
./scripts/install-vst3.ps1 -InstallWorker
```

## Tests

```powershell
./scripts/test.ps1
```

The Python tests cover request validation, cache identity, safe output names, manifests, and incomplete-job cleanup. The native tests cover stem naming and mixer-state defaults. A real Demucs smoke test is opt-in because it downloads a large model and may take several minutes:

```powershell
./scripts/test.ps1 -RunModelSmokeTest -AudioFile "C:\path\to\licensed-test.wav"
```

## Worker protocol

The worker reads one newline-delimited JSON request from standard input and emits NDJSON events on standard output. Logs go to standard error.

Request:

```json
{"jobId":"...","inputPath":"C:/song.wav","outputDir":"C:/cache","model":"htdemucs_6s","device":"auto"}
```

Events are `progress`, `complete`, or `error`. A complete event includes `manifestPath`, cache status, sample rate, duration, and the six stem paths. Killing the worker cancels a job; all writes occur under `.partial/<jobId>` until the cache entry is complete.
