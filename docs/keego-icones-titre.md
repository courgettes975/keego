# Icône d'une entrée d'après son titre

Statut : **codé, testé en unité sur Mac, pas encore vérifié à l'écran**. Version bureau (Windows, macOS) seulement ;
l'app iPhone/iPad n'est pas concernée pour l'instant.

## Ce que ça fait

Le bouton « Télécharger la favicône » de la fiche d'une entrée (et la boîte de téléchargement groupé) cherche d'abord
l'icône du site de l'**URL** de l'entrée, comme avant. Si l'URL ne donne rien, ou s'il n'y a pas d'URL, KEEGO essaie
ensuite le site que le **titre** de l'entrée semble nommer. Le message de la fiche indique le site utilisé
(« Icône trouvée grâce au titre de l'entrée : github.com »).

## Comment le site est deviné (`src/core/TitleHosts.h`)

1. Chaque mot du titre qui ressemble à un nom de site est retenu : `impots.gouv.fr (perso)` donne `impots.gouv.fr`,
   `Mon compte bob@example.org` donne `example.org`, `https://www.keepassxc.org/x` donne `keepassxc.org`.
2. Sinon, on devine `<nom>.com` à partir du titre entier (s'il a deux mots au plus) puis de son premier mot, sans
   accents ni espaces : `GitHub` donne `github.com`, `Stack Overflow` donne `stackoverflow.com` puis `stack.com`.
3. Trois sites au plus. Un nom privé (`nas.local`, `.lan`, `.home`, `.internal`...) n'est jamais cherché ni deviné.

## Ce qui est envoyé, et quand

- Seulement quand vous demandez l'icône : jamais en arrière-plan, jamais à l'ouverture d'une base.
- Seul le fichier `https://<site>/favicon.ico` est demandé (et le service DuckDuckGo, si vous l'avez activé dans
  Paramètres > Sécurité). Le titre lui-même n'est envoyé nulle part.
- Le titre passe après l'URL : un site déjà couvert par l'URL n'est pas demandé deux fois.
- Dans le téléchargement groupé, seules les entrées qui ont une URL essaient aussi le titre. Les entrées sans URL se
  traitent une par une, avec le bouton de la fiche, où le résultat se voit avant d'être gardé.
- Réglage : Paramètres > Sécurité > « Si aucune icône n'est trouvée, essayer le site nommé par le titre de
  l'entrée » (activé par défaut ; clé `Security/IconTitleFallback`). Décoché, le comportement redevient celui d'avant.

## Limite à connaître

Un titre comme « Courriel » devient `courriel.com`, qui peut être un site sans rapport : l'icône trouvée n'est alors
pas la bonne. Le message nomme le site utilisé ; l'icône se change comme n'importe quelle icône.

## Vérifié

- Compilation du bureau sous macOS (Apple Silicon) et sous Windows (Visual Studio, Qt 6.8.3).
- `testicondownloader` : 40 cas réussis sous macOS et sous Windows (les 26 anciens sur les URL, plus 14 nouveaux sur les titres et l'ordre des adresses essayées). `testcertificatevault` et `testcertificatesreport` passent aussi sous Windows.
- Le paquet portable Windows se lance (fenêtre ouverte, processus arrêté ensuite) et passe `verify-package.ps1`.

## Pas vérifié

- Le bouton, le message et la boîte de téléchargement groupé à l'écran, avec un vrai téléchargement.
- `testcli` : échecs intermittents sous Windows, sans rapport apparent avec cette fonction (cause non diagnostiquée, voir `keego-installateur-windows.md`).
