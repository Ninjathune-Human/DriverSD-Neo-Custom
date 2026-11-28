# Mise à jour de l'appli : plan de réalisation

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** L'appli signale une version plus récente publiée sur GitHub, puis s'installe et redémarre en un clic, en gardant les réglages.

**Architecture:** Le code est découpé en quatre parties :
- un module pur `update.c` : versions, lecture de la réponse GitHub, contrôle d'empreinte ; testé avec gcc ;
- un module Windows `updater.c` : requêtes WinHTTP dans un fil, mise en place du nouvel exe ; testé en CI ;
- le branchement dans l'exe : minuteur, pastille, menu, redémarrage, notification ;
- un bouton dans l'en-tête de la page.

**Tech Stack:** C (MSVC /W4 /WX, gcc), WinHTTP, Shell_NotifyIcon, HTML/JS (WebView2), Playwright, Pillow.

**Spec:** `docs/superpowers/specs/2026-11-28-mise-a-jour-design.md`

## Global Constraints

- **Dépôt et fichiers** :
  - API : `https://api.github.com/repos/Ninjathune-Human/DriverSD-Neo-Custom/releases/latest`, avec les en-têtes `User-Agent: DriverSD-Neo-Custom` et `Accept: application/vnd.github+json` ;
  - asset : `DriverSD-Neo-Custom.exe` ;
  - préfixe d'URL obligatoire : `https://github.com/Ninjathune-Human/DriverSD-Neo-Custom/releases/download/`.
- **Version** : `APP_VERSION` vaut `1.0.<github.run_number>` dans le workflow et `0.0.0` en local ; le tag publié est `v1.0.<run_number>`.
- **Minuteurs** : vérification 60 s après le démarrage, puis toutes les 24 h (86 400 000 ms). Attente de l'ancien processus : 10 s au plus.
- **Dossier de secours** : `%LOCALAPPDATA%\Programs\DriverSD-Neo Custom`. Ancien exe renommé `DriverSD-Neo-Custom.exe.old` (ou `<nom>.old`).
- **Point rouge** : #E5484D.
- **Textes** : en français, sans emoji ni tiret cadratin. La page suit le cahier des charges design : bouton pilule et état de chargement `aria-busy` de largeur constante.

## Review Focus

1. **Réponse GitHub inattendue** (JSON abîmé, asset absent, `digest` absent ou non SHA-256, URL hors du dépôt, limite de requêtes atteinte) : pas de pastille, pas d'erreur visible. Testé dans la tâche 1, et dans la tâche 2 pour la limite.
2. **Téléchargement tronqué ou modifié** : refusé avant toute écriture. Testé dans la tâche 1 (`upd_verify`).
3. **Dossier de l'exe protégé, ou `.old` restant d'une mise à jour précédente** : installation dans le dossier de secours, ou remplacement du `.old`. Testé dans la tâche 2.
4. **Deuxième instance au redémarrage** : le nouvel exe attend la fin de l'ancien avant de prendre le verrou d'instance. Par lecture et à l'essai.
5. **Clic répété pendant une installation** : ignoré, une seule installation à la fois. Testé dans la tâche 4 (bouton occupé), et par lecture côté exe.

---

### Task 1: Module pur et message de la page

**Files:**
- Create: `update.h`, `update.c`, `tests/test_update.c`
- Modify: `uimsg.h`, `uimsg.c`, `tests/test_uimsg.c`, `tests/pure.list`

**Interfaces:**
- Produces (update.h) :
  ```c
  typedef struct { char version[32]; char url[512]; size_t size; unsigned char sha[32]; } upd_info;
  int ver_parse(const char *s, int v[3]);                     /* "v1.0.22" ou "1.0.22" : 0, sinon -1 */
  int ver_cmp(const char *a, const char *b);                  /* -1, 0, 1 ; une version illisible vaut 0.0.0 */
  int upd_parse_release(const char *json, size_t len, upd_info *out);   /* 0 si complet et sur ; version sans "v" */
  int upd_verify(const unsigned char *data, size_t len, const upd_info *info);   /* 0 si taille et SHA-256 conformes */
  ```
- Produces (uimsg) :
  - message `{"t":"update.install"}` donne `UM_UPDATE` ;
  - `um_extra` gagne `const char *version; const char *update; int updating;` ;
  - l'état gagne `"version":"1.0.22","update":"1.0.23"` (ou `null`) et `"updating":false`.

