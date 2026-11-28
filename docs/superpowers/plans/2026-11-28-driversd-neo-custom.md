# DriverSD-Neo Custom : plan de réalisation

> **Pour les agents :** sous-skill requis : superpowers:subagent-driven-development (recommandé) ou superpowers:executing-plans, tâche par tâche. Les étapes utilisent des cases à cocher (`- [ ]`).

**But :** une appli Windows résidente en C, qui remplace le logiciel Elgato pour piloter un Stream Deck Neo. Elle gère 10 pages, les actions Ouvrir, Raccourci, OBS et Dossier, des plugins par script, et une fenêtre de réglage WebView2.

**Architecture :** les règles métier sont écrites en C pur, sans Windows, et testées avec gcc ici puis avec MSVC en CI. Il s'agit du protocole du Neo, du JSON, du modèle de configuration, des manifestes de plugin, de la logique OBS et des messages de la fenêtre. Autour, des modules Windows minces se chargent des fichiers, du rendu WIC, des actions, des plugins, de l'USB, de WinHTTP et de WebView2. Ils sont testés en CI quand c'est possible, sinon seulement compilés. Un exe principal relie le tout. La page de réglage est un fichier HTML unique, inclus dans l'exe, et testable seule dans Chrome grâce à un pont simulé.

**Technologies :** C11, API Windows (HID, SetupAPI, WIC, WinHTTP WebSocket, DPAPI, Shell), WebView2 SDK `Microsoft.Web.WebView2` 1.0.3650.58 (`WebView2LoaderStatic.lib`), HTML, CSS et JS sans dépendance, MSVC en CI (`windows-latest`), gcc et MinGW ici, Playwright et Chrome ici pour la page.

**Conception :** `docs/superpowers/specs/2026-11-28-driversd-neo-custom-design.md`

## Contraintes globales

- Nom affiché `DriverSD-Neo Custom`. Exe `DriverSD-Neo-Custom.exe`. Dépôt `ninjathune-human/DriverSD-Neo-Custom`.
- Mutex `DriverSD-Neo-Custom.Instance`. Classe de fenêtre cachée `DriverSDNeoCustomWnd`. Valeur Run `DriverSD-Neo Custom` sous `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`.
- Données : `%APPDATA%\DriverSD-Neo Custom\` (`config.json`, `config.prev.json`, `config.bad.json`, `plugins\<id>\`, `staging\`). Cache WebView2 : `%LOCALAPPDATA%\DriverSD-Neo Custom\WebView2`.
- Neo : VID `0x0FD9`, PID `0x009A`. 8 touches JPEG 96 × 96, Infobar JPEG 248 × 58, toutes deux retournées horizontalement et verticalement. Rapports de 1024 octets, en-tête de 8 octets.
- OBS : `127.0.0.1:4455` par défaut, `rpcVersion` 1, `eventSubscriptions` = 76 (Scenes 4 + Inputs 8 + Outputs 64).
- 1 à 10 pages. Démarrage sur la page 1. Les touches tactiles bouclent.
- Pas de minuteur périodique, sauf l'horloge (si choisie) et la reconnexion OBS toutes les 10 s (seulement si une touche OBS est affichée et qu'OBS n'est pas joint).
- C : MSVC `/W4 /WX /utf-8 /O1 /MT`, sources UTF-8. Commentaires en français sans accents, comme DriverJBL-Q Custom. Tests purs aussi avec `gcc -std=c11 -Wall -Wextra -Werror`.
- Exe de moins de 1 Mo (1 048 576 octets), refusé au-delà par la CI.
- Fenêtre : cahier des charges de design de l'utilisateur (skill `cahier-des-charges-design`), puis skill `apple-hig-design`. Police Instrument Sans, graisses 400 et 600. Clair ou sombre selon Windows.
- Workflow : compile et teste à chaque poussée, ne publie que depuis `main`, puis déplace le tag `deploye` sur le commit publié.

## Points de vigilance de la relecture

1. **`config.json` abîmé ou retouché à la main** (champ manquant, mauvais type, 11 pages, 9 touches, type d'action inconnu) : l'appli charge ce qu'elle peut et ne plante jamais. Tests dans la tâche 3.
2. **Zip de plugin bizarre ou hostile** (dossier racine unique, chemins `..`, image manquante, script qui ne s'arrête pas, sortie énorme sans retour à la ligne) : il est refusé avec un message clair, ou le script est arrêté. Tests dans les tâches 4 et 10.
3. **Noms et chemins accentués** (« Élite », `C:\Users\serra\Jeux\Élite.lnk`, page « Créa ») : affichés et ouverts correctement, sans aucune perte entre UTF-8 et UTF-16. Tests dans les tâches 7 et 9.
4. **OBS absent, mauvais mot de passe, ou OBS fermé en cours de session** : les touches OBS s'éteignent, un appui affiche une alerte, et rien ne bloque la fenêtre ni le Neo. Test de la remise à zéro de l'état dans la tâche 5, essai réel dans la tâche 16 (OBS fermé pendant que l'appli tourne, puis mauvais mot de passe).
5. **Appuis rapides, ou changement de page pendant qu'un script de plugin tourne** : le résultat s'applique à la bonne touche de la bonne page, et un second appui arrête le script. Tests dans la tâche 10.

---

### Tâche 1 : dépôt, outillage et protocole du Neo

**Fichiers :**
- Créer : `neoproto.h`, `tests/test_neoproto.c`, `tests/check.h`, `tests/run.sh`, `.gitignore`, `LICENSE` (MIT, « Ninjathune »), `app.manifest` (copie de celui de DriverJBL-Q Custom)

**Interfaces :**
- Produit (`neoproto.h`, fonctions `static inline`, sans Windows) :
  - `#define NEO_VID 0x0FD9`, `NEO_PID 0x009A`, `NEO_KEYS 8`, `NEO_TOUCH 2`, `NEO_KEY_PX 96`, `NEO_BAR_W 248`, `NEO_BAR_H 58`, `NEO_REPORT_LEN 1024`, `NEO_HEADER_LEN 8`, `NEO_PAYLOAD_LEN 1016`, `NEO_INPUT_LEN 14`, `NEO_TARGET_BAR (-1)`
  - `size_t neo_report_count(size_t image_len)` : nombre de rapports (0 si `image_len` vaut 0).
  - `int neo_build_image_report(unsigned char *buf, size_t buflen, int target, const unsigned char *img, size_t img_len, size_t page)` : remplit 1024 octets. `target` de 0 à 7 pour une touche, `NEO_TARGET_BAR` pour l'Infobar. Renvoie 0, ou -1 si `buflen < 1024`, si `target` est invalide ou si `page` dépasse le dernier rapport.
  - `int neo_parse_input(const unsigned char *buf, size_t len, unsigned char states[NEO_KEYS + NEO_TOUCH])` : copie `buf[4..13]` en 0 ou 1. Renvoie -1 si `len < 14`.
  - `int neo_build_brightness(unsigned char *buf, size_t len, int percent)` : 32 octets, `03 08 p`, avec `p` borné entre 0 et 100.
  - `int neo_build_reset(unsigned char *buf, size_t len)` : 32 octets, `03 02`.
- Produit (`tests/check.h`) : `static int echecs;` et la macro `CHECK(cond)` de DriverJBL-Q Custom, plus `#define CHECK_STR(a,b)` qui compare avec `strcmp`. Chaque test se termine par `return echecs ? 1 : 0;`.
- Produit (`tests/run.sh`) : compile chaque `tests/test_<x>.c` pur avec gcc et les `.c` purs qu'il demande (liste en tête du script, à compléter à chaque tâche), puis l'exécute. Code retour non nul au premier échec.

- [ ] **Étape 1 : écrire les tests qui échouent** (`tests/test_neoproto.c`)

