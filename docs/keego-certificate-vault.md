# Coffre de certificats KEEGO

Branche : `feature/06-certificate-vault`. Extension KEEGO, optionnelle, non officielle.

## 1. Ce que c'est
Un coffre pour des certificats X.509 (`.p12`, `.pfx`, `.pem`, `.cer`, `.crt`, `.der`) **dans la base de données**, sans nouveau format de fichier :
- le fichier du certificat est une **pièce jointe** d'une entrée ordinaire (chiffrée avec la base comme toute pièce jointe) ;
- l'entrée porte l'attribut personnalisé `KEEGO.Certificate = 1` (marqueur) et des attributs publics : `KEEGO.Certificate.Subject`, `.Issuer`, `.Serial`, `.SHA256`, `.NotBefore`, `.NotAfter`, `.Format`, `.HasPrivateKey`, `.File` ;
- la date d'expiration de l'entrée est réglée sur `notAfter` : les fonctions d'expiration de KeePassXC s'appliquent aussi (recherche « expirée », message à l'ouverture) ;
- pour un `.p12` / `.pfx`, le **mot de passe du fichier** est enregistré dans le champ mot de passe de l'entrée (jamais dans les attributs publics) ;
- le tag `certificate` est ajouté ; les entrées vont dans un groupe « Certificats » à la racine, créé au besoin.
Un KeePassXC sans cette extension voit simplement des entrées avec une pièce jointe.

## 2. Utilisation
- Base de données > Relevés > **Certificats** : liste (nom, émetteur, SHA-256, expiration, jours restants, clé privée oui/non), rouge = expiré, orange = expire bientôt ; bouton **Importer un certificat…** ; bouton **Copier l'empreinte SHA-256**.
- Alerte à la première ouverture de la base : « N certificat(s) expirent dans moins de X jours ». Réglage : Paramètres > Sécurité > « Avertir des certificats qui expirent dans » (30 jours par défaut, `Jamais` pour désactiver).
- Récupérer un fichier : onglet Avancé de l'entrée, pièce jointe, enregistrer (fonction existante).

## 3. Lecture des fichiers
| Format | Moyen | Remarques |
|---|---|---|
| PEM | Botan (X.509) | tous les blocs `CERTIFICATE` ; un bloc `PRIVATE KEY` est seulement détecté (jamais analysé ni affiché) |
| DER | Botan | un certificat |
| PKCS#12 | API Windows (`PFXImportCertStore`), **Windows seulement** | en mémoire, `PKCS12_NO_PERSIST_KEY` : aucun conteneur de clé Windows n'est créé ; mot de passe demandé (vide accepté) |
Pour un fichier à plusieurs certificats (chaîne), l'entrée décrit celui qui a une clé privée, sinon le premier. Taille maximale 5 Mio. Un même certificat (même SHA-256) ne peut être importé qu'une fois, quel que soit le format.

## 4. Sécurité : ce qui est garanti, ce qui ne l'est pas
- Pas de réseau, pas de vérification de révocation (OCSP/CRL), **pas de validation de chaîne de confiance** : l'outil affiche et surveille, il ne dit pas si un certificat est « de confiance ».
- La clé privée n'est jamais extraite du fichier : elle reste dans la pièce jointe chiffrée. Les attributs publics sont en clair dans la base déverrouillée, comme tous les attributs.
- Les attributs publics sont **déclaratifs** : ils sont copiés à l'import et un utilisateur peut les modifier à la main ; ils ne prouvent rien sur la pièce jointe. Seules les entrées portant le marqueur sont listées.
- Le mot de passe d'un `.p12` copié dans l'entrée est protégé comme tout mot de passe d'entrée ; l'effacement en mémoire est « au mieux » (temporaires de Qt et de Windows non maîtrisés).
- Les alertes dépendent de l'horloge du poste.
- Hors périmètre actuel : export du certificat seul (sans clé) depuis la page, renouvellement, import depuis le magasin Windows, support PKCS#12 hors Windows.

## 5. Tests
`tests/TestCertificateVault.cpp` (17 cas) : PEM, PEM avec clé, DER, PKCS#12 (mot de passe, mauvais mot de passe, vide), certificat expiré, arithmétique des jours, fichiers invalides ou trop gros, noms de fichiers, création d'entrée (pièce jointe, expiration, aucun matériel de clé dans les attributs), mot de passe `.p12` uniquement dans le champ mot de passe, refus des doublons, alertes, entrées non marquées ignorées.
Les certificats de test sont des clés jetables, générées en mémoire par `tests/data/certs/make-fixtures.ps1` (aucun magasin Windows touché) ; ne jamais les réutiliser.
