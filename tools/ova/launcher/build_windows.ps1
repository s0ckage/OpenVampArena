param([Parameter(Mandatory)][string] $OutputDirectory)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root=(Resolve-Path (Join-Path $PSScriptRoot '../../..')).Path
$output=[IO.Path]::GetFullPath($OutputDirectory)
if(Test-Path -LiteralPath $output){throw 'Provide a new launcher build directory.'}
$null=New-Item -ItemType Directory $output
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$install=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(!$install){throw 'Visual C++ build tools are required.'}
$vars=Join-Path $install 'VC/Auxiliary/Build/vcvars64.bat'
$dll=Join-Path $root 'code/libsdl/windows/mingw/lib64/SDL264.dll'
$source=Join-Path $PSScriptRoot 'launcher.c'
$browser=Join-Path $PSScriptRoot 'server_browser.c'
$master=Join-Path $PSScriptRoot 'master_browser.c'
$worker=Join-Path $PSScriptRoot 'ql_worker.c'
$includes=Join-Path $root 'code/libsdl/include/SDL2'
$assetDir=Join-Path $PSScriptRoot 'assets'
$icon=Join-Path $root 'code/win32/openvamparena.ico'
$versionDefinition=Select-String -LiteralPath $source -Pattern '^#define VERSION "(\d+\.\d+\.\d+(?:\.\d+)?)"$'
if(!$versionDefinition){throw 'Cannot find the launcher version.'}
$version=$versionDefinition.Matches[0].Groups[1].Value
$numericVersion=$version.Replace('.',',')
if ($version.Split('.').Length -eq 3) { $numericVersion += ',0' }
@"
#include <winresrc.h>
101 ICON "$($icon.Replace('\','/'))"
1 VERSIONINFO
FILEVERSION $numericVersion
PRODUCTVERSION $numericVersion
FILEOS VOS_NT_WINDOWS32
FILETYPE VFT_APP
BEGIN
    BLOCK "StringFileInfo"
    BEGIN
        BLOCK "040904B0"
        BEGIN
            VALUE "FileDescription", "OpenVampArena Launcher"
            VALUE "FileVersion", "$version"
            VALUE "ProductName", "OpenVampArena"
            VALUE "ProductVersion", "$version"
        END
    END
    BLOCK "VarFileInfo"
    BEGIN
        VALUE "Translation", 0x0409, 1200
    END
END
"@ | Set-Content -Encoding ascii "$output/launcher.rc"
$commands=@"
@echo off
call "$vars" >nul
if errorlevel 1 exit /b 1
dumpbin /nologo /exports "$dll" > "$output\sdl-exports.txt"
if errorlevel 1 exit /b 1
"@
$commands | Set-Content -Encoding ascii (Join-Path $output 'exports.cmd')
& cmd.exe /d /c (Join-Path $output 'exports.cmd')
if($LASTEXITCODE){throw 'Cannot read SDL exports.'}
@('LIBRARY SDL264.dll','EXPORTS') + @(Get-Content "$output/sdl-exports.txt" | ForEach-Object {
    if($_ -match '^\s+\d+\s+[A-Fa-f0-9]+\s+[A-Fa-f0-9]+\s+(SDL_[A-Za-z0-9_]+)\s*$'){$matches[1]}
}) | Set-Content -Encoding ascii "$output/SDL264.def"
@"
@echo off
call "$vars" >nul
if errorlevel 1 exit /b 1
lib /nologo /def:"$output\SDL264.def" /machine:x64 /out:"$output\SDL264.lib"
if errorlevel 1 exit /b 1
rc /nologo /fo"$output\launcher.res" "$output\launcher.rc"
if errorlevel 1 exit /b 1
cl /nologo /c /std:c11 /O2 /I"$includes" /Fo"$output\server_browser.obj" "$browser"
if errorlevel 1 exit /b 1
cl /nologo /c /std:c11 /O2 /I"$includes" /Fo"$output\master_browser.obj" "$master"
if errorlevel 1 exit /b 1
cl /nologo /c /std:c11 /O2 /D_WIN32_WINNT=0x0601 /Fo"$output\ql_worker.obj" "$worker"
if errorlevel 1 exit /b 1
cl /nologo /std:c11 /O2 /D_WIN32_WINNT=0x0601 /I"$includes" /Fo"$output\launcher.obj" /Fe"$output\openvamparena-launcher.x64.exe" "$source" "$output\launcher.res" "$output\SDL264.lib" "$output\server_browser.obj" "$output\master_browser.obj" "$output\ql_worker.obj" ws2_32.lib advapi32.lib shell32.lib ole32.lib user32.lib comdlg32.lib delayimp.lib /link /subsystem:windows /entry:mainCRTStartup /DELAYLOAD:SDL264.dll
"@ | Set-Content -Encoding ascii "$output/compile.cmd"
& cmd.exe /d /c "$output/compile.cmd"
if($LASTEXITCODE){throw 'Launcher compilation failed.'}
Copy-Item -LiteralPath $dll -Destination "$output/SDL264.dll"
Copy-Item -LiteralPath $assetDir -Destination "$output/launcher-assets" -Recurse
