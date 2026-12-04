<#
.SYNOPSIS
  Construit l'installateur Windows de KEEGO (KEEGO-<version>-Setup.exe) avec Inno Setup 6.
.DESCRIPTION
  1. Assemble le paquet portable (make-portable.ps1) dans un dossier temporaire, signe si -SignThumbprint est donne.
  2. Compile utils\keego\installer\keego-setup.iss : installe ce paquet sans le marqueur .portable.
  3. Signe l'installateur et le desinstallateur avec le meme certificat (signtool, via la directive SignTool).
.EXAMPLE
  .\make-installer.ps1 -BuildDir D:\Claude\KEEGO\build-keego -QtDir D:\Claude\KEEGO\tools\Qt\6.8.3\msvc2022_64 `
      -VcpkgBin D:\Claude\KEEGO\build-baseline\vcpkg_installed\x64-windows\bin -OutDir D:\Claude\KEEGO\dist `
      -SignThumbprint 6CFCC0FA9B8B72A21E51AC360ABDFDA54552B41F
#>
param(
    [Parameter(Mandatory)] [string] $BuildDir,
    [Parameter(Mandatory)] [string] $QtDir,
    [Parameter(Mandatory)] [string] $VcpkgBin,
    [Parameter(Mandatory)] [string] $OutDir,
    [string] $Version = '2.8.0-keego0.1',
    # Empreinte (SHA-1) du certificat de signature de code du magasin CurrentUser\My ; vide = non signe
    [string] $SignThumbprint = '',
    [string] $TimestampUrl = 'http://timestamp.digicert.com',
    # ISCC.exe ; par defaut cherche dans le PATH puis dans les emplacements d'installation habituels
    [string] $Iscc = ''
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
    $ts = if ($TimestampUrl) { " /tr $TimestampUrl /td SHA256" } else { '' }
    # $f est remplace par Inno Setup par le fichier a signer ; $q par un guillemet
    $isccArgs += "/Skeegosign=`$q$($signtool.FullName)`$q sign /sha1 $SignThumbprint /fd SHA256 /d `$qKEEGO`$q$ts `$f"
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
