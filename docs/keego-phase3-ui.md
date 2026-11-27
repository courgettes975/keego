# Phase 3 : rebranding de l'interface et thème moderne

Branche : `feature/03-keego-ui`. Statut : **compilé, testé automatiquement, testé manuellement (captures de la fenêtre, Windows, thèmes clair et sombre)**. Plusieurs écrans ne sont pas revus (voir « Limites »).

## Captures
| | |
|---|---|
| Avant (KeePassXC amont) | ![avant](images/avant-amont-deverrouillage.png) |
| Accueil KEEGO (clair) | ![accueil](images/keego-accueil-clair.png) |
| Entrées (clair) | ![clair](images/keego-entrees-clair.png) |
| Entrées (sombre) | ![sombre](images/keego-entrees-sombre.png) |
| Édition d'une entrée (sombre) | ![edition](images/keego-edition-sombre.png) |

Les données affichées sont fictives (bases de démonstration créées pour les captures).

## 1. Nom de produit dans toute l'interface
- `src/core/BrandTranslator.{h,cpp}` : traducteur Qt installé en dernier. Il demande la traduction aux catalogues existants et remplace « KeePassXC » par « KEEGO ». **Aucun des ~100 catalogues de langues n'est modifié** : les fusions avec l'amont restent simples et toutes les langues bénéficient du changement.
- Crédits conservés : « KeePassXC Team / team », « KeePassXC-Browser » et « KeePassXC-Proxy » ne sont jamais réécrits.
- Boîte « À propos » : nom KEEGO + mention « Fork non officiel de KeePassXC, sans affiliation avec le projet KeePassXC » ; remerciements aux auteurs d'origine inchangés.
- Accueil : « Bienvenue sur KEEGO » (chaîne ajoutée au catalogue français).
- Ressources Windows de `KEEGO.exe` : ProductName/FileDescription « KEEGO », société « KEEGO contributors (unofficial fork of KeePassXC) ».
- Tests : `tests/TestBrandTranslator.cpp` (10 cas : remplacement, crédits protégés, chaîne sans marque, traduction déléguée, `%n`).

## 2. Thème « moderne et épuré » inspiré d'Apple
Inspiration, pas copie : aucune ressource ni police Apple.
- **Palette** (`LightStyle.cpp`, `DarkStyle.cpp`) : gris neutres, texte `#1D1D1F` / `#F2F2F7`, accent bleu `#007AFF` (clair) / `#0A84FF` (sombre), remplace le vert d'origine. Fond clair `#F5F5F7`, fond sombre `#262628`.
- **Formes** (`BaseStyle.cpp`) : rayons 8 px (boutons, champs, listes déroulantes), 10 px (cadres), 6 px (onglets) ; champs et boutons plus hauts et plus aérés.
- **Bouton principal** : pastille bleue pleine dessinée nativement (texte blanc) ; survol discret sur tous les boutons.
- **Zones de texte multilignes**, **panneau de déverrouillage**, **info-bulles**, **menus** : angles arrondis (QSS).
- **Bannières de messages** (`KMessageWidget.cpp`) : teintes douces à plat (vert, bleu, ambre, rouge) qui suivent le thème, au lieu de blocs saturés.
- **Accueil** : grande icône, titre plus grand, sous-titre en couleur secondaire.

## 3. Icônes colorées (demande utilisateur)
- `src/gui/Icons.cpp` : table d'accents par icône d'action, deux tonalités (clair/sombre). Bleu = fichiers/réglages/rapports, vert = création, orange = édition, rouge = suppression, indigo = verrouillage, violet = mot de passe/TOTP/copie, turquoise = web/étiquettes/pièces jointes.
- Les icônes désactivées restent grises ; les icônes sélectionnées restent blanches ; les icônes sans accent gardent la couleur du texte.
- `clone()` du moteur d'icônes conserve désormais ses couleurs (il les perdait).

