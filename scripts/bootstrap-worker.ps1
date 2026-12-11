[CmdletBinding()]
param(
    [switch]$CpuOnly
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$workspaceRoot = Split-Path -Parent $projectRoot
$venvPath = Join-Path $projectRoot '.venv'
$venvPython = Join-Path $venvPath 'Scripts\python.exe'

if (-not (Test-Path -LiteralPath $venvPython)) {
    $pyLauncher = Get-Command py -ErrorAction SilentlyContinue
    if ($pyLauncher) {
        & $pyLauncher.Source -3.11 -m venv $venvPath
    } else {
        $python = Get-Command python -ErrorAction SilentlyContinue
        if (-not $python) {
            throw 'Python 3.11 was not found. Install it from python.org, then rerun this script.'
        }
        & $python.Source -m venv $venvPath
    }
}

& $venvPython -m pip install --upgrade pip

$useCuda = (-not $CpuOnly) -and [bool](Get-Command nvidia-smi -ErrorAction SilentlyContinue)
if ($useCuda) {
    Write-Host 'Installing the CUDA 13.2 PyTorch runtime.'
    & $venvPython -m pip install 'torch==2.15.0' 'torchaudio==2.11.1' --index-url 'https://download.pytorch.org/whl/cu132'
} else {
    Write-Host 'Installing the CPU PyTorch runtime.'
    & $venvPython -m pip install 'torch==2.15.0' 'torchaudio==2.11.1' --index-url 'https://download.pytorch.org/whl/cpu'
}

& $venvPython -m pip install -r (Join-Path $projectRoot 'worker\requirements.lock.txt')
& $venvPython (Join-Path $projectRoot 'worker\stem_worker.py') --self-test

$env:STEMFORGE_PYTHON = $venvPython
[Environment]::SetEnvironmentVariable('STEMFORGE_PYTHON', $venvPython, 'User')
Write-Host "Worker ready. STEMFORGE_PYTHON=$venvPython"
