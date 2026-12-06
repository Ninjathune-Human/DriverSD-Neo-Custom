# DriverSD-Neo Custom : conception

Date : 28/11/2026. Statut : validée par l'utilisateur.

## Intention

L'utilisateur possède un Stream Deck Neo (modèle `20GBJ9901`, identifiants USB `0FD9:009A`). Il s'en sert pour lancer des jeux, piloter OBS et déclencher des « boutons Claude », dont le plugin Dictée Claude écrit avec Claude.

Le logiciel Elgato Stream Deck 7.6.1 est jugé trop lourd. Son installeur pèse 219 Mo et dépasse 500 Mo une fois installé. Il embarque Qt 6 et un Chromium complet (`Qt6WebEngineCore.dll`, 205 Mo), qui sert notamment à afficher les pages de réglage des plugins. Il installe aussi un service audio, un greffon pour OBS et des plugins tiers basés sur Node.js.

DriverSD-Neo Custom remplace ce logiciel pour les usages de l'utilisateur. C'est une appli résidente en C, sur le modèle de [DriverJBL-Q Custom](https://github.com/Ninjathune-Human/DriverJBL-Q-Custom). Elle démarre avec Windows, attend le Neo, affiche les touches et exécute les actions. Une fenêtre de réglage ne s'ouvre qu'à la demande.

## Objectifs

- Lancement automatique à l'ouverture de session, sans droits administrateur.
- Attente passive du Neo : branchement, débranchement, réveil du PC.
- Les 8 touches, l'Infobar et les 2 touches tactiles sont pris en charge.
- Jusqu'à 10 pages de 8 touches. Les touches tactiles passent d'une page à l'autre.
- Actions intégrées : Ouvrir une application, Raccourci (clavier), OBS, Dossier.
- Plugins dans un format propre, très simple : un script lancé à chaque appui. Dictée Claude est converti à ce format.
- Une fenêtre de réglage (parti B validé : le Neo, plus un panneau à onglets Touches, Infobar et Plug-ins).
- Enregistrement automatique de chaque modification, copie de la version précédente, export et import de toute la configuration.
- Installation identique à DriverJBL-Q Custom : un exe téléchargé depuis les Releases GitHub, rangé dans un dossier définitif et lancé une fois.

## Non-objectifs

- Compatibilité avec les plugins Elgato (format `.streamDeckPlugin`, SDK Node.js, WebSocket Elgato, Marketplace).
- Autres modèles de Stream Deck.
- Multi-actions, soundboard, minuteur, profils par application, réglage de la luminosité.
- Import des profils Elgato. Le profil actuel de l'utilisateur est celui livré par défaut et ne contient rien de ses usages.

## Anti-objectifs (échec même si ça marche)

- Un runtime embarqué (Node.js, .NET, Qt, Electron) ou un Chromium livré avec l'appli. La fenêtre de réglage utilise WebView2, déjà présent dans Windows 11, et rien ne reste en mémoire une fois qu'elle est fermée.
- Un processus de plugin qui tourne en permanence. Un script de plugin ne vit que le temps d'un appui.
- Au repos, fenêtre fermée : une boucle de polling ou un minuteur périodique. Exceptions bornées : l'horloge de l'Infobar (un réveil par minute, seulement si l'horloge est choisie), la reconnexion à OBS (seulement si une touche OBS est affichée et qu'OBS n'est pas joint) et la consommation Claude (une lecture toutes les 2 min, seulement si une touche Consommation Claude est affichée sur le Neo connecté).
- Un pilote ou un service Windows.

## Contraintes

- Windows 10 et 11, 64 bits. Fenêtre de réglage : runtime WebView2 Evergreen. Il est présent sur Windows 11. S'il manque, l'appli l'indique et donne le lien de téléchargement Microsoft.
- Le logiciel Elgato doit être quitté et retiré du démarrage : deux applis ne peuvent pas piloter le Neo en même temps.
- Aucun accès au matériel depuis l'environnement de développement. La compilation se fait sur GitHub Actions (`windows-latest`, MSVC), et les essais réels sont faits par l'utilisateur.

## Protocole du Neo

Source : [python-elgato-streamdeck](https://github.com/abcminiuser/python-elgato-streamdeck), licence MIT, `src/StreamDeck/Devices/StreamDeckNeo.py` et `ProductIDs.py`.

- Identifiants : VID `0x0FD9`, PID `0x009A`.
- Touches : 8, sur 4 colonnes et 2 lignes. Image JPEG de 96 × 96 px, retournée horizontalement et verticalement (`KEY_FLIP = (True, True)`).
- Infobar : image JPEG de 248 × 58 px, retournée de la même façon.
- Écriture d'image : rapports de sortie de 1024 octets, en-tête de 8 octets, 1016 octets de données par rapport.
  - Touche : `02 07 <touche> <dernier> <long. bas> <long. haut> <page bas> <page haut>`.
  - Infobar : `02 0B 00 <dernier> <long. bas> <long. haut> <page bas> <page haut>`.
  - `<dernier>` vaut 1 sur le dernier rapport de l'image. `<page>` est le numéro du rapport, en partant de 0.
- Lecture des appuis : rapport d'entrée de 4 + 10 octets. Les octets 4 à 11 sont les 8 touches, les octets 12 et 13 les 2 touches tactiles. Une valeur non nulle signifie appuyé.
- Rapports *feature* de 32 octets : remise à zéro `03 02`, luminosité `03 08 <pour cent>`, couleur d'une touche tactile `03 06 <index 8 ou 9> <r> <g> <b>`.
- **À vérifier sur le matériel** : lequel des index 8 et 9 correspond à la touche tactile de gauche.

## Protocole d'OBS

Source : [obs-websocket](https://github.com/obsproject/obs-websocket), `docs/generated/protocol.md` et `protocol.json`. Il s'agit du serveur obs-websocket 5, intégré à OBS 28 et suivants.

- Adresse par défaut `ws://127.0.0.1:4455`. Le port est réglable dans OBS, menu Outils.
- Séquence : le serveur envoie `Hello` (op 0). Le client répond `Identify` (op 1) avec `rpcVersion: 1`, l'authentification et `eventSubscriptions`. Le serveur confirme par `Identified` (op 2). Ensuite viennent les requêtes (op 6), leurs réponses (op 7) et les événements (op 5).
- Authentification : `secret = base64(sha256(mot_de_passe + salt))`, puis `authentication = base64(sha256(secret + challenge))`.
- Requêtes utilisées : `GetSceneList`, `SetCurrentProgramScene`, `ToggleRecord`, `GetRecordStatus`, `ToggleStream`, `GetStreamStatus`, `GetInputList`, `ToggleInputMute`, `GetInputMute`.
- Événements écoutés : `CurrentProgramSceneChanged` et `SceneListChanged` (abonnement Scenes), `RecordStateChanged` et `StreamStateChanged` (abonnement Outputs), `InputMuteStateChanged` (abonnement Inputs).

## Approches envisagées

1. **Installer OpenDeck** (logiciel libre, Rust et Tauri, compatible avec les plugins Elgato). Rien à construire, mais c'est une appli complète, sa prise en charge du Neo n'est pas confirmée et son poids n'a pas été mesuré.
2. **Appli en C avec ses propres plugins.** Un script par appui, pas de Node.js. Les plugins du Marketplace ne fonctionnent pas. **Retenue par l'utilisateur.**
3. **L'approche 2, plus la compatibilité avec les plugins Elgato.** Il faudrait embarquer Node.js (plusieurs dizaines de Mo, un processus par plugin), avec beaucoup plus de travail : on retrouve en partie ce qui rend le logiciel Elgato lourd.

Fenêtre de réglage, trois partis maquettés : A (bibliothèque d'actions, appareil, réglages, comme Elgato), **B (appareil et panneau de réglage, retenu)** et C (planche de toutes les pages). Maquettes : https://claude.ai/artifact/PvAp4wCQfAgQdNKYUoQbNR

## Ce que l'utilisateur a décidé

- Approche 2 : appli légère avec ses propres plugins. Dictée Claude passe par un plugin.
- Fenêtre de réglage, parti B. Le panneau est classé en trois onglets, comme dans le logiciel Elgato : **Touches**, **Infobar**, **Plug-ins**.
- Dans Touches, les actions principales sont **Ouvrir une application** et **Raccourci**. OBS et Dossier restent proposés en dessous.
- Jusqu'à **10 pages**, avec un système pour passer de l'une à l'autre dans la fenêtre, sur le modèle de l'indicateur numéroté d'Elgato (1, 2, 3, +).
- Fonctionnalités validées le 28/11/2026 : actions intégrées, plugins par script, enregistrement automatique, export et import.

## Conception

### Fichiers du dépôt

- `DriverSD-Neo-Custom.c` : boucle principale, fenêtre cachée, icône de la zone de notification, registre, coordination.
- `neo.c`, `neo.h` : recherche du Neo, lecture des appuis, envoi des images.
- `neoproto.h` : construction des rapports d'image et lecture du rapport d'appuis, sans dépendance à Windows, testable partout.
- `render.c` : dessin des touches et de l'Infobar (icône, titre, état), encodage JPEG avec WIC.
- `actions.c` : Ouvrir une application, Raccourci, Dossier.
- `obs.c` : client obs-websocket (WebSocket WinHTTP, SHA-256 et base64 avec BCrypt).
- `obsauth.h` : calcul de la chaîne d'authentification, testable partout.
- `plugins.c` : installation, lecture des manifestes, exécution des scripts.
- `config.c` : lecture et écriture de `config.json`, copie de sécurité, export et import.
- `json.c`, `json.h` : lecteur et écrivain JSON minimal, testable partout.
- `ui.c` : fenêtre de réglage WebView2 et échange de messages avec la page.
- `ui/index.html` : la page de réglage (HTML, CSS, JS), incluse dans l'exe comme ressource.
- `plugins/dictee-claude/` : le plugin Dictée Claude au nouveau format. Le workflow le publie en `Dictee-Claude.zip`.
- `tests/` : tests des modules sans dépendance à Windows.
- `DriverSD-Neo-Custom.rc`, `.ico`, `app.manifest` (`asInvoker`, DPI PerMonitorV2), `build.cmd`.
- `.github/workflows/release.yml` : compilation, tests, publication de l'exe et du zip du plugin, puis déplacement du tag `deploye` sur le commit publié.
- `README.md`, `banner.png`, `index.html`, `LICENSE` (MIT) : comme DriverJBL-Q Custom.

### Fonctionnement général

1. **Démarrage** : mutex nommé (une seule instance), lecture de la configuration, fenêtre cachée, icône. Abonnement aux arrivées et départs HID (`RegisterDeviceNotification`, `GUID_DEVINTERFACE_HID`), au réveil du PC (`WM_POWERBROADCAST`) et au redémarrage de l'Explorateur (`TaskbarCreated`).
2. **Neo branché** : ouverture en lecture et écriture partagées. Envoi des 8 images et de l'Infobar de la page affichée (la page 1 au démarrage). Un seul fil secondaire lit les rapports d'entrée en asynchrone et transmet les changements à la fenêtre cachée (`PostMessage`).
3. **Appui sur une touche** : l'action se déclenche à l'enfoncement. Elle est exécutée hors du fil de lecture.
4. **Touches tactiles** : page précédente ou suivante. On passe de la dernière page à la première, et inversement. Elles sont ignorées s'il n'y a qu'une page.
5. **Débranchement** : fermeture des handles et arrêt du fil. Les rafales de `WM_DEVICECHANGE` sont regroupées par un minuteur unique de 500 ms, comme dans DriverJBL-Q Custom.
6. **Réveil du PC** : nouvelle recherche, puis renvoi de toutes les images.

### Icône de la zone de notification

- Clic gauche : ouvre la fenêtre de réglage, ou la ramène au premier plan.
- Clic droit : un menu avec l'état (grisé : « Neo connecté » ou « Neo absent »), « ✓ Lancer au démarrage de Windows » et « Quitter ».
- Démarrage automatique : valeur `DriverSD-Neo Custom` dans `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, activée au premier lancement.

### Pages

- 1 à 10 pages. Chaque page a un nom (par défaut « Page 1 », « Page 2 »…) et 8 emplacements de touche, vides ou non.
- Dans la fenêtre : un indicateur numéroté sous le Neo, comme dans le logiciel Elgato, avec un « + » pour ajouter une page. Il disparaît à 10 pages. Cliquer un numéro affiche la page dans la fenêtre et sur le Neo. Renommer et supprimer une page se fait depuis l'indicateur. Supprimer une page qui contient des touches demande une confirmation.
- La page affichée sur le Neo et celle affichée dans la fenêtre sont toujours la même.

### Actions intégrées (onglet Touches)

Choisir une action pour une touche vide : un clic dans la liste. Les actions principales sont en tête et en grand, OBS et Dossier en dessous (maquette B2, onglet Touches).

- **Ouvrir une application** : un exe, un raccourci `.lnk` ou `.url`, un fichier, un dossier ou une adresse (`https://`, `steam://`…). Lancement par `ShellExecuteExW`. On choisit la cible avec « Parcourir » (sélecteur de fichier natif) ou en glissant un fichier depuis l'Explorateur sur une touche de la fenêtre. Le titre (nom du fichier sans extension) et l'icône (`IShellItemImageFactory`, grande taille) sont proposés automatiquement.
- **Raccourci** : une touche ou une combinaison, saisie en l'appuyant dans un champ « Appuyer sur la combinaison », puis rejouée avec `SendInput`. On enregistre les codes de touches virtuelles, pas les caractères, pour ne pas dépendre de la disposition du clavier. La combinaison est enfoncée à l'enfoncement de la touche du Neo et relâchée à son relâchement, ce qui permet de la maintenir en jeu.
- **OBS** : quatre variantes.
  - Changer de scène : la liste des scènes vient de `GetSceneList`. La touche est allumée quand la scène est à l'antenne.
  - Enregistrement : démarrer ou arrêter. La touche est allumée pendant l'enregistrement.
  - Stream : démarrer ou arrêter. La touche est allumée pendant le direct.
  - Couper un son : la liste vient de `GetInputList`. La touche est allumée quand la source est coupée.
  - Connexion : adresse (défaut `127.0.0.1:4455`) et mot de passe, saisis une fois dans une section repliable de l'action OBS, avec un chevron. Le mot de passe est chiffré avec DPAPI (`CryptProtectData`, portée utilisateur) avant d'être enregistré.
  - Quand OBS n'est pas joint, l'appui tente une connexion, puis exécute la requête. Si OBS reste injoignable, la touche affiche une alerte brève. Tant qu'une touche OBS est affichée et qu'OBS n'est pas joint, une tentative de connexion a lieu toutes les 10 s. Une fois connecté, l'état des touches suit les événements, sans interrogation.
- **Dossier** : va à une page choisie parmi les pages existantes.

Réglages communs à toutes les touches : titre (affiché en bas de la touche, et pouvant rester vide) et icône (proposée par l'action, remplaçable en cliquant l'aperçu ou en y déposant une image PNG, JPG, ICO ou SVG). « Vider la touche » est toujours visible, jamais révélé au survol.

Dans la fenêtre, glisser une touche sur une autre les échange. Le comportement suit le cahier des charges de design : la vignette se soulève et suit le pointeur, l'autre touche s'écarte, puis la touche se cale.

### Infobar (onglet Infobar)

- On sélectionne l'Infobar en la cliquant sur le Neo de la fenêtre.
- Deux affichages, choisis une fois pour toutes les pages : **Nom de la page** (avec un point par page, celui de la page affichée étant plein) ou **Horloge** (heure et date).
- L'horloge est redessinée par un minuteur unique, recalé sur chaque changement de minute.

### Plugins (onglet Plug-ins)

**Format.** Un plugin est un dossier, distribué en `.zip`, qui contient un `plugin.json`, des images et un script.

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

- `{plugin}` est remplacé par le chemin du dossier du plugin installé.
- `onPress` : `"next-state"` passe tout de suite à l'état suivant pendant que le script tourne. C'est le comportement du plugin actuel. `"none"` garde l'état jusqu'à la réponse du script.

**Exécution.**
- À l'appui, la commande `run` est lancée sans fenêtre (`CreateProcessW`, `CREATE_NO_WINDOW`), dans un objet de tâche Windows (*job object*) pour pouvoir arrêter le script et tout ce qu'il lance. La sortie standard est lue.
- La dernière ligne de la forme `ETAT:<nom>` choisit l'état de la touche par son nom.
- Un nouvel appui pendant que le script tourne l'arrête et remet l'état 0. C'est le comportement du plugin actuel.
- Un code de sortie non nul, ou un dépassement de `timeout`, remet l'état 0 et affiche une alerte brève sur la touche.
- Le script tourne avec les droits de l'utilisateur, comme dans le logiciel Elgato.

**Installation.**
- On dépose le `.zip` dans la zone prévue de l'onglet Plug-ins.
- Une confirmation affiche le nom, l'auteur et la commande qui sera lancée. C'est l'unique moment où l'utilisateur voit ce que le plugin exécute.
- Le zip est extrait par `tar.exe`, fourni avec Windows 10 1803 et suivants, dans un dossier temporaire. Puis `plugin.json` est vérifié (champs obligatoires, images et script présents, aucun chemin qui sorte du dossier). Enfin le dossier est déplacé dans `%APPDATA%\DriverSD-Neo Custom\plugins\<id>\`.
- Installer une version plus récente remplace l'ancienne et garde les touches qui l'utilisent.
- « Désinstaller », toujours visible, supprime le dossier. Les touches qui utilisaient le plugin sont vidées, après confirmation.

**Dictée Claude.**
- `claude-dictee.ps1` reste inchangé.
- Les images reprennent celles du plugin actuel (`key`, `key-rec`, `action`), converties en PNG si besoin.
- Il est publié en `Dictee-Claude.zip` dans chaque version, à côté de l'exe.

### Fenêtre de réglage

- Fenêtre Win32 qui héberge WebView2. Elle est créée au clic sur l'icône et détruite à la fermeture, ce qui libère WebView2 et ses processus.
- La page `ui/index.html` est incluse dans l'exe et chargée par `NavigateToString` ou par un nom d'hôte virtuel. Elle n'a aucun accès réseau.
- Échanges : la page envoie des messages JSON (`chrome.webview.postMessage`), l'exe y répond (`PostWebMessageAsJson`). L'exe est la seule source de vérité : chaque modification passe par lui, est enregistrée, puis renvoyée à la page et au Neo.
- Glisser un fichier depuis l'Explorateur : la page transmet l'objet fichier à l'exe avec `postMessageWithAdditionalObjects`, et l'exe lit son chemin (`ICoreWebView2File`). La page ne voit jamais de chemin. Même chemin pour une image d'icône et pour le zip d'un plugin.
- Les boîtes de dialogue natives (ouvrir un fichier, exporter, importer) sont ouvertes par l'exe à la demande de la page.
- Mise en page : la maquette B2, avec l'en-tête (nom, état du Neo, « Enregistré », menu « ⋯ »), le Neo et son indicateur de pages, et le panneau à trois onglets.
- Le menu « ⋯ » contient Exporter la configuration et Importer une configuration.
- Design : cahier des charges de design de l'utilisateur (`cahier-des-charges-design`), puis Apple HIG pour ce qu'il ne couvre pas. Police Instrument Sans (OFL), incluse dans l'exe en woff2, en deux graisses.
- Clair ou sombre selon le réglage de Windows.

### Rendu des touches

- Fond noir, icône centrée, titre en bas sur une ligne (police Segoe UI de Windows), dessinés en 96 × 96, retournés, puis encodés en JPEG avec WIC (qualité 90).
- L'état « allumé » (OBS) ajoute un liseré coloré. Une touche vide est noire.
- Le rendu de chaque touche est mis en cache, et seules les touches qui changent sont renvoyées.

### Enregistrement

- Dossier `%APPDATA%\DriverSD-Neo Custom\` : `config.json`, `config.prev.json`, `plugins\`.
- `config.json` contient les pages, les touches (action, paramètres, titre), le mode de l'Infobar, la connexion OBS (mot de passe chiffré) et les icônes personnalisées, en JPEG 96 × 96 encodé en base64. Un seul fichier suffit donc pour exporter.
- Chaque modification est écrite aussitôt. On écrit d'abord un fichier temporaire, puis on le substitue (`MoveFileExW` avec `MOVEFILE_REPLACE_EXISTING`). Juste avant, l'ancienne version devient `config.prev.json`.
- Export : copie de `config.json` vers le fichier choisi. Le mot de passe OBS n'est pas exporté, car le chiffrement DPAPI est lié à la session Windows.
- Import : remplace la configuration après confirmation. L'ancienne version devient `config.prev.json`.
- Un `config.json` illisible au démarrage est renommé `config.bad.json`. L'appli repart alors de `config.prev.json`, ou d'une configuration vide.
- Premier lancement : une seule page, « Page 1 », avec 8 touches vides, et l'Infobar sur le nom de la page.

### Compilation

MSVC, C, runtime lié en statique (`/MT`), aucune DLL à livrer. WebView2 est lié par `WebView2LoaderStatic.lib`, issu du paquet NuGet `Microsoft.Web.WebView2`, téléchargé en CI, dont la version est fixée dans le workflow. Bibliothèques Windows : `user32`, `shell32`, `gdi32`, `advapi32`, `hid`, `setupapi`, `ole32`, `windowscodecs`, `winhttp`, `bcrypt`, `crypt32`, `shlwapi`.

## Critères de réussite

- Compilation sans avertissement en CI (`/W4`), tests verts.
- Exe de moins de 1 Mo. Si `WebView2LoaderStatic.lib` le permet, viser 500 Ko.
- Chez l'utilisateur :
  1. Le Neo affiche la page 1 au démarrage de Windows, sans le logiciel Elgato.
  2. Une touche « Ouvrir une application » lance un jeu. Une touche Raccourci déclenche la combinaison.
  3. Les touches tactiles changent de page, et l'Infobar suit.
  4. OBS : changer de scène, enregistrer, couper un son. Les touches s'allument et s'éteignent en même temps qu'OBS, y compris quand l'action est faite dans OBS lui-même.
  5. Dictée Claude, installé depuis son zip : 1er appui, la dictée démarre et la touche passe en enregistrement. 2e appui, le message part et la touche revient au repos.
  6. Débrancher puis rebrancher le Neo, mettre le PC en veille puis le réveiller : les touches reviennent.
  7. Une modification faite dans la fenêtre est encore là après un redémarrage. Un export puis un import restituent la configuration.
  8. Gestionnaire des tâches, fenêtre fermée : moins de 10 Mo de mémoire et 0 % de processeur au repos.

## Choix laissés au constructeur, et choix faits par Claude

- **(Choix de Claude)** Nom « DriverSD-Neo Custom », dépôt `ninjathune-human/DriverSD-Neo-Custom`, sur le modèle de DriverJBL-Q Custom.
- **(Choix de Claude)** Fenêtre de réglage en WebView2 plutôt qu'en contrôles Win32 natifs, pour tenir le cahier des charges de design (glisser-déposer animé, typographie) sans rien charger quand elle est fermée.
- **(Choix de Claude)** Les touches tactiles bouclent de la dernière page à la première.
- **(Choix de Claude)** Un seul mode d'Infobar pour toutes les pages.
- **(Choix de Claude)** Clic gauche sur l'icône : ouvrir la fenêtre. Clic droit : menu. « Ouvrir les réglages » n'est pas dans le menu, pour qu'une fonction n'ait qu'un seul déclencheur.
- **(Choix de Claude)** Confirmation à l'installation d'un plugin, avec la commande affichée.
- **(Choix de Claude)** Extraction des zip par `tar.exe` de Windows, plutôt qu'une bibliothèque de décompression embarquée.
- **(Choix de Claude)** Icônes personnalisées stockées dans `config.json`, pour que l'export tienne en un fichier.
- **(Choix de Claude)** Reconnexion à OBS toutes les 10 s, seulement tant qu'une touche OBS est affichée et qu'OBS n'est pas joint.
- **(Choix de Claude)** Mot de passe OBS chiffré avec DPAPI, et non exporté.
- **(Choix de Claude)** Titres des touches en Segoe UI, fenêtre en Instrument Sans.
- **(Choix de Claude)** Fenêtre claire ou sombre selon le réglage de Windows. Les maquettes ne montrent que la version claire.
- **(Choix de Claude)** Raccourci maintenu tant que la touche du Neo est enfoncée.
- **(Choix de Claude)** Premier lancement avec une page vide.
- Au constructeur : vérifier sur le matériel l'ordre des touches tactiles, la version exacte du paquet WebView2, la mise en page fine de l'indicateur de pages (à montrer en maquette à l'utilisateur avant de le coder) et les icônes des actions.
