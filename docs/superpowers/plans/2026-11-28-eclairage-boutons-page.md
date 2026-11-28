# Éclairage des boutons de page Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Un interrupteur dans l'onglet Infobar allume (blanc) ou éteint les deux boutons tactiles du Neo, enregistré et réappliqué à chaque connexion.

**Architecture:** Rapport pur dans neoproto.h, envoi dans neo.c, réglage `touch_light` dans deck_config (JSON `touchLight`), message `touch.light` dans uimsg.c, application avec cache dans l'app (comme les images), interrupteur dans ui/index.html.

**Tech Stack:** C (gcc pour les tests purs, MSVC en CI), WebView2, Playwright.

**Spec:** docs/superpowers/specs/2026-11-28-eclairage-boutons-page-design.md

## Global Constraints

- Rapport : 32 octets, `03 06 touche r g b`, touche 8 (gauche) ou 9 (droite).
- Allumé = 255,255,255 ; éteint = 0,0,0.
- JSON : clé `touchLight` (booléen), absente = allumé.
- Libellé : « Éclairer les boutons de page ». Français, sans tiret cadratin.
- Cahier des charges design : zone de clic ≥ 44 px, focus visible, `prefers-reduced-motion`.

## Review Focus

- Neo rebranché : la remise à zéro éteint les boutons, il faut les rallumer (cache oublié à la connexion).
- Configuration ancienne sans `touchLight` : allumé.
- Valeur non booléenne dans config.json ou dans le message : défaut ou refus, jamais de plantage.
- Échec de l'écriture du rapport : ne ferme pas le Neo, réessai au prochain rafraîchissement.
- L'interrupteur au clavier (Espace, Entrée) et au toucher.

---

### Task 1: Rapport, réglage et message (code pur)

**Files:**
- Modify: `neoproto.h`, `model.h`, `model.c`, `uimsg.c`
- Test: `tests/test_neoproto.c`, `tests/test_model.c`, `tests/test_uimsg.c`

**Interfaces:**
- Produces: `int neo_build_touch_color(unsigned char *buf, size_t len, int touch, int r, int g, int b)` (touch 0 ou 1 → octet 8 ou 9 ; -1 si len < 32 ou touch hors 0..1 ; composantes bornées 0..255) ; `deck_config.touch_light` (int, défaut 1) ; message `{"t":"touch.light","on":bool}` → `UM_CHANGED` ; état `"touchLight": bool`.

- [ ] Tests : `neo_build_touch_color(f,32,0,255,255,255)` donne `03 06 08 FF FF FF`, le reste à 0 ; touche 1 → octet 9 ; touche 2 ou len 31 → -1. Config : défaut 1 ; aller-retour avec 0 ; `{"touchLight":"oui","pages":[{}]}` → 1. Message : `on:false` → 0 et UM_CHANGED ; sans `on` → UM_ERROR, inchangé ; état contient `touchLight:false`.
- [ ] `sh tests/run.sh` → échec attendu (fonctions et champ absents).
- [ ] Implémenter, `sh tests/run.sh` → tout passe. Commit.

### Task 2: Envoi au Neo et application dans l'app

**Files:**
- Modify: `neo.h`, `neo.c`, `DriverSD-Neo-Custom.c`
- Test: compilation MinGW (`tools/check-mingw.sh`) et CI (MSVC /W4 /WX, test_win)

**Interfaces:**
- Consumes: `neo_build_touch_color`, `g_cfg.touch_light`.
- Produces: `int neo_set_touch_light(int on)` (0 si les deux rapports passent, -1 sinon ; n'appelle pas neo_close).

- [ ] `refresh_device` envoie l'éclairage si `g_touch_sent != g_cfg.touch_light` ; `forget_sent` remet `g_touch_sent = -1`.
- [ ] `sh tools/check-mingw.sh` → aucune erreur. Commit, CI verte.

### Task 3: Interrupteur dans l'onglet Infobar

**Files:**
- Modify: `ui/index.html` (panneau Infobar, CSS, bridge simulé), `README.md`
- Test: `tests/ui_test.py`

- [ ] Test : onglet Infobar, `[role=switch]#touch-light` visible, `aria-checked="true"` par défaut, hauteur ≥ 44 px ; clic → dernier message `{"t":"touch.light","on":false}` puis `aria-checked="false"` ; Espace le rallume.
- [ ] `python3 tests/ui_test.py` → échec attendu.
- [ ] Implémenter (bouton `role="switch"`, piste et pastille, accent quand allumé, transition coupée en mouvement réduit ; bridge simulé : `touchLight` dans l'état, gestion de `touch.light`). README : une ligne dans la section Infobar.
- [ ] `python3 tests/ui_test.py` → OK. Commit, CI verte.
