# KEEGO pour iPhone et iPad (version 0.1, experimentale)

Application tactile qui ouvre une base KeePass (.kdbx) choisie dans l'app **Fichiers** d'iOS, l'affiche et permet de **creer et modifier des fiches**.
Si l'app OneDrive est installee sur l'appareil, OneDrive apparait dans Fichiers : la base s'ouvre donc depuis OneDrive.

## Ce que fait l'application

- Ouvre une base KDBX 3 / 4 avec mot de passe et, en option, un fichier cle.
- Ouvre aussi une base protegee par une cle FIDO2 KEEGO **si elle a un mot de passe de secours** : le mot de passe de secours deverrouille alors la base.
- **Coffre** : navigation par groupes, recherche dans toute la base, fiche d'entree en cartes ou l'on touche un champ pour le copier.
- **Creation et edition de fiches** : titre, identifiant, mot de passe (bouton « Generate »), site, code a usage unique (secret Base32 ou lien `otpauth://`), groupe, notes ; mise a la corbeille. L'edition garde l'ancienne version dans l'historique de l'entree.
- **Codes** : tous les codes TOTP de la base, avec un anneau de compte a rebours (vert, orange, puis rouge les dernieres secondes) ; toucher un code le copie.
- **Generateur** : longueur 8 a 64, majuscules, minuscules, chiffres, symboles, option « eviter les caracteres ambigus » ; affichage colore (chiffres en bleu, symboles en orange) et estimation de robustesse en bits. Tirage uniforme avec le generateur aleatoire du noyau KEEGO, au moins un caractere de chaque famille choisie.
- **Scan d'un QR code pour creer un code a usage unique** : bouton « Scan » sur la ligne « One-time code » d'une fiche (remplit le secret, et le titre et l'identifiant s'ils sont vides) et bouton « Scan » de l'onglet Codes (cree une nouvelle fiche prerempli). Au choix : **la camera**, ou **une photo ou une capture d'ecran** (utile quand le QR code est affiche sur l'appareil lui-meme : on en fait une capture, puis on la choisit). Formats lus : `otpauth://totp/...` (QR standard de tous les sites) et l'**export de Google Authenticator** (`otpauth-migration://`), un ou plusieurs comptes (dans l'onglet Codes, KEEGO propose de les importer tous en une fois). Les codes bases sur un compteur (HOTP) sont refuses avec un message clair. L'image de la camera est analysee sur l'appareil, jamais enregistree ni envoyee ; le selecteur de photos n'a besoin d'aucune autorisation.
- **Face ID / Touch ID** (option, par base) : voir « Securite ».
- **Logos des sites** (option, desactivee par defaut) : voir « Securite ».
- Verrouille a l'instant ou l'app passe en arriere-plan, et apres 5 minutes sans toucher l'ecran.
- Presse-papiers : une valeur copiee reste sur l'appareil (elle n'est pas proposee aux autres appareils par le presse-papiers universel) et iOS la supprime de lui-meme apres le delai des reglages (30 s par defaut, jamais possible), meme si KEEGO est en arriere-plan. Quand l'app passe en arriere-plan, la base se verrouille mais le presse-papiers n'est pas vide : on peut aller coller dans une autre app.

## Interface

Inspiree de Strongbox et Bitwarden : barre d'onglets en bas (**Coffre**, **Codes**, **Generateur**, **Reglages**, chacun avec sa couleur), listes groupees avec icones colorees (ou logo du site), bouton « + » flottant pour creer une fiche, interrupteurs facon iOS, apparence **claire et sombre** suivant le reglage d'iOS.

## Remplissage automatique (AutoFill)

KEEGO peut servir de **gestionnaire de mots de passe d'iOS** (Reglages > General > Remplissage auto et mots de passe) grace a une extension AutoFill (`ios/autofill/`).

- **Compte payant obligatoire** : la capacite « AutoFill credential provider » n'est accordee qu'aux membres de l'Apple Developer Program (table officielle d'Apple « Supported capabilities (iOS) » : cochee pour ADP et Enterprise, pas pour le compte gratuit). Le build AutoFill (`-DKEEGO_IOS_AUTOFILL=ON`) utilise l'identifiant `com.richardlavallee.keego` et l'App Group `group.com.richardlavallee.keego` ; c'est une app distincte de la version gratuite (`com.keego.mobile`).
- **Activation** (opt-in) : dans KEEGO, Reglages > « Use for AutoFill ». KEEGO garde alors une **copie chiffree** de la base (le fichier .kdbx, jamais des donnees dechiffrees) dans le conteneur partage de l'App Group, protegee comme les autres copies, rafraichie a chaque deverrouillage ou enregistrement dans l'app, et supprimee quand on desactive l'option.
- **Utilisation** : sur un champ de connexion, iOS propose KEEGO. On deverrouille par Face ID (si active dans l'app : l'element du Trousseau est range dans l'App Group pour que l'extension puisse le lire) ou par le mot de passe. Les fiches dont le site correspond viennent en premier (`github.com` correspond a `accounts.github.com`, et inversement), puis toutes les autres, avec recherche. Toucher une fiche transmet l'identifiant et le mot de passe a iOS ; si la fiche a un code a usage unique, il est place dans le presse-papiers pour 60 secondes, sur cet appareil seulement.
- **Lecture seule** : l'extension ne modifie jamais la base et la libere des que l'ecran se ferme. Rien n'est rempli sans deverrouillage (pas de remplissage silencieux).
- **Limites** : l'extension voit la base telle qu'elle etait a la derniere ouverture dans l'app. Pas de fichier cle dans l'extension. iOS limite la memoire des extensions : une base reglee avec un Argon2 tres gourmand en memoire peut refuser de s'ouvrir dans l'extension.
- **Installation** : `Installer-KEEGO-AutoFill.command` (bureau du Mac, a lancer dans le Terminal) compile, signe avec l'equipe `ES4YP8B6LY` (adhesion payante) et installe sur l'iPhone et l'iPad branches. Les journaux sont dans `~/keego-build/af-run.log` et `af-build-<appareil>.log`.
- **Verifie** : sur le simulateur, la logique de l'extension (ouverture de la base, correspondance des sites, mot de passe et code a usage unique) ; la signature d'Apple accorde a l'extension le droit AutoFill et l'App Group ; **sur l'iPhone 16 Pro, le remplissage automatique fonctionne** (essai de l'utilisateur).
- **QR codes** : sur le simulateur (la camera n'y existe pas), lecture d'un QR standard, du meme QR dans une capture d'ecran, d'un export Google Authenticator a un puis a deux comptes (le secret binaire est bien encode), d'une URL ordinaire et d'un code HOTP (messages d'erreur) ; creation d'une fiche par scan, enregistrement, puis code visible dans l'onglet Codes. **Sur l'iPhone 16 Pro, le scan fonctionne** (essai de l'utilisateur : camera avec autorisation au premier usage). **Non verifie** : le scan sur l'iPad et, separement, l'import d'un export Google Authenticator a plusieurs comptes sur un appareil.
- **Non verifie** : le remplissage sur l'iPad, une base reglee avec un Argon2 tres gourmand en memoire dans l'extension.

## Enregistrement des modifications (important)

La base de OneDrive n'est **jamais ecrasee en silence** :

1. Chaque modification est enregistree tout de suite dans une **copie locale protegee** (dossier prive de l'app, chiffree comme la base, illisible quand l'appareil est verrouille, exclue des sauvegardes de l'appareil).
2. Un bandeau orange « Not sent yet » rappelle que la base de OneDrive n'a pas encore les modifications.
3. En touchant le bandeau (ou « Send changes » dans Reglages), KEEGO **rouvre d'abord la copie locale avec la meme cle** et verifie qu'elle contient le meme nombre d'entrees ; si ce n'est pas le cas, rien n'est envoye.
4. KEEGO ouvre ensuite le selecteur d'iOS : on choisit le dossier de la base dans OneDrive, puis « Remplacer ».

Si l'app est fermee avant l'envoi, les modifications sont conservees et proposees au lancement suivant. « Discard unsent changes » dans Reglages les abandonne.

**Limite** : KEEGO travaille sur la copie prise a l'ouverture. Si la base a ete modifiee ailleurs (sur le PC) entre-temps, l'envoi remplace ces changements. KEEGO le rappelle avant l'envoi ; dans le doute, rouvrez la base depuis OneDrive avant de modifier.

## Ce qu'elle ne fait pas (version 0.1)

- **Pas de cle FIDO2 ni de YubiKey** : une base qui exige la cle sans mot de passe de secours ne peut pas s'ouvrir.
- Pas d'ecriture directe dans OneDrive (voir ci-dessus), pas de fusion avec une version modifiee ailleurs.
- Pas de saisie automatique dans d'autres apps (extension AutoFill), pas de pieces jointes, pas d'edition des groupes.
- Face ID n'est pas propose pour une base qui demande un fichier cle.

## Ce qui a ete verifie

- Le code se **compile et se lie** pour iPhone et iPad (arm64, iOS 16 minimum) avec Xcode 27.2 et Qt 6.8.3, en version simulateur et en version appareil (non signee).
- **Simulateur iPhone 17**, base de test KDBX 4 (Argon2) :
  - ouverture, groupes, recherche, detail, mot de passe errone, verrouillage, mode sombre ;
  - les quatre onglets ; codes TOTP avec compte a rebours ; generateur colore ;
  - **creation de fiches** (avec code TOTP), enregistrement dans la copie locale, **verification de la copie** (« verify ok »), puis **reouverture de la copie** avec le mot de passe : les nouvelles fiches sont presentes ;
  - proposition « Unlock with Face ID? » apres un deverrouillage par mot de passe (avec un visage inscrit sur le simulateur) ;
  - **logos reels** telecharges depuis amazon.fr, github.com, proton.me et fr.wikipedia.org ; desactivation de l'option.
- **iPad Pro 11 pouces (M4)** et **iPhone 16 Pro** (version precedente, signee avec un compte Apple gratuit) : l'icone s'affiche, une vraie base `.kdbx` s'ouvre depuis OneDrive.
- **iPhone 16 Pro, version actuelle** (signee avec un compte Apple gratuit), essais faits a la main par l'utilisateur : ouverture de la vraie base, **Face ID** (proposition, puis deverrouillage), les quatre onglets, creation d'une fiche avec le bandeau « Not sent yet », logos des sites. L'envoi vers OneDrive etait facultatif dans ces essais : son resultat n'est pas consigne ici.
- **Non verifie** :
  - l'**envoi vers OneDrive** (selecteur d'export et « Remplacer ») : impossible a piloter sur le simulateur, non consigne sur l'iPhone ;
  - Face ID sur le simulateur : il refuse l'acces au Trousseau sans signature Xcode (erreur -34018) ; verifie a la place sur l'iPhone ;
  - la modification d'une fiche existante et la mise a la corbeille au toucher, le presse-papiers sur l'iPad, la disparition de la valeur apres le delai sur un vrai appareil et la copie locale sans presse-papiers universel (sur l'iPhone, le collage dans une autre app est confirme par l'utilisateur ; sur le simulateur, la valeur reste disponible quand on passe dans une autre app, puis disparait apres le delai), le verrouillage a l'arriere-plan, une base FIDO2 avec mot de passe de secours, le clavier a l'ecran dans le formulaire.
- Les tests du simulateur utilisent l'option CMake `KEEGO_IOS_UI_TEST` (desactivee par defaut, jamais pour une version a installer) qui pilote l'app depuis des variables d'environnement.

## Choix du fichier (important sur iOS)

- Le selecteur de fichiers standard de Qt ne donne qu'un acces temporaire au fichier : la lecture echouait ensuite avec « Operation not permitted ».
- Le mode « copie » du selecteur d'iOS a ensuite echoue sur iPad : l'extension OneDrive refusait de livrer une copie de la base (erreur Cocoa 3328, « la fonctionnalite n'est pas prise en charge »), et le selecteur restait ouvert sans rien dire.
- KEEGO ouvre donc le fichier **sur place** (`ios/FilePicker.mm`) et le copie lui-meme, pendant l'acces accorde par iOS, par une lecture coordonnee (le fournisseur telecharge le fichier d'abord si besoin), dans un dossier prive. Si la lecture echoue, la raison donnee par iOS s'affiche en rouge.
- Le selecteur accepte le type « donnees » et tous les types qu'iOS associe aux extensions `.kdbx`, `.kdb`, `.keyx` et `.key` sur l'appareil (une autre app peut declarer son propre type pour `.kdbx`).
- **Sur l'iPad**, le refus venait des droits d'acces de l'app OneDrive : apres les avoir retablis dans OneDrive, la base s'ouvre (verifie par l'utilisateur). Si l'erreur « la fonctionnalite n'est pas prise en charge » apparait, verifier d'abord les droits d'acces de OneDrive sur l'appareil.
- La nouvelle methode (ouverture sur place) n'a ete essayee que sur l'iPad ; l'iPhone l'aura a sa prochaine installation.
- Ces copies ne contiennent que des donnees chiffrees (base ou fichier cle) et sont supprimees quand on change de fichier, et au demarrage suivant.

## Apple Watch (experimental)

Une petite app Apple Watch, native (SwiftUI, `ios/watch/`), affiche les **codes a usage unique** de votre base. Qt n'existe pas pour watchOS : c'est une app separee qui ne contient aucun code du noyau KEEGO, seulement le calcul des codes (RFC 6238 : SHA-1, SHA-256, SHA-512 et Steam).

- **Ce qui est envoye a la Watch** : seulement, pour chaque entree qui a un code, le titre, l'identifiant et la **cle secrete** du code. Jamais un mot de passe, jamais la base. C'est **desactive par defaut** : Reglages > « Send codes to Apple Watch ». Le fait de couper l'option efface les codes de la Watch. La carte n'apparait pas sur iPad.
- **Comment** : WatchConnectivity (`ios/WatchSync.mm`), le lien chiffre du systeme entre l'iPhone et sa Watch. KEEGO n'utilise aucun reseau. La liste est renvoyee a chaque deverrouillage et a chaque enregistrement.
- **Sur la Watch** : les codes sont ranges dans le Trousseau de la Watch (disponibles apres le premier deverrouillage, sur cette Watch seulement, ni sauvegardes ni synchronises). « Erase from this watch » les efface. Quand l'ecran est en veille (poignet baisse), les chiffres sont masques.
- **Limite a connaitre** : une Watch deverrouillee montre les codes a qui la porte. Son code de verrouillage est la seule protection. N'activez l'option que si cela vous convient.

**Verifie (simulateur)** : l'app compile pour le simulateur et pour une vraie Watch (arm64 et arm64_32) ; les codes calcules par la Watch sont identiques aux 18 valeurs de reference de la RFC 6238 et a ceux du noyau KEEGO pour 4 comptes (SHA-1 a 6 chiffres, SHA-256 a 8 chiffres et 60 s, SHA-512 a 7 chiffres et 45 s, Steam) ; la liste et la vue d'un code s'affichent comme prevu ; le contenu envoye par l'iPhone se decode cote Watch.

**Non verifie** : l'envoi iPhone vers Watch **de bout en bout**. Sur le simulateur, la Watch repond « Companion app is not installed » (l'installation simulee ne declare pas l'app compagnon), donc ce lien n'a pas pu etre essaye. L'installation sur une vraie Watch (`ios/watch/install-watch.sh`), le masquage en veille et l'effacement sont aussi a essayer sur la Watch.

**Installer sur la Watch** (sur le Mac, dans le Terminal, pas par SSH) :

1. Mettre a jour l'app iPhone avec `Installer-KEEGO-AutoFill.command` (elle contient la carte Apple Watch).
2. iPhone branche et deverrouille ; Watch deverrouillee, au poignet, **Mode developpeur actif** (Reglages > Confidentialite et securite). Dans Xcode, Window > Devices and Simulators doit montrer la Watch.
3. Lancer `ios/watch/install-watch.sh` (copie sur le bureau du Mac : `Installer-KEEGO-Watch.command`). Il compile l'app Watch, la signe avec votre equipe et l'installe sur la Watch. Si la Watch n'est pas visible, il le dit et s'arrete.
4. Sur l'iPhone : KEEGO > Reglages > « Send codes to Apple Watch ». Le texte sous le bouton dit si KEEGO est reconnu sur la Watch.

Le projet Xcode de la Watch se regenere avec `python3 ios/watch/gen-project.py`. Une variante de test (`-DKEEGO_WATCH_DEMO`) existe pour voir les ecrans avec des comptes d'exemple ; elle ne sert jamais aux versions installees.

## Publier sur l'App Store (via Xcode) : preparation

Etat : l'archive de distribution se prepare, mais RIEN n'a ete envoye a Apple et aucune fiche n'existe dans App Store
Connect. Les etapes de compte, de signature de distribution, de declarations et de soumission sont a faire par le
proprietaire du compte Apple.

AVERTISSEMENT LICENCE : KEEGO est un fork de KeePassXC (GPL, voir COPYING et LICENSE.GPL-2 / LICENSE.GPL-3). La GPL est
connue pour entrer en conflit avec les conditions de l'App Store (cas de VLC pour iOS, retire en janvier 2011). Ce n'est
pas un avis juridique : faire verifier ce point avant de soumettre, et verifier aussi la licence de Qt pour iOS.

Ce que le projet fait deja pour l'App Store :
- manifestes de confidentialite Apple : ios/PrivacyInfo.xcprivacy (app) et ios/autofill/PrivacyInfo.xcprivacy
  (extension). Aucun pistage, aucune donnee collectee. Raisons declarees (liste officielle d'Apple) : FileTimestamp
  C617.1 et 3B52.1 (fichiers de l'app et fichiers choisis par l'utilisateur), UserDefaults CA92.1 (reglages propres a
  l'app), SystemBootTime 35F9.1 (minuteries). Elles reposent sur une lecture des symboles du binaire (stat, fstat,
  lstat, standardUserDefaults, systemUptime) ; a revalider si le code change.
- numero de build : option KEEGO_BUILD_NUMBER (CFBundleVersion), a augmenter a chaque envoi ; version : 2.8.1 (la meme que le bureau ; l'app etait en 0.1.0 avant).
- build App Store : option KEEGO_WATCH_CARD=OFF masque la carte Apple Watch (fonction experimentale non livree).
- mode test (KEEGO_IOS_UI_TEST) a OFF.
- chiffrement : ITSAppUsesNonExemptEncryption est volontairement NON defini : c'est une declaration legale du
  proprietaire du compte (App Store Connect pose la question a l'envoi ; la distribution en France demande des
  documents specifiques).

Verifie (archive SANS signature, sur le Mac) : l'archive se construit ; app et extension portent la meme version
0.1.0 et le meme numero de build ; les deux manifestes sont dans l'archive ; aucune trace du mode test. NON verifie :
archive signee, certificat Apple Distribution, envoi, traitement par App Store Connect, revue d'Apple, affichage reel
sans la carte Watch.

Etapes :
1. App Store Connect (appstoreconnect.apple.com) > Apps > + > Nouvelle app : iOS, nom, langue, identifiant
   com.richardlavallee.keego (declare dans le compte par Xcode pour l'app, l'extension et l'App Group), SKU.
2. Sur le Mac, dans le Terminal (pas par SSH) : ~/Desktop/Archiver-KEEGO-AppStore.command (copie de
   ios/appstore-archive.sh). Le script construit l'archive signee, la controle et l'ouvre dans l'Organizer de Xcode.
   Pour un controle sans signature : KEEGO_UNSIGNED=1 ~/keego-build/appstore-archive.sh
3. Dans l'Organizer : Distribute App > App Store Connect > Distribute, signature automatique (cree le certificat Apple
   Distribution), repondre a la question sur le chiffrement, Upload.
4. Dans App Store Connect : attendre le traitement, puis remplir la fiche : politique de confidentialite (URL
   obligatoire), URL d'assistance, categorie, classification d'age, description, captures aux tailles demandees (celles
   de ~/Desktop/KEEGO-captures ne sont probablement pas aux bonnes tailles), confidentialite de l'app (a declarer par le
   proprietaire : KEEGO ne collecte rien ; les icones de sites sont facultatives, desactivees par defaut, et telechargent
   directement depuis le site de la fiche, sans serveur KEEGO).
5. Notes pour la revue : l'app n'a pas de compte ; fournir un fichier de base .kdbx de demonstration et son mot de passe.
6. Soumettre pour revue (a faire par le proprietaire du compte).

## Reglages, corbeille, historique, sante des mots de passe, etiquettes (iPhone et iPad)

- **Reglages** : delai de verrouillage (1, 5, 15 minutes, ou jamais sauf quand l'app quitte l'ecran), delai d'effacement du
  presse-papiers (15 s a 2 min, ou jamais), apparence (automatique, clair, sombre). Gardes sur l'appareil seulement.
- **Corbeille** (Reglages) : liste les fiches supprimees ; toucher une fiche la restaure ou la supprime pour de bon ;
  « Empty the trash » vide la corbeille. Chaque changement est enregistre sur l'appareil, comme les autres.
- **Historique** (fiche) : bouton « History (N) » quand la fiche a des versions anterieures ; toucher une version la restaure
  (la version courante reste dans l'historique).
- **Sante des mots de passe** (Reglages) : mots de passe faibles, reutilises, non changes depuis un an. Estimation grossiere
  (longueur et types de caracteres), calculee sur l'appareil ; seuls les titres sont affiches.
- **Etiquettes** : champ « Tags » dans le formulaire (separees par des virgules), affichees dans la fiche ; ce sont les
  etiquettes KDBX, compatibles avec le bureau.
- **Verifie** : compilation pour simulateur (pas encore pour appareil), affichage de la sante des mots de passe
  et de la corbeille vide sur le simulateur iPhone 17. **Non verifie** : choix des delais et de l'apparence (fenetre de choix
  iOS), restauration depuis la corbeille et depuis l'historique, etiquettes, iPad.

## Compiler et installer (sur un Mac)

1. Installer Xcode, Qt 6.8.3 pour macOS **et** pour iOS (`aqt install-qt mac ios 6.8.3 ios`), puis les dependances vcpkg pour le triplet `arm64-ios` : `botan`, `minizip`, `zlib` (le port botan de KEEGO force `--os=ios` et desactive `getentropy`).
2. Lancer `ios/build-ios.sh` : verification de compilation, sans signature.
3. Pour installer sur un appareil : `ios/build-ios.sh --sign`, ouvrir `keego-ios.xcodeproj` dans Xcode, choisir votre equipe dans *Signing & Capabilities* (votre identifiant Apple), brancher l'iPhone ou l'iPad, puis *Run*.
   Avec un compte Apple gratuit, l'app expire apres 7 jours ; avec un compte payant, elle peut passer par TestFlight.

L'identifiant de paquet `com.keego.mobile` est provisoire : a remplacer par le votre dans `ios/CMakeLists.txt` si besoin.

## Securite

- Pas de telemetrie, aucun secret dans les journaux. **Aucun reseau par defaut.**
- La base dechiffree reste en memoire uniquement et est liberee au verrouillage.
- **Face ID / Touch ID** (`ios/Biometrics.mm`) : desactive tant que l'utilisateur n'a pas accepte. Le mot de passe de la base est alors range dans le **Trousseau iOS**, dans un element que seul le capteur biometrique peut liberer (« cet appareil uniquement », code de l'appareil obligatoire, invalide si les visages ou empreintes inscrits changent). Si le mot de passe stocke ne deverrouille plus la base (change ailleurs), il est efface. Reglages permet de le retirer a tout moment.
- **Logos des sites** (`ios/SiteIcons.cpp`) : desactive par defaut. Active, l'icone est demandee **directement au site de l'entree**, en HTTPS uniquement, sans service tiers ; seul ce site voit la demande, rien de la base n'est envoye. Les icones sont mises en cache sur l'appareil ; desactiver l'option efface le cache.
- Copie locale des modifications : voir « Enregistrement des modifications ».
