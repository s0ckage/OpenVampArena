[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $Build,
    [string] $ReferenceDirectory = (Join-Path $PSScriptRoot 'quick-benchmark-reference'),
    [string] $OutputDirectory = (Join-Path ([IO.Path]::GetTempPath()) 'OVA-QuickBenchmark'),
    [string] $Baseline,
    [string[]] $CalibrationRun,
    [ValidateRange(1,9)][int[]] $Test,
    [string] $Python
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$buildPath = (Resolve-Path -LiteralPath $Build).Path
$referencePath = (Resolve-Path -LiteralPath $ReferenceDirectory).Path
if (!$Baseline) {
    $candidateBaseline = Join-Path $referencePath 'qualified-baseline.json'
    if (Test-Path -LiteralPath $candidateBaseline -PathType Leaf) { $Baseline = $candidateBaseline }
}
if (!$Python) {
    $packagedPython = Join-Path $buildPath 'tools/ova/python/python.exe'
    if (Test-Path -LiteralPath $packagedPython -PathType Leaf) { $Python = $packagedPython }
    else {
        $command = Get-Command python.exe -ErrorAction SilentlyContinue
        if (!$command) { throw 'Python 3.11 or newer is required. Pass -Python or use an extracted client.' }
        $Python = $command.Source
    }
}
$adapter = @(Get-CimInstance Win32_VideoController | Where-Object { $_.Name -match '^AMD Radeon RX 5700$' -and $_.Status -eq 'OK' })
if ($adapter.Count -ne 1) { throw 'An active AMD Radeon RX 5700 is required.' }
$arguments = @(
    (Join-Path $PSScriptRoot 'quick_benchmark.py'), '--build', $buildPath,
    '--reference', $referencePath, '--output', [IO.Path]::GetFullPath($OutputDirectory),
    '--gpu', $adapter[0].Name, '--driver', $adapter[0].DriverVersion
)
if ($Baseline) { $arguments += @('--baseline', (Resolve-Path -LiteralPath $Baseline).Path) }
foreach ($run in $CalibrationRun) { $arguments += @('--calibration', (Resolve-Path -LiteralPath $run).Path) }
foreach ($number in $Test) { $arguments += @('--test', $number.ToString('00')) }
& $Python @arguments
exit $LASTEXITCODE
