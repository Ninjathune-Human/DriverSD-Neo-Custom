![DriverSD-Neo Custom](banner.png)

# DriverSD-Neo Custom

Petite application Windows qui pilote le **Stream Deck Neo** d'Elgato à la place du logiciel Stream Deck : lancer des jeux et des applications, envoyer des raccourcis clavier, commander OBS, et faire tourner des plugins simples comme **Dictée Claude**.

- Un seul exécutable de moins de 500 Ko, sans installation, sans Node.js ni runtime embarqué. Aucun droit administrateur.
- Démarre avec Windows et affiche la page 1 sur le Neo dès qu'il est branché.
- Au repos, fenêtre fermée : aucune boucle d'interrogation. Les seuls réveils sont l'horloge de l'Infobar (une fois par minute, si elle est choisie) et la reconnexion à OBS (toutes les 10 s, seulement si une touche OBS est affichée et qu'OBS n'est pas joint).
- La fenêtre de réglage n'existe que lorsqu'elle est ouverte : la fermer libère tout ce qu'elle utilisait.

Page de présentation : [index.html](index.html) (publiable avec GitHub Pages).

> **État** : le protocole du Neo est celui de la bibliothèque open source python-elgato-streamdeck, mais DriverSD-Neo Custom n'a pas encore été vérifié sur un Neo réel. Les retours d'essai sont les bienvenus.

## Comment ça marche

```
Neo ──USB (HID)──> DriverSD-Neo Custom ──> Ouvrir, Raccourci, Dossier
                         │      │
                         │      ├──WebSocket──> OBS (obs-websocket 5)
                         │      └──script──> plugins (Dictée Claude…)
                         └── fenêtre de réglage (WebView2, ouverte à la demande)
```

1. **Attendre.** L'application s'abonne aux arrivées et départs de périphériques USB. Quand le Neo apparaît, elle l'ouvre et lui envoie les 8 images et l'Infobar de la page affichée.
2. **Écouter.** Un seul fil lit les appuis. L'action part à l'enfoncement de la touche ; un raccourci reste enfoncé tant que la touche l'est.
3. **Ne renvoyer que ce qui change.** Chaque image envoyée est gardée ; une touche n'est renvoyée au Neo que si son image a changé.

## Installation

1. **Quitter le logiciel Elgato.** Deux applications ne peuvent pas piloter le Neo en même temps. Clic droit sur l'icône Stream Deck de la zone de notification, puis Quitter. Retirez-le aussi du démarrage : **Paramètres > Applications > Démarrage**, désactivez Stream Deck (ou désinstallez-le).
2. Téléchargez `DriverSD-Neo-Custom.exe` depuis la page [Releases](../../releases/latest).
3. Placez-le dans votre dossier utilisateur : tapez `%LOCALAPPDATA%\Programs` dans la barre d'adresse de l'Explorateur, créez-y le dossier `DriverSD-Neo Custom` et mettez-y l'exe. Les mises à jour peuvent alors remplacer l'exe sans rien demander à Windows. Aucun droit administrateur n'est nécessaire.
4. Lancez-le. Windows peut afficher un écran SmartScreen bleu, car l'exécutable n'est pas signé : cliquez sur **Informations complémentaires > Exécuter quand même**.

Au premier lancement, le Neo affiche une page vide, « Page 1 », et le lancement au démarrage de Windows est **activé** (décochable dans le menu). S'il est activé, il lance toujours la dernière copie ouverte de l'application, jamais une ancienne copie restée ailleurs. L'application s'installe dans la zone de notification ; si l'icône n'est pas visible, elle se trouve sous la flèche « Afficher les icônes cachées ».

La fenêtre de réglage utilise le runtime Microsoft Edge WebView2, présent sur Windows 11 et sur la plupart des Windows 10 à jour. S'il manque, l'application l'indique et donne le lien de téléchargement.

## Utilisation

**Icône de la zone de notification** : un clic gauche ouvre la fenêtre de réglage. Un clic droit ouvre le menu :

```
Neo connecté
─────────────
✓ Lancer au démarrage de Windows
Quitter
```

