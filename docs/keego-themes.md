# Thèmes « KEEGO clair » et « KEEGO sombre » (PC)

KEEGO propose deux thèmes optionnels pour la version PC (Windows et macOS). Ils s'ajoutent aux thèmes existants (automatique, clair, sombre, classique), qui ne changent pas.

## Les activer

Menu **Affichage > Thème**, puis « KEEGO clair » ou « KEEGO sombre ». Le choix est enregistré dans le réglage `GUI/ApplicationTheme` (valeurs `keego-light` et `keego-dark`). Le changement s'applique sans redémarrer.

## Ce que changent ces thèmes

| Écran | Avec un thème KEEGO | Autres thèmes |
|---|---|---|
| Fenêtre principale | Palette bleu-gris, boutons arrondis, barre d'outils blanche avec filet | inchangé |
| Aperçu de la fiche | À droite de la liste (trois colonnes), largeur minimale 360 px | sous la liste |
| Liste des fiches | Cartes : pastille colorée avec les initiales (ou l'icône choisie), titre, identifiant, code à usage unique en direct pour la fiche sélectionnée | tableau à colonnes |
| Détail d'une fiche | Pastille dans l'en-tête, anneau de décompte autour du code, boutons de copie, symboles en rouge et chiffres en bleu dans le mot de passe, champs sur une colonne | disposition d'origine |
| Déverrouillage | Panneau de présentation à gauche du formulaire (fenêtre d'au moins 900 px) | formulaire seul |
| Rapport de santé | Bandeau en haut : score sur 100 et quatre compteurs (mots de passe faibles, réutilisés, non modifiés depuis un an, sans code à usage unique) | tableau seul |

Les réglages et les boîtes de dialogue prennent la palette du thème sans autre changement de disposition.

## Choix de confidentialité

- Le code à usage unique n'est affiché dans la liste que pour la fiche **sélectionnée**, pour ne pas exposer des codes valides à quelqu'un qui regarde l'écran.
- Le bandeau de santé calcule ses chiffres sur la base ouverte, à partir du même contrôle que le tableau en dessous. Aucun mot de passe ni résultat n'est envoyé ailleurs, et rien n'est enregistré dans la base.

## Comment est calculé le bandeau de santé

- Sont comptées les fiches qui ont un mot de passe, hors corbeille et hors fiches exclues des rapports.
- **Faibles** : qualité du mot de passe inférieure à « bonne » (même règle que le tableau).
- **Réutilisés** : fiches dont le mot de passe est identique à celui d'une autre fiche comptée.
- **Non modifiés depuis un an** : date de dernière modification de la fiche plus ancienne que 365 jours.
- **Sans code à usage unique** : fiches sans champ TOTP.
- **Score** : part des fiches comptées dont le mot de passe est de qualité au moins « bonne » et utilisé une seule fois, arrondie en pourcentage. L'anneau est vert à partir de 80, ambre à partir de 50, rouge en dessous.

## Colonnes de la liste

En mode cartes, les colonnes que vous aviez choisies sont gardées de côté et c'est cet état qui est enregistré. Elles reviennent quand vous repassez à un autre thème.

## Fichiers du code

- `src/gui/styles/keego/` : style (`KeegoStyle`) et feuille de style `keegostyle.qss`.
- `src/gui/entry/EntryView.cpp` : liste en cartes. `src/gui/entry/EntryAvatar.h` : initiales et couleur de la pastille.
- `src/gui/EntryPreviewWidget.cpp` : détail de la fiche. `src/gui/CountdownRing.h` : anneau de décompte.
- `src/gui/DatabaseOpenWidget.cpp` : panneau de présentation du déverrouillage.
- `src/gui/DatabaseWidget.cpp` : aperçu à droite de la liste.
- `src/gui/reports/HealthSummary.h` et `ReportsWidgetHealthcheck.cpp` : bandeau de santé.

## Vérifié et non vérifié

Vérifié sur Windows : compilation, tests automatiques, captures des deux thèmes (fenêtre principale, liste, aperçu, déverrouillage, rapport de santé, réglages) avec une base de démonstration, et thème classique inchangé.

Non vérifié :
- macOS (non compilé avec ces thèmes) ;
- le changement de thème à chaud pour chaque écran déjà ouvert ;
- le glisser-déposer, le menu contextuel et la recherche avec les cartes ;
- une très grande base (la liste se redessine chaque seconde) ;
- les fenêtres de plus de 1240 px de large ;
- la version iPhone et iPad, qui a sa propre interface.
