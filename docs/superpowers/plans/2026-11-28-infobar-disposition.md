# Disposition de l'Infobar : plan de réalisation

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Dans l'onglet Infobar, chaque élément (heure, date, nom de la page, points) se déplace sur un aperçu, et se règle en police, taille et alignement.

**Architecture:**
- La disposition est un tableau de 4 éléments dans `deck_config`, lu et écrit dans `config.json` de façon tolérante, et modifié par un nouveau message de page `bar.item`. Tout cela est pur C, testé avec gcc.
- `render.c` dessine chaque élément à son ancrage.
- La page dessine en HTML un aperçu agrandi que l'on manipule, et l'exe renvoie le rendu réel.

**Tech Stack:** C (MSVC /W4 /WX, gcc pour les tests purs), GDI et WIC, HTML/JS dans WebView2, Playwright pour la page.

**Spec:** `docs/superpowers/specs/2026-11-28-infobar-disposition-design.md`

## Global Constraints

- Infobar : 248 × 58 px. Aimants à x = 16, 124 et 232, et y = 29, à 4 px près.
- Polices autorisées, dans cet ordre : `Segoe UI`, `Bahnschrift`, `Calibri`, `Corbel`, `Arial`, `Verdana`, `Trebuchet MS`, `Georgia`, `Cambria`, `Consolas`.
- Limites :
  - x de 0 à 248 et y de 0 à 58 ;
  - taille de 10 à 48 pour le texte, de 4 à 16 pour les points (diamètre) ;
  - alignement `left`, `center` ou `right`.
- Valeurs par défaut :

| Élément | x | y | Taille | Alignement | Police |
|---|---|---|---|---|---|
| time | 16 | 29 | 30 | left | Segoe UI |
| date | 232 | 29 | 14 | right | Segoe UI |
| name | 16 | 29 | 22 | left | Segoe UI |
| dots | 232 | 29 | 6 | right | Segoe UI, non utilisée |

- Graisse et couleur inchangées :
  - heure : semi-gras, #EDEDEA ;
  - date : normal, #9A9A9E ;
  - nom : semi-gras, #EDEDEA ;
  - points : #EDEDEA pour la page courante, #55555A pour les autres ;
  - écart entre deux points : un diamètre.
- `config.json` reste en version 1. Une clé absente ou invalide reprend sa valeur par défaut, champ par champ.
- Pas d'emoji ni de tiret cadratin dans les textes. Toute la page suit le cahier des charges design : boutons pilule, aimants et glisser au pixel près, `aria-label` et cibles de 44 px.

## Review Focus

1. **`bar` abîmé dans `config.json`** (mauvais types, police inconnue, x = 900, taille 0) : chaque champ fautif reprend son défaut, rien ne plante. Testé dans la tâche 1.
2. **Police absente du PC** (Bahnschrift manque sur un vieux Windows 10) : GDI la remplace par une police voisine, sans erreur. Par lecture.
3. **Nom de page très long, ou élément posé au bord** : le texte est coupé au bord de l'Infobar, sans débordement de mémoire. Testé dans la tâche 2 par un rendu à x = 248.
4. **État reçu en plein glisser dans l'aperçu** (minute de l'horloge, événement OBS) : le glisser continue, et le dépôt envoie la bonne position. Testé dans la tâche 3.
5. **Écart entre l'aperçu HTML et le rendu GDI** : même ancrage et même centrage vertical. Contrôlé sur les captures de la tâche 3, puis lors de l'essai.

---

### Task 1: Modèle, config.json et message `bar.item`

**Files:**
- Modify: `model.h`, `model.c`, `uimsg.c`
- Test: `tests/test_model.c`, `tests/test_uimsg.c`