```c
CHECK(neo_report_count(0) == 0);
CHECK(neo_report_count(1) == 1);
CHECK(neo_report_count(1016) == 1);
CHECK(neo_report_count(1017) == 2);
CHECK(neo_report_count(3000) == 3);
/* image de 1500 octets, touche 3 : rapport 0 */
CHECK(neo_build_image_report(buf, 1024, 3, img, 1500, 0) == 0);
CHECK(buf[0]==0x02 && buf[1]==0x07 && buf[2]==3 && buf[3]==0);
CHECK(buf[4]==(1016 & 0xFF) && buf[5]==(1016 >> 8) && buf[6]==0 && buf[7]==0);
CHECK(memcmp(buf + 8, img, 1016) == 0);
/* rapport 1 : le dernier, 484 octets, puis des zéros */
CHECK(neo_build_image_report(buf, 1024, 3, img, 1500, 1) == 0);
CHECK(buf[3]==1 && buf[4]==(484 & 0xFF) && buf[5]==(484 >> 8) && buf[6]==1);
CHECK(memcmp(buf + 8, img + 1016, 484) == 0 && buf[8 + 484] == 0 && buf[1023] == 0);
/* Infobar */
CHECK(neo_build_image_report(buf, 1024, NEO_TARGET_BAR, img, 100, 0) == 0);
CHECK(buf[1]==0x0B && buf[2]==0x00 && buf[3]==1);
/* refus */
CHECK(neo_build_image_report(buf, 1023, 0, img, 100, 0) == -1);
CHECK(neo_build_image_report(buf, 1024, 8, img, 100, 0) == -1);
CHECK(neo_build_image_report(buf, 1024, 0, img, 100, 1) == -1);
/* lecture : touche 0 et touche tactile 9 appuyées */
unsigned char in[14] = {1,0,0,0, 1,0,0,0,0,0,0,0, 0,1}; unsigned char st[10];
CHECK(neo_parse_input(in, 14, st) == 0 && st[0]==1 && st[1]==0 && st[8]==0 && st[9]==1);
CHECK(neo_parse_input(in, 13, st) == -1);
CHECK(neo_build_brightness(f, 32, 150) == 0 && f[0]==0x03 && f[1]==0x08 && f[2]==100);
CHECK(neo_build_reset(f, 32) == 0 && f[0]==0x03 && f[1]==0x02 && f[2]==0);
```

- [ ] **Étape 2 : lancer `tests/run.sh`.** Attendu : échec de compilation (`neoproto.h` absent).
- [ ] **Étape 3 : écrire `neoproto.h`** avec les signatures ci-dessus. Les valeurs viennent de `StreamDeckNeo.py`, citées dans la conception.
- [ ] **Étape 4 : lancer `tests/run.sh`.** Attendu : `test_neoproto : OK`, code retour 0.
- [ ] **Étape 5 : commit** « Protocole du Neo et outillage de tests ».

### Tâche 2 : JSON

**Fichiers :**
- Créer : `json.h`, `json.c`, `tests/test_json.c`

**Interfaces :**
- Produit :
  - `typedef enum { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ } jtype;`, `typedef struct jval jval;` (opaque)
  - `jval *json_parse(const char *text, size_t len)` : NULL en cas d'erreur, profondeur maximale 64. Les chaînes sont décodées en UTF-8, y compris `\uXXXX` et les paires de substitution. Une BOM UTF-8 en tête est ignorée.
  - `void json_free(jval *v)`, `jtype json_type(const jval *v)` (`J_NULL` si `v` est NULL)
  - `const jval *json_get(const jval *obj, const char *key)`, `size_t json_len(const jval *v)`, `const jval *json_at(const jval *v, size_t i)`, `const char *json_key_at(const jval *obj, size_t i)`
  - `const char *json_str(const jval *v, const char *def)`, `double json_num(const jval *v, double def)`, `int json_bool(const jval *v, int def)` : valeur par défaut si le type ne correspond pas.
  - Écriture : `typedef struct { char *buf; size_t len, cap; int err; int depth; unsigned char first[64]; } jbuf;`, `void jb_init(jbuf *b)`, `void jb_free(jbuf *b)`, `char *jb_take(jbuf *b)` (chaîne terminée, NULL si `err`), `jb_obj_begin`, `jb_obj_end`, `jb_arr_begin`, `jb_arr_end`, `jb_key(jbuf*, const char *k)`, `jb_str(jbuf*, const char *utf8)` (NULL écrit `null`), `jb_int(jbuf*, long long)`, `jb_num(jbuf*, double)`, `jb_bool(jbuf*, int)`, `jb_null(jbuf*)`, `jb_raw(jbuf*, const char *json)` (insère un JSON déjà formé). Les virgules sont gérées automatiquement.

- [ ] **Étape 1 : écrire les tests qui échouent**

```c
jval *v = json_parse("{\"a\":[1,-1.5e3,true,null,\"\\u00e9\\n\\\"\"],\"b\":{}}", n);
CHECK(v && json_type(json_get(v,"b")) == J_OBJ);
const jval *a = json_get(v, "a");
CHECK(json_len(a) == 5 && json_num(json_at(a,1),0) == -1500.0 && json_bool(json_at(a,2),0) == 1);
CHECK(json_type(json_at(a,3)) == J_NULL);
CHECK_STR(json_str(json_at(a,4), ""), "\xC3\xA9\n\"");
jval *e = json_parse("\"\\ud83c\\udfae\"", 14); CHECK_STR(json_str(e, ""), "\xF0\x9F\x8E\xAE");
CHECK(json_parse("[1,]", 4) == NULL);
CHECK(json_parse("\"abc", 4) == NULL);
CHECK(json_parse(deep65, strlen(deep65)) == NULL);   /* 65 crochets imbriqués */
CHECK(json_parse("\xEF\xBB\xBF{}", 5) != NULL);
CHECK(json_str(json_get(v,"zz"), "def")[0] == 'd');
/* écriture */
jbuf b; jb_init(&b); jb_obj_begin(&b); jb_key(&b,"t"); jb_str(&b,"\xC3\xA9\"\x01");
jb_key(&b,"n"); jb_arr_begin(&b); jb_int(&b,1); jb_int(&b,2); jb_arr_end(&b); jb_obj_end(&b);
CHECK_STR(jb_take(&b), "{\"t\":\"\xC3\xA9\\\"\\u0001\",\"n\":[1,2]}");
```

- [ ] **Étape 2 : lancer `tests/run.sh`.** Attendu : échec (`json.h` absent).
- [ ] **Étape 3 : écrire `json.c`** : analyseur récursif à descente, valeurs allouées en arbre, objets conservés dans l'ordre. `jb_num` écrit avec `%.17g`.
- [ ] **Étape 4 : lancer `tests/run.sh`.** Attendu : tous les tests OK.
- [ ] **Étape 5 : commit** « Lecteur et écrivain JSON ».

### Tâche 3 : modèle de configuration

**Fichiers :**
- Créer : `model.h`, `model.c`, `tests/test_model.c`

