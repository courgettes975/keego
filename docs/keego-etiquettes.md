# Couleurs des étiquettes

KEEGO permet de donner une couleur à chaque étiquette, avec tous les thèmes.

## Utiliser

1. Dans le panneau « Recherches et étiquettes » (sous les groupes), faites un clic droit sur une étiquette.
2. **Changer la couleur…** ouvre le sélecteur de couleur ; **Retirer la couleur** revient à l'icône normale.
3. La couleur s'affiche sous forme d'un disque devant l'étiquette dans ce panneau et dans le menu **Entrées > Étiquettes**.

« Retirer l'étiquette » (qui l'enlève de toutes les fiches) supprime aussi sa couleur.

Ce que KEEGO ne propose pas : renommer une étiquette. Pour la renommer, ajoutez la nouvelle aux fiches concernées, puis retirez l'ancienne depuis le panneau.

## Où c'est enregistré

Dans la base, comme donnée personnalisée (`CustomData` des métadonnées), sous la clé `KEEGO_TagColors`. La valeur est un objet JSON de la forme `{"Travail":"#2f54c9","Perso":"#078a63"}`.

- Les couleurs voyagent avec le fichier `.kdbx` : elles sont chiffrées avec le reste de la base.
- C'est une extension facultative : les autres programmes KeePass gardent cette donnée sans la lire ni la modifier, et ouvrent la base normalement.
- Aucune étiquette n'est stockée ailleurs ; une couleur dont l'étiquette n'est plus utilisée reste dans le fichier tant qu'on ne la retire pas (elle n'est pas affichée).

## Vérifié et non vérifié

Vérifié sur Windows :
- compilation ;
- test automatique `testdatabase` : enregistrement en `#rrggbb`, noms d'étiquettes avec accents, guillemets et séparateurs, saisies invalides ignorées, enregistrement puis réouverture du fichier, suppression ;
- affichage des couleurs dans le menu **Entrées > Étiquettes** avec les thèmes KEEGO clair et sombre (couleurs lues dans une base importée).

Non vérifié :
- le clic droit dans le panneau et le sélecteur de couleur, que je n'ai pas pu essayer à l'écran ;
- l'affichage des disques dans le panneau (il était replié dans ma configuration d'essai) ;
- macOS ;
- la fusion de deux bases qui n'ont pas les mêmes couleurs : le JSON est stocké dans une seule clé, donc en cas de conflit c'est la plus récente qui l'emporte.