**Fenêtre de réglage** : le Neo à gauche, les réglages à droite, en trois onglets.

- **Touches** : cliquez une touche du Neo dessiné, puis choisissez son action.
  - *Ouvrir une application* : un jeu, une application, un raccourci `.lnk` ou `.url`, un fichier, un dossier ou une adresse. Choisissez la cible avec Parcourir, ou glissez un fichier depuis l'Explorateur sur une touche. Le titre et l'icône sont proposés automatiquement.
  - *Raccourci* : cliquez le champ, puis appuyez sur la combinaison. Elle reste enfoncée tant que vous tenez la touche du Neo, ce qui permet de la maintenir en jeu.
  - *OBS* : changer de scène, démarrer ou arrêter l'enregistrement ou le direct, couper un son. La touche s'allume avec un liseré (bleu pour la scène à l'antenne, rouge pour l'enregistrement, le direct et un son coupé), y compris quand l'action est faite dans OBS. La connexion se règle dans la section repliable « Connexion à OBS ».
  - *Dossier* : va à une autre page.
  - Titre et icône se changent pour chaque touche ; déposez une image PNG, JPG ou ICO sur l'aperçu. « Vider la touche » est toujours visible.
  - Glissez une touche sur une autre pour les échanger. Pour la ranger sur une autre page, survolez le numéro de cette page pendant le glisser : elle s'ouvre, puis déposez la touche.
- **Infobar** : nom de la page (avec un point par page) ou horloge (heure et date). L'aperçu sous ce choix se manipule :
  - glissez un élément pour le placer : il se cale sur les bords, le centre et le milieu ; les flèches du clavier le décalent d'un pixel ;
  - pour l'élément choisi, réglez la police (Segoe UI, Bahnschrift, Calibri, Corbel, Arial, Verdana, Trebuchet MS, Georgia, Cambria ou Consolas), la taille (10 à 48 px, ou le diamètre des points, 4 à 16 px) et l'alignement ;
  - l'alignement fixe de quel côté le texte s'allonge quand il change (09:33 devient 10:00).
- **Plug-ins** : déposez le `.zip` d'un plugin ; une confirmation affiche son auteur et la commande qu'il lancera. Glissez ensuite une action du plugin sur une touche du Neo (ou cliquez-la pour la placer sur la touche choisie).

**Pages** : jusqu'à 10. L'indicateur sous le Neo dessiné change de page et en ajoute (« + »). Le nom et la suppression de la page affichée sont au-dessus du Neo. Sur le Neo, les deux touches tactiles de part et d'autre de l'Infobar passent à la page précédente ou suivante, en boucle. Elles sont éclairées en blanc ; l'interrupteur « Éclairer les boutons de page », en bas de l'onglet Infobar, les éteint ou les rallume.

**Configuration** (menu en haut à droite) : exporter toute la configuration dans un fichier `.json`, ou en importer une. Le mot de passe d'OBS n'est pas exporté.

Chaque modification est enregistrée aussitôt.

## Mises à jour

Une minute après le démarrage, puis une fois par jour, l'application demande à GitHub quelle est la dernière version publiée. C'est la seule connexion à Internet qu'elle fait d'elle-même ; le téléchargement n'a lieu que quand vous cliquez.

- **Rechercher une mise à jour**, dans le menu de l'icône, lance la recherche tout de suite ; une notification répond (nouvelle version, à jour, ou recherche impossible).
- **Pastille** : si une version plus récente existe, un point rouge apparaît sur l'icône, « Mettre à jour vers v1.0.N » en tête de son menu, et un bouton **Mettre à jour** dans l'en-tête de la fenêtre.
- **Installation**, en un clic sur l'un ou l'autre :
  - l'application télécharge le nouvel exe et vérifie son empreinte SHA-256 publiée par GitHub ;
  - elle met le nouvel exe à la place de l'ancien, puis redémarre ;
  - le Neo se rallume sur la page 1, et une notification confirme la version installée.
