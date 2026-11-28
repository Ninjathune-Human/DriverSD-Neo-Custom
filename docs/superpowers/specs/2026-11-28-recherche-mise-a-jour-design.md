# Rechercher une mise à jour depuis le menu : conception courte

Validée par Ninjathune le 28/11/2026 (« oui » à « j'ajoute une ligne Rechercher une mise à jour dans le menu de l'icône »).

## Intention

L'application ne cherche une mise à jour qu'une minute après son démarrage puis toutes les 24 heures. Après une publication, Ninjathune devait la redémarrer pour la voir. Il veut lancer la recherche lui-même.

## Ce qui est construit

- Menu de l'icône : « Rechercher une mise à jour », juste avant « Lancer au démarrage de Windows ». Grisé avec « Recherche d'une mise à jour… » pendant une recherche.
- Même recherche que l'automatique ; une seule à la fois.
- Réponse par notification, seulement pour une recherche lancée à la main :
  - nouvelle version : « Version vX disponible : clic droit sur l'icône pour l'installer. » (la pastille et la ligne « Mettre à jour vers vX » apparaissent comme d'habitude) ;
  - à jour : « DriverSD-Neo Custom est à jour (vX). » ;
  - échec : « Recherche impossible : vérifie la connexion à Internet. »
- Pour cela la recherche distingue « à jour » et « échec » (wParam du message WM_APP_UPDATE).

## Approches

- **Retenue : ligne de menu et notification.** Le menu de l'icône est déjà là où se trouve « Mettre à jour vers vX ».
- Écartée : bouton dans la fenêtre de réglage. La fenêtre est souvent fermée ; le menu est toujours accessible.

## Hors périmètre

Changer le rythme automatique (démarrage + 24 h).