## 4. Icône de l'application
- Nouvelle icône originale (clé blanche sur carré arrondi bleu) : `share/icons/application/scalable/apps/keepassxc*.svg` (couleur, verrouillé, déverrouillé, monochromes clair/sombre) et `share/windows/keepassxc.ico` générée par `utils/keego/make-ico.ps1` (7 tailles, sans outil externe).
- Les noms de fichiers `keepassxc*` sont conservés volontairement (références internes). Le logo KeePassXC n'est plus utilisé par l'application.

## Vérifications
- Build : `BUILD_OK`. Suite de tests : 44/44 hors `testcli` ; `testcli` 3/3 cette fois (intermittence connue, voir `baseline-tests.md`) ; nouveaux tests de marque et de config réussis.
- Paquet `KEEGO-Portable` régénéré (76,8 Mo) et copié sur la clé `E:` : empreintes SHA-256 conformes, démarrage depuis la clé avec un `PATH` minimal, fenêtre « KEEGO ».
- Captures de la fenêtre seule via `--allow-screencapture` (option amont ; la capture d'écran est bloquée par défaut, ce qui est une protection voulue).

## Limites et points ouverts
- **Écrans revus visuellement** (clair, et sombre pour la plupart) : accueil, déverrouillage, liste d'entrées, édition d'entrée, paramètres de la base, paramètres de l'application, rapports, générateur de mots de passe, À propos, réglages de clé (dont la clé FIDO2).
- **Écrans non revus visuellement** : assistant « Nouvelle base de données » (les captures de cette fenêtre n'ont pas été exploitables et l'une d'elles montrait le bureau : supprimée), assistants d'import et d'export, Auto-Type, historique, menus contextuels, boîtes de dialogue de confirmation, thèmes « classique » et « auto » en contraste élevé.
- **Défauts trouvés à la revue finale et corrigés** : (1) boutons à bascule écrasés dans le générateur ; (2) accent gris en fenêtre inactive ; (3) graphie « KeepassXC » non remplacée ; (4) dans « À propos », la mention de fork et le remerciement à l'équipe d'origine étaient réécrits en « KEEGO » par le traducteur de marque : ils sont désormais protégés d'après le texte anglais source (test ajouté).
- **Liens de l'À propos** : « Website » et « Signaler les bogues » pointent encore vers le projet amont. À remplacer par ceux de KEEGO dès qu'ils existent (un fork ne doit pas envoyer ses bogues à l'amont).
- Le bouton « Close » de l'À propos reste en anglais (texte Qt standard sans traduction française, présent aussi dans l'amont).
- **Accessibilité non mesurée** : aucun ratio de contraste calculé ; les couleurs d'accent orange et turquoise sur fond clair peuvent être juste sous 4,5:1 (les icônes sont décoratives, les libellés restent en gris foncé). Navigation clavier et lecteur d'écran non testés.
- **Polices** : police système (Segoe UI sous Windows) ; pas de police « SF ».
- **Icône 16 px** (barre de titre) : la clé est peu lisible à cette taille ; elle ressemble à une loupe.
- **Textes encore en anglais ou KeePassXC** : chaînes sans traduction française, éventuelles chaînes non passées par `tr()` (ex. User-Agent HIBP, champ « Generator » des fichiers KDBX, libellé TOTP par défaut), aide hors ligne et fichiers de documentation.
- **Banner de pré-version** : l'avertissement « version de développement » s'affiche (base = snapshot de `develop`).
- **Déverrouillage lent par intermittence** : observé aussi sur la base amont non modifiée dans cet environnement (4 essais : un dépassement de 25 s, 12 s, 4,6 s, 3,6 s). Cause non étudiée ; ne pas l'attribuer au thème.
- Seul Windows x64 a été exécuté ; Linux et macOS : code non compilé ici (les chemins `Q_OS_MACOS` et le thème natif macOS n'ont pas été adaptés).
- Les modifications de `BaseStyle.cpp` (fichier dérivé de Phantomstyle) restent sous GPL-2/3 ; voir `licensing-and-trademarks.md`.
