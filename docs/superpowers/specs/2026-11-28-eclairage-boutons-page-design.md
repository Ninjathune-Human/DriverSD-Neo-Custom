# Éclairage des boutons de page du Neo : conception courte

Validée par Ninjathune le 28/11/2026 (« oui »).

## Intention

Les deux boutons tactiles du Stream Deck Neo, de chaque côté de l'Infobar, passent d'une page à l'autre. Ils sont rétroéclairés, mais DriverSD les laisse éteints : la remise à zéro faite à la connexion les éteint et rien ne les rallume. Ninjathune veut pouvoir les allumer ou les éteindre.

## Ce qui est construit

- Un interrupteur « Éclairer les boutons de page » dans l'onglet Infobar, à côté de la note qui explique ces deux boutons.
- Allumé : les deux boutons en blanc. Éteint : noir.
- Le réglage est enregistré dans config.json et réappliqué à chaque connexion du Neo.
- Par défaut : allumé, y compris pour une configuration qui n'a pas encore ce réglage.

## Protocole

Rapport de caractéristique de 32 octets : `03 06 touche r g b`, touche 8 ou 9 (les deux boutons tactiles, après les 8 touches).
Source : python-elgato-streamdeck, `StreamDeckNeo.set_key_color`.

## Approches

- **Retenue : interrupteur simple, blanc.** Ce que Ninjathune a demandé ; une seule commande.
- Écartée pour l'instant : choix de couleur. Possible plus tard, sur le même rapport.
- Écartée : allumer seulement le bouton qui mène à une page. Non demandé.

## Hors périmètre

Couleur, intensité séparée, éclairage différent par page.