- [ ] **Step 1: Tests en échec.**
  - `test_update.c` :
    - `ver_cmp("v1.0.22","1.0.23") == -1`, `ver_cmp("1.0.10","1.0.9") == 1`, `ver_cmp("1.0.22","v1.0.22") == 0` ;
    - `ver_cmp("abc","0.0.1") == -1`, `ver_parse("1.0","...") == -1` ;
    - `upd_parse_release` sur une réponse type (tag `v1.0.23`, deux assets dont le zip, `digest` `sha256:` suivi de 64 hex) donne la version `1.0.23`, l'URL et la taille de l'exe, et l'empreinte décodée ;
    - refus (-1) : asset exe absent, `digest` absent, `digest` en `sha512:`, hex de 63 caractères, URL `https://evil.example/...`, JSON abîmé ;
    - `upd_verify` : 0 pour « abc » avec la bonne empreinte, -1 si un octet change ou si la taille diffère.
  - `test_uimsg.c` : `update.install` donne UM_UPDATE ; l'état contient `version`, `update` et `updating`, avec `update` à `null` quand `x->update` est NULL.
- [ ] **Step 2:** `sh tests/run.sh`. Attendu : ECHEC (fichiers absents).
- [ ] **Step 3:** Implémenter `update.c` (json.h et sha256.h), puis `uimsg.c`. Ajouter `test_update : update.c json.c` à `tests/pure.list`.
- [ ] **Step 4:** `sh tests/run.sh`. Attendu : 7 lignes `OK`.
- [ ] **Step 5:** Commit « Mise à jour : versions et message ».

### Task 2: Module Windows `updater.c`, et version dans l'exe

**Files:**
- Create: `updater.h`, `updater.c`
- Modify: `build.cmd`, `.github/workflows/release.yml`, `tools/check-mingw.sh`, `tests/test_win.c`

**Interfaces:**
- Consumes : `upd_info`, `upd_parse_release`, `ver_cmp`, `upd_verify` (tâche 1).
- Produces (updater.h) :
  ```c
  #define WM_APP_UPDATE      (WM_APP + 9)    /* lParam : upd_info* alloue si plus recent, sinon NULL */
  #define WM_APP_UPDATE_DONE (WM_APP + 10)   /* wParam 0 : lParam = wchar_t* alloue (nouvel exe) ; 1 : lParam = message UTF-8 alloue */
  int upd_fetch_latest(upd_info *out);       /* 0 ; -1 reseau ; -2 statut HTTP ; -3 reponse refusee */
  int upd_download(const upd_info *info, unsigned char **data, size_t *len);   /* 0 si telecharge ET verifie */
  int upd_place(const wchar_t *exe, const unsigned char *data, size_t len, const wchar_t *fallback_dir,
                wchar_t *out, size_t outcap);  /* 0 ; out = chemin du nouvel exe */
  void upd_check_async(HWND notify, const char *current);
  void upd_install_async(HWND notify, const upd_info *info);
  ```
- `upd_place` :
  1. Écrire `<exe>.new`, à côté de l'exe.
  2. Si l'écriture réussit : renommer l'exe en `<exe>.old` (MoveFileEx REPLACE_EXISTING), puis `.new` en exe. Si le second renommage échoue, remettre l'ancien.
  3. Si l'écriture échoue : créer `fallback_dir`, puis y écrire `DriverSD-Neo-Custom.exe` (via `.new`, puis MoveFileEx REPLACE_EXISTING).
- Version :
  - `build.cmd` : `if not defined APP_VERSION set "APP_VERSION=0.0.0"`, et `/DAPP_VERSION=\"%APP_VERSION%\"` pour l'exe ;
  - workflow : `APP_VERSION: 1.0.${{ github.run_number }}` sur l'étape « Compiler et tester ».

- [ ] **Step 1: Tests en échec**, dans `test_win.c` `test_updater` :
  - en place : `app.exe` contient « OLD », `upd_place` avec « NEW » donne out = chemin de `app.exe`, qui contient « NEW », et `app.exe.old` contient « OLD » ;
  - un second appel, avec un `.old` déjà présent, réussit aussi ;
  - secours : exe dans un dossier absent, donc out = `<secours>\DriverSD-Neo-Custom.exe`, qui contient « NEW » ;
  - réseau : si `upd_fetch_latest` donne 0, alors `upd_download` donne 0, et la taille est égale à `info.size`. Si le code vaut -1 ou -2, afficher « réseau : ignoré » sans échec. Si -3, c'est un échec.
- [ ] **Step 2:** Pousser `dev`. Attendu : la CI échoue sur `test_win` (symboles absents).
- [ ] **Step 3:** Implémenter `updater.c` :
  - requêtes avec WinHttpCrackUrl et des délais de 10 s ;
  - redirections https suivies ;
  - corps borné à 2 Mo pour l'API, et à `info.size` pour l'exe ;
  - fils qui postent les messages.
  
  Ajouter `updater.c update.c winhttp.lib` aux compilations de `test_win` et de l'exe, et `updater.c` à `check-mingw.sh`.
