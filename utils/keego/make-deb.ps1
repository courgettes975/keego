<#
.SYNOPSIS
  Construit le paquet Debian de KEEGO (keego_<version>_amd64.deb) depuis Windows, dans un conteneur Docker.
.DESCRIPTION
  Lance utils/keego/linux/build-deb.sh dans un conteneur Debian (debian:trixie par defaut) : installation des
  dependances, compilation, tests, puis creation du .deb et de son empreinte SHA-256 dans -OutDir.
  Les sources sont montees en lecture seule ; rien n'est installe sur le poste Windows.
  Prerequis : Docker Desktop demarre (moteur Linux).
.EXAMPLE
  .\make-deb.ps1 -OutDir D:\Claude\KEEGO\dist
#>
param(
    [Parameter(Mandatory)] [string] $OutDir,
    [string] $Version = '2.8.0-keego0.1',
    # Image Debian de construction (le paquet depend des versions de Qt et Botan de cette Debian)
    [string] $Image = 'debian:trixie',
    # Ne pas compiler ni lancer les tests (construction plus rapide)
    [switch] $SkipTests
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path

docker info --format '{{.OSType}}' 2>$null | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'Docker ne repond pas : demarrez Docker Desktop.' }

New-Item -ItemType Directory -Force $OutDir | Out-Null
$out = (Resolve-Path $OutDir).Path
$commit = (git -C $repo rev-parse --short HEAD).Trim()
if (git -C $repo status --porcelain) { $commit += '-modifie' }

& docker run --rm `
    -v "${repo}:/src:ro" -v "${out}:/out" `
    -e "KEEGO_COMMIT=$commit" -e "RUN_TESTS=$(if ($SkipTests) { 0 } else { 1 })" `
    $Image bash /src/utils/keego/linux/build-deb.sh /src /out $Version
if ($LASTEXITCODE -ne 0) { throw "Echec de la construction du paquet Debian (code $LASTEXITCODE)." }
Write-Host "Paquet : $(Join-Path $out "keego_${Version}_amd64.deb")"
