<#
.SYNOPSIS
  Assemble le paquet portable KEEGO (Windows x64) a partir d'un dossier de build.
.DESCRIPTION
  Organisation : KEEGO.exe (petit lanceur) + un seul dossier KEEGO-fichiers contenant tout le reste
  (application KEEGO-app.exe, DLL, plugins Qt, traductions, licences, .portable, VERSION, empreintes, catalogue).
.EXAMPLE
  .\make-portable.ps1 -BuildDir D:\Claude\KEEGO\build-keego -QtDir D:\Claude\KEEGO\tools\Qt\6.8.3\msvc2022_64 `
      -VcpkgBin D:\Claude\KEEGO\build-baseline\vcpkg_installed\x64-windows\bin -OutDir D:\Claude\KEEGO\dist
#>
param(
    [Parameter(Mandatory)] [string] $BuildDir,
    [Parameter(Mandatory)] [string] $QtDir,
    [Parameter(Mandatory)] [string] $VcpkgBin,
    [Parameter(Mandatory)] [string] $OutDir,
    [string] $Version = '2.8.0-keego0.1',
    # Empreinte (SHA-1) du certificat de signature de code du magasin CurrentUser\My ; vide = paquet non signe
    [string] $SignThumbprint = '',
    # Serveur d'horodatage RFC 3161 (ne recoit que l'empreinte de la signature) ; vide = pas d'horodatage
    [string] $TimestampUrl = 'http://timestamp.digicert.com'
)
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
$pkg  = Join-Path $OutDir 'KEEGO-Portable'
$app  = Join-Path $pkg 'KEEGO-fichiers'
if (Test-Path $pkg) { Remove-Item $pkg -Recurse -Force }
New-Item -ItemType Directory -Force $app | Out-Null
# Chemins longs : un chemin court (RICHAR~1, typique de %TEMP%) fausserait les chemins relatifs de SHA256SUMS.txt
$pkg = (Get-Item -LiteralPath $pkg).FullName
$app = (Get-Item -LiteralPath $app).FullName

# Executables (le proxy de messagerie native du navigateur est inclus ; l'integration reste desactivee par defaut dans les reglages)
Copy-Item (Join-Path $BuildDir 'src\KEEGO-launcher.exe') (Join-Path $pkg 'KEEGO.exe')   # lanceur : seul fichier a la racine avec le dossier
Copy-Item (Join-Path $BuildDir 'src\KEEGO.exe') (Join-Path $app 'KEEGO-app.exe')
Copy-Item (Join-Path $BuildDir 'src\cli\keepassxc-cli.exe') (Join-Path $app 'keego-cli.exe')
Copy-Item (Join-Path $BuildDir 'src\proxy\keego-proxy.exe') (Join-Path $app 'keego-proxy.exe')   # proxy messagerie native (extension navigateur)

# Extension navigateur KEEGO Browser (fork de KeePassXC-Browser, GPL-3) : a charger en mode developpeur dans Chrome/Edge/Brave
$extSrc = Join-Path $repo 'browser-extension'
$extDst = Join-Path $app 'extension-navigateur'
Copy-Item (Join-Path $extSrc 'extension') $extDst -Recurse
Copy-Item (Join-Path $extSrc 'LICENSE') (Join-Path $extDst 'LICENSE-GPL-3.txt')
Copy-Item (Join-Path $extSrc 'UPSTREAM.md') (Join-Path $extDst 'ORIGINE.md')

# Bibliotheques tierces (vcpkg) puis Qt
foreach ($d in 'botan-3','minizip','qrencode','readline','z') { Copy-Item (Join-Path $VcpkgBin "$d.dll") $app }
$env:Path = "$QtDir\bin;$env:Path"
# Contenu identique avec ou sans l'environnement Visual Studio (vcvars64) :
# - windeployqt cherche dxcompiler.dll/dxil.dll dans WindowsSdkDir, que seul vcvars definit : on le fournit ;
# - --no-compiler-runtime : pas de vc_redist.x64.exe (le runtime MSVC est copie en local plus bas).
if (-not $env:WindowsSdkDir) {
    $sdk = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\'
    if (Test-Path (Join-Path $sdk 'Redist\D3D\x64\dxcompiler.dll')) { $env:WindowsSdkDir = $sdk }
}
& (Join-Path $QtDir 'bin\windeployqt.exe') --release --no-translations --no-opengl-sw --no-compiler-runtime (Join-Path $app 'KEEGO-app.exe') | Out-Null
foreach ($d in 'dxcompiler.dll','dxil.dll') {
    if (-not (Test-Path (Join-Path $app $d))) { Write-Warning "$d absent du paquet (SDK Windows introuvable)." }
}

# Runtime MSVC en deploiement local (le PC cible n'a pas forcement le Visual C++ Redistributable)
$crt = Get-ChildItem "${env:ProgramFiles}\Microsoft Visual Studio\*\*\VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT" -Directory -ErrorAction SilentlyContinue |
    Sort-Object FullName | Select-Object -Last 1
if (-not $crt) { throw "Runtime MSVC introuvable : installez le composant C++ de Visual Studio." }
Copy-Item (Join-Path $crt.FullName '*.dll') $app

# Traductions de l'application
$tr = Join-Path $BuildDir 'share\translations'
if (Test-Path $tr) { New-Item -ItemType Directory -Force (Join-Path $app 'share\translations') | Out-Null
    Copy-Item "$tr\keepassxc_*.qm" (Join-Path $app 'share\translations')
    # Boutons et textes standard de Qt (Oui, Non, Fermer, Annuler...) : l'application les charge depuis share\translations
    $qtFr = Join-Path $QtDir 'translations\qtbase_fr.qm'
    if (Test-Path $qtFr) { Copy-Item $qtFr (Join-Path $app 'share\translations') } }

# Mode portable : fichier .portable (config dans .\config) -> rien n'est ecrit dans le profil Windows
New-Item -ItemType File -Force (Join-Path $app '.portable') | Out-Null

# Licences et mentions (GPL : conserver les notices d'origine)
foreach ($f in 'LICENCE-KEEGO.txt','COPYING','LICENSE.GPL-2','LICENSE.GPL-3','LICENSE.LGPL-2.1','LICENSE.LGPL-3','LICENSE.BSD','LICENSE.MIT','LICENSE.CC0','LICENSE.OFL','LICENSE.NOKIA-LGPL-EXCEPTION') {
    Copy-Item (Join-Path $repo $f) $app }
Copy-Item (Join-Path $PSScriptRoot 'LISEZMOI-KEEGO.txt') $app
$versionText = "KEEGO $Version (base KeePassXC 2.8.0)`r`nCommit: $(git -C $repo rev-parse --short HEAD)"

# Signature Authenticode des binaires qui ne sont pas deja signes (KEEGO.exe lanceur, KEEGO-app.exe, keego-cli.exe, DLL vcpkg).
# Les DLL de Qt (The Qt Company) et le runtime MSVC (Microsoft) gardent leur signature d'origine.
if ($SignThumbprint) {
    # Certificat du magasin de l'utilisateur, sinon de l'ordinateur (cle materielle ou service distant : /sm)
    $cert = Get-Item "Cert:\CurrentUser\My\$SignThumbprint" -ErrorAction SilentlyContinue
    $sm = @()
    if (-not $cert) { $cert = Get-Item "Cert:\LocalMachine\My\$SignThumbprint" -ErrorAction Stop; $sm = @('/sm') }
    $signtool = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\signtool.exe" | Sort-Object FullName | Select-Object -Last 1
    if (-not $signtool) { throw 'signtool.exe introuvable (SDK Windows).' }
    $toSign = Get-ChildItem $pkg -Recurse -Include *.exe, *.dll -File |
        Where-Object { (Get-AuthenticodeSignature $_.FullName).Status -eq 'NotSigned' }
    foreach ($f in $toSign) {
        $common = @('sign', '/sha1', $SignThumbprint, '/fd', 'SHA256', '/d', 'KEEGO') + $sm
        $ok = $false
        if ($TimestampUrl) {
            & $signtool.FullName @common '/tr' $TimestampUrl '/td' 'SHA256' $f.FullName *> $null
            $ok = ($LASTEXITCODE -eq 0)
            if (-not $ok) { Write-Warning "Horodatage impossible pour $($f.Name) : signature sans horodatage." }
        }
        if (-not $ok) {
            & $signtool.FullName @common $f.FullName *> $null
            if ($LASTEXITCODE -ne 0) { throw "Echec de signature : $($f.Name)" }
        }
    }
    Export-Certificate -Cert $cert -FilePath (Join-Path $app 'KEEGO-signing.cer') -Type CERT | Out-Null
    $versionText += "`r`nSignature : $($cert.Subject)`r`nEmpreinte du certificat (SHA-1) : $($cert.Thumbprint)`r`nFichiers signes par KEEGO : $($toSign.Count)"
    Write-Host "Signes : $($toSign.Count) fichiers (certificat $($cert.Thumbprint))"
}
Set-Content (Join-Path $app 'VERSION.txt') $versionText

# Empreintes SHA-256 de tous les fichiers (chemins relatifs a la racine du paquet ; la liste est dans KEEGO-fichiers)
Get-ChildItem $pkg -Recurse -File | Where-Object Name -ne 'SHA256SUMS.txt' | ForEach-Object {
    '{0}  {1}' -f (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower(), $_.FullName.Substring($pkg.Length + 1) } |
    Set-Content (Join-Path $app 'SHA256SUMS.txt')

# Catalogue signe : couvre TOUS les fichiers du paquet (y compris DLL tierces, plugins Qt, traductions).
# Un fichier ajoute, retire ou modifie fait echouer la verification (verify-package.ps1), meme si SHA256SUMS.txt
# est recalcule par un attaquant, car le catalogue porte la signature de KEEGO.
if ($SignThumbprint) {
    $cat = Join-Path $app 'KEEGO.cat'
    New-FileCatalog -Path $pkg -CatalogFilePath $cat -CatalogVersion 2.0 | Out-Null
    & $signtool.FullName sign /sha1 $SignThumbprint @sm /fd SHA256 /d 'KEEGO catalogue' $cat *> $null
    if ($LASTEXITCODE -ne 0) { throw 'Echec de signature du catalogue.' }
    if ($TimestampUrl) { & $signtool.FullName timestamp /tr $TimestampUrl /td SHA256 $cat *> $null }
    Write-Host 'Catalogue signe : KEEGO.cat'
}
Write-Host "Paquet : $pkg"
