[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string] $OutputDirectory,
    [string] $WindowsSdkVersion = '10.0.26100.0',
    [ValidateSet('20/40', '40/40', '50/40', '50/50', '60/60', '100/50', '100/100', '125/125')]
    [string] $NetcodeProfile,
    [ValidateSet(25000, 50000, 75000, 100000)]
    [int] $NetRate,
    [ValidateSet(100, 125, 150)]
    [int] $NetClientPackets,
    [ValidateSet(1, 2)]
    [int] $NetPacketDup,
    [switch] $OwnerTest,
    [switch] $DisableLocalQuakeLive,
    [string] $QLPythonRuntime,
    [string] $MapgenPythonArchive,
    [string] $BetaAssetDirectory,
    [string] $BetaQvmDirectory
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($QLPythonRuntime -and $MapgenPythonArchive) {
    throw 'Choose one Python runtime for tools/ova/python.'
}
if ($DisableLocalQuakeLive -and ($OwnerTest -or $QLPythonRuntime)) {
    throw 'A build without the local Quake Live provider cannot bundle the owner-test provider or its Python runtime.'
}
$source = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
if (!$NetcodeProfile) {
    $header = Get-Content -Raw -LiteralPath (Join-Path $source 'code/qcommon/ova_net_profile.h')
    $tick = [regex]::Match($header, '(?m)^#define OVA_NET_TICK_HZ ([0-9]+)\r?$').Groups[1].Value
    $snapshots = [regex]::Match($header, '(?m)^#define OVA_NET_SNAPSHOT_HZ ([0-9]+)\r?$').Groups[1].Value
    if (!$tick -or !$snapshots) { throw 'Cannot read the default OVA network profile.' }
    $NetcodeProfile = "$tick/$snapshots"
}
$projects = Join-Path $source 'code\win32\msvc2017'
$vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if ($LASTEXITCODE -or -not $vs) { throw 'Visual Studio with the x64 C++ toolchain is required.' }
$msbuild = Join-Path $vs 'MSBuild\Current\Bin\amd64\MSBuild.exe'
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Use a fresh output directory for each build.' }
$output = (New-Item -ItemType Directory -Path $OutputDirectory -Force).FullName
$binary = (New-Item -ItemType Directory -Path (Join-Path $output 'bin')).FullName
$shaders = (New-Item -ItemType Directory -Path (Join-Path $output 'shaders')).FullName
$layout = Join-Path $output 'layout.props'
$qlDefine = if ($OwnerTest) { 'OVA_QL_OWNER_TEST=1;' } else { '' }
if ($DisableLocalQuakeLive) { $qlDefine = 'OVA_DISABLE_LOCAL_QL=1;' }
$tickHz, $snapshotHz = $NetcodeProfile -split '/'
$header = Get-Content -Raw -LiteralPath (Join-Path $source 'code/qcommon/ova_net_profile.h')
if (!$NetRate) { $NetRate = [int][regex]::Match($header, '(?m)^#define OVA_NET_RATE ([0-9]+)\r?$').Groups[1].Value }
if (!$NetClientPackets) { $NetClientPackets = [int][regex]::Match($header, '(?m)^#define OVA_NET_CLIENT_PACKETS ([0-9]+)\r?$').Groups[1].Value }
if (!$NetPacketDup) { $NetPacketDup = [int][regex]::Match($header, '(?m)^#define OVA_NET_PACKET_DUP ([0-9]+)\r?$').Groups[1].Value }
@(
    '<Project xmlns="http://schemas.microsoft.com/developer/msbuild/2003">'
    '  <PropertyGroup>'
    '    <OutDir>$(OvaBuildRoot)\bin\</OutDir>'
    '    <IntDir>$(OvaBuildRoot)\obj\$(MSBuildProjectName)\</IntDir>'
    '  </PropertyGroup>'
    '  <ItemDefinitionGroup>'
    '    <ClCompile>'
    "      <PreprocessorDefinitions>$($qlDefine)OVA_NET_TICK_HZ=$tickHz;OVA_NET_SNAPSHOT_HZ=$snapshotHz;OVA_NET_RATE=$NetRate;OVA_NET_CLIENT_PACKETS=$NetClientPackets;OVA_NET_PACKET_DUP=$NetPacketDup;%(PreprocessorDefinitions)</PreprocessorDefinitions>"
    '    </ClCompile>'
    '    <Link><AdditionalOptions>/PDBALTPATH:%_PDB% %(AdditionalOptions)</AdditionalOptions></Link>'
    '  </ItemDefinitionGroup>'
    '</Project>'
) | Set-Content -Encoding utf8NoBOM -LiteralPath $layout

