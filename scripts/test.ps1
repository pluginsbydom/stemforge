[CmdletBinding()]
param(
    [switch]$RunModelSmokeTest,
    [string]$AudioFile
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$workspaceRoot = Split-Path -Parent $projectRoot
$venvPython = Join-Path $projectRoot '.venv\Scripts\python.exe'
$portablePython = Join-Path $workspaceRoot '.tools\python311\python.exe'
$python = if (Test-Path -LiteralPath $venvPython) { $venvPython } else { $portablePython }

if (-not (Test-Path -LiteralPath $python)) {
    throw 'The worker environment is missing. Run scripts/bootstrap-worker.ps1 first.'
}

& $python -m unittest discover -s (Join-Path $projectRoot 'worker\tests') -v
if ($LASTEXITCODE -ne 0) { throw 'StemForge worker tests failed.' }
& $python (Join-Path $projectRoot 'worker\stem_worker.py') --self-test
if ($LASTEXITCODE -ne 0) { throw 'StemForge worker self-test failed.' }

$buildPath = Join-Path $projectRoot 'build-ninja'
if (Test-Path -LiteralPath (Join-Path $buildPath 'CTestTestfile.cmake')) {
    $ctestCommand = Get-Command ctest -ErrorAction SilentlyContinue
    $portableCtest = Join-Path $workspaceRoot '.tools\cmake-3.31.8-windows-x86_64\bin\ctest.exe'
    $ctest = if ($ctestCommand) { $ctestCommand.Source } elseif (Test-Path -LiteralPath $portableCtest) { $portableCtest } else { $null }
    if (-not $ctest) { throw 'ctest was not found.' }
    & $ctest --test-dir $buildPath -C Release --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw 'Native tests failed.' }
}

if ($RunModelSmokeTest) {
    if ([string]::IsNullOrWhiteSpace($AudioFile) -or -not (Test-Path -LiteralPath $AudioFile -PathType Leaf)) {
        throw 'Provide -AudioFile pointing to a licensed WAV, FLAC, or MP3 file.'
    }
    $smokeRoot = Join-Path ([System.IO.Path]::GetTempPath()) ('stemforge-smoke-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $smokeRoot | Out-Null
    try {
        $request = @{
            jobId = [guid]::NewGuid().ToString()
            inputPath = (Resolve-Path -LiteralPath $AudioFile).Path
            outputDir = $smokeRoot
            model = 'htdemucs_6s'
            device = 'auto'
        } | ConvertTo-Json -Compress
        $request | & $python -u (Join-Path $projectRoot 'worker\stem_worker.py')
        if ($LASTEXITCODE -ne 0) { throw "Model smoke test failed with exit code $LASTEXITCODE." }
    } finally {
        if ((Resolve-Path -LiteralPath $smokeRoot).Path.StartsWith([System.IO.Path]::GetTempPath(), [System.StringComparison]::OrdinalIgnoreCase)) {
            Remove-Item -LiteralPath $smokeRoot -Recurse -Force
        }
    }
}