**Interfaces:**
- Produces (model.h) :
  ```c
  enum { BAR_TIME, BAR_DATE, BAR_NAME, BAR_DOTS, BAR_ITEMS };
  typedef enum { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT } bar_align;
  typedef struct { int x, y, size; bar_align align; char font[32]; } bar_item;
  #define BAR_FONT_COUNT 10
  extern const char *const BAR_FONTS[BAR_FONT_COUNT];
  extern const char *const BAR_ITEM_IDS[BAR_ITEMS];   /* "time","date","name","dots" */
  /* deck_config gagne : bar_item items[BAR_ITEMS]; */
  void cfg_bar_default(bar_item items[BAR_ITEMS]);
  int bar_font_valid(const char *font);              /* 1 si dans BAR_FONTS */
  int bar_item_index(const char *id);                /* 0..3, ou -1 */
  ```
- JSON (config et état) : `"bar":{"time":{"x":16,"y":29,"size":30,"align":"left","font":"Segoe UI"},"date":{…},"name":{…},"dots":{"x":232,"y":29,"size":6,"align":"right"}}`. L'état ajoute aussi `"fonts":[…BAR_FONTS…]`.
- Message de la page : `{"t":"bar.item","item":"time","x":20,"y":29,"size":34,"align":"center","font":"Bahnschrift"}` donne `UM_CHANGED`. `font` est ignorée pour `dots`. Erreurs (`UM_ERROR`, texte en français) : élément inconnu, x ou y hors limites, taille hors limites, alignement inconnu, police hors liste.

- [ ] **Step 1: Tests en échec.**
  - `test_model.c` :
    - `test_bar` : `cfg_default` donne le tableau de défauts.
    - aller-retour JSON avec `time` = {200, 10, 40, ALIGN_CENTER, "Consolas"} identique.
    - tolérance : `{"bar":{"time":{"x":900,"size":"a","align":"haut","font":"Comic"},"dots":5},"pages":[{}]}` donne time.x = 16, size 30, ALIGN_LEFT, "Segoe UI", et les points par défaut.
    - un `bar` absent donne les défauts.
  - `test_uimsg.c` : `bar.item` valide donne UM_CHANGED et les champs écrits ; police `"Comic Sans MS"`, x = 249, taille 9 pour `time`, taille 17 pour `dots`, `item:"logo"` et `align:"bas"` donnent UM_ERROR sans rien modifier. Pour `dots`, un `font` absent est accepté. L'état contient `"bar"` et `"fonts"` (10 entrées, la première `"Segoe UI"`).
- [ ] **Step 2:** `sh tests/run.sh`. Attendu : ECHEC à la compilation (symboles absents).
- [ ] **Step 3:** Implémenter dans `model.c` les tableaux, `cfg_bar_default` (appelée par `cfg_default`), la lecture champ par champ dans `cfg_from_json`, l'écriture dans `cfg_to_json`, `bar_font_valid` et `bar_item_index`. Dans `uimsg.c`, ajouter `bar.item` et les clés `bar` et `fonts` à `um_state_json`.
- [ ] **Step 4:** `sh tests/run.sh`. Attendu : 6 lignes `OK`.
- [ ] **Step 5:** Commit « Disposition de l'Infobar : modèle et messages ».

### Task 2: Rendu GDI et branchement dans l'exe

**Files:**
- Modify: `render.h`, `render.c`, `DriverSD-Neo-Custom.c`
- Test: `tests/test_win.c`

**Interfaces:**
- Consumes : `bar_item` (tâche 1). `render.h` inclut `model.h`.
- Produces :
  ```c
  int render_bar_page(const char *name, int page, int count, const bar_item *name_it, const bar_item *dots_it,
                      int flags, unsigned char **jpeg, size_t *len);
  int render_bar_clock(const SYSTEMTIME *t, const bar_item *time_it, const bar_item *date_it,
                       int flags, unsigned char **jpeg, size_t *len);
  ```
- Ancrage :
  - horizontal : x est le bord gauche, le centre ou le bord droit de la largeur mesurée (GetTextExtentPoint32W) ;
  - vertical : le texte est centré sur y d'après la hauteur de cellule (tmAscent + tmDescent) ;
  - police : CreateFontW avec -size, le nom de police converti en UTF-16 et la graisse de l'élément ;
  - points : largeur totale (2n - 1) × d, ancrée de la même façon, centrés sur y.

