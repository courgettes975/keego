<#
.SYNOPSIS
  Construit l'installateur Windows de KEEGO (KEEGO-<version>-Setup.exe) avec Inno Setup 6.
.DESCRIPTION
  0. Avec -Build : compile d'abord le dossier de build (cmake --build, Ninja, environnement Visual Studio).
  1. Assemble le paquet portable (make-portable.ps1) dans un dossier temporaire, signe si -SignThumbprint est donne.
  2. Compile utils\keego\installer\keego-setup.iss : installe ce paquet sans le marqueur .portable.
  3. Signe l'installateur et le desinstallateur avec le meme certificat (signtool, via la directive SignTool).
.EXAMPLE
  .\make-installer.ps1 -BuildDir D:\Claude\KEEGO\build-keego -QtDir D:\Claude\KEEGO\tools\Qt\6.8.3\msvc2022_64 `
      -VcpkgBin D:\Claude\KEEGO\build-baseline\vcpkg_installed\x64-windows\bin -OutDir D:\Claude\KEEGO\dist `
      -SignThumbprint 6CFCC0FA9B8B72A21E51AC360ABDFDA54552B41F -Build
#>
param(
    [Parameter(Mandatory)] [string] $BuildDir,
    [Parameter(Mandatory)] [string] $QtDir,
    [Parameter(Mandatory)] [string] $VcpkgBin,
    [Parameter(Mandatory)] [string] $OutDir,
    [string] $Version = '2.8.1-keego0.1',
    # Empreinte (SHA-1) du certificat de signature de code du magasin CurrentUser\My ; vide = non signe
    [string] $SignThumbprint = '',
    [string] $TimestampUrl = 'http://timestamp.digicert.com',
    # ISCC.exe ; par defaut cherche dans le PATH puis dans les emplacements d'installation habituels
    [string] $Iscc = '',
    # Compile le build avant d'assembler (sinon : binaires du build tels quels)
    [switch] $Build,
    # ninja.exe ; par defaut : celui du cache CMake s'il existe encore, sinon PATH, Visual Studio, vcpkg
    [string] $Ninja = ''
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path

if (-not $Iscc) {
    $cmd = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($cmd) { $Iscc = $cmd.Source }
}
if (-not $Iscc) {
    $roots = Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*',
        'HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*',
        'HKLM:\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*' -ErrorAction SilentlyContinue |
        Where-Object { $_.DisplayName -like 'Inno Setup*' -and $_.InstallLocation } |
        ForEach-Object { Join-Path $_.InstallLocation 'ISCC.exe' }
    $Iscc = $roots | Where-Object { Test-Path $_ } | Select-Object -First 1
}
if (-not $Iscc -or -not (Test-Path $Iscc)) { throw 'ISCC.exe (Inno Setup 6) introuvable : installez-le (winget install JRSoftware.InnoSetup) ou passez -Iscc.' }

# 0. Compilation (optionnelle). Le cache CMake retient le chemin absolu de ninja.exe : s'il a disparu (mise a jour
#    ou desinstallation winget), un autre Ninja est cherche et le cache est mis a jour (CMAKE_MAKE_PROGRAM).
if ($Build) {
    $cache = Join-Path $BuildDir 'CMakeCache.txt'
    if (-not (Test-Path $cache)) { throw "$cache introuvable : configurez d'abord le build avec CMake (generateur Ninja)." }
    $cached = (Select-String $cache -Pattern '^CMAKE_MAKE_PROGRAM:[A-Z]+=(.*)$' | Select-Object -First 1).Matches.Groups[1].Value
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = if (Test-Path $vswhere) {
        & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    }
    if (-not $vs) { throw 'Visual Studio avec les outils C++ (x64) introuvable.' }
    $vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'

    if (-not $Ninja) {
        $candidates = @()
        if ($cached) { $candidates += $cached }
        $cmd = Get-Command ninja.exe -ErrorAction SilentlyContinue
        if ($cmd) { $candidates += $cmd.Source }
        $candidates += Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
        foreach ($root in @($env:VCPKG_ROOT, (Join-Path $repo '..\vcpkg')) | Where-Object { $_ }) {
            $candidates += Get-ChildItem (Join-Path $root 'downloads\tools\ninja-*\ninja.exe') -ErrorAction SilentlyContinue |
                Sort-Object FullName | Select-Object -Last 1 -ExpandProperty FullName
        }
        $Ninja = $candidates | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
    }
    if (-not $Ninja -or -not (Test-Path $Ninja)) { throw 'ninja.exe introuvable : installez-le (winget install Ninja-build.Ninja) ou passez -Ninja.' }
    $Ninja = (Resolve-Path $Ninja).Path

    $steps = @()
    if ($Ninja.Replace('\', '/') -ne $cached) {
        Write-Host "Ninja : $Ninja (le cache CMake indiquait $cached)"
        $steps += "cmake -B `"$BuildDir`" -DCMAKE_MAKE_PROGRAM:FILEPATH=`"$($Ninja.Replace('\', '/'))`""
    }
    $steps += "cmake --build `"$BuildDir`""
    cmd /c "`"$vcvars`" >nul && $($steps -join ' && ')"
    if ($LASTEXITCODE -ne 0) { throw "Echec de la compilation (code $LASTEXITCODE)." }
}

# 1. Paquet portable dans un dossier temporaire
$stage = Join-Path ([IO.Path]::GetTempPath()) "keego-installer-$PID"
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
& (Join-Path $PSScriptRoot 'make-portable.ps1') -BuildDir $BuildDir -QtDir $QtDir -VcpkgBin $VcpkgBin -OutDir $stage `
    -Version $Version -SignThumbprint $SignThumbprint -TimestampUrl $TimestampUrl
$source = Join-Path $stage 'KEEGO-Portable'

# 2. Compilation de l'installateur
New-Item -ItemType Directory -Force $OutDir | Out-Null
$isccArgs = @("/DSourceDir=$source", "/DAppVersion=$Version", "/DRepoDir=$repo", "/DOutDir=$((Resolve-Path $OutDir).Path)", '/Q')
if ($SignThumbprint) {
    $signtool = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\signtool.exe" | Sort-Object FullName | Select-Object -Last 1
    if (-not $signtool) { throw 'signtool.exe introuvable (SDK Windows).' }
    $sm = if (Test-Path "Cert:\CurrentUser\My\$SignThumbprint") { '' } else { ' /sm' }
    $ts = if ($TimestampUrl) { " /tr $TimestampUrl /td SHA256" } else { '' }
    # $f est remplace par Inno Setup par le fichier a signer ; $q par un guillemet
    $isccArgs += "/Skeegosign=`$q$($signtool.FullName)`$q sign /sha1 $SignThumbprint$sm /fd SHA256 /d `$qKEEGO`$q$ts `$f"
    $isccArgs += '/DSignTool=keegosign'
}
& $Iscc @isccArgs (Join-Path $PSScriptRoot 'installer\keego-setup.iss')
if ($LASTEXITCODE -ne 0) { throw "Echec de la compilation Inno Setup (code $LASTEXITCODE)." }
Remove-Item $stage -Recurse -Force

$setup = Join-Path $OutDir "KEEGO-$Version-Setup.exe"
$hash = (Get-FileHash $setup -Algorithm SHA256).Hash.ToLower()
"$hash  KEEGO-$Version-Setup.exe" | Set-Content (Join-Path $OutDir "KEEGO-$Version-Setup.sha256")
Write-Host "Installateur : $setup"
Write-Host "SHA-256 : $hash"
