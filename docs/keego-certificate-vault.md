# Coffre de certificats KEEGO

Branche : `feature/06-certificate-vault`. Extension KEEGO, optionnelle, non officielle.

## 1. Ce que c'est
Un coffre pour des certificats X.509 (`.pem`, `.crt`, `.cer`, `.cert`, `.der`, `.p7b`, `.p7c`, `.p12`, `.pfx`) **dans la base de données**, sans nouveau format de fichier :
- le fichier du certificat est une **pièce jointe** d'une entrée ordinaire (chiffrée avec la base comme toute pièce jointe) ;
- l'entrée porte l'attribut personnalisé `KEEGO.Certificate = 1` (marqueur) et des attributs publics : `KEEGO.Certificate.Subject`, `.Issuer`, `.Serial`, `.SHA256`, `.NotBefore`, `.NotAfter`, `.Format`, `.HasPrivateKey`, `.File` ;
- la date d'expiration de l'entrée est réglée sur `notAfter` : les fonctions d'expiration de KeePassXC s'appliquent aussi (recherche « expirée », message à l'ouverture) ;
- pour un `.p12` / `.pfx`, le **mot de passe du fichier** est enregistré dans le champ mot de passe de l'entrée (jamais dans les attributs publics) ;
- le tag `certificate` est ajouté ; les entrées vont dans un groupe « Certificats » à la racine, créé au besoin.
Un KeePassXC sans cette extension voit simplement des entrées avec une pièce jointe.

## 2. Utilisation
- Base de données > Relevés > **Certificats** : liste (nom, émetteur, SHA-256, expiration, jours restants, clé privée oui/non), rouge = expiré, orange = expire bientôt ; bouton **Importer des certificats…** (sélection de plusieurs fichiers) ou glisser-déposer des fichiers sur la page ; un récapitulatif indique les certificats importés, ceux déjà présents (ignorés) et les erreurs ; bouton **Copier l'empreinte SHA-256**.
- Alerte à la première ouverture de la base : « N certificat(s) expirent dans moins de X jours ». Réglage : Paramètres > Sécurité > « Avertir des certificats qui expirent dans » (30 jours par défaut, `Jamais` pour désactiver).
- Supprimer : sélectionner une ligne puis **Supprimer le certificat…**. Après confirmation, l'entrée (fichier et mot de passe compris) va dans la corbeille de la base ; si la base n'a pas de corbeille, la fenêtre l'indique et la suppression est définitive. Seules les entrées du coffre peuvent être supprimées depuis cette page.
- Exporter : sélectionner une ligne puis **Exporter…**, ou, dans la liste des entrées, clic droit sur une entrée du coffre puis **Exporter le certificat…** (aussi dans le menu Entrées ; l'action n'apparaît que pour une entrée du coffre). Trois choix dans la fenêtre d'enregistrement :
  - **Certificat seul, PEM** (`.pem`/`.crt`) ou **Certificat seul, DER** (`.cer`/`.der`) : uniquement le certificat public décrit par l'entrée, jamais de clé privée, quel que soit le fichier d'origine. Pour un `.p12`/`.pfx`, le mot de passe de l'entrée ouvre le fichier (Windows seulement) ;
  - **Fichier d'origine, tel qu'importé** : la pièce jointe telle quelle. Si elle contient une clé privée, une confirmation rappelle qu'elle ne sera plus protégée par la base (clé PEM éventuellement non chiffrée ; clé d'un `.p12` toujours chiffrée par son mot de passe).
  L'écriture est atomique (fichier temporaire puis renommage) : un échec ne laisse pas de fichier à moitié écrit.
- Empreinte SHA-256 : la liste l'affiche sous deux formes, avec deux-points (`85:66:6a:…`, abrégée, entière dans l'infobulle) et en hexadécimal continu en minuscules (`265d9db6…`, 64 caractères, colonne « SHA-256 (hex) »). Deux boutons la copient : **Copier l'empreinte SHA-256** (avec deux-points) et **Copier le SHA-256 (hexadécimal)**. Rien n'est ajouté au format : l'attribut `.SHA256` de l'entrée reste avec deux-points, la forme continue est calculée à l'affichage.
- Nommer et décrire : sélectionner une ligne puis **Nom et description…** (ou double-clic sur la ligne). Le **nom** remplace le titre de l'entrée (par défaut le CN du certificat ; un nom vide le rétablit) et la **description**, sur une ou plusieurs lignes, est le champ Notes de l'entrée. Ce sont des champs ordinaires de l'entrée : rien n'est ajouté au format, un KeePassXC sans cette extension les voit, et l'ancienne version reste dans l'historique de l'entrée. La liste affiche la première ligne de la description, le texte entier est dans l'infobulle. Le nom sert aussi de nom de fichier proposé à l'export.
- Récupérer un fichier autrement : onglet Avancé de l'entrée, pièce jointe, enregistrer (fonction existante).

