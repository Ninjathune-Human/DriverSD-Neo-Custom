# Disposition de l'Infobar : conception courte

Validée par l'utilisateur le 28/11/2026.

## Intention

Dans l'onglet Infobar, l'utilisateur place lui-même chaque élément affiché, et choisit sa police et sa taille.

## Ce qui change

- **Éléments** : en mode Horloge, l'heure et la date ; en mode Page, le nom de la page et les points. Le réglage vaut pour toutes les pages, comme le mode.
- **Déplacer** : un aperçu agrandi de l'Infobar (248 × 58 px) dans le panneau. Cliquer un élément le choisit ; le glisser le déplace, à la souris, au doigt ou au stylet. Les flèches du clavier le décalent d'un pixel.
- **Aimants** : les marges gauche et droite (x = 16 et 232), le centre horizontal (x = 124) et le milieu vertical (y = 29), à 4 px près.
- **Régler l'élément choisi** :
  - police (sauf pour les points) ;
  - taille : texte de 10 à 48 px, points de 4 à 16 px de diamètre ;
  - alignement Gauche, Centre ou Droite, qui fixe de quel côté le texte s'allonge quand il change (09:33 devient 10:00, samedi devient mercredi).
- **Polices** : une courte sélection présente sur Windows 10 et 11, chacune affichée dans son style dans la liste. Il y en a dix : Segoe UI, Bahnschrift, Calibri, Corbel, Arial, Verdana, Trebuchet MS, Georgia, Cambria et Consolas.
- **Inchangé** : la graisse et la couleur de chaque élément.
- **Par défaut**, la disposition reproduit l'actuelle :

| Élément | Position | Police | Taille | Alignement |
|---|---|---|---|---|
| Heure | x 16, y 29 | Segoe UI | 30 | gauche |
| Date | x 232, y 29 | Segoe UI | 14 | droite |
| Nom de la page | x 16, y 29 | Segoe UI | 22 | gauche |
| Points | x 232, y 29 | sans objet | 6 | droite |

## Approches

- **Retenue** : la position est un point d'ancrage (bord gauche, centre ou bord droit selon l'alignement, et milieu vertical), enregistré dans `config.json`. L'aperçu du panneau est dessiné en HTML pendant le glisser, et le Neo comme le dessin du Neo reçoivent le rendu de l'exe après chaque dépôt.
- **Écartée** : une position du coin haut gauche, sans alignement. Le texte qui change de longueur déborderait d'un côté imprévu.
- **Écartée** : toutes les polices du PC. L'utilisateur a choisi une courte sélection.

## Contraintes

- `config.json` garde la version 1 : une clé absente ou fausse reprend sa valeur par défaut, sans erreur.
- L'exe refuse une police hors de la liste, une taille ou une position hors limites, ou un élément inconnu.
- La règle de l'appli : une modification est enregistrée aussitôt.

## Laissé au constructeur

- Le détail du rendu GDI : ancrage horizontal et centrage vertical sur la cellule du texte.
- Le facteur d'agrandissement de l'aperçu.
- Le style des repères d'aimant.
