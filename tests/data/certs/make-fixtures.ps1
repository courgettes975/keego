<#
.SYNOPSIS
  Regenere les certificats de TEST du coffre de certificats (cles jetables, sans valeur).
.DESCRIPTION
  Tout est genere en memoire (.NET), aucun magasin de certificats Windows n'est touche.
  Mot de passe des .pfx : keego-test (test-nopass.pfx : mot de passe vide).
  NE JAMAIS utiliser ces cles ailleurs que dans les tests.
#>
$ErrorActionPreference = 'Stop'
$dir = $PSScriptRoot
Add-Type -AssemblyName System.Security
function New-TestCert($cn, [datetime]$from, [datetime]$to) {
    # dates en UTC (minuit UTC), pour des resultats identiques quel que soit le fuseau du poste
    $from = [datetime]::SpecifyKind($from, 'Utc'); $to = [datetime]::SpecifyKind($to, 'Utc')
    $rsa = [Security.Cryptography.RSA]::Create(2048)
    $req = [Security.Cryptography.X509Certificates.CertificateRequest]::new("CN=$cn, O=KEEGO Tests", $rsa,
        [Security.Cryptography.HashAlgorithmName]::SHA256, [Security.Cryptography.RSASignaturePadding]::Pkcs1)
    $req.CreateSelfSigned([DateTimeOffset]$from, [DateTimeOffset]$to)
}
$valid = New-TestCert 'KEEGO Test Valid' ([datetime]'2026-01-01') ([datetime]'2046-01-01')
[IO.File]::WriteAllBytes("$dir\test-valid.pfx", $valid.Export([Security.Cryptography.X509Certificates.X509ContentType]::Pfx, 'keego-test'))
[IO.File]::WriteAllBytes("$dir\test-valid.crt", $valid.Export([Security.Cryptography.X509Certificates.X509ContentType]::Cert))
[IO.File]::WriteAllText("$dir\test-valid.pem", $valid.ExportCertificatePem() + "`n")
[IO.File]::WriteAllText("$dir\test-withkey.pem", $valid.ExportCertificatePem() + "`n" + [Security.Cryptography.X509Certificates.RSACertificateExtensions]::GetRSAPrivateKey($valid).ExportPkcs8PrivateKeyPem() + "`n")
$nopass = New-TestCert 'KEEGO Test NoPassword' ([datetime]'2026-01-01') ([datetime]'2046-01-01')
[IO.File]::WriteAllBytes("$dir\test-nopass.pfx", $nopass.Export([Security.Cryptography.X509Certificates.X509ContentType]::Pfx, ''))
$old = New-TestCert 'KEEGO Test Expired' ([datetime]'2020-01-01') ([datetime]'2021-01-01')
[IO.File]::WriteAllText("$dir\test-expired.pem", $old.ExportCertificatePem() + "`n")
"valid  sha256 = " + [BitConverter]::ToString([Security.Cryptography.SHA256]::HashData($valid.RawData))
