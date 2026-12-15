#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

plugins="$HOME/Library/Audio/Plug-Ins/VST3"
mkdir -p "$plugins"
rm -rf "$plugins/StemForge.vst3"
ditto "build-ninja/StemForge_artefacts/Release/VST3/StemForge.vst3" "$plugins/StemForge.vst3"
echo "Installed VST3: $plugins/StemForge.vst3"

if [ "${1:-}" = "--worker" ]; then
    worker="$HOME/Library/Application Support/StemForge/worker"
    rm -rf "$worker"
    ditto worker/dist/stem_worker "$worker"
    echo "Installed worker: $worker/stem_worker"
fi
