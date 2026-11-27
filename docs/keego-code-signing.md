# Signature de code du paquet KEEGO Portable

Branche : `security/fido2-audit`. Date : 2026-11-27.

## 1. Ce qui est fait
- Les binaires non signés (`KEEGO.exe`, `keego-cli.exe`, DLL vcpkg : 7 fichiers) sont signés Authenticode (SHA-256) avec un certificat de signature de code **auto-signé**, avec horodatage RFC 3161 (DigiCert). Les DLL de Qt et le runtime MSVC gardent la signature de leur éditeur (36 fichiers).
- `KEEGO.cat` : catalogue Windows signé (`New-FileCatalog`, version 2) couvrant **tous** les fichiers du paquet (hors lui-même).
- `utils/keego/verify-package.ps1` contrôle : SHA256SUMS, signatures par fichier, catalogue signé.
- Le certificat public est dans `utils/keego/signing/KEEGO-dev-signing.cer` et dans chaque paquet (`KEEGO-signing.cer`). Empreinte SHA-1 : `6CFCC0FA9B8B72A21E51AC360ABDFDA54552B41F`. Expiration : 2029-11-27.

## 2. Ce que la signature prouve, et ne prouve pas
- Prouve : le paquet vérifié est identique à celui produit par le détenteur de la clé privée ; tout ajout, retrait ou modification est détecté.
- Ne prouve pas : que le code est sûr (voir `security-audit-fido2.md`), ni l'identité réelle de l'éditeur. Le certificat n'est pas émis par une autorité publique : Windows affiche « éditeur inconnu » / `UnknownError` (racine non approuvée). Aucune confiance n'est ajoutée au magasin de certificats de Windows.
- La confiance repose sur **l'épinglage de l'empreinte** : elle doit être obtenue par un canal distinct de la clé USB (sinon un attaquant remplace paquet et empreinte).

## 3. Essais de falsification (sur copie du paquet, SHA256SUMS recalculé par l'« attaquant »)
| Essai | Résultat |
|---|---|
| Paquet intact | conforme |
| 1 bit modifié dans `keego-cli.exe` | échec (signature invalide + catalogue) |
| DLL étrangère valablement signée Microsoft ajoutée | échec (fichier hors catalogue) |
| `LISEZMOI-KEEGO.txt` modifié | échec (catalogue) |
| `KEEGO.cat` supprimé | échec |
Déploiement sur `E:\KEEGO-Portable` : conforme, lancement (fenêtre « KEEGO »), `keego-cli --version` OK, aucun module chargé hors du dossier du paquet et de System32.

## 4. Limites
- Auto-signé : pas de chaîne de confiance publique, SmartScreen avertira. Une signature par une autorité (ou Azure Trusted Signing) reste à faire pour une diffusion large.
- Clé privée dans le magasin de l'utilisateur Windows de ce poste ; marquée exportable dans le magasin (`PrivateKey` lisible). À protéger comme un secret ; en cas de doute, révoquer et regénérer. Ne pas réutiliser les autres certificats du poste.
- La vérification est un script PowerShell : un poste déjà compromis peut la contourner. Elle protège le transport et le stockage du paquet, pas l'exécution.
- Horodatage : le serveur ne reçoit que l'empreinte de la signature ; si injoignable, signature sans horodatage (avertissement). Une signature sans horodatage cesse d'être valide à l'expiration du certificat.
- Catalogue : `Test-FileCatalog` existe sous Windows PowerShell/PowerShell 7 sur Windows uniquement.
- Après un premier lancement, le dossier `config\` (réglages portables) apparaît : `verify-package.ps1` le signale comme « hors liste/catalogue ». À vérifier sur un paquet frais ou en excluant ce dossier à la main ; ne jamais y placer de binaire.
- Reproductibilité du build non traitée : deux builds produisent des binaires différents.

## 5. Procédure
```powershell
utils\keego\make-portable.ps1 -BuildDir ... -QtDir ... -VcpkgBin ... -OutDir ... -SignThumbprint 6CFCC0FA9B8B72A21E51AC360ABDFDA54552B41F
utils\keego\verify-package.ps1 -Package E:\KEEGO-Portable -ExpectedThumbprint 6CFCC0FA9B8B72A21E51AC360ABDFDA54552B41F
```
