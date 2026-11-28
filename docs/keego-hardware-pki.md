# Gestion PKI et clés matérielles (KEEGO)

Menu **Spécial > Gestion PKI…** (page « Gestion PKI » des relevés de la base). Extension de KEEGO, optionnelle, sans réseau.

## Ce que ça fait

- **Inventaire des certificats X.509** présents sur vos cartes à puce et clés de sécurité :
  - **PIV** (par PC/SC, sans module à installer) : emplacements 9A, 9C, 9D, 9E et les 20 emplacements retirés 82 à 95. La lecture se fait par `GET DATA` sur l'application PIV ; selon la norme PIV, un certificat se lit sans PIN. La page lit les cartes PIV à son ouverture.
  - **PKCS#11** : vous choisissez le module (DLL) de votre jeton (liste préremplie avec les modules connus présents sur la machine, par exemple OpenSC ; sinon « Parcourir… »). Les certificats sont listés par une session publique en lecture seule.
- **Affichage X.509** : sujet, émetteur, numéro de série, validité et jours restants, empreinte SHA-256, emplacement exact (lecteur, emplacement PIV ou identifiant d'objet, fabricant, modèle, numéro de série du jeton PKCS#11, état du jeton).
- **Diagnostic** : texte copiable (lecteurs lus, réponses de la carte, module chargé et sa signature, état du jeton : PIN défini, peu d'essais restants, dernier essai, verrouillé). Il ne contient que des données publiques.
- **Association à une entrée** : relie un certificat à une entrée de la base (nouvelle entrée, ou entrée existante).
- **Enregistrer le certificat (.cer)** : exporte le certificat public.

## Ce que ça ne fait jamais

- KEEGO ne demande, n'envoie et ne stocke **aucun PIN**. Il n'ouvre pas de session authentifiée sur un jeton, ne lit ni n'utilise aucune clé privée, ne signe rien.
- Les objets protégés par le PIN ne sont donc **pas listés**. Un jeton dont tous les certificats sont privés apparaît sans certificat, avec une note.
- Aucun accès réseau (la vérification de signature du module ne fait pas de requête de révocation).

## Sécurité du chargement d'un module PKCS#11

Charger une DLL exécute son code **dans KEEGO**. Pour cette raison :

- rien n'est chargé sans une confirmation explicite (réponse par défaut : Non), qui affiche le chemin du fichier et l'état de sa signature Authenticode ;
- l'état de signature (`signé`, `aucune signature intégrée`, `signature présente mais non approuvée ou endommagée`) est **indicatif**, ce n'est pas une décision de confiance : il ne reconnaît pas les fichiers signés par catalogue, et un module signé reste du code que vous choisissez d'exécuter ;
- ne chargez qu'un module du fabricant de votre jeton ou d'un projet de confiance. Un module défectueux peut faire planter KEEGO (il tourne dans le même processus) ; une exécution dans un processus séparé n'est pas faite.
- un module 32 bits ne se charge pas dans KEEGO 64 bits : le message d'erreur du système est affiché.

## Association à une entrée (format)

Aucun changement du format KDBX : l'entrée porte des attributs personnalisés et une pièce jointe, comme le coffre de certificats.

| Attribut | Contenu |
|---|---|
| `KEEGO.PKI` | `1` (marqueur) |
| `KEEGO.PKI.Kind` | `PIV` ou `PKCS#11` |
| `KEEGO.PKI.TokenLabel`, `.TokenSerial`, `.TokenModel` | identité du jeton (PIV : le nom du lecteur ; pas de numéro de série lu) |
| `KEEGO.PKI.Location` | lecteur PC/SC, ou description de l'emplacement PKCS#11 |
| `KEEGO.PKI.Module` | chemin du module PKCS#11 (vide pour PIV) |
| `KEEGO.PKI.Source`, `.KeyId` | `PIV 9A` / `PKCS#11`, et emplacement PIV ou `CKA_ID` |
| `KEEGO.PKI.Subject`, `.Issuer`, `.Serial`, `.SHA256`, `.NotBefore`, `.NotAfter` | données publiques du certificat |

La pièce jointe `pki-xxxxxxxx.cer` est le certificat **public**. Une nouvelle entrée est créée dans le groupe « Certificats matériels » avec la date d'expiration du certificat (les alertes d'expiration de KeePassXC s'appliquent). Une entrée existante garde son titre, son mot de passe et sa propre date d'expiration ; l'état précédent reste dans son historique. Associer une entrée déjà associée à un autre certificat demande une confirmation de remplacement. Un même certificat ne crée pas deux entrées.

Un KeePassXC sans ce fork voit des entrées normales avec une pièce jointe.

## Vérifications faites

- Tests unitaires (`testhardwarepki`, 18 cas) : table des emplacements PIV, APDU `GET DATA`, analyse des objets PIV (longueurs BER sur 1 et 2 octets, certificat compressé gzip, données invalides ou tronquées), chaînes PKCS#11 à largeur fixe, association (nouvelle entrée, entrée existante, remplacement, aucun secret stocké), lecture réelle des cartes (cohérence).
- Le chargeur PKCS#11 est testé avec un **module factice** (`tests/pkcs11mock`) qui simule deux jetons, un objet certificat public et un objet privé illisible, et une liste de fonctions incomplète : le module est vraiment chargé par `LoadLibrary`, interrogé, puis libéré.
- Essai manuel sur du vrai matériel (une clé Feitian avec application PIV) : la lecture PIV par PC/SC et la lecture par le module OpenSC (PKCS#11, signé) listent les **mêmes 4 certificats** (9A, 9C, 9D, 9E) ; l'association d'un certificat à une nouvelle entrée a été faite par l'interface, et les attributs relus dans le fichier `.kdbx` par le CLI. Seules des données publiques ont été lues ; aucun PIN n'a été demandé.

## Limites connues

- Pas testé avec une YubiKey, ni avec d'autres modules que OpenSC et le module factice.
- Pas de génération de clé ni de CSR, pas d'import sur le jeton, pas de changement de PIN, pas de vérification OCSP/CRL, pas de validation de chaîne : c'est un inventaire et une association.
- Un certificat privé (protégé par le PIN) n'est pas visible : le contourner demanderait de saisir le PIN, ce que KEEGO ne fait pas.
- Le nom du groupe « Certificats matériels » est enregistré dans la langue de l'interface au moment de la création : en changeant de langue, un second groupe peut être créé (même comportement que le coffre de certificats).
- Lecture PIV : seul le premier certificat de chaque objet est lu ; le numéro de série de la carte PIV n'est pas lu.
