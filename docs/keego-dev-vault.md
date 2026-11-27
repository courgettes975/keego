# Coffre développeur KEEGO

Branche : `feature/08-dev-vault`. Extension KEEGO, optionnelle, non officielle.

## 1. Ce que c'est
Un rangement pour les secrets de développement **dans la base de données**, sans nouveau format de fichier. Une entrée est un secret développeur quand elle porte l'attribut personnalisé `KEEGO.DevSecret.Kind`. Types :

| Type | Identifiant | Stockage du secret | Données en clair (attributs) |
|---|---|---|---|
| Clé d'API | `api-key` | champ mot de passe | `Service`, `Provider`, `Scopes` |
| Jeton Git (GitHub, GitLab, PAT) | `git-token` | champ mot de passe | `Service`, `Provider`, `Scopes`, nom d'utilisateur, URL |
| Secret client OAuth | `oauth-client` | champ mot de passe (identifiant client = nom d'utilisateur) | `Service`, `Scopes` (ex. URI de redirection) |
| Chaîne de connexion | `connection-string` | champ mot de passe (chaîne complète) | hôte:port, base, utilisateur (jamais le mot de passe) |
| Fichier `.env` | `env-file` | attribut **protégé** `Env` (texte complet) | `Variables` : **noms** des variables seulement |

Tag `dev`, groupe « Secrets développeur » créé au besoin, date d'expiration de l'entrée si demandée (utile pour les PAT). Un KeePassXC sans cette extension voit des entrées normales.

## 2. Utilisation
Base de données > Relevés > **Secrets développeur** :
- **Nouveau…** : type, nom, secret (masqué, case « Afficher »), service, compte, portées, expiration. La reconnaissance automatique propose le type quand on colle un jeton (« Reconnu : jeton d'accès personnel GitHub »).
- **Importer un fichier .env…** : stocke le fichier comme une seule entrée.
- **Copier la valeur** / **Copier au format NOM=valeur** (`GITHUB_TOKEN`, `GITLAB_TOKEN`, `DATABASE_URL`, ou le nom en majuscules) : passent par le presse-papiers sécurisé (type « jeton » : délai d'effacement propre, confirmation optionnelle).
- **Exporter en .env…** : écrit les variables **sans chiffrement**, après un avertissement (réponse par défaut : Non).
La liste n'affiche jamais un secret en entier : jeton = 4 premiers et 2 derniers caractères (valeurs courtes entièrement masquées), chaîne de connexion avec le mot de passe remplacé par `****`, `.env` = nombre de variables (noms en infobulle).

## 3. Reconnaissance des formats (heuristique)
Préfixes et longueurs publiques : GitHub (`ghp_`, `github_pat_`, `gho_/ghu_/ghs_/ghr_`), GitLab (`glpat-`), AWS (identifiant `AKIA`/`ASIA`), Slack (`xox…`), Google (`AIza`), Stripe (`sk_/rk_ live/test`), npm (`npm_`), clés `sk-…`, chaînes de connexion (URL ou `Server=…;Password=…`), fichiers `.env` (au moins deux lignes `NOM=valeur`).
**C'est une aide à la saisie** : elle ne prouve pas qu'un jeton est valide ou actif, ne le teste jamais en ligne, et un format inconnu n'est simplement pas reconnu. Un format peut changer côté service.

## 4. Fichiers `.env`
Lecture : `NOM=valeur`, préfixe `export`, commentaires `#` (ligne ou fin de ligne précédée d'un espace), guillemets simples (littéral), guillemets doubles (`\n \t \" \\`, valeurs sur plusieurs lignes), fins de ligne CRLF. Les lignes invalides sont ignorées et signalées par leur **numéro**, jamais par leur contenu. Écriture : guillemets seulement si nécessaire (espaces, `#`, `$`, guillemets, barre oblique inverse, retours à la ligne), relecture identique garantie par test.
Non géré : substitution de variables (`${AUTRE}`), fichiers `.env` multiples/fusion, dotenv-vault.

## 5. Sécurité : limites
- Le texte `.env` complet est conservé tel quel (y compris lignes non comprises et commentaires). Les **noms** des variables sont en clair dans les attributs de l'entrée : ne pas y mettre d'information sensible.
- Aucun appel réseau : aucun jeton n'est vérifié, révoqué ni renouvelé automatiquement. L'expiration est un rappel (liste, recherche « expirée »), pas une rotation.
- Les chaînes de connexion `Server=…;Password="a;b"` avec `;` dans un mot de passe entre guillemets peuvent être mal masquées dans la liste ; le champ mot de passe de l'entrée reste exact.
- Pas de détection de secrets dans les entrées existantes ni d'analyse de dépôts.
- Les valeurs passent brièvement par des `QString` (effacement mémoire « au mieux »).

## 6. Tests
`tests/TestDevSecrets.cpp` (23 cas) : reconnaissance (10 formats, refus des cas proches), masquage, `.env` (bases, guillemets, multi-lignes, ligne non fermée, avertissements sans valeurs, aller-retour), noms de variables, chaînes de connexion (URL, clé=valeur, invalides, masquage), noms suggérés, création de chaque type, `.env` protégé, aucun secret dans les attributs publics, erreurs ne créant rien, expiration, fournisseur, listes masquées, entrées ordinaires/falsifiées/corbeille ignorées. `tests/TestDevSecretsReport.cpp` : lignes, absence de secret en clair, état des boutons. Les faux jetons sont construits par répétition de caractères.
Non testé : boîtes de fichier et de saisie dans l'interface réelle.
