[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [switch]$InstallWorker,
    [switch]$WorkerOnly,
    [switch]$SystemWide
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$workspaceRoot = Split-Path -Parent $projectRoot
$sourceVst = Join-Path $projectRoot "build-ninja\StemForge_artefacts\$Configuration\VST3\StemForge.vst3"
$vstRoot = if ($SystemWide) { 'C:\Program Files\Common Files\VST3' } else { Join-Path $env:LOCALAPPDATA 'Programs\Common\VST3' }
$targetVst = Join-Path $vstRoot 'StemForge.vst3'

if (-not $WorkerOnly) {
    if (-not (Test-Path -LiteralPath $sourceVst)) {
        throw "Built VST3 not found at $sourceVst. Run scripts/build.ps1 first."
    }
    New-Item -ItemType Directory -Path $vstRoot -Force | Out-Null
    if (Test-Path -LiteralPath $targetVst) {
        Remove-Item -LiteralPath $targetVst -Recurse -Force
    }
    Copy-Item -LiteralPath $sourceVst -Destination $targetVst -Recurse
    Write-Host "Installed VST3: $targetVst"
}

if ($InstallWorker -or $WorkerOnly) {
    $sourceWorker = Join-Path $projectRoot 'worker\dist\stem_worker'
    if (-not (Test-Path -LiteralPath (Join-Path $sourceWorker 'stem_worker.exe'))) {
        throw 'Packaged worker not found. Run scripts/package-worker.ps1 first.'
    }
    $workerDirectory = Join-Path $env:APPDATA 'StemForge\worker'
    New-Item -ItemType Directory -Path $workerDirectory -Force | Out-Null
    foreach ($item in 'stem_worker.exe', '_internal') {
        $target = Join-Path $workerDirectory $item
        if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Recurse -Force }
        Copy-Item -LiteralPath (Join-Path $sourceWorker $item) -Destination $target -Recurse
    }
    Write-Host "Installed worker: $workerDirectory\stem_worker.exe"
}
