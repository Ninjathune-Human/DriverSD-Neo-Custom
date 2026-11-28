# Rechercher une mise à jour Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Une ligne « Rechercher une mise à jour » dans le menu de l'icône lance la recherche et répond par une notification.

**Architecture:** updater.c distingue « à jour » (wParam 0) et « échec » (wParam 1) ; l'app garde un drapeau de recherche en cours et un drapeau « lancée à la main » qui décide de la notification.

**Tech Stack:** C, Win32 (MSVC /W4 /WX en CI).

**Spec:** docs/superpowers/specs/2026-11-28-recherche-mise-a-jour-design.md

## Global Constraints

- Textes exacts de la spec ; français, sans tiret cadratin.
- Une seule recherche à la fois (automatique ou manuelle).

## Review Focus

- Recherche manuelle pendant une recherche automatique : pas de double requête, la réponse arrive quand même.
- Pas de réseau : notification d'échec, pas de « à jour ».
- Version déjà connue (pastille déjà là) : la recherche manuelle la confirme sans casser le bouton « Mettre à jour ».
- Recherche automatique : toujours silencieuse.

---

### Task 1: Résultat distinct « à jour » / « échec »

**Files:** Modify `updater.h`, `updater.c` ; Test `tests/test_win.c`

**Interfaces:** Produces `UPD_CHECK_DONE` (0) et `UPD_CHECK_FAILED` (1), valeurs de wParam de WM_APP_UPDATE ; lParam reste `upd_info*` si plus récente, sinon 0.

- [ ] Test `test_check_async` : fenêtre HWND_MESSAGE ; `upd_check_async(h, "999.0.0")` → WM_APP_UPDATE wParam `UPD_CHECK_DONE`, lParam 0 (sauf réseau absent : wParam `UPD_CHECK_FAILED`, test ignoré) ; `upd_check_async(h, "0.0.1")` → lParam non nul.
- [ ] `sh tools/check-mingw.sh` → échec (constantes absentes).
- [ ] Implémenter ; compilation OK ; CI verte (test_win). Commit.

### Task 2: Ligne de menu et notifications

**Files:** Modify `DriverSD-Neo-Custom.c`, `README.md`

**Interfaces:** Consumes `UPD_CHECK_DONE`, `UPD_CHECK_FAILED`.

- [ ] `start_check()` (ignorée si une recherche est en cours) utilisée par le minuteur et par `IDM_CHECK` ; WM_APP_UPDATE remet les drapeaux et notifie si la recherche était manuelle.
- [ ] `sh tools/check-mingw.sh` → OK ; CI verte. README : une ligne dans « Mises à jour ». Commit.
