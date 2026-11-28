# Extension navigateur KEEGO Browser

Extension Chrome / Edge / Brave (Manifest V3) qui relie le navigateur à KEEGO : proposition d'enregistrement des comptes, remplissage de l'identifiant, du mot de passe, du TOTP et des champs d'identité et d'adresse. Fork non officiel de KeePassXC-Browser (GPL-3), dans `browser-extension/` (origine et modifications : `browser-extension/UPSTREAM.md`).

## Ce qui est fourni

| Élément | Où |
|---|---|
| Extension (à charger en mode développeur) | `KEEGO-fichiers\extension-navigateur\` dans le paquet ; sources dans `browser-extension/extension/` |
| Proxy de messagerie native | `KEEGO-fichiers\keego-proxy.exe` |
| Identifiant de l'extension (fixe, via le champ `key`) | `lgehcbjlmhcnihgjjlpoidbjdnodcicb` |
| Nom d'hôte natif | `org.keego.browser` (distinct de KeePassXC) |
| Tube local de communication | `org.keego.Browser.Server_<utilisateur>` (distinct de KeePassXC) |

KEEGO n'accepte que cette extension (une seule origine autorisée dans le script de messagerie native) et n'utilise plus ni le nom d'hôte ni le tube de KeePassXC : il ne parle jamais à un KeePassXC installé, et inversement.

## Mise en route

1. Dans KEEGO : Outils > Paramètres > Intégration navigateur : activer l'intégration, cocher votre navigateur. **Cela écrit une clé de registre** `HKEY_CURRENT_USER\Software\<navigateur>\NativeMessagingHosts\org.keego.browser` et un fichier JSON, même en mode portable ; décocher le navigateur les retire. Le chemin enregistré est celui de `keego-proxy.exe` : si vous déplacez la clé USB, décochez puis recochez.
2. Dans le navigateur : `chrome://extensions`, activer le mode développeur, « Charger l'extension non empaquetée », choisir `KEEGO-fichiers\extension-navigateur`. Le navigateur affichera l'avertissement habituel des extensions non empaquetées.
3. Base déverrouillée dans KEEGO : cliquer l'icône de l'extension, « Connecter ». KEEGO demande un nom pour cette association (la clé du navigateur est alors stockée dans la base, comme pour KeePassXC).

L'intégration est **désactivée par défaut**. Aucun accès réseau : tout passe par la messagerie native et un tube local.

## Fonctions

- **Enregistrement des comptes** : après l'envoi d'un formulaire de connexion, l'extension propose d'enregistrer (ou de mettre à jour) l'entrée ; **vous validez dans la bannière**, rien n'est enregistré sans cette confirmation. Titre, adresse, identifiant et mot de passe sont créés dans la base.
- **Remplissage** de l'identifiant et du mot de passe (icône dans le champ, menu de l'extension, raccourcis Alt+Maj+U / Alt+Maj+P).
- **TOTP** (code à usage unique) : si l'entrée a un TOTP configuré, le code est rempli dans le champ détecté (Alt+Maj+O ou remplissage automatique, selon les réglages de l'extension). Les codes HOTP ne sont pas pris en compte par ces champs (non vérifié).
- **Champs divers (identité, adresse)** : ajoutez à l'entrée des attributs personnalisés dont le **nom** est `KPH: addr.<jeton>` (onglet « Avancé » de l'entrée, valeur : le texte). Les jetons sont ceux de l'attribut HTML `autocomplete` :
  `name`, `given-name`, `additional-name`, `family-name`, `email`, `tel`, `organization`, `street-address`, `address-line1`, `address-line2`, `postal-code`, `address-level2` (ville), `address-level1` (région), `country`, `country-name`, `bday`.
  Quand le site déclare `autocomplete`, il est utilisé ; sinon l'extension devine d'après `name`, `id`, `placeholder` et `aria-label` (français et anglais). Ne sont **jamais** remplis : champs cachés, désactivés, en lecture seule, déjà renseignés, mots de passe, champs dont `autocomplete` désigne autre chose. Le nom complet et l'adresse complète sont reconstitués si seuls les éléments sont fournis.

## Vérifications faites

- Tests unitaires `testbrowser` (97 vérifications, dont 2 nouvelles) : l'entrée transmise à l'extension contient identifiant, mot de passe, TOTP à 6 chiffres et seulement les attributs `KPH: ` ; le script de messagerie native porte le nom d'hôte KEEGO et l'unique origine autorisée ; le tube n'est plus celui de KeePassXC.
- `browser-extension/tests/keego-address.test.js` (Node, sans dépendance) : extraction des valeurs, classement par `autocomplete` et par motifs, champs ignorés, nom complet reconstitué.
- Essai de bout en bout du protocole : un client Node (le `nacl` de l'extension) lance le vrai `keego-proxy.exe`, échange les clés (`change-public-keys`) avec une instance KEEGO dont l'intégration était activée, puis demande `get-databasehash` chiffré : réponse correcte, version `2.8.0-snapshot` (donc bien KEEGO), base déverrouillée atteinte.
- Le paquet signé contient le proxy (signé par KEEGO) et l'extension ; `verify-package.ps1` : conforme. Le proxy du paquet démarre avec un PATH minimal (ses DLL sont trouvées).

## Non vérifié (à essayer avant de vous y fier)

- **Chargement dans un vrai Chrome / Edge / Brave** : l'extension n'a pas été chargée dans un navigateur, ni l'association (boîte de nom côté KEEGO), ni un remplissage ou un enregistrement sur un vrai site. Le code d'interface de l'extension est celui de KeePassXC-Browser 1.10.4.1 (non modifié hors la liste de `UPSTREAM.md`).
- Le remplissage d'adresse (`address.js`) n'est testé que sur des champs simulés, pas sur de vrais formulaires (frameworks, champs en iframe, listes déroulantes de pays).
- Edge, Brave, Vivaldi : le même script de messagerie native est écrit pour eux, non essayé. Firefox : non pris en charge (pas d'identifiant d'extension Firefox).
- Les icônes de l'extension sont encore celles de l'amont.

## Limites et risques

- Pas d'enregistrement automatique des **adresses** : l'enregistrement par la bannière ne crée que titre, adresse du site, identifiant et mot de passe ; les attributs d'adresse se saisissent dans KEEGO. Pas d'enregistrement sans confirmation, par choix.
- L'identifiant fixe vient du champ `key` du manifeste : toute extension chargée avec ce même manifeste aurait le même identifiant. La protection réelle est l'association par base, que vous approuvez dans KEEGO. Ne validez pas une demande d'association que vous n'avez pas déclenchée.
- La clé privée générée pour calculer l'identifiant n'est pas dans le dépôt ; elle ne servirait qu'à empaqueter un `.crx`. Pas de publication sur le Chrome Web Store.
- Les identifiants ne sont envoyés qu'au site dont l'adresse correspond à l'entrée (logique de l'amont, non modifiée).
