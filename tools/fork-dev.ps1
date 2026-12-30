param(
    [ValidateSet('Check', 'Configure', 'Build')][string]$Action = 'Check',
    [string]$BuildDirectory = (Join-Path $env:USERPROFILE 'Documents\ChatGPT\Media\build\validation\starfox-fork'),
    [ValidateRange(1, 16)][int]$Jobs = 2
)
$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path $PSScriptRoot -Parent
$buildRoot = [IO.Path]::GetFullPath($BuildDirectory)

function Invoke-Checked([string]$Program, [string[]]$Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program failed with exit code $LASTEXITCODE" }
}

# This helper never deletes previous work or launches a visible game.
$volume = [IO.DriveInfo]::new([IO.Path]::GetPathRoot($buildRoot))
if ($volume.AvailableFreeSpace -lt 20GB) { throw 'Keep at least 20 GiB free before building.' }
if (Test-Path -LiteralPath $buildRoot) {
    $usage = (Get-ChildItem -LiteralPath $buildRoot -File -Recurse | Measure-Object Length -Sum).Sum
    if ($usage -gt 1GB) { throw 'Validation scratch exceeds the existing 1 GiB budget; review it before continuing.' }
}

Push-Location $repoRoot
try {
    if ($Action -eq 'Check') {
        $checks = Join-Path $buildRoot 'baseline'
        Invoke-Checked cmake @('-S', 'tests/fork-baseline', '-B', $checks, '-G', 'Visual Studio 17 2022', '-A', 'x64')
        Invoke-Checked cmake @('--build', $checks, '--config', 'Release', '--parallel', "$Jobs")
        Invoke-Checked ctest @('--test-dir', $checks, '-C', 'Release', '--output-on-failure')
    } else {
        $runtime = Join-Path $buildRoot 'runtime'
        if ($Action -eq 'Configure' -or -not (Test-Path -LiteralPath (Join-Path $runtime 'CMakeCache.txt'))) {
            Invoke-Checked cmake @('--preset', 'fork-windows', '-B', $runtime)
        }
        if ($Action -eq 'Build') {
            Invoke-Checked cmake @('--build', $runtime, '--config', 'Release', '--target', 'starfox_pc', '--parallel', "$Jobs")
        }
    }
} finally { Pop-Location }
