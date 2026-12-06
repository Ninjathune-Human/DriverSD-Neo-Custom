# Consommation Claude Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Une action intégrée « Consommation Claude » affiche sur une touche du Neo la session de 5 h ou la semaine (tous modèles) de la page Utilisation de Claude, en jauge, mise à jour toutes les 2 minutes quand elle est affichée.

**Architecture:** Module pur `usage.c` (lecture de la réponse et des identifiants, renouvellement du jeton dans le JSON, niveaux, texte de réinitialisation), `jb_value` dans json.c, type d'action `ACT_CLAUDE` dans model.c, dessin `render_usage` dans render.c, réseau WinHTTP sur un fil dans `claude.c`, intégration (cache, minuteur, appui) dans DriverSD-Neo-Custom.c, choix dans ui/index.html.

**Tech Stack:** C11 (gcc pour les tests purs, MinGW pour la vérification, MSVC /W4 /WX en CI), WinHTTP, GDI + WIC, WebView2, Playwright.

**Spec:** docs/superpowers/specs/2026-12-06-consommation-claude-design.md

## Global Constraints

- Données : `GET https://api.anthropic.com/api/oauth/usage`, en-têtes `Authorization: Bearer <accessToken>` et `anthropic-beta: oauth-2025-04-20`. Champs `five_hour` / `seven_day` (`utilization` 0 à 100, `resets_at` ISO 8601) ; repli `limits[]`, `kind` `session` / `weekly_all`, champs `percent`, `resets_at`.
- Identifiants : `%USERPROFILE%\.claude\.credentials.json`, objet `claudeAiOauth` : `accessToken`, `refreshToken`, `expiresAt` (ms depuis 1970).
- Renouvellement : `POST https://console.anthropic.com/v1/oauth/token`, corps `{"grant_type":"refresh_token","refresh_token":"…","client_id":"9d1c250a-e61b-44d9-88ed-5944d1962f5e"}`, réponse `access_token`, `refresh_token` (facultatif : sinon garder l'ancien), `expires_in` (s). Déclenché si `expiresAt - maintenant < 60 s` ou sur un 401 ; relire le fichier d'abord ; après un 4xx, pas d'essai avant 15 min ; réécriture par fichier temporaire + `ReplaceFileW`, tous les autres champs gardés.
- Délais réseau 15 s. Fil à part, résultat par `WM_APP_CLAUDE_DONE` = `WM_APP + 11`.
- Minuteur `TIMER_CLAUDE` = 6, 120 000 ms, armé seulement si le Neo est connecté et qu'une touche `ACT_CLAUDE` est sur la page affichée. Données périmées après 120 s. Une erreur n'efface pas des valeurs réussies de moins de 30 min.
- Niveaux : < 70 vert `#30D158`, ≥ 70 jaune `#FFD60A`, ≥ 90 orange `#FF9F0A`, ≥ 100 rouge `#FF453A`. Piste `#262626`, libellé `#8E8E93`, texte `#F5F5F7`, fond noir.
- Libellés : `5 H` (session), `7 J` (semaine). Réinitialisation : `18:30` (session), `mer. 11:00` (semaine ; jours `dim. lun. mar. mer. jeu. ven. sam.`), heure locale.
- Messages d'erreur (ligne 1 / ligne 2) : identifiants `Claude Code` / `non connecté` ; renouvellement refusé `Session` / `expirée` ; réseau `Hors ligne` ; 429 `API saturée` ; autre statut `Erreur API` ; fenêtre absente `Données` / `absentes`. Avant toute réponse : un tiret `–` à la place du pourcentage.
- Config : `{"type":"claude","window":"session"}` ou `"week"`.
- Interface : rangée « Consommation Claude » sous OBS et Dossier (rubrique Autres) ; boutons « Session · 5 h » et « Semaine · 7 j ». Français avec accents dans les textes visibles, commentaires du code en français sans accents, pas de tiret cadratin. Cahier des charges design : zone de clic ≥ 44 px, focus visible, `prefers-reduced-motion`.
- Aucun processus lancé, aucune bibliothèque hors Windows. MSVC /W4 /WX propre.

## Review Focus

- Fichier d'identifiants absent, illisible, sans `claudeAiOauth` ou sans `accessToken` : « Claude Code non connecté », jamais de plantage.
- Réponse inattendue : fenêtre `null`, `utilization` hors 0..100 ou non numérique : borné à 0..100 ; fenêtre absente : « Données absentes ».
- Réécriture des identifiants : tous les autres champs gardés à l'identique ; en cas d'échec le fichier d'origine reste intact.
- Page changée, Neo débranché ou fenêtre fermée pendant une requête : le résultat est traité sans erreur ; jamais deux requêtes en même temps ; aucun minuteur sans touche affichée.
- Sortie de l'appli pendant une requête : pas de plantage (fil attendu ou résultat ignoré).

---

### Task 1: Code pur : `jb_value` et module `usage`

**Files:**
- Create: `usage.h`, `usage.c`, `tests/test_usage.c`
- Modify: `json.h`, `json.c`, `tests/test_json.c`, `tests/pure.list` (ajouter `test_usage usage.c json.c`)

**Interfaces:**
- Produces (json.h) : `void jb_value(jbuf *b, const jval *v);` écrit une valeur lue par `json_parse`, ordre des clés gardé.
- Produces (usage.h) :
  - `enum { US_SESSION = 0, US_WEEK = 1 };`
  - `enum { US_E_NONE, US_E_CREDS, US_E_EXPIRED, US_E_OFFLINE, US_E_RATE, US_E_HTTP, US_E_DATA };`
  - `typedef struct { int present; double pct; long long resets_at; } us_win;` (`resets_at` en secondes UTC, 0 si absent)
  - `typedef struct { us_win w[2]; } us_data;`
  - `int us_parse_usage(const char *json, size_t len, us_data *d);` 0 si au moins une fenêtre lue, sinon -1 ; `pct` borné à 0..100.
  - `int us_level(double pct);` 0 vert, 1 jaune, 2 orange, 3 rouge.
  - `int us_parse_iso(const char *s, long long *epoch);` accepte `Z`, `+hh:mm`, `-hh:mm` et des fractions de seconde ; 0 ou -1.
  - `typedef struct { char access[2048]; char refresh[2048]; double expires_ms; } us_creds;`
  - `int us_parse_creds(const char *json, size_t len, us_creds *c);` 0 si `accessToken` non vide.
  - `char *us_refresh_body(const char *refresh_token);` chaîne allouée.
  - `char *us_apply_refresh(const char *creds, size_t len, const char *resp, size_t rlen, double now_ms);` nouveau texte des identifiants (alloué), ou NULL si `resp` n'a pas `access_token` et `expires_in`.
  - `void us_reset_text(int window, int wday, int hour, int minute, char out[24]);` wday 0 = dimanche.
  - `void us_error_lines(int err, const char **l1, const char **l2);` l2 peut être "".

- [ ] Tests (`tests/test_json.c`) : `jb_value` d'un objet imbriqué (tableau, nombres entier et décimal, booléen, null, chaîne avec `"` et `é`) relu par `json_parse` donne les mêmes valeurs et le même ordre de clés.
- [ ] Tests (`tests/test_usage.c`) : réponse `five_hour` 70 / `seven_day` 63 avec `resets_at` → présents, pct exacts, epochs justes ; `five_hour: null` → session absente, semaine présente ; repli `limits` (`session` 12, `weekly_all` 40) ; `utilization` 150 → 100, -3 → 0 ; `{}` → -1. `us_level` aux bornes 69.9/70/89.9/90/99.9/100. `us_parse_iso("2026-12-06T17:30:00Z")`, `"2026-12-06T18:30:00.123+01:00"` (même instant), chaîne vide → -1. `us_parse_creds` : fichier complet ; sans `claudeAiOauth` → -1 ; `accessToken` vide → -1. `us_apply_refresh` : les champs inconnus (racine et dans `claudeAiOauth`, par exemple `scopes`, `subscriptionType`, `mcpOAuth`) sont gardés à l'identique, `accessToken` et `expiresAt` (= now + expires_in × 1000) remplacés, `refreshToken` remplacé si fourni, gardé sinon ; réponse sans `access_token` → NULL. `us_refresh_body` contient les trois champs avec le `client_id` exact. `us_reset_text` : session 18:30 → `18:30`, semaine mercredi 11:00 → `mer. 11:00`, 9:05 → `09:05`. `us_error_lines` pour chaque code (textes du Global Constraints).
- [ ] `sh tests/run.sh` → échec attendu (fonctions absentes).
- [ ] Implémenter, `sh tests/run.sh` → tout passe. Commit.

### Task 2: Type d'action `ACT_CLAUDE` (config et messages)

**Files:**
- Modify: `model.h`, `model.c`, `tests/test_model.c`, `tests/test_uimsg.c`

**Interfaces:**
- Consumes: rien de la Task 1.
- Produces : `ACT_CLAUDE` ajouté à la fin de `act_kind` ; `deck_key.claude` (int, `US_SESSION` 0 ou `US_WEEK` 1) ; `cfg_parse_action` accepte `{"type":"claude","window":"session"|"week"}` (autre valeur ou absente → -1) ; `cfg_write_action` l'écrit.

- [ ] Tests : aller-retour config d'une touche `claude` `week` (titre et icône gardés comme pour les autres) ; `window` `"mois"` ou absente → touche vide ; message `key.set` avec l'action `claude` → `UM_CHANGED`, touche réglée ; l'état envoyé à la page contient `"type":"claude","window":"week"`.
- [ ] `sh tests/run.sh` → échec attendu. Implémenter, tout passe. Commit.

### Task 3: Dessin de la touche

**Files:**
- Modify: `render.h`, `render.c`, `tests/test_win.c`

**Interfaces:**
- Consumes : `us_level` (Task 1) pour la couleur.
- Produces :
  - `int render_usage(double pct, const char *label, const char *reset, int flags, unsigned char **jpeg, size_t *len);` jauge (pct borné 0..100), `reset` NULL ou "" = pas de ligne du bas.
  - `int render_usage_msg(const char *label, const char *line1, const char *line2, int flags, unsigned char **jpeg, size_t *len);` tiret à la place du pourcentage, une ou deux lignes en bas (NULL ou "" possibles).
  - `flags` : mêmes drapeaux que `render_key` (`RK_NOFLIP`, `RK_ALERT`).

Géométrie à 96 × 96, reprise du plugin (144) à l'échelle 2/3 : centre (48, 44), rayon 32, trait 7, arc de 270° qui part de 135° (en bas à gauche) dans le sens horaire, bouts arrondis ; pourcentage 24 px (le signe % à 11 px) centré vers y 53 ; libellé 9 px semi-gras vers y 73 ; ligne du bas 11 px vers y 90 (deux lignes : 9 px vers y 84 et 94). Dessiner sur une surface 3 × plus grande puis réduire (lissage), comme le reste de render.c le permet (`scale_bgra`).

- [ ] Tests (`tests/test_win.c`) : `render_usage(70, "5 H", "18:30", RK_NOFLIP, …)` donne un JPEG ; décodé (`render_decode`), un pixel sur l'arc près du départ (vers (25, 67)) est jaune (R > 180, G > 160, B < 110) et un pixel de piste non atteinte (vers (71, 67)) est gris foncé ; à 30 % le même pixel de départ est vert (G > R) ; `render_usage_msg("7 J", "Hors ligne", NULL, …)` ne contient aucun pixel coloré (|R - G| < 40 partout).
- [ ] `sh tools/check-mingw.sh` propre. Les tests Windows tournent en CI (build.cmd). Commit.

### Task 4: Réseau et identifiants (`claude.c`)

**Files:**
- Create: `claude.h`, `claude.c`
- Modify: `build.cmd` (WIN_SRC, APP_SRC, ajouter `usage.c claude.c`), `tools/check-mingw.sh` (ajouter `claude.c`), `tests/test_win.c`

**Interfaces:**
- Consumes : `usage.h` (Task 1).
- Produces :
  - `#define WM_APP_CLAUDE_DONE (WM_APP + 11)` ; lParam = `claude_result *` alloué (libéré par le destinataire avec `free`).
  - `typedef struct { int err; int status; us_data data; } claude_result;` (`err` = `US_E_*`, `status` = statut HTTP si `US_E_HTTP`).
  - `int claude_fetch(HWND notify);` lance un fil si aucun n'est en cours : 0 lancé, 1 déjà en cours, -1 échec.
  - `void claude_shutdown(void);` attend la fin du fil en cours (au plus 20 s) ; un résultat qui arrive ensuite n'est pas posté.
  - `int claude_write_creds(const wchar_t *path, const char *text);` réécrit par fichier temporaire du même dossier puis `ReplaceFileW` ; 0 ou -1, le fichier d'origine intact en cas d'échec.
  - `int claude_creds_path(wchar_t *out, size_t cap);` `%USERPROFILE%\.claude\.credentials.json` (`SHGetKnownFolderPath(FOLDERID_Profile)`).

Déroulement du fil : lire le fichier (absent ou sans jeton → `US_E_CREDS`) ; si le jeton expire dans moins de 60 s, renouveler ; GET ; sur 401 renouveler puis un seul nouvel essai ; 429 → `US_E_RATE` ; autre statut ≠ 200 → `US_E_HTTP` ; erreur réseau → `US_E_OFFLINE` ; JSON sans fenêtre → `US_E_DATA`. Renouveler : relire le fichier, et si son `accessToken` a changé et n'expire pas dans les 60 s, l'utiliser ; sinon, si le dernier refus date de moins de 15 min → `US_E_EXPIRED` ; sinon POST ; 4xx → noter l'heure du refus, `US_E_EXPIRED` ; succès → `us_apply_refresh` puis `claude_write_creds`. Petite fonction https maison (méthode, en-têtes, corps, réponse bornée à 64 Kio) dans claude.c, sans toucher à updater.c. Le jeton n'est jamais journalisé.

- [ ] Tests (`tests/test_win.c`) : `claude_write_creds` dans un dossier temporaire : le contenu lu ensuite est exactement le nouveau texte ; aucun fichier temporaire ne reste ; chemin dans un dossier inexistant → -1. `claude_creds_path` finit par `\.claude\.credentials.json`.
- [ ] `sh tools/check-mingw.sh` propre, `sh tests/run.sh` propre. Commit.

### Task 5: Intégration dans l'appli

**Files:**
- Modify: `DriverSD-Neo-Custom.c`

**Interfaces:**
- Consumes : Tasks 1 à 4.

Comportement :
- Cache global : dernier résultat, heure de la dernière réponse, heure de la dernière réponse réussie. Une erreur ne remplace pas des données réussies de moins de 30 min (on garde les données, l'erreur est oubliée).
- `claude_timer_update()` appelée par `show_page`, la connexion et la déconnexion du Neo et `changed` : si le Neo est connecté et qu'une touche `ACT_CLAUDE` est sur la page affichée, armer `TIMER_CLAUDE` (120 000 ms) et lancer `claude_fetch` si les données ont plus de 120 s ou n'existent pas ; sinon couper le minuteur.
- `TIMER_CLAUDE` → `claude_fetch`. Appui sur une touche `ACT_CLAUDE` → `claude_fetch` (forcé).
- `WM_APP_CLAUDE_DONE` → mettre le cache à jour, libérer, redessiner la page (`refresh_device`) et l'aperçu de la fenêtre si elle est ouverte (`push_state`).
- `render_slot` pour `ACT_CLAUDE` : pas encore de réponse → `render_usage_msg(label, NULL, NULL)` ; fenêtre présente → `render_usage(pct, label, reset)` avec `resets_at` converti en heure locale (`SystemTimeToTzSpecificLocalTime`) puis `us_reset_text` ; sinon `us_error_lines` puis `render_usage_msg`. Le titre et l'icône de la touche ne sont pas utilisés.
- Sortie : `claude_shutdown()` avec les autres arrêts ; `KillTimer(TIMER_CLAUDE)`.

- [ ] `sh tools/check-mingw.sh` propre ; CI verte (pousser la branche `consommation-claude`). Commit.

### Task 6: Fenêtre de réglage

**Files:**
- Modify: `ui/index.html`, `tests/ui_test.py`

- [ ] Tests (`tests/ui_test.py`, souris et toucher) : touche vide → rangée « Consommation Claude » sous Dossier ; un clic envoie `key.set` avec `{"type":"claude","window":"session"}` ; le panneau montre « Session · 5 h » pressé et « Semaine · 7 j » ; un clic sur Semaine envoie `window` `week` ; pas de champ Titre ni de changement d'icône pour ce type ; zones de clic ≥ 44 px ; aucune erreur de console.
- [ ] Implémenter : `KINDS.claude = "Consommation Claude"`, icône de jauge (arc ouvert, même style que les autres icônes d'action), rangée `pick-claude`, panneau avec les deux boutons (même composant segmenté qu'OBS) et une ligne discrète : « Chiffres de la page Utilisation de Claude, lus avec la connexion Claude Code de ce PC. Mise à jour toutes les 2 minutes ; un appui la force. » Aperçu de la touche gardé (image envoyée par l'exe). Pont simulé : rien à changer si `key.set` suffit.
- [ ] `python3 tests/ui_test.py` → tout passe. Commit.

### Task 7: Documentation

**Files:**
- Modify: `docs/superpowers/specs/2026-11-28-driversd-neo-custom-design.md` (anti-objectifs : exception du minuteur de 2 min), `README.md` (fonctions et ligne des réveils au repos), `index.html` (liste de « L'essentiel » si elle cite les actions)

- [ ] Une ligne par endroit, dans le style et la langue de chaque fichier, sans tiret cadratin. Commit.
