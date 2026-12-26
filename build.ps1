# Builds the loader and the city extension. Needs Visual Studio 2022 Build Tools (C++).
# Construit le chargeur et l'extension de la ville.
#   powershell -ExecutionPolicy Bypass -File build.ps1
$ErrorActionPreference = 'Stop'
$w = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = if (Test-Path $w) { & $w -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath }
if (-not $vs) { throw 'Visual Studio C++ tools not found.' }
$l = "$PSScriptRoot\loader\source"; $x = "$PSScriptRoot\city_extension\source"; $t = "$PSScriptRoot\third_party\vise"; $b = "$PSScriptRoot\build"; $o = "$b\obj"
New-Item -ItemType Directory -Force "$o\ext", "$b\mods\_chargeur", "$b\mods\BMW_M5_E60\extension" | Out-Null
$c = '/nologo /std:c++20 /O2 /EHsc /MT /W4 /WX /permissive- /utf-8 /DNDEBUG /Zc:threadSafeInit-'
$cmd = @('@echo off', "call `"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>nul", "cd /d `"$o`"",
    "cl /nologo /std:c++20 /O1 /Oi- /GS- /W4 /WX /utf-8 /c `"$l\porte.cpp`" || exit /b 1",
    "link /nologo /DLL /NODEFAULTLIB /ENTRY:entree /DYNAMICBASE /HIGHENTROPYVA /SUBSYSTEM:WINDOWS /Brepro porte.obj /OUT:`"$b\rpcrt4.dll`" /IMPLIB:porte.lib /DEF:`"$l\porte.def`" || exit /b 1",
    "cl $c /LD `"$l\chargeur.cpp`" `"$l\fusion.cpp`" `"$l\jeu.cpp`" `"$l\menu.cpp`" `"$l\hote.cpp`" `"$l\apparition.cpp`" `"$l\traduction.cpp`" /Fe:`"$b\mods\_chargeur\chargeur.dll`" /link /Brepro user32.lib gdi32.lib || exit /b 1",
    "cd /d `"$o\ext`"",
    "cl $c /LD /I`"$t`" `"$x\m5_circulation.cpp`" `"$x\crochet.cpp`" /Fe:`"$b\mods\BMW_M5_E60\extension\m5_circulation.asi`" /link /Brepro || exit /b 1")
[IO.File]::WriteAllLines("$o\build.cmd", $cmd, (New-Object Text.UTF8Encoding $false))
& $env:ComSpec /c "`"$o\build.cmd`""
if ($LASTEXITCODE) { throw "Build failed ($LASTEXITCODE)" }
Get-ChildItem $b -Recurse -File -Include *.dll, *.asi | ForEach-Object { "$($_.Length) $($_.FullName.Substring($b.Length + 1))" }
