[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$workspaceRoot = Split-Path -Parent $projectRoot
$venvPython = Join-Path $projectRoot '.venv\Scripts\python.exe'
$portablePython = Join-Path $workspaceRoot '.tools\python311\python.exe'
$python = if (Test-Path -LiteralPath $venvPython) { $venvPython } else { $portablePython }
$worker = Join-Path $projectRoot 'worker\stem_worker.py'
$dist = Join-Path $projectRoot 'worker\dist'
$work = Join-Path $projectRoot 'worker\build'

if (-not (Test-Path -LiteralPath $python)) {
    throw 'The worker environment is missing. Run scripts/bootstrap-worker.ps1 first.'
}

# One folder, not one file: a one-file worker unpacks itself to %TEMP% on every run and leaves that there when cancelled.
& $python -m PyInstaller --noconfirm --clean --onedir --name stem_worker `
    --distpath $dist --workpath $work --specpath (Join-Path $projectRoot 'worker') `
    --collect-all demucs $worker
if ($LASTEXITCODE -ne 0) { throw 'Worker packaging failed.' }
& (Join-Path $dist 'stem_worker\stem_worker.exe') --import-self-test
if ($LASTEXITCODE -ne 0) { throw 'The packaged worker self-test failed.' }

Write-Host "Packaged worker: $dist\stem_worker"