- **Réglages** : pages, touches, plugins, Infobar et connexion OBS sont conservés. Ils sont dans `%APPDATA%\DriverSD-Neo Custom`, hors de l'exe.
- **Dossier protégé** : si l'exe est dans un dossier qui n'accepte pas l'écriture, comme `C:\Program Files`, la mise à jour s'installe dans `%LOCALAPPDATA%\Programs\DriverSD-Neo Custom`. Le lancement au démarrage y pointe désormais, et une notification indique que l'ancien dossier peut être supprimé.
- **En cas d'échec** (réseau, fichier différent de celui publié, écriture refusée), rien n'est remplacé et un message dit pourquoi.
- **Numéro de version** : il est affiché en bas du menu Configuration de la fenêtre.

Le plugin Dictée Claude n'est pas mis à jour par ce mécanisme : déposez son nouveau zip dans l'onglet Plug-ins.

## Dictée Claude

Le plugin [Dictée Claude](plugins/dictee-claude) est publié avec chaque version, sous le nom `Dictee-Claude.zip`. Déposez-le dans l'onglet Plug-ins, confirmez, puis placez l'action « Dicter » sur une touche.

- 1er appui : la dictée de Claude Desktop démarre et la touche passe en enregistrement.
- 2e appui : la dictée s'arrête, le message part et la touche revient au repos.
- Journal du dernier appui : `%TEMP%\claude-dictee.log`.

## Écrire un plugin

Un plugin est un dossier, distribué en `.zip`, qui contient un `plugin.json`, des images et un script. Chaque appui lance la commande `run` sans fenêtre, dans le dossier du plugin.

```json
{
  "id": "ninjathune.dictee-claude",
  "name": "Dictée Claude",
  "version": "1.2.0",
  "author": "Ninjathune",
  "actions": [
    {
      "id": "dicter",
      "name": "Dicter",
      "description": "1er appui : dictée. 2e appui : arrêt et envoi.",
      "icon": "imgs/action.png",
      "states": [
        { "name": "IDLE", "image": "imgs/key.png" },
        { "name": "REC", "image": "imgs/key-rec.png" }
      ],
      "run": ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "{plugin}\\claude-dictee.ps1"],
      "timeout": 45,
      "onPress": "next-state"
    }
  ]
}
```

| Champ | Règle |
|---|---|
| `id` | Lettres minuscules, chiffres, `.`, `_`, `-`. Sert de nom de dossier. |
| `name`, `actions` | Obligatoires. |
| `states` | De 1 à 8 états, chacun avec un nom et une image (chemin relatif au dossier du plugin, sans sortir de celui-ci). |
| `run` | Programme puis arguments. `{plugin}` est remplacé par le dossier du plugin installé. |
| `timeout` | De 1 à 600 secondes, 45 par défaut. |
| `onPress` | `"next-state"` passe tout de suite à l'état suivant pendant que le script tourne ; `"none"` (par défaut) attend sa réponse. |

**Protocole de sortie** : la dernière ligne de la forme `ETAT:<nom>` choisit l'état affiché par son nom, par exemple `ETAT:REC`.

- Un code de sortie non nul, ou un dépassement du délai, remet l'état 0 et affiche une alerte brève (« ! ») sur la touche.
- Un nouvel appui pendant que le script tourne l'arrête, avec tout ce qu'il a lancé, et remet l'état 0.
- Le script tourne avec les droits de l'utilisateur, comme dans le logiciel Elgato : n'installez que des plugins dont vous connaissez l'auteur.

## Réglages enregistrés

| Réglage | Emplacement |
|---|---|
| Pages, touches, Infobar, connexion OBS | `%APPDATA%\DriverSD-Neo Custom\config.json` ; version précédente : `config.prev.json` |
| Plugins installés | `%APPDATA%\DriverSD-Neo Custom\plugins\<id>\` |
| Mot de passe d'OBS | Dans `config.json`, chiffré par Windows (DPAPI) pour votre session |
| Données de la fenêtre de réglage | `%LOCALAPPDATA%\DriverSD-Neo Custom\WebView2\` |
| Premier lancement | `HKCU\Software\DriverSD-Neo Custom`, valeur `FirstRun` |
| Démarrage automatique | `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, valeur `DriverSD-Neo Custom` |
| Ancien exe après une mise à jour | `DriverSD-Neo-Custom.exe.old`, à côté de l'exe ; supprimé au démarrage suivant |