- [ ] **Step 1: Test en échec.** Dans `test_render`, rendre l'horloge (RK_NOFLIP), décoder avec `render_decode`, puis vérifier la colonne la plus à gauche contenant un pixel clair (luminance > 128) :
  - time à x = 16 (gauche) : colonne entre 14 et 24, et aucun pixel clair avant 12 ;
  - time à x = 150 (gauche) : aucun pixel clair avant 140 ;
  - time à x = 124 (centre) : colonne clair la plus à gauche < 124 et la plus à droite > 124 ;
  - Consolas et Georgia donnent des JPEG différents ;
  - nom de page de 200 caractères à x = 248 : rendu sans erreur (rc 0).
- [ ] **Step 2:** `sh tools/check-mingw.sh`, puis pousser `dev`. Attendu : la CI échoue sur `test_win` (signature changée), puis passe après l'étape 3.
- [ ] **Step 3:** Implémenter le rendu à l'ancrage dans `render.c`. Dans `DriverSD-Neo-Custom.c`, `render_bar` passe `&g_cfg.items[...]`.
- [ ] **Step 4:** CI verte. Attendu : `test_win : OK`, exe < 1 Mo.
- [ ] **Step 5:** Commit « Disposition de l'Infobar : rendu ».

### Task 3: Aperçu manipulable dans la page

**Files:**
- Modify: `ui/index.html`
- Test: `tests/ui_test.py`

**Interfaces:**
- Consumes : l'état `bar`, `fonts` et `infobar` (tâche 1), et le message `bar.item`.
- Produces : un aperçu `.bar-stage` (248 × 58 agrandi à la largeur du panneau). Les éléments sont des `<button class="bar-it" data-item="time">` avec `aria-label` « Heure, glisser ou flèches pour déplacer ». Les réglages de l'élément choisi :
  - `#bar-font` : un `<select>`, chaque option dans sa police, masqué pour les points ;
  - `#bar-size` : un `input type=range` avec sa valeur en px ;
  - « Aligner » : trois boutons Gauche, Centre et Droite, sous forme de segment `aria-pressed`.

- [ ] **Step 1: Tests en échec**, dans `ui_test.py`, onglet Infobar en mode Horloge :
  - glisser `.bar-it[data-item=time]` vers le centre envoie `bar.item` time avec x = 124 (aimant) et y = 29 ;
  - pendant le glisser, un état reçu (`__recv`) n'interrompt pas l'envoi final ;
  - choisir « Consolas » dans `#bar-font` envoie font = "Consolas" ;
  - régler `#bar-size` à 36 envoie size = 36 ;
  - cliquer « Droite » envoie align = "right" ;
  - flèche droite sur l'élément focalisé envoie x + 1 ;
  - en mode Page, choisir les points masque `#bar-font`.
- [ ] **Step 2:** `python3 tests/ui_test.py`. Attendu : ECHEC (aperçu absent).
- [ ] **Step 3:** Implémenter l'aperçu :
  - positions : left = x·s et top = y·s, avec translate(0 / -50% / -100%, -50%) et font-size size·s ;
  - glisser par pointer events, avec les aimants (repères affichés quand ils agissent) ;
  - réglages ;
  - mise à jour du mock : `bar`, `fonts` et `bar.item`.
- [ ] **Step 4:** `python3 tests/ui_test.py`. Attendu : `ui_test : OK`. Prendre les captures clair et sombre, et dérouler la liste du cahier pour les boutons.
- [ ] **Step 5:** Commit « Disposition de l'Infobar : aperçu dans la page ».

### Task 4: README et publication

**Files:**
- Modify: `README.md` (section Utilisation, Infobar)

- [ ] **Step 1:** Décrire l'aperçu, les aimants, la police, la taille et l'alignement.
- [ ] **Step 2:** Lancer toute la suite (`sh tests/run.sh`, `python3 tests/ui_test.py`, `sh tools/check-mingw.sh`), pousser `dev` et attendre la CI verte. Puis faire avancer `main` (publication annoncée à l'utilisateur et validée avec la conception). Attendu : une version v1.0.N contenant l'exe et le zip, avec le tag `deploye` sur le commit publié.
- [ ] **Step 3:** Envoyer les captures à l'utilisateur pour qu'il essaie.
