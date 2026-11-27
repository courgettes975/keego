<#
.SYNOPSIS
  Assemble le paquet portable KEEGO (Windows x64) a partir d'un dossier de build.
.EXAMPLE
  .\make-portable.ps1 -BuildDir D:\Claude\KEEGO\build-keego -QtDir D:\Claude\KEEGO\tools\Qt\6.8.3\msvc2022_64 `
      -VcpkgBin D:\Claude\KEEGO\build-baseline\vcpkg_installed\x64-windows\bin -OutDir D:\Claude\KEEGO\dist
#>
param(
    [Parameter(Mandatory)] [string] $BuildDir,
    [Parameter(Mandatory)] [string] $QtDir,
    [Parameter(Mandatory)] [string] $VcpkgBin,
    [Parameter(Mandatory)] [string] $OutDir,
    [string] $Version = '2.8.0-keego0.1'
)
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
$pkg  = Join-Path $OutDir 'KEEGO-Portable'
if (Test-Path $pkg) { Remove-Item $pkg -Recurse -Force }
New-Item -ItemType Directory -Force $pkg | Out-Null

# Executables (le proxy navigateur n'est volontairement PAS inclus : integration navigateur desactivee)
Copy-Item (Join-Path $BuildDir 'src\KEEGO.exe') $pkg
Copy-Item (Join-Path $BuildDir 'src\cli\keepassxc-cli.exe') (Join-Path $pkg 'keego-cli.exe')

# Bibliotheques tierces (vcpkg) puis Qt
foreach ($d in 'botan-3','minizip','qrencode','readline','z') { Copy-Item (Join-Path $VcpkgBin "$d.dll") $pkg }
$env:Path = "$QtDir\bin;$env:Path"
& (Join-Path $QtDir 'bin\windeployqt.exe') --release --no-translations --no-opengl-sw (Join-Path $pkg 'KEEGO.exe') | Out-Null

# Runtime MSVC en deploiement local (le PC cible n'a pas forcement le Visual C++ Redistributable)
$crt = Get-ChildItem "${env:ProgramFiles}\Microsoft Visual Studio\*\*\VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT" -Directory -ErrorAction SilentlyContinue |
    Sort-Object FullName | Select-Object -Last 1
if (-not $crt) { throw "Runtime MSVC introuvable : installez le composant C++ de Visual Studio." }
Copy-Item (Join-Path $crt.FullName '*.dll') $pkg

# Traductions de l'application
$tr = Join-Path $BuildDir 'share\translations'
if (Test-Path $tr) { New-Item -ItemType Directory -Force (Join-Path $pkg 'share\translations') | Out-Null
    Copy-Item "$tr\keepassxc_*.qm" (Join-Path $pkg 'share\translations') }

# Mode portable : fichier .portable (config dans .\config) -> rien n'est ecrit dans le profil Windows
New-Item -ItemType File -Force (Join-Path $pkg '.portable') | Out-Null

# Licences et mentions (GPL : conserver les notices d'origine)
foreach ($f in 'COPYING','LICENSE.GPL-2','LICENSE.GPL-3','LICENSE.LGPL-2.1','LICENSE.LGPL-3','LICENSE.BSD','LICENSE.MIT','LICENSE.CC0','LICENSE.OFL','LICENSE.NOKIA-LGPL-EXCEPTION') {
    Copy-Item (Join-Path $repo $f) $pkg }
Copy-Item (Join-Path $PSScriptRoot 'LISEZMOI-KEEGO.txt') $pkg
Set-Content (Join-Path $pkg 'VERSION.txt') "KEEGO $Version (base KeePassXC 2.8.0)`r`nCommit: $(git -C $repo rev-parse --short HEAD)"

# Empreintes SHA-256 de tous les fichiers
Get-ChildItem $pkg -Recurse -File | Where-Object Name -ne 'SHA256SUMS.txt' | ForEach-Object {
    '{0}  {1}' -f (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower(), $_.FullName.Substring($pkg.Length + 1) } |
    Set-Content (Join-Path $pkg 'SHA256SUMS.txt')
Write-Host "Paquet : $pkg"