- [ ] **Step 4:** CI verte. Attendu : `test_win : OK`.
- [ ] **Step 5:** Commit « Mise à jour : téléchargement et mise en place ».

### Task 3: Branchement dans l'exe

**Files:**
- Modify: `DriverSD-Neo-Custom.c`, `DriverSD-Neo-Custom.rc`, `tools/icons.py`
- Create: `tray-dark-update.ico`, `tray-light-update.ico`, générés par `tools/icons.py`

**Interfaces:**
- Consumes : updater.h, et `um_extra.version`, `update`, `updating`.
- Arguments du nouvel exe : `--after <pid>`, `--updated <version>`, `--ui` (si la fenêtre était ouverte) et `--moved "<ancien dossier>"` (si le dossier a changé).
- Ressources : `4 ICON "tray-dark-update.ico"`, `5 ICON "tray-light-update.ico"`.

- [ ] **Step 1:** Ajouter au glyphe de `tools/icons.py` un point #E5484D en haut à droite, détouré, pour les deux icônes ; générer les icônes et les vérifier sur une planche.
- [ ] **Step 2:** Dans l'exe :
  - `TIMER_UPDATE` (5) : 60 s, puis 24 h, et `upd_check_async(g_hwnd, APP_VERSION)` ;
  - `WM_APP_UPDATE` : garder ou effacer `g_update`, puis rafraîchir l'icône (point), l'infobulle et l'état ;
  - menu : « Mettre à jour vers v1.0.N » (`IDM_UPDATE`) en tête quand `g_update` existe ;
  - `UM_UPDATE` et `IDM_UPDATE` : si `g_update` existe et qu'aucune installation n'est en cours, `g_updating = 1` puis `upd_install_async` ;
  - `WM_APP_UPDATE_DONE` :
    - succès : CreateProcessW du nouvel exe avec ses arguments, puis DestroyWindow ;
    - échec : `g_updating = 0`, puis `ui_error`, ou une notification si la fenêtre est fermée ;
  - démarrage : lire les arguments (CommandLineToArgvW). `--after` : attendre la fin du processus (10 s au plus) avant le verrou d'instance. Supprimer son propre `.old`. `--updated` : notification « Mise à jour vers v1.0.N installée. », complétée par « L'ancien dossier <dir> peut être supprimé. » avec `--moved`. `--ui` : ouvrir la fenêtre.
- [ ] **Step 3:** `sh tools/check-mingw.sh`, puis la CI. Attendu : vert, exe < 1 Mo.
- [ ] **Step 4:** Commit « Mise à jour : pastille, installation et redémarrage ».

### Task 4: Bouton dans la page

**Files:**
- Modify: `ui/index.html`, `tests/ui_test.py`

**Interfaces:**
- Consumes : l'état `version`, `update` et `updating`, et le message `update.install`.
- Produces : un `<button class="btn" id="update-btn">` avec « Mettre à jour » et `aria-label` « Mettre à jour vers v1.0.N », placé avant `#saved` et présent seulement si `update` vaut autre chose que `null`. Il porte `aria-busy="true"` si `updating`. Le menu Configuration se termine par « Version 1.0.N ».

- [ ] **Step 1: Tests en échec** :
  - sans `update`, pas de `#update-btn` ;
  - un état avec `update: "1.0.23"` fait apparaître le bouton, et la position de « Configuration » ne change pas (même x avant et après) ;
  - un clic envoie `{"t":"update.install"}` ;
  - avec `updating: true`, le bouton porte `aria-busy="true"` et un clic n'envoie rien ;
  - le menu Configuration affiche « Version ».
- [ ] **Step 2:** `python3 tests/ui_test.py`. Attendu : ECHEC.
- [ ] **Step 3:** Implémenter, avec l'état de chargement du cahier : contenu masqué en place et indicateur rotatif.
- [ ] **Step 4:** `python3 tests/ui_test.py`. Attendu : OK. Capture de l'en-tête avec le bouton.
- [ ] **Step 5:** Commit « Mise à jour : bouton dans la fenêtre ».

### Task 5: README et publication

- [ ] **Step 1:** README :
  - installation dans `%LOCALAPPDATA%\Programs\DriverSD-Neo Custom` ;
  - section « Mises à jour » : vérification quotidienne, pastille, clic, réglages conservés, dossier de secours ;
  - tableau des réglages : ajouter les fichiers de mise à jour (`.old`).
- [ ] **Step 2:** Suite complète, push `dev`, CI verte, relecture finale indépendante et corrections. Puis faire avancer `main` (publication validée avec la conception). Attendu : une version v1.0.N, avec le tag `deploye` sur le commit publié.
