#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

[ -x .venv/bin/python ] || { echo "Run scripts/bootstrap-worker.sh first." >&2; exit 1; }

.venv/bin/python -m PyInstaller --noconfirm --clean --onedir --name stem_worker \
    --distpath worker/dist --workpath worker/build --specpath worker \
    --collect-all demucs worker/stem_worker.py
worker/dist/stem_worker/stem_worker --import-self-test

echo "Packaged worker: worker/dist/stem_worker"
