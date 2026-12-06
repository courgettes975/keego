<#
.SYNOPSIS
  Verifie un paquet KEEGO Portable : empreintes SHA-256 et signatures Authenticode.
.DESCRIPTION
  - Compare chaque fichier a SHA256SUMS.txt.
  - Les binaires KEEGO (exe et DLL non signees par un tiers) doivent porter une signature dont le
    certificat a l'empreinte attendue. Le certificat KEEGO est AUTO-SIGNE : Windows le signale « non approuve »
    tant qu'il n'est pas installe comme racine approuvee. La verification epingle donc l'empreinte au lieu de
    s'appuyer sur la chaine de confiance : Status HashMismatch / NotSigned = ECHEC ; UnknownError (racine non approuvee)
    est accepte uniquement si l'empreinte du signataire est celle attendue.
  - Les DLL de Qt et du runtime MSVC doivent rester valides (signees par leurs editeurs).
  - Decision de securite : le catalogue KEEGO.cat. Sa signature est verifiee cryptographiquement avec la cle du
    certificat signataire (SignedCms.CheckSignature, sans dependre du statut renvoye par Windows), ce certificat doit
    avoir l'empreinte attendue, et le catalogue doit couvrir exactement les fichiers du paquet. Un statut Authenticode
    « inconnu » ne suffit donc jamais a accepter un fichier ou un catalogue falsifie.
.EXAMPLE
  .\verify-package.ps1 -Package E:\KEEGO-Portable -ExpectedThumbprint 6CFCC0FA9B8B72A21E51AC360ABDFDA54552B41F
#>
param(
    [Parameter(Mandatory)] [string] $Package,
    [Parameter(Mandatory)] [string] $ExpectedThumbprint
)
$ErrorActionPreference = 'Stop'
$Package = (Get-Item -LiteralPath $Package).FullName.TrimEnd('\')   # chemin canonique (evite les noms courts 8.3)
$failures = 0
function Fail($msg) { Write-Host "ECHEC  $msg" -ForegroundColor Red; $script:failures++ }

# 1) empreintes
$sums = Join-Path $Package 'KEEGO-fichiers\SHA256SUMS.txt'   # liste dans le dossier, chemins relatifs a la racine
if (-not (Test-Path $sums)) { Fail 'SHA256SUMS.txt absent' } else {
    foreach ($line in Get-Content $sums) {
        $hash, $rel = $line -split '  ', 2
        $path = Join-Path $Package $rel
        if (-not (Test-Path $path)) { Fail "manquant : $rel"; continue }
        if ((Get-FileHash $path -Algorithm SHA256).Hash.ToLower() -ne $hash) { Fail "empreinte differente : $rel" }
    }
    $listed = (Get-Content $sums).Count
    $present = (Get-ChildItem $Package -Recurse -File | Where-Object { $_.Name -notin 'SHA256SUMS.txt', 'KEEGO.cat' }).Count
    if ($listed -ne $present) { Fail "fichiers hors liste : $present presents, $listed listes" }
}

# 2) signatures
$own = 0; $thirdParty = 0
foreach ($f in Get-ChildItem $Package -Recurse -Include *.exe, *.dll -File) {
    $sig = Get-AuthenticodeSignature $f.FullName
    $rel = $f.FullName.Substring($Package.Length).TrimStart('\')
    if ($sig.Status -eq 'HashMismatch') { Fail "fichier modifie apres signature : $rel"; continue }
    if ($sig.Status -eq 'NotSigned') { Fail "non signe : $rel"; continue }
    if ($sig.SignerCertificate -and $sig.SignerCertificate.Thumbprint -eq $ExpectedThumbprint) {
        # certificat KEEGO auto-signe : « racine non approuvee » est normal, tout autre statut est une erreur
        if ($sig.Status -notin 'Valid', 'UnknownError') { Fail "signature KEEGO invalide ($($sig.Status)) : $rel" } else { $own++ }
    } elseif ($sig.Status -eq 'Valid') {
        $thirdParty++   # Qt, Microsoft : chaine de confiance normale
    } else {
        Fail "signature inattendue ($($sig.Status), $($sig.SignerCertificate.Subject)) : $rel"
    }
}
Write-Host "Binaires signes par KEEGO : $own ; signes par un tiers (valides) : $thirdParty"

# 3) catalogue signe : liste exhaustive des fichiers autorises (detecte tout ajout, retrait ou modification)
$catPath = Join-Path $Package 'KEEGO-fichiers\KEEGO.cat'
if (-not (Test-Path $catPath)) {
    Fail 'KEEGO.cat absent (catalogue signe)'
} else {
    # Verification cryptographique de la signature du catalogue (PKCS#7) : la signature doit se verifier avec la cle
    # publique du certificat signataire, et ce certificat doit etre celui attendu. Le statut de Get-AuthenticodeSignature
    # (UnknownError pour une racine non approuvee) ne distingue pas une signature falsifiee : il n'est pas utilise ici.
    $catOk = $false
    try {
        Add-Type -AssemblyName System.Security -ErrorAction SilentlyContinue
        $cms = New-Object System.Security.Cryptography.Pkcs.SignedCms
        $cms.Decode([System.IO.File]::ReadAllBytes($catPath))
        if ($cms.SignerInfos.Count -ne 1) { throw "nombre de signataires inattendu : $($cms.SignerInfos.Count)" }
        $signer = $cms.SignerInfos[0]
        if (-not $signer.Certificate) { throw 'certificat du signataire absent' }
        if ($signer.Certificate.Thumbprint -ne $ExpectedThumbprint.ToUpperInvariant()) {
            throw "signataire inattendu ($($signer.Certificate.Thumbprint))"
        }
        $signer.CheckSignature($true)   # signature seule (la chaine auto-signee n'est volontairement pas evaluee)
        $catOk = $true
    } catch {
        Fail "catalogue : signature KEEGO invalide ($($_.Exception.Message))"
    }
    if ($catOk) {
        $res = Test-FileCatalog -CatalogFilePath $catPath -Path $Package -FilesToSkip 'KEEGO.cat' -Detailed
        if ($res.Status -ne 'Valid') {
            Fail "catalogue : $($res.Status)"
            $res.CatalogItems.GetEnumerator() | Where-Object { $res.PathItems[$_.Key] -ne $_.Value } | Select-Object -First 10 | ForEach-Object { Write-Host "         difference : $($_.Key)" }
            $res.PathItems.Keys | Where-Object { -not $res.CatalogItems.ContainsKey($_) } | Select-Object -First 10 | ForEach-Object { Write-Host "         fichier hors catalogue : $_" }
        }
    }
}
if ($failures) { Write-Host "$failures probleme(s)." -ForegroundColor Red; exit 1 }
Write-Host 'Paquet conforme.' -ForegroundColor Green