[xml]$gl2Project = Get-Content -Raw -LiteralPath (Join-Path $projects 'renderer2.vcxproj')
$compileItems = $gl2Project.SelectNodes("//*[local-name()='ClCompile'][@Include]")
$generatedShaders = @($compileItems | Where-Object Include -like 'build\dynamic\renderer2\*.c')
if (!$generatedShaders) { throw 'Could not resolve the upstream OpenGL 2 shader sources.' }
foreach ($item in $generatedShaders) {
    $name = [IO.Path]::GetFileNameWithoutExtension($item.Include)
    $lines = Get-Content -LiteralPath (Join-Path $source "code\renderer2\glsl\$name.glsl")
    $quoted = foreach ($line in $lines) {
        '"' + $line.Replace('\', '\\').Replace([string][char]9, '\t').Replace('"', '\"') + '\n"'
    }
    @("const char *fallbackShader_$name =", $quoted, ';') |
        Set-Content -LiteralPath (Join-Path $shaders "$name.c") -Encoding ascii
}

foreach ($project in 'renderer', 'renderer2', 'renderervk', 'quake3e', 'quake3e-ded') {
    $log = Join-Path $output "$project.log"
    $arguments = @(
        (Join-Path $projects "$project.vcxproj"), '/nologo', '/m:4', '/nr:false', '/v:quiet',
        "/flp:logfile=$log;verbosity=normal", '/p:Configuration=Release', '/p:Platform=x64',
        '/p:PlatformToolset=v143', "/p:WindowsTargetPlatformVersion=$WindowsSdkVersion",
        "/p:ForceImportBeforeCppTargets=$layout", "/p:OvaBuildRoot=$output",
        '/p:OvaDynamicRenderers=true', "/p:OvaShaderDirectory=$shaders"
    )
    if ($project -in 'renderer', 'renderer2', 'renderervk') {
        $arguments += '/p:OvaRendererModule=true'
    }
    & $msbuild @arguments
    if ($LASTEXITCODE) { throw "$project failed. See $log." }
}

$artifacts = 'openvamparena.x64.exe', 'openvamparena.ded.x64.exe',
    'openvamparena_opengl_x86_64.dll', 'openvamparena_opengl2_x86_64.dll', 'openvamparena_vulkan_x86_64.dll'
if (!$DisableLocalQuakeLive) {
    $qlTools = New-Item -ItemType Directory -Path (Join-Path $binary 'tools/ova') -Force
    $qlScripts = Get-ChildItem -LiteralPath $PSScriptRoot -File | Where-Object {
        $_.Name -like 'author_motion_profile_*.py' -or $_.Name -like 'retarget_*.json' -or $_.Name -in @(
            'author_local_taunts.py', 'prepare_local_assets.py', 'prepare_local_maps.py', 'local_map_layout.json', 'prepare_local_hq.py', 'prepare_hq_models.py',
            'prepare_ql_weapon_materials.py', 'audit_map_resources.py',
            'local_asset_cache.py', 'local_finger_taunts.py', 'prepare_taunt_model.py', 'author_oa_taunt_model.py', 'author_major_taunts.py', 'md3_clips.py', 'reduce_player_md3.py',
            'author_local_articulated.py', 'author_local_offensive.py', 'approved_come_here.py', 'bake_articulated_motion.py', 'torso_motion.py', 'torso_motion_reference.json', 'repair_taunt_edges.py', 'come_here_controls.json', 'taunt_lod_transfer.py', 'author_local_come_here.py', 'md3_articulation.py', 'md3_motion_bind.py', 'rigid_motion.py', 'taunt_choreography.py', 'audit_md3_motion.py', 'approved_articulated_motion.py', 'articulated_offensive_motion.py', 'ARTICULATED_MOTION_PROVENANCE.md')
    }
    $qlScripts | Copy-Item -Destination $qlTools.FullName
    $artifacts += @($qlScripts | ForEach-Object { 'tools/ova/' + $_.Name })
    $reference = 'references/torso-motion-reference.md3'
    $null = New-Item -ItemType Directory -Path (Join-Path $qlTools.FullName 'references') -Force
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $reference) -Destination (Join-Path $qlTools.FullName $reference)
    $artifacts += "tools/ova/$reference"
}
if ($MapgenPythonArchive) {
    $mapgenPath = 'tools/ova/mapgen'
    $archive = (Resolve-Path -LiteralPath $MapgenPythonArchive).Path
    $catalogue = Get-Content -Raw -LiteralPath (Join-Path $source "$mapgenPath/config/python.json") | ConvertFrom-Json
    if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $catalogue.sha256) {
        throw 'The map generator Python archive does not match its pinned SHA-256.'
    }
    $portableRuntime = New-Item -ItemType Directory -Path (Join-Path $binary 'tools/ova/python') -Force
    Expand-Archive -LiteralPath $archive -DestinationPath $portableRuntime.FullName
    $mapgenFiles = & git -C $source ls-files -- "$mapgenPath/src" "$mapgenPath/config" "$mapgenPath/integration" `
        "$mapgenPath/LICENSE.txt" "$mapgenPath/RANDOM-MAPS.md"
    if ($LASTEXITCODE -or !$mapgenFiles) { throw 'Could not enumerate the map generator source and data.' }
    foreach ($path in $mapgenFiles) {
        $destination = Join-Path $binary $path
        $null = New-Item -ItemType Directory -Path (Split-Path -Parent $destination) -Force
        Copy-Item -LiteralPath (Join-Path $source $path) -Destination $destination
    }
    $artifacts += $mapgenFiles
} elseif ($QLPythonRuntime) {
    if (!$OwnerTest) { throw 'Bundle the local Quake Live runtime only for a private Owner Test build.' }
    $runtime = (Resolve-Path -LiteralPath $QLPythonRuntime).Path
    $portableRuntime = New-Item -ItemType Directory -Path (Join-Path $qlTools.FullName 'python')
    $runtimeFiles = @(
        'python.exe', 'python3.dll', 'vcruntime140.dll', 'vcruntime140_1.dll', 'LICENSE.txt'
    )
    $versionDll = @(Get-ChildItem -LiteralPath $runtime -File | Where-Object Name -match '^python3[0-9]{2}\.dll$')
    if ($versionDll.Count -ne 1) { throw 'Use the tools directory of one official x64 CPython NuGet runtime.' }
    $runtimeFiles += $versionDll[0].Name
    foreach ($name in $runtimeFiles) {
        Copy-Item -LiteralPath (Join-Path $runtime $name) -Destination $portableRuntime.FullName
    }
    foreach ($name in 'Lib', 'DLLs') {
        $destination = Join-Path $portableRuntime.FullName $name
        & robocopy (Join-Path $runtime $name) $destination /E /XJ /XD __pycache__ site-packages test tests /NJH /NJS /NFL /NDL /NP
        if ($LASTEXITCODE -ge 8) { throw "Could not stage CPython $name (Robocopy code $LASTEXITCODE)." }
    }
}
if ($QLPythonRuntime -or $MapgenPythonArchive) {
    & (Join-Path $portableRuntime.FullName 'python.exe') -I -B -c 'import struct, sys, zipfile; sys.exit(not (sys.version_info >= (3, 11) and struct.calcsize("P") == 8))'
    if ($LASTEXITCODE) { throw 'The packaged CPython runtime must support isolated x64 Python 3.11 or newer.' }
    $artifacts += @(Get-ChildItem -LiteralPath $portableRuntime.FullName -File -Recurse | ForEach-Object {
        $_.FullName.Substring($binary.Length + 1).Replace('\', '/')
    })
}
$licenseDir = New-Item -ItemType Directory -Path (Join-Path $binary 'LICENSES')
Copy-Item -LiteralPath (Join-Path $source 'code/thirdparty/bearssl/LICENSE.txt') -Destination (Join-Path $licenseDir 'BearSSL.txt')
$artifacts += 'LICENSES/BearSSL.txt'
$launcherRecipe = Join-Path $PSScriptRoot 'launcher/build_windows.ps1'
if ((Test-Path -LiteralPath $launcherRecipe -PathType Leaf) -and !$BetaAssetDirectory -and !$BetaQvmDirectory) {
    $launcherBuild = Join-Path $output 'launcher'
    & $launcherRecipe -OutputDirectory $launcherBuild | Out-Null
    foreach ($name in 'openvamparena-launcher.x64.exe', 'SDL264.dll', 'launcher-assets') {
        Copy-Item -LiteralPath (Join-Path $launcherBuild $name) -Destination $binary -Recurse
    }
    $artifacts += 'openvamparena-launcher.x64.exe', 'SDL264.dll'
    # Use the game's bundled Vorbis decoder and SDL import library.
    $soundRecipe = Join-Path $launcherBuild 'audio.cmd'
    @"
@echo off
call "$vs\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c11 /O2 /MT /LD /I"$source\code\libsdl\include\SDL2" /I"$source\code\libvorbis\include" /I"$source\code\libogg\include" /Fo"$launcherBuild\weapon_audio.obj" /Fe"$binary\ova-audition.x64.dll" "$PSScriptRoot\launcher\weapon_audio.c" "$binary\libvorbis.lib" "$binary\libogg.lib" "$launcherBuild\SDL264.lib" /link /IMPLIB:"$launcherBuild\ova-audition.lib"
"@ | Set-Content -Encoding ascii -LiteralPath $soundRecipe
    & $soundRecipe
    if ($LASTEXITCODE) { throw 'Weapon preview audio build failed.' }
    $artifacts += 'ova-audition.x64.dll'

    $profileMigration = 'tools/ova/copy_legacy_profile.py'
    $null = New-Item -ItemType Directory -Path (Join-Path $binary 'tools/ova') -Force
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'launcher/copy_legacy_profile.py') -Destination (Join-Path $binary $profileMigration)
    $artifacts += $profileMigration
    $artifacts += @(Get-ChildItem -LiteralPath (Join-Path $binary 'launcher-assets') -File | ForEach-Object {
        'launcher-assets/' + $_.Name
    })
}
$manifest = foreach ($name in $artifacts) {
    $file = Get-Item -LiteralPath (Join-Path $binary $name)
    [ordered]@{ path = $name; bytes = $file.Length; sha256 = (Get-FileHash $file.FullName).Hash.ToLowerInvariant() }
}
$revision = & git -C $source rev-parse HEAD
if ($LASTEXITCODE) { throw 'Cannot identify the source revision.' }
$changes = & git -C $source status --porcelain
if ($LASTEXITCODE) { throw 'Cannot identify the source worktree state.' }
[ordered]@{
    source = $revision
    worktreeChanges = @($changes)
    platform = 'windows-x86_64'
    ownerQLTest = [bool]$OwnerTest
    localQuakeLiveImport = !$DisableLocalQuakeLive
    netcodeProfile = $NetcodeProfile
    netRate = $NetRate
    netClientPackets = $NetClientPackets
    netPacketDup = $NetPacketDup
    windowsSdk = $WindowsSdkVersion
    msbuildVersion = (Get-Item -LiteralPath $msbuild).VersionInfo.ProductVersion
    artifacts = @($manifest)
} | ConvertTo-Json -Depth 4 | Set-Content -Encoding utf8NoBOM -LiteralPath (Join-Path $output 'BUILD.json')
if ($BetaAssetDirectory -or $BetaQvmDirectory) {
    if (!$OwnerTest -or !$BetaAssetDirectory -or !$BetaQvmDirectory) {
        throw 'Fixed Beta staging requires OwnerTest, BetaAssetDirectory and BetaQvmDirectory.'
    }
    & (Join-Path $PSScriptRoot 'stage_windows_beta.ps1') -BuildDirectory $output -AssetDirectory $BetaAssetDirectory -QvmDirectory $BetaQvmDirectory
} else {
    Write-Output $binary
}

