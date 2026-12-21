[CmdletBinding()]
param([Parameter(Mandatory)][string]$OutputDirectory)

$ErrorActionPreference = 'Stop'
$compiler = Join-Path $env:WINDIR 'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
if (!(Test-Path -LiteralPath $compiler)) {
    throw 'The Windows .NET Framework x64 compiler is required to rebuild the launcher.'
}
$target = New-Item -Path $OutputDirectory -ItemType Directory -Force
$binary = Join-Path $target.FullName 'Open-OVA-Map-Beta.exe'
& $compiler /nologo /target:exe /platform:x64 /optimize+ /warnaserror "/out:$binary" (Join-Path $PSScriptRoot 'OpenMapBeta.cs')
if ($LASTEXITCODE) { exit $LASTEXITCODE }
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'Open-OVA-Map-Beta.cmd') -Destination $target.FullName