Un `config.json` illisible au démarrage est renommé `config.bad.json`, et l'application repart de `config.prev.json`.

## Désinstallation

1. Clic droit sur l'icône, puis décochez **Lancer au démarrage de Windows**.
2. Clic droit à nouveau, puis **Quitter**.
3. Supprimez le dossier de `DriverSD-Neo-Custom.exe`, puis, si vous ne gardez pas la configuration, `%APPDATA%\DriverSD-Neo Custom` et `%LOCALAPPDATA%\DriverSD-Neo Custom`.

La clé `HKCU\Software\DriverSD-Neo Custom` peut rester : elle ne contient qu'un nombre.

## Dépannage

| Symptôme | Cause probable | Solution |
|---|---|---|
| « Neo absent » alors qu'il est branché | Le logiciel Elgato tourne encore et garde le Neo | Le quitter (clic droit sur son icône, Quitter) et le retirer du démarrage |
| Le Neo reste sur le logo Elgato | Application pas lancée, ou câble débranché | Vérifier l'icône dans la zone de notification ; rebrancher le Neo |
| Une touche OBS affiche « ! » | OBS fermé, serveur WebSocket désactivé, ou mauvais mot de passe | Dans OBS : Outils > Paramètres du serveur WebSocket, activer le serveur. Recopier le port et le mot de passe dans « Connexion à OBS » |
| Une touche de plugin affiche « ! » | Le script a échoué ou a dépassé son délai | Pour Dictée Claude, lire `%TEMP%\claude-dictee.log` |
| Une touche « Ouvrir » affiche « ! » | La cible a été déplacée ou supprimée | Choisir à nouveau la cible avec Parcourir |
| La fenêtre de réglage ne s'ouvre pas | Runtime WebView2 absent | Installer le runtime depuis le lien affiché |
| Les touches tactiles vont dans le mauvais sens | Ordre des points tactiles à confirmer sur le matériel | Le signaler dans une issue : c'est une constante (`TOUCH_PREV`) |
| Rien ne se lance au démarrage de Windows | Case décochée, ou exécutable déplacé depuis la coche | Décocher puis recocher **Lancer au démarrage de Windows** |

## Protocoles et sources

- **Stream Deck Neo** : identifiant fournisseur `0x0FD9`, produit `0x009A`. 8 touches de 96 × 96 et une Infobar de 248 × 58, en JPEG retourné à 180°, envoyées par rapports HID de 1 024 octets. Protocole repris de [python-elgato-streamdeck](https://github.com/abcminiuser/python-elgato-streamdeck).
- **OBS** : [obs-websocket](https://github.com/obsproject/obs-websocket) version 5, adresse par défaut `ws://127.0.0.1:4455`.

## Compilation

Avec Visual Studio (outils C++) et le paquet NuGet `Microsoft.Web.WebView2` (version fixée dans le workflow) installé dans `packages\` : `build.cmd` compile et lance les tests, puis produit `DriverSD-Neo-Custom.exe` à la racine. Les tests sans Windows se lancent aussi avec `tests/run.sh` (gcc), et la page de réglage avec `tests/ui_test.py` (Playwright). Sur GitHub, le workflow [release.yml](.github/workflows/release.yml) fait la même chose, refuse un exécutable de 1 Mo ou plus, fabrique `Dictee-Claude.zip`, puis publie une version depuis `main`.

## Crédits

- [python-elgato-streamdeck](https://github.com/abcminiuser/python-elgato-streamdeck), pour le protocole du Neo.
- [obs-websocket](https://github.com/obsproject/obs-websocket), pour le protocole d'OBS.
- Police de la fenêtre, de la bannière et de la page : [Instrument Sans](https://github.com/Instrument/instrument-sans), licence SIL Open Font License.

Elgato et Stream Deck sont des marques de leur propriétaire. DriverSD-Neo Custom est un projet indépendant, non affilié à Elgato.

## Licence

[MIT](LICENSE)