**Interfaces :**
- Consomme : `json.h` (tâche 2).
- Produit :
  - `#define MAX_PAGES 10`
  - `typedef enum { ACT_NONE, ACT_OPEN, ACT_HOTKEY, ACT_OBS, ACT_FOLDER, ACT_PLUGIN } act_kind;`
  - `typedef enum { OBS_SCENE, OBS_RECORD, OBS_STREAM, OBS_MUTE } obs_op;`
  - `typedef struct { act_kind kind; char title[64]; char *icon; char target[1024]; unsigned short vk[4]; int vk_count; obs_op obs; char obs_name[256]; int folder; char plugin[128]; char action[64]; } deck_key;` (`icon` : JPEG 96 × 96 en base64, alloué, ou NULL)
  - `typedef struct { char name[64]; deck_key keys[8]; } deck_page;`
  - `typedef enum { BAR_PAGE, BAR_CLOCK } bar_mode;`
  - `typedef struct { int page_count; deck_page pages[MAX_PAGES]; bar_mode bar; char obs_host[256]; int obs_port; char *obs_secret; } deck_config;` (`obs_secret` : mot de passe chiffré DPAPI en base64, ou NULL)
  - `void cfg_default(deck_config *c)` : 1 page « Page 1 », 8 touches vides, `BAR_PAGE`, `127.0.0.1`, 4455.
  - `void cfg_free(deck_config *c)`, `void cfg_clear_key(deck_key *k)`
  - `int cfg_from_json(deck_config *c, const char *text, size_t len)` : 0 si lu, -1 si illisible (racine qui n'est pas un objet, ou `pages` absent ou vide). En cas d'échec, `c` reste dans l'état `cfg_default`. Tolérant : 10 pages au plus, 8 touches au plus, une touche invalide devient vide, `folder` hors plage devient vide, chaînes tronquées à leur taille.
  - `char *cfg_to_json(const deck_config *c, int with_secret)` : chaîne allouée. `with_secret = 0` omet `obs.secret`.
  - `int cfg_add_page(deck_config *c)` : index de la nouvelle page (nom « Page N »), ou -1 à 10 pages.
  - `int cfg_delete_page(deck_config *c, int p)` : -1 s'il ne reste qu'une page. Les dossiers qui visent `p` sont vidés, ceux qui visent une page suivante sont décalés.
  - `int cfg_page_has_keys(const deck_config *c, int p)`
  - `void cfg_swap_keys(deck_config *c, int pa, int ka, int pb, int kb)`
  - `int cfg_step_page(const deck_config *c, int from, int dir)` : `dir` vaut +1 ou -1, avec bouclage.
  - `int cfg_clear_plugin(deck_config *c, const char *plugin_id)` : nombre de touches vidées.
- Schéma de `config.json`, figé :

```json
{"version":1,"infobar":"page","obs":{"host":"127.0.0.1","port":4455,"secret":"<base64>"},
 "pages":[{"name":"Page 1","keys":[null,
   {"title":"ARC Raiders","icon":"<base64>","action":{"type":"open","target":"C:\\...\\ARC Raiders.url"}},
   {"title":"Copier","action":{"type":"hotkey","vk":[17,67]}},
   {"title":"Jeu","action":{"type":"obs","op":"scene","name":"Jeu"}},
   {"title":"OBS","action":{"type":"folder","page":1}},
   {"title":"Dicter","action":{"type":"plugin","plugin":"ninjathune.dictee-claude","action":"dicter"}},
   null,null]}]}
```

  `infobar` vaut `page` ou `clock`, `op` vaut `scene`, `record`, `stream` ou `mute`. `page` (dossier) est l'index de la page, en partant de 0.

- [ ] **Étape 1 : écrire les tests qui échouent**

```c
cfg_default(&c); CHECK(c.page_count==1 && strcmp(c.pages[0].name,"Page 1")==0 && c.obs_port==4455);
/* aller-retour avec chaque type d'action, titre accentué et icône */
CHECK(cfg_from_json(&c2, j = cfg_to_json(&c, 1), strlen(j)) == 0 && memcmp_keys(&c, &c2));
/* l'export n'a pas le secret */
c.obs_secret = strdup("QUJD"); CHECK(strstr(cfg_to_json(&c,0),"secret")==NULL && strstr(cfg_to_json(&c,1),"QUJD"));
/* tolérance */
CHECK(cfg_from_json(&c, "[]", 2) == -1 && c.page_count == 1);
CHECK(cfg_from_json(&c, "{\"pages\":[]}", 12) == -1);
CHECK(cfg_from_json(&c, json_11_pages_9_keys, n) == 0 && c.page_count == 10);
CHECK(cfg_from_json(&c, json_unknown_type_and_bad_folder, n) == 0
      && c.pages[0].keys[0].kind == ACT_NONE && c.pages[0].keys[1].kind == ACT_NONE);
CHECK(cfg_from_json(&c, json_title_100_chars, n) == 0 && strlen(c.pages[0].keys[0].title) < 64);
/* pages */
for (i = 1; i < 10; i++) CHECK(cfg_add_page(&c) == i);
CHECK(cfg_add_page(&c) == -1 && strcmp(c.pages[9].name, "Page 10") == 0);
CHECK(cfg_step_page(&c, 9, +1) == 0 && cfg_step_page(&c, 0, -1) == 9);
cfg_default(&d); CHECK(cfg_step_page(&d, 0, +1) == 0);   /* une seule page : rien ne bouge */
/* suppression : dossier vers la page 3 vidé, dossier vers la page 5 devient 4 */
CHECK(cfg_delete_page(&c, 3) == 0 && k_to3->kind == ACT_NONE && k_to5->folder == 4 && c.page_count == 9);
cfg_default(&d); CHECK(cfg_delete_page(&d, 0) == -1);
cfg_swap_keys(&c, 0, 1, 2, 7); CHECK(strcmp(c.pages[2].keys[7].title, ancien_titre) == 0);
CHECK(cfg_clear_plugin(&c, "ninjathune.dictee-claude") == 1);
```

- [ ] **Étape 2 : lancer `tests/run.sh`.** Attendu : échec (`model.h` absent).
- [ ] **Étape 3 : écrire `model.c`** avec les signatures ci-dessus.
- [ ] **Étape 4 : lancer `tests/run.sh`.** Attendu : tous les tests OK.
- [ ] **Étape 5 : commit** « Modèle de configuration et format config.json ».

### Tâche 4 : manifeste de plugin

**Fichiers :**
- Créer : `pluginmf.h`, `pluginmf.c`, `tests/test_pluginmf.c`

**Interfaces :**
- Consomme : `json.h`.
- Produit :
  - `typedef struct { char name[32]; char image[260]; } pl_state;`
  - `typedef struct { char id[64]; char name[64]; char desc[160]; char icon[260]; pl_state states[8]; int state_count; char **argv; int argc; int timeout_s; int next_state; } pl_action;`
  - `typedef struct { char id[128]; char name[64]; char version[32]; char author[64]; pl_action *actions; int action_count; } pl_manifest;`
  - `int pl_parse(pl_manifest *m, const char *json, size_t len, char *err, size_t errlen)` : 0, ou -1 avec un message en français dans `err` (« Champ manquant : run », « Chemin refusé : ../x.png »…).
  - `void pl_free(pl_manifest *m)`
  - `int pl_id_safe(const char *id)` : 1 si `[a-z0-9._-]`, de 1 à 127 caractères.
  - `int pl_path_safe(const char *rel)` : 1 si relatif, sans `..`, sans `:`, sans `/` ni `\` en tête.
  - `int pl_state_from_output(const pl_action *a, const char *out, size_t len)` : index de l'état nommé par la dernière ligne `ETAT:<nom>` (`\r` toléré), ou -1.
  - `char *pl_expand(const char *arg, const char *plugin_dir)` : remplace `{plugin}`, chaîne allouée.
- Règles : `timeout` de 1 à 600, 45 par défaut. `onPress` vaut `next-state` (alors `next_state = 1`) ou `none` (défaut). De 1 à 8 états. `run[0]` non vide. `icon` et chaque `image` doivent passer `pl_path_safe`. Au moins une action.

- [ ] **Étape 1 : écrire les tests qui échouent** : avec le manifeste Dictée Claude de la conception (copié tel quel dans le test), puis :

```c
CHECK(pl_parse(&m, dictee, n, err, sizeof err) == 0 && m.action_count == 1);
CHECK(m.actions[0].state_count == 2 && m.actions[0].timeout_s == 45 && m.actions[0].next_state == 1);
CHECK_STR(m.actions[0].argv[5], "{plugin}\\claude-dictee.ps1");
CHECK_STR(pl_expand("{plugin}\\a.ps1", "C:\\P\\x"), "C:\\P\\x\\a.ps1");
CHECK(pl_parse(&m, sans_run, n, err, sizeof err) == -1 && strstr(err, "run"));
CHECK(pl_parse(&m, image_dotdot, n, err, sizeof err) == -1 && strstr(err, "../x.png"));
CHECK(pl_path_safe("imgs/a.png") && !pl_path_safe("C:\\a.png") && !pl_path_safe("\\a") && !pl_path_safe("a/../b"));
CHECK(pl_id_safe("ninjathune.dictee-claude") && !pl_id_safe("Ninja Thune") && !pl_id_safe(""));
CHECK(pl_state_from_output(&m.actions[0], "x\r\nETAT:REC\r\n", 15) == 1);
CHECK(pl_state_from_output(&m.actions[0], "ETAT:REC\nETAT:IDLE\n", 19) == 0);
CHECK(pl_state_from_output(&m.actions[0], "ETAT:AUTRE\n", 11) == -1);
CHECK(pl_state_from_output(&m.actions[0], big_no_newline, 65536) == -1);
```

- [ ] **Étape 2 : lancer `tests/run.sh`.** Attendu : échec.
- [ ] **Étape 3 : écrire `pluginmf.c`.**
- [ ] **Étape 4 : lancer `tests/run.sh`.** Attendu : tous les tests OK.
- [ ] **Étape 5 : commit** « Format des plugins ».

### Tâche 5 : logique OBS

**Fichiers :**
- Créer : `sha256.h` (`static inline`, FIPS 180-4), `b64.h` (`static inline`), `obsproto.h`, `obsproto.c`, `tests/test_obsproto.c`

**Interfaces :**
- Consomme : `json.h`, `model.h` (`obs_op`). SHA-256 et base64 sont écrits en C portable plutôt qu'avec BCrypt, pour être testés partout : écart assumé avec la conception, sans effet sur le comportement.
- Produit :
  - `void sha256(const void *data, size_t len, unsigned char out[32])`
  - `size_t b64_encode(const unsigned char *in, size_t len, char *out, size_t outlen)` : nombre de caractères écrits, terminé par NUL. Renvoie 0 si le tampon est trop petit.
  - `int b64_decode(const char *in, unsigned char *out, size_t outlen, size_t *written)` : 0 ou -1.
  - `int obs_auth(const char *password, const char *salt, const char *challenge, char out[45])`
  - `int obs_parse_hello(const char *json, size_t len, int *needs_auth, char salt[128], char challenge[128])`
  - `char *obs_identify_msg(const char *auth)` : `{"op":1,"d":{"rpcVersion":1,"authentication":"…","eventSubscriptions":76}}`. `authentication` est absent si `auth` vaut NULL.
  - `char *obs_request_msg(const char *type, const char *id, const char *data_json)` : `{"op":6,"d":{"requestType":…,"requestId":…,"requestData":…}}`, avec `requestData` absent si `data_json` vaut NULL.
  - `typedef struct { char scene[256]; int recording, streaming; struct { char name[256]; int muted; } mutes[64]; int mute_count; } obs_state;`
  - `void obs_state_reset(obs_state *s)` : tout à zéro.
  - `int obs_apply(obs_state *s, const char *json, size_t len)` : traite op 5 (événements de la conception) et op 7 (réponses de `GetSceneList`, `GetRecordStatus`, `GetStreamStatus`, `GetInputMute`, `ToggleInputMute`, `ToggleRecord`, `ToggleStream`). Pour op 7, `requestId` vaut `<type>` ou `<type>:<nom de source>`. Renvoie un masque `OBS_CH_SCENE 1`, `OBS_CH_RECORD 2`, `OBS_CH_STREAM 4`, `OBS_CH_MUTE 8`, 0 si rien n'a changé, -1 si le JSON est illisible.
  - `int obs_is_lit(const obs_state *s, obs_op op, const char *name)` (`obs_op` vient de `model.h`).

- [ ] **Étape 1 : écrire les tests qui échouent.** Valeurs de référence calculées avec `hashlib` de Python :

```c
sha256("abc",3,h); CHECK_STR(hex(h), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
CHECK(b64_encode((u8*)"foobar",6,o,sizeof o)==8 && strcmp(o,"Zm9vYmFy")==0);
CHECK(b64_decode("Zm9vYg==",d,sizeof d,&w)==0 && w==4 && memcmp(d,"foob",4)==0);
CHECK(obs_auth("supersecretpassword","lM1GncleQOaCu9lT1yeUZhFYnqhsLLP1G5lAGo3ixaI=",
               "+IxH4CnCiqpX1rM9scsNynZzbOe4KhDeYcTNS3PDaeY=", a) == 0);
CHECK_STR(a, "1Ct943GAT+6YQUUX47Ia/ncufilbe6+oD6lY+5kaCu4=");
CHECK(obs_parse_hello(hello_auth, n, &na, salt, ch) == 0 && na == 1);
CHECK(obs_parse_hello(hello_noauth, n, &na, salt, ch) == 0 && na == 0);
CHECK(strstr(obs_identify_msg(NULL),"authentication")==NULL && strstr(obs_identify_msg(a),"\"eventSubscriptions\":76"));
obs_state_reset(&s);
CHECK(obs_apply(&s, ev("RecordStateChanged","{\"outputActive\":true,\"outputState\":\"OBS_WEBSOCKET_OUTPUT_STARTED\"}"), n) == OBS_CH_RECORD && s.recording == 1);
CHECK(obs_apply(&s, ev("CurrentProgramSceneChanged","{\"sceneName\":\"Créa\"}"), n) == OBS_CH_SCENE);
CHECK(obs_is_lit(&s, OBS_SCENE, "Créa") && !obs_is_lit(&s, OBS_SCENE, "Jeu"));
CHECK(obs_apply(&s, ev("InputMuteStateChanged","{\"inputName\":\"Micro\",\"inputMuted\":true}"), n) == OBS_CH_MUTE && obs_is_lit(&s, OBS_MUTE, "Micro"));
CHECK(obs_apply(&s, resp("GetInputMute:Mic/Aux","{\"inputMuted\":true}"), n) == OBS_CH_MUTE && obs_is_lit(&s, OBS_MUTE, "Mic/Aux"));
CHECK(obs_apply(&s, resp("GetInputMute:Mic/Aux","{\"inputMuted\":false}"), n) == OBS_CH_MUTE && !obs_is_lit(&s, OBS_MUTE, "Mic/Aux"));
CHECK(obs_apply(&s, "{pas du json", 12) == -1);
obs_state_reset(&s); CHECK(!obs_is_lit(&s, OBS_RECORD, NULL) && !obs_is_lit(&s, OBS_MUTE, "Micro"));
```

- [ ] **Étape 2 : lancer `tests/run.sh`.** Attendu : échec.
- [ ] **Étape 3 : écrire `sha256.h`, `b64.h`, `obsproto.c`.** Chaîne d'authentification : `base64(sha256(base64(sha256(password + salt)) + challenge))`.
- [ ] **Étape 4 : lancer `tests/run.sh`.** Attendu : tous les tests OK.
- [ ] **Étape 5 : commit** « Logique obs-websocket ».

### Tâche 6 : messages de la fenêtre de réglage

**Fichiers :**
- Créer : `uimsg.h`, `uimsg.c`, `tests/test_uimsg.c`

**Interfaces :**
- Consomme : `json.h`, `model.h`.
- Produit :
  - `typedef enum { UM_NONE, UM_CHANGED, UM_HELLO, UM_SELECT, UM_BROWSE_OPEN, UM_BROWSE_ICON, UM_FILE_OPEN, UM_FILE_ICON, UM_OBS_CONN, UM_OBS_LISTS, UM_PLUGIN_ZIP, UM_PLUGIN_CONFIRM, UM_PLUGIN_UNINSTALL, UM_EXPORT, UM_IMPORT, UM_ERROR } um_effect;`
  - `typedef struct { um_effect effect; int page, key; char text[1024]; char text2[256]; int num; } um_result;`
  - `int um_apply(deck_config *c, int *current, const char *json, size_t len, um_result *r)` : applique les messages qui ne modifient que le modèle et renvoie `UM_CHANGED`. Pour les autres, il renseigne l'effet que l'exe doit exécuter. Il renvoie `UM_ERROR` avec un texte pour un message illisible ou des index hors plage, sans modifier `c`.
  - `typedef const char *(*um_img_fn)(int page, int key, void *ctx);` (aperçu JPEG en base64, ou NULL)
  - `typedef struct { int connected; int obs_connected; const char *plugins_json; um_img_fn img; void *ctx; const char *bar_img; } um_extra;`
  - `char *um_state_json(const deck_config *c, int current, const um_extra *x)`
- Messages de la page vers l'exe (champ `t`). Ceux qui modifient le modèle : `page.select {page}` (renvoie `UM_SELECT`), `page.add`, `page.rename {page,name}`, `page.delete {page}`, `key.set {page,key,action}` (même forme que `action` dans `config.json`, le titre et l'icône sont conservés), `key.title {page,key,title}`, `key.clear {page,key}`, `key.swap {from:[p,k],to:[p,k]}`, `bar.mode {mode}`. Les effets : `hello`, `open.browse {page,key}`, `icon.browse {page,key}`, `open.file {page,key}` et `icon.file {page,key}` (fichier joint), `obs.conn {host,port,password}`, `obs.lists`, `plugin.zip` (fichier joint), `plugin.confirm {token,ok}`, `plugin.uninstall {id}`, `config.export`, `config.import`.
- État de l'exe vers la page : `{"t":"state","connected":…,"page":…,"infobar":"page|clock","barImg":"data:image/jpeg;base64,…","pages":[{"name":…,"keys":[null|{"title","action","img":"data:image/jpeg;base64,…"}]}],"plugins":[…],"obs":{"host","port","hasPassword","connected"}}`. Les autres messages de l'exe (`obs.lists`, `plugin.confirm`, `error`) sont écrits directement par l'appelant.

- [ ] **Étape 1 : écrire les tests qui échouent**

```c
CHECK(um_apply(&c,&cur,"{\"t\":\"page.add\"}",n,&r)==UM_CHANGED && c.page_count==2);
CHECK(um_apply(&c,&cur,"{\"t\":\"page.select\",\"page\":1}",n,&r)==UM_SELECT && cur==1);
CHECK(um_apply(&c,&cur,"{\"t\":\"page.rename\",\"page\":1,\"name\":\"Créa\"}",n,&r)==UM_CHANGED);
CHECK(um_apply(&c,&cur,"{\"t\":\"key.set\",\"page\":1,\"key\":2,\"action\":{\"type\":\"hotkey\",\"vk\":[17,16,83]}}",n,&r)==UM_CHANGED
      && c.pages[1].keys[2].kind==ACT_HOTKEY && c.pages[1].keys[2].vk_count==3);
CHECK(um_apply(&c,&cur,"{\"t\":\"key.set\",\"page\":9,\"key\":0,\"action\":{\"type\":\"open\",\"target\":\"x\"}}",n,&r)==UM_ERROR);
CHECK(um_apply(&c,&cur,"{\"t\":\"key.swap\",\"from\":[1,2],\"to\":[0,7]}",n,&r)==UM_CHANGED && c.pages[0].keys[7].kind==ACT_HOTKEY);
CHECK(um_apply(&c,&cur,"{\"t\":\"page.delete\",\"page\":1}",n,&r)==UM_CHANGED && cur==0);
CHECK(um_apply(&c,&cur,"{\"t\":\"open.browse\",\"page\":0,\"key\":3}",n,&r)==UM_BROWSE_OPEN && r.page==0 && r.key==3);
CHECK(um_apply(&c,&cur,"{\"t\":\"obs.conn\",\"host\":\"h\",\"port\":4455,\"password\":\"p\"}",n,&r)==UM_OBS_CONN
      && strcmp(r.text,"h")==0 && r.num==4455 && strcmp(r.text2,"p")==0);
CHECK(um_apply(&c,&cur,"{\"t\":\"bar.mode\",\"mode\":\"clock\"}",n,&r)==UM_CHANGED && c.bar==BAR_CLOCK);
CHECK(um_apply(&c,&cur,"n'importe quoi",n,&r)==UM_ERROR);
s = um_state_json(&c, cur, &x); CHECK(strstr(s,"\"t\":\"state\"") && strstr(s,"\"infobar\":\"clock\"") && strstr(s,"data:image/jpeg;base64,"));
```

- [ ] **Étape 2 : lancer `tests/run.sh`.** Attendu : échec.
- [ ] **Étape 3 : écrire `uimsg.c`.** Supprimer la page affichée ramène `*current` à `min(current, page_count - 1)`.
- [ ] **Étape 4 : lancer `tests/run.sh`.** Attendu : tous les tests OK.
- [ ] **Étape 5 : commit** « Messages de la fenêtre de réglage ».

### Tâche 7 : CI Windows, fichiers et secrets

**Fichiers :**
- Créer : `config.h`, `config.c`, `winutil.h` (conversions UTF-8 et UTF-16), `tests/test_win.c`, `build.cmd`, `.github/workflows/release.yml`, `tools/check-mingw.sh`

**Interfaces :**
- Consomme : `model.h`.
- Produit :
  - `wchar_t *u8_to_w(const char *s)` et `char *w_to_u8(const wchar_t *s)` (`winutil.h`, alloués, NULL accepté)
  - `int cfgfile_dir(wchar_t *out, size_t n)` : `%APPDATA%\DriverSD-Neo Custom`, créé si absent.
  - `int cfgfile_load(const wchar_t *dir, deck_config *c)` : 0 si lu, 1 si récupéré depuis `config.prev.json` (le fichier illisible devient `config.bad.json`), 2 si configuration par défaut.
  - `int cfgfile_save(const wchar_t *dir, const deck_config *c)` : `config.json` existant renommé en `config.prev.json`, écriture de `config.json.tmp`, puis `MoveFileExW(..., MOVEFILE_REPLACE_EXISTING)`.
  - `int cfgfile_export(const deck_config *c, const wchar_t *path)` (sans secret) et `int cfgfile_import(const wchar_t *dir, deck_config *c, const wchar_t *path)` (garde le secret actuel, enregistre).
  - `int secret_protect(const char *plain, char **b64)` et `int secret_unprotect(const char *b64, char **plain)` (DPAPI, portée utilisateur).
- `build.cmd` (sur le modèle de DriverJBL-Q Custom) : compile et lance chaque test pur et `tests\test_win.c` avec `cl /nologo /W4 /WX /utf-8 /I.`, puis l'exe (à partir de la tâche 15). `tests\test_win.c` grandit à chaque tâche Windows.
- `release.yml` : déclenché à chaque poussée et à la main. Étapes : `nuget install Microsoft.Web.WebView2 -Version 1.0.3650.58 -OutputDirectory packages` (utilisé à partir de la tâche 14), `call build.cmd`. Puis, sur `main` seulement : refus si l'exe fait 1 048 576 octets ou plus, `gh release create "v1.0.<run>"` avec l'exe et `Dictee-Claude.zip` (à partir de la tâche 16), et `git tag -f deploye` suivi d'un `push -f`.
- `tools/check-mingw.sh` : `x86_64-w64-mingw32-gcc -std=c11 -c -Wall -Wextra -Werror -DUNICODE -D_UNICODE -I.` sur chaque `.c` Windows sauf `ui.c` (l'en-tête WebView2 n'est disponible qu'en CI).

- [ ] **Étape 1 : demander à l'utilisateur de créer le dépôt GitHub vide** `ninjathune-human/DriverSD-Neo-Custom` (public, sans README ni licence), puis le rattacher avec `add_repo` (accès push) et pousser `main`. Le développement continue sur la branche `dev`.
- [ ] **Étape 2 : écrire les tests qui échouent** (`tests/test_win.c`, dossier temporaire `%TEMP%\sdneo-test-<pid>` contenant « É ») :

```c
CHECK(cfgfile_load(dir, &c) == 2 && c.page_count == 1);
strcpy(c.pages[0].name, "Créa"); CHECK(cfgfile_save(dir, &c) == 0);
CHECK(cfgfile_save(dir, &c) == 0 && exists(dir, L"config.prev.json"));
CHECK(cfgfile_load(dir, &c2) == 0 && strcmp(c2.pages[0].name, "Créa") == 0);
write_file(dir, L"config.json", "{abîmé");
CHECK(cfgfile_load(dir, &c3) == 1 && exists(dir, L"config.bad.json") && strcmp(c3.pages[0].name, "Créa") == 0);
CHECK(secret_protect("mot-dé-passe", &b) == 0 && secret_unprotect(b, &p) == 0 && strcmp(p, "mot-dé-passe") == 0);
c.obs_secret = b; CHECK(cfgfile_export(&c, exp) == 0 && !file_contains(exp, b));
CHECK(cfgfile_import(dir, &c4, exp) == 0 && strcmp(c4.obs_secret, b) == 0);
CHECK(strcmp(w_to_u8(u8_to_w("Élite")), "Élite") == 0);
```

- [ ] **Étape 3 : lancer `tools/check-mingw.sh`.** Attendu : échec (`config.c` absent).
- [ ] **Étape 4 : écrire `winutil.h`, `config.c`, `build.cmd`, `release.yml`.**
- [ ] **Étape 5 : lancer `tools/check-mingw.sh` et `tests/run.sh`.** Attendu : aucune erreur. Pousser `dev`, puis suivre le run avec `gh run watch`. Attendu : `build.cmd` vert, `test_win : OK`.
- [ ] **Étape 6 : commit** « Configuration sur disque, secrets et CI ».

### Tâche 8 : rendu des touches et de l'Infobar

**Fichiers :**
- Créer : `render.h`, `render.c`. Compléter : `tests/test_win.c`

**Interfaces :**
- Consomme : `winutil.h`, `b64.h`.
- Produit :
  - `typedef struct { unsigned char px[96 * 96 * 4]; } icon96;` (BGRA prémultiplié)
  - `int render_init(void)` (COM et fabrique WIC), `void render_shutdown(void)`
  - `int icon_from_file(const wchar_t *path, icon96 *out)` : PNG, JPG, ICO, BMP et GIF par WIC, mis à l'échelle dans 96 × 96 en gardant les proportions. Pour un exe, un `.lnk`, un `.url` ou toute autre cible, passe par `IShellItemImageFactory::GetImage` (96, `SIIGBF_BIGGERSIZEOK`).
  - `int icon_from_b64(const char *b64, icon96 *out)` et `int icon_to_b64(const icon96 *in, char **b64)` (JPEG, qualité 0,9)
  - `#define RK_LIT_RED 1`, `RK_LIT_BLUE 2`, `RK_ALERT 4`, `RK_NOFLIP 8`
  - `int render_key(const icon96 *icon, const char *title, int flags, unsigned char **jpeg, size_t *len)` : fond `#000000`. Avec un titre : icône dans 56 × 56, centrée en haut à y = 10, et titre en Segoe UI Semibold 13 px, `#EDEDEA`, centré, une ligne tronquée par « … », ligne de base à y = 88. Sans titre : icône dans 72 × 72, centrée. Liseré intérieur de 4 px `#E5484D` (rouge) ou `#3B6BE0` (bleu). Alerte : « ! » blanc de 40 px sur un disque `#E5484D` de 56 px, centré. Image retournée à 180° sauf avec `RK_NOFLIP`.
  - `int render_bar_page(const char *name, int page, int count, int flags, unsigned char **jpeg, size_t *len)` : fond noir, nom en Segoe UI Semibold 22 px à x = 16, centré en hauteur. Points de 6 px espacés de 6 px, alignés à droite à 16 px du bord, `#EDEDEA` pour la page courante et `#55555A` pour les autres, sauf s'il n'y a qu'une page.
  - `int render_bar_clock(const SYSTEMTIME *t, int flags, unsigned char **jpeg, size_t *len)` : « HH:MM » en Segoe UI Semibold 30 px à gauche (x = 16), date « samedi 28/11 » en 14 px `#9A9A9E` à droite, avec `GetDateFormatEx(L"fr-FR", ...)` et le format `dddd dd/MM`.

- [ ] **Étape 1 : écrire les tests qui échouent**

```c
CHECK(render_key(NULL, "Élite", 0, &j, &n) == 0 && decode(j, n, &w, &h, &bgra) && w == 96 && h == 96);
/* retournement : icône rouge sur la moitié haute -> moitié basse rouge dans le JPEG */
CHECK(render_key(&rouge_haut, NULL, 0, &j, &n) == 0 && mean_red(decode_rows(j,n, 60, 95)) > 150);
CHECK(render_key(&rouge_haut, NULL, RK_NOFLIP, &j, &n) == 0 && mean_red(decode_rows(j,n, 0, 35)) > 150);
CHECK(render_bar_page("Créa", 2, 10, RK_NOFLIP, &j, &n) == 0 && decode(j,n,&w,&h,0) && w == 248 && h == 58);
CHECK(render_bar_clock(&st, 0, &j, &n) == 0);
CHECK(icon_from_file(L"C:\\Windows\\notepad.exe", &ic) == 0 && opaque_pixels(&ic) > 500);
CHECK(icon_to_b64(&ic, &b) == 0 && icon_from_b64(b, &ic2) == 0);
CHECK(icon_from_file(L"C:\\nexiste\\pas.png", &ic) != 0);
```

- [ ] **Étape 2 : lancer `tools/check-mingw.sh`.** Attendu : échec.
- [ ] **Étape 3 : écrire `render.c`.** Dessin sur une DIB 32 bits avec GDI (texte ClearType désactivé, `ANTIALIASED_QUALITY`), puis encodage JPEG avec WIC (`GUID_ContainerFormatJpeg`, propriété `ImageQuality` à 0,9).
- [ ] **Étape 4 : lancer `tools/check-mingw.sh`, pousser `dev` et suivre la CI.** Attendu : `test_win : OK`.
- [ ] **Étape 5 : commit** « Rendu des touches et de l'Infobar ».

### Tâche 9 : actions Ouvrir et Raccourci

**Fichiers :**
- Créer : `actions.h`, `actions.c`. Compléter : `tests/test_win.c`

**Interfaces :**
- Consomme : `render.h` (`icon_from_file`, `icon_to_b64`), `winutil.h`, `model.h`.
- Produit :
  - `int act_open(const char *target)` : `ShellExecuteExW` avec `SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI` et `SW_SHOWNORMAL`. Renvoie 0, ou -1 si la cible n'existe pas.
  - `void act_hotkey(const unsigned short *vk, int count, int down)` : `SendInput`. À l'enfoncement, dans l'ordre. Au relâchement, en ordre inverse. `KEYEVENTF_EXTENDEDKEY` pour `VK_LEFT`, `VK_UP`, `VK_RIGHT`, `VK_DOWN`, `VK_INSERT`, `VK_DELETE`, `VK_HOME`, `VK_END`, `VK_PRIOR`, `VK_NEXT`, `VK_RCONTROL`, `VK_RMENU`, `VK_LWIN`, `VK_RWIN`, `VK_DIVIDE`, `VK_NUMLOCK`, `VK_SNAPSHOT`.
  - `int act_propose(const wchar_t *path, char title[64], char **icon_b64)` : le titre est le nom du fichier sans extension (pour une adresse, l'hôte), l'icône vient de `icon_from_file`.

- [ ] **Étape 1 : écrire les tests qui échouent**

```c
CHECK(act_propose(L"C:\\Windows\\notepad.exe", t, &b) == 0 && strcmp(t, "notepad") == 0 && b != NULL);
CHECK(act_propose(dir_accent_lnk /* %TEMP%\...\Élite.lnk créé par IShellLinkW vers notepad */, t, &b) == 0 && strcmp(t, "Élite") == 0);
CHECK(act_open("C:\\nexiste\\pas.exe") == -1);
```

- [ ] **Étape 2 : lancer `tools/check-mingw.sh`.** Attendu : échec.
- [ ] **Étape 3 : écrire `actions.c`.**
- [ ] **Étape 4 : `tools/check-mingw.sh`, pousser `dev`, CI.** Attendu : `test_win : OK`.
- [ ] **Étape 5 : commit** « Actions Ouvrir une application et Raccourci ».

### Tâche 10 : plugins sous Windows

**Fichiers :**
- Créer : `plugins.h`, `plugins.c`. Compléter : `tests/test_win.c`, plus `tests/fixtures/plug-ok/` (`plugin.json`, `imgs/a.png`, `imgs/b.png`, `run.cmd`)

**Interfaces :**
- Consomme : `pluginmf.h`, `winutil.h`, `json.h`.
- Produit :
  - `int plugins_load_all(const wchar_t *dir)` : lit `dir\plugins\*\plugin.json`. Un plugin invalide est ignoré.
  - `const pl_manifest *plugins_find(const char *id)`, `const pl_action *plugins_action(const char *id, const char *action, wchar_t plugin_dir[MAX_PATH])`
  - `char *plugins_summary_json(void)` : `[{"id","name","version","author","actions":[{"id","name","description","icon":"data:image/png;base64,…"}]}]`
  - `int plugins_stage_zip(const wchar_t *dir, const wchar_t *zip, pl_manifest *m, wchar_t staging[MAX_PATH], char *err, size_t errlen)` : `%SystemRoot%\System32\tar.exe -xf <zip> -C <dir>\staging\<n>`. Le `plugin.json` est cherché à la racine, sinon dans l'unique dossier de premier niveau. Le manifeste est validé et chaque image et le script sont vérifiés présents. Le message d'erreur est en français.
  - `int plugins_commit(const wchar_t *dir, const wchar_t *staging, const char *id)` : remplace `dir\plugins\<id>` puis recharge.
  - `int plugins_uninstall(const wchar_t *dir, const char *id)`
  - `char *plugins_command_line(const pl_action *a, const wchar_t *plugin_dir)` : la ligne affichée dans la confirmation.
  - `typedef struct plrun plrun;`
  - `int plugins_run(const char *id, const char *action, HWND notify, int page, int key, plrun **out)` : `CreateProcessW` avec `CREATE_NO_WINDOW | CREATE_SUSPENDED`, rattaché à un *job object* (`JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`), puis reprise. La sortie standard est lue par un tube, 64 Ko au plus conservés (les derniers). À la fin, ou au dépassement du délai, publie `WM_APP_PLUGIN_DONE` avec `lParam` = `plresult *` alloué `{ int page, key; int state; int error; plrun *run; }` (`error` : 0, 1 code de sortie non nul, 2 délai dépassé, 3 arrêt demandé).
  - `void plugins_kill(plrun *r)` (le résultat arrive quand même, avec `error = 3`) et `void plugins_free_run(plrun *r)`
  - `#define WM_APP_PLUGIN_DONE (WM_APP + 4)`

- [ ] **Étape 1 : écrire les tests qui échouent.** Les zips sont fabriqués dans le test avec `tar.exe -a -cf`.

```c
CHECK(plugins_stage_zip(dir, zip_ok, &m, stg, err, sizeof err) == 0);
CHECK(plugins_commit(dir, stg, m.id) == 0 && plugins_find("test.ok") != NULL);
CHECK(plugins_stage_zip(dir, zip_dossier_racine /* plug-ok/ dans le zip */, &m, stg, err, sizeof err) == 0);
CHECK(plugins_stage_zip(dir, zip_sans_image, &m, stg, err, sizeof err) != 0 && strstr(err, "imgs/b.png"));
CHECK(plugins_stage_zip(dir, zip_pas_de_manifeste, &m, stg, err, sizeof err) != 0);
/* exécution : run.cmd écrit "ETAT:B" */
CHECK(plugins_run("test.ok", "act", hwnd_test, 3, 5, &r) == 0);
wait_msg(WM_APP_PLUGIN_DONE, &res); CHECK(res->page == 3 && res->key == 5 && res->state == 1 && res->error == 0);
/* délai : action "lente" (ping -n 30 127.0.0.1, timeout 1) */
CHECK(plugins_run("test.ok", "lente", hwnd_test, 0, 0, &r) == 0);
wait_msg(WM_APP_PLUGIN_DONE, &res); CHECK(res->error == 2);
/* arrêt demandé */
plugins_run("test.ok", "lente", hwnd_test, 0, 1, &r); plugins_kill(r);
wait_msg(WM_APP_PLUGIN_DONE, &res); CHECK(res->error == 3 && res->key == 1);
CHECK(plugins_uninstall(dir, "test.ok") == 0 && plugins_find("test.ok") == NULL);
```

- [ ] **Étape 2 : lancer `tools/check-mingw.sh`.** Attendu : échec.
- [ ] **Étape 3 : écrire `plugins.c`.**
- [ ] **Étape 4 : `tools/check-mingw.sh`, pousser `dev`, CI.** Attendu : `test_win : OK`.
- [ ] **Étape 5 : commit** « Installation et exécution des plugins ».

### Tâche 11 : liaison USB avec le Neo

**Fichiers :**
- Créer : `neo.h`, `neo.c`

**Interfaces :**
- Consomme : `neoproto.h`.
- Produit :
  - `#define WM_APP_NEO_INPUT (WM_APP + 2)` (`wParam` = index de 0 à 9, `lParam` = 1 si appuyé, 0 si relâché) et `#define WM_APP_NEO_STATE (WM_APP + 3)` (`wParam` = 1 si connecté, 0 sinon)
  - `void neo_init(HWND notify)`
  - `void neo_rescan(void)` : si le Neo est fermé, cherche `0FD9:009A` (`SetupDiGetClassDevs`, `GUID_DEVINTERFACE_HID`) et ouvre deux handles, l'un *overlapped* pour la lecture, l'autre synchrone pour l'écriture. Envoie `neo_build_reset` puis publie l'état 1. Un fil de lecture ne publie que les changements d'état par rapport à la lecture précédente.
  - `void neo_close(void)` (publie l'état 0), `int neo_is_open(void)`
  - `int neo_set_key(int key, const unsigned char *jpeg, size_t len)` et `int neo_set_bar(const unsigned char *jpeg, size_t len)` : rapports de `neo_build_image_report` écrits avec `WriteFile`. Un échec d'écriture ferme le Neo.

- [ ] **Étape 1 : écrire `neo.c`** avec ces signatures, sur le modèle de `dongle.c` de DriverJBL-Q Custom (recherche, handles, fil de lecture, événement d'arrêt).
- [ ] **Étape 2 : lancer `tools/check-mingw.sh`, pousser `dev`, CI.** Attendu : compilation sans avertissement. Sans matériel ici, l'essai réel se fait à la tâche 16.
- [ ] **Étape 3 : commit** « Liaison USB avec le Neo ».

### Tâche 12 : client OBS

**Fichiers :**
- Créer : `obs.h`, `obs.c`

**Interfaces :**
- Consomme : `obsproto.h`, `winutil.h`.
- Produit :
  - `#define WM_APP_OBS_CHANGED (WM_APP + 5)` (`wParam` = masque `OBS_CH_*`, ou 0xFF à la connexion et à la déconnexion), `WM_APP_OBS_LISTS (WM_APP + 6)` (`lParam` = `char *` JSON alloué `{"t":"obs.lists","scenes":[…],"inputs":[…]}` ou `{"t":"obs.lists","error":"…"}`), `WM_APP_OBS_ERROR (WM_APP + 7)` (`wParam` = page × 8 + touche de l'appui qui a échoué)
  - `void obs_init(HWND notify)`
  - `void obs_configure(const char *host, int port, const char *password)` : ferme la connexion en cours.
  - `void obs_connect_async(void)` : sans effet si déjà connecté ou en cours.
  - `void obs_press(obs_op op, const char *name, int page, int key)` : met en file `SetCurrentProgramScene`, `ToggleRecord`, `ToggleStream` ou `ToggleInputMute`. Connecte d'abord si besoin. Un échec publie `WM_APP_OBS_ERROR`.
  - `void obs_watch_input(const char *name)` : demande `GetInputMute` une fois connecté (`requestId` `GetInputMute:<nom>`).
  - `void obs_request_lists(void)`
  - `int obs_connected(void)` et `void obs_copy_state(obs_state *out)` (sous verrou)
- Fonctionnement : un fil unique fait tourner WinHTTP (`WinHttpOpen`, `WinHttpConnect`, requête `GET /`, `WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET`, `WinHttpWebSocketCompleteUpgrade`, puis `WinHttpWebSocketReceive` en boucle avec réassemblage des fragments). Il traite Hello, Identify et Identified, puis interroge `GetSceneList`, `GetRecordStatus` et `GetStreamStatus`. Les messages arrivent par `obs_apply`. Une fermeture fait `obs_state_reset` et publie 0xFF. Délai de connexion : 2 s. Aucune action de l'utilisateur n'attend le réseau.

- [ ] **Étape 1 : écrire `obs.c`.**
- [ ] **Étape 2 : `tools/check-mingw.sh`, pousser `dev`, CI.** Attendu : compilation sans avertissement. Essai réel avec OBS à la tâche 16.
- [ ] **Étape 3 : commit** « Client OBS ».

### Tâche 13 : page de réglage

**Fichiers :**
- Créer : `ui/index.html`, `tools/fonts.py`, `tests/ui_test.py`

**Interfaces :**
- Consomme : les messages de la tâche 6, exactement.
- Produit : une page autonome. En WebView2, elle parle à `window.chrome.webview`. Ailleurs, un pont simulé (`window.__sent` reçoit les messages envoyés, et `window.__recv(msg)` injecte un message de l'exe) avec un état de démonstration de 3 pages. On peut ainsi l'ouvrir dans Chrome et la montrer à l'utilisateur.

- [ ] **Étape 1 : maquette de l'indicateur de pages, à faire valider avant de coder.** Ajouter un artboard « Indicateur de pages » sur la planche https://claude.ai/artifact/PvAp4wCQfAgQdNKYUoQbNR, en reprenant B2-Touches. L'indicateur numéroté sous le Neo (1 à 10, page courante pleine, « + » qui disparaît à 10) remplace les pastilles nommées du haut. Le nom de la page s'édite dans un champ au-dessus du Neo, et « Supprimer la page » reste toujours visible. Montrer, attendre la validation et noter les retours.
- [ ] **Étape 2 : charger les skills `cahier-des-charges-design` et `apple-hig-design`.** `tools/fonts.py` récupère Instrument Sans depuis `github.com/Instrument/instrument-sans` (OFL), puis la réduit aux caractères latins et français avec `pyftsubset` et l'encode en woff2 pour les graisses 400 et 600.
- [ ] **Étape 3 : écrire les tests qui échouent** (`tests/ui_test.py`, Playwright et Chrome, `file://.../ui/index.html`, souris puis émulation tactile) :

```python
assert page.locator('[role=tab][aria-selected=true]').inner_text() == 'Touches'
page.click('.neo-key >> nth=7')                       # touche vide
page.click('text=Ouvrir une application'); assert sent()[-1] == {'t':'open.browse','page':0,'key':7}
page.click('text=Raccourci'); page.keyboard.press('Control+Shift+S')
assert sent()[-1]['action'] == {'type':'hotkey','vk':[17,16,83]}
page.click('.neo-bar'); assert tab_selected() == 'Infobar'
page.click('text=Horloge'); assert sent()[-1] == {'t':'bar.mode','mode':'clock'}
for i in range(7): page.click('[aria-label="Ajouter une page"]')   # 3 + 7 = 10
assert page.locator('[aria-label="Ajouter une page"]').count() == 0
drag('.neo-key >> nth=0', '.neo-key >> nth=5'); assert sent()[-1] == {'t':'key.swap','from':[0,0],'to':[0,5]}
recv({'t':'state','connected':False, ...}); assert page.locator('text=Neo absent').is_visible()
assert box('.btn').height == 36 and box_touch('.btn').height == 44      # cahier, règle de hauteur
assert visible('text=Vider la touche') and visible('text=Désinstaller')  # jamais au survol
page.click('.page-ind >> text=1'); page.click('text=Supprimer la page'); assert confirm_visible()   # page avec des touches
assert console_errors() == []
```

- [ ] **Étape 4 : lancer `python3 tests/ui_test.py`.** Attendu : échec (page absente).
- [ ] **Étape 5 : écrire `ui/index.html`** : parti B2, onglets Touches, Infobar et Plug-ins, indicateur validé à l'étape 1, glisser-déposer selon le cahier (soulèvement, suivi au pixel, l'autre touche s'écarte, calage), un seul `<script>`, polices en `@font-face` base64, clair et sombre par `prefers-color-scheme`. Confirmation dans la page avant de supprimer une page qui contient des touches et avant d'importer une configuration. Le glisser d'un fichier depuis l'Explorateur appelle `chrome.webview.postMessageWithAdditionalObjects(msg, [file])`.
- [ ] **Étape 6 : lancer `python3 tests/ui_test.py`.** Attendu : tous les tests OK. Capturer la page en clair et en sombre et les regarder. Puis dérouler la liste de vérification du chapitre « Bouton » du cahier.
- [ ] **Étape 7 : montrer la page à l'utilisateur** (artifact de prévisualisation, en pont simulé) et intégrer ses retours.
- [ ] **Étape 8 : commit** « Page de réglage ».

### Tâche 14 : hôte WebView2

**Fichiers :**
- Créer : `ui.h`, `ui.c`

**Interfaces :**
- Consomme : `ui/index.html` (ressource `RCDATA` 101, ajoutée au `.rc` à la tâche 15), `winutil.h`.
- Produit :
  - `typedef void (*ui_msg_fn)(const char *json, wchar_t **files, int nfiles);`
  - `int ui_open(HINSTANCE inst, ui_msg_fn on_msg)` : crée ou ramène la fenêtre (960 × 640 à 96 dpi, mise à l'échelle selon le DPI, taille minimale 880 × 560, titre « DriverSD-Neo Custom »). Sans runtime WebView2 : `MessageBoxW` qui renvoie vers https://developer.microsoft.com/microsoft-edge/webview2/ et -1.
  - `void ui_close(void)`, `int ui_is_open(void)`
  - `void ui_post(const char *json)` : `PostWebMessageAsJson`, sans effet si la fenêtre est fermée.
- Fonctionnement : `CreateCoreWebView2EnvironmentWithOptions(NULL, <cache>, NULL, ...)`, contrôleur sur toute la zone client, `put_IsVisible`. Menus contextuels et outils de développement désactivés en compilation Release. La page est chargée par `NavigateToString` depuis la ressource. `add_WebMessageReceived` lit `get_WebMessageAsJson`, puis, via `ICoreWebView2WebMessageReceivedEventArgs2::get_AdditionalObjects`, chaque `ICoreWebView2File::get_Path`. La fermeture libère le contrôleur et l'environnement.

- [ ] **Étape 1 : écrire `ui.c`** en C avec `COBJMACROS` et des gestionnaires COM écrits à la main (vtable statique et compteur de références), sur l'en-tête `WebView2.h` de `packages\Microsoft.Web.WebView2.1.0.3650.58\build\native\include`.
- [ ] **Étape 2 : ajouter `ui.c` et `WebView2LoaderStatic.lib` à `build.cmd`, pousser `dev`, CI.** Attendu : compilation sans avertissement.
- [ ] **Étape 3 : commit** « Hôte WebView2 de la fenêtre de réglage ».

### Tâche 15 : l'application

**Fichiers :**
- Créer : `DriverSD-Neo-Custom.c`, `DriverSD-Neo-Custom.rc`, `tools/icons.py`, `DriverSD-Neo-Custom.ico`, `tray-dark.ico`, `tray-light.ico`. Modifier : `build.cmd` (compilation de l'exe)

**Interfaces :**
- Consomme : toutes les interfaces des tâches 1 à 14.
- Produit : l'exe. Ressources : icône 1 (exe), 2 (zone de notification sombre), 3 (claire), `RCDATA` 101 `ui/index.html`, manifeste.

Comportements à relier, tous issus de la conception :
- Démarrage : mutex, puis `cfgfile_load`, `plugins_load_all`, `render_init`, `neo_init`, `obs_init` et `obs_configure` (secret déchiffré). Fenêtre cachée, icône, `RegisterDeviceNotification`, `TaskbarCreated`. Valeur Run créée au premier lancement (absence de `HKCU\Software\DriverSD-Neo Custom\FirstRun`). Puis `neo_rescan`.
- `WM_DEVICECHANGE` : minuteur 1 de 500 ms, puis `neo_rescan` (ou `neo_close` si le Neo a disparu). `PBT_APMRESUMEAUTOMATIC` : idem.
- `WM_APP_NEO_STATE` à 1 : rendu et envoi des 8 touches et de l'Infobar de la page courante. L'état est poussé dans la fenêtre si elle est ouverte.
- `WM_APP_NEO_INPUT` sur une touche (0 à 7). Enfoncement : `act_open`, `act_hotkey(down)`, `obs_press`, page du dossier, ou plugin (si un script tourne déjà sur cette touche, `plugins_kill`, sinon `plugins_run`, et `next_state` affiche l'état suivant tout de suite). Relâchement : `act_hotkey(up)` seulement. Un échec affiche `RK_ALERT` pendant 1,5 s (minuteur 4).
- Touches tactiles (8 et 9) : `cfg_step_page` à l'enfoncement. L'index 8 recule et le 9 avance ; si l'essai réel montre l'inverse, on inverse la constante `TOUCH_PREV`.
- Rendu : une touche de plugin montre l'image de son état (`icon_from_file` sur le dossier du plugin), les autres leur `icon` stockée. Chaque JPEG rendu est gardé en cache par page et par touche, et seul ce qui change est renvoyé au Neo.
- `WM_APP_PLUGIN_DONE` : l'état est rangé par plugin, action, page et touche. La touche est redessinée seulement si elle est affichée. L'alerte s'affiche si `error` vaut 1 ou 2.
- `WM_APP_OBS_CHANGED` : redessine les touches OBS affichées (scène et son en bleu ou rouge selon la conception, enregistrement et stream en rouge). Minuteur 3 de 10 s : armé seulement si la page affichée a une touche OBS et qu'OBS n'est pas connecté.
- Infobar `BAR_CLOCK` : minuteur 2, recalé à chaque minute (`60000 - ms écoulées`).
- Icône : clic gauche `ui_open`, clic droit menu (état, « Lancer au démarrage de Windows », « Quitter »).
- `ui_msg_fn` : `um_apply`. `UM_CHANGED` donne `cfgfile_save`, redessin de la page et `ui_post(um_state_json)`. Les effets : `IFileOpenDialog` (Ouvrir et icône) puis `act_propose`, `icon.file`, `obs_configure` et `secret_protect`, `obs_request_lists`, `plugins_stage_zip` puis `plugin.confirm {token,name,author,version,command}`, `plugins_commit`, `plugins_uninstall` puis `cfg_clear_plugin`, `IFileSaveDialog` et `cfgfile_export`, `cfgfile_import`. Les erreurs remontent à la page en `{"t":"error","message":…}`.

- [ ] **Étape 1 : écrire `tools/icons.py`** (Pillow) : icône sobre (le Neo stylisé, 4 × 2 carrés) en 16, 24, 32, 48 et 256 px, avec une variante claire et une variante sombre pour la zone de notification. Puis l'exécuter.
- [ ] **Étape 2 : écrire `DriverSD-Neo-Custom.c` et le `.rc`.** Ajouter la compilation de l'exe à `build.cmd` (`/SUBSYSTEM:WINDOWS`, bibliothèques de la conception, `WebView2LoaderStatic.lib`).
- [ ] **Étape 3 : `tools/check-mingw.sh`, pousser `dev`, CI.** Attendu : exe produit, taille affichée, inférieure à 1 048 576 octets, tests verts.
- [ ] **Étape 4 : commit** « Application DriverSD-Neo Custom ».

### Tâche 16 : Dictée Claude, publication et essais réels

**Fichiers :**
- Créer : `plugins/dictee-claude/plugin.json` (celui de la conception), `plugins/dictee-claude/claude-dictee.ps1` (copie inchangée), `plugins/dictee-claude/imgs/*.png` (images du plugin actuel), `README.md`, `index.html`, `banner.png`. Modifier : `release.yml` (zip du plugin publié)

- [ ] **Étape 1 : convertir le plugin.** Copier le script et les images depuis le `.streamDeckPlugin` fourni par l'utilisateur. Vérifier que `pl_parse` accepte `plugin.json` (test ajouté à `tests/test_pluginmf.c` sur le fichier réel). Dans `release.yml`, fabriquer `Dictee-Claude.zip` avec `tar.exe -a -cf` et le joindre à la version.
- [ ] **Étape 2 : README, page et bannière**, sur le modèle de DriverJBL-Q Custom : installation, comment quitter le logiciel Elgato et le retirer du démarrage, utilisation, format des plugins avec le protocole `ETAT:`, emplacements des réglages, désinstallation, dépannage, crédits (python-elgato-streamdeck, obs-websocket, Instrument Sans). La page et la bannière sont vérifiées sur ordinateur et sur iPhone (captures).
- [ ] **Étape 3 : fusionner `dev` dans `main` et pousser.** Attendu : version publiée avec `DriverSD-Neo-Custom.exe` et `Dictee-Claude.zip`, et tag `deploye` déplacé (vérifié par `gh api` et `git ls-remote`).
- [ ] **Étape 4 : essais réels par l'utilisateur**, avec les 8 critères de réussite de la conception, plus l'ordre des touches tactiles. Corriger ce qui échoue, en partant d'un test qui reproduit le problème quand c'est possible.