## 3. Lecture des fichiers
| Format | Moyen | Remarques |
|---|---|---|
| PEM | Botan (X.509) | blocs `CERTIFICATE`, `TRUSTED CERTIFICATE`, `X509 CERTIFICATE` et `PKCS7` ; le texte autour des blocs (sortie `openssl`, « Bag Attributes ») est ignoré ; un bloc `PRIVATE KEY` est seulement détecté (jamais analysé ni affiché) |
| DER | Botan | un certificat |
| PKCS#7 (`.p7b`, `.p7c`, DER ou PEM) | lecteur DER minimal de KEEGO + Botan | liste de certificats d'un `SignedData` (chaîne, export Windows) ; encodage BER à longueur indéfinie non pris en charge |
| PKCS#12 | API Windows (`PFXImportCertStore`), **Windows seulement** | en mémoire, `PKCS12_NO_PERSIST_KEY` : aucun conteneur de clé Windows n'est créé ; mot de passe demandé (vide accepté) |
Le contenu du fichier décide du format, pas l'extension : un PEM enregistré en `.txt` ou sans extension est accepté.
Fichier à plusieurs certificats **sans clé privée** (`.p7b`, PEM regroupant une chaîne) : une entrée par certificat, chacune avec son propre fichier PEM en pièce jointe. Fichier avec clé privée ou PKCS#12 : conservé entier dans une seule entrée, qui décrit le certificat ayant la clé privée, sinon le premier. Taille maximale 5 Mio. Un même certificat (même SHA-256) ne peut être importé qu'une fois, quel que soit le format.

## 4. Sécurité : ce qui est garanti, ce qui ne l'est pas
- Pas de réseau, pas de vérification de révocation (OCSP/CRL), **pas de validation de chaîne de confiance** : l'outil affiche et surveille, il ne dit pas si un certificat est « de confiance ».
- La clé privée n'est jamais extraite du fichier : elle reste dans la pièce jointe chiffrée. Les attributs publics sont en clair dans la base déverrouillée, comme tous les attributs.
- Les attributs publics sont **déclaratifs** : ils sont copiés à l'import et un utilisateur peut les modifier à la main ; ils ne prouvent rien sur la pièce jointe. Seules les entrées portant le marqueur sont listées.
- Le mot de passe d'un `.p12` copié dans l'entrée est protégé comme tout mot de passe d'entrée ; l'effacement en mémoire est « au mieux » (temporaires de Qt et de Windows non maîtrisés).
- Les alertes dépendent de l'horloge du poste.
- Hors périmètre actuel : renouvellement, import depuis le magasin Windows, support PKCS#12 hors Windows.

## 5. Tests
`tests/TestCertificateVault.cpp` (35 cas) : PEM, PEM avec clé, DER, PKCS#12 (mot de passe, mauvais mot de passe, vide), certificat expiré, arithmétique des jours, fichiers invalides ou trop gros, noms de fichiers, création d'entrée (pièce jointe, expiration, aucun matériel de clé dans les attributs), mot de passe `.p12` uniquement dans le champ mot de passe, refus des doublons, alertes, entrées non marquées ignorées, chaînes PEM, PEM précédé de texte, PKCS#7 DER et PEM, PKCS#7 tronqué ou invalide, import selon le contenu et non l'extension, import par lot (une entrée par certificat, doublons ignorés, fichier avec clé conservé entier), suppression (corbeille, définitive sans corbeille, refus des entrées hors coffre ou d'une autre base), export (PEM et DER identiques au certificat d'origine, aucune clé privée dans un export « certificat seul », y compris depuis un PEM avec clé ou un `.pfx`, fichier d'origine inchangé, pièce jointe absente ou remplacée), nom et description (valeurs, historique, nom sur une ligne, retour au nom du certificat, refus des entrées hors coffre ou à la corbeille).
Les certificats de test sont des clés jetables, générées en mémoire par `tests/data/certs/make-fixtures.ps1` (aucun magasin Windows touché) ; ne jamais les réutiliser. `test-bundle.pem`, `test-chain.p7b` et `test-chain-pem.p7b` regroupent les certificats publics `test-valid` et `test-expired` (générés avec `openssl crl2pkcs7 -nocrl`).
