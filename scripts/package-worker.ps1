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

& $python -m PyInstaller --noconfirm --clean --onefile --name stem_worker `
    --distpath $dist --workpath $work --specpath (Join-Path $projectRoot 'worker') `
    --collect-all demucs $worker

Write-Host "Packaged worker: $dist\stem_worker.exe"
