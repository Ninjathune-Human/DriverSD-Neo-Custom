/* DriverSD-Neo-Custom.c - appli residente de zone de notification : affiche les pages sur le
 * Stream Deck Neo, declenche les actions des touches, et relie la fenetre de reglage, OBS et les
 * plugins. Le materiel est dans neo.c, le dessin dans render.c, la fenetre dans ui.c. */
#define COBJMACROS
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <dbt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

#include "model.h"
#include "config.h"
#include "render.h"
#include "actions.h"
#include "plugins.h"
#include "neo.h"
#include "obs.h"
#include "ui.h"
#include "uimsg.h"
#include "winutil.h"
#include "b64.h"
#include "updater.h"
#include "claude.h"

#ifndef APP_VERSION
#define APP_VERSION "0.0.0"              /* 1.0.N, fixe par le workflow a la compilation */
#endif

/* ---- Constantes ---- */

#define WM_TRAY          (WM_APP + 1)   /* rappel de l'icone ; WM_APP + 2 a + 7 : neo.h, plugins.h, obs.h */
#define WM_APP_DIALOG    (WM_APP + 8)   /* boite de dialogue demandee par la page, ouverte hors de son evenement */
#define TRAY_UID         1
#define TIMER_RESCAN     1              /* 500 ms : regroupe les changements de peripheriques */
#define TIMER_CLOCK      2              /* horloge de l'Infobar, recalee sur chaque minute */
#define TIMER_OBS        3              /* 10 s : nouvelle tentative de connexion a OBS */
#define TIMER_ALERT      4              /* 1,5 s : fin de l'alerte d'une touche */
#define TIMER_UPDATE     5              /* recherche d'une mise a jour : 60 s apres le demarrage, puis chaque jour */
#define TIMER_CLAUDE     6              /* 2 min : consommation Claude, seulement Neo connecte et touche affichee */
#define DELAY_CLAUDE_MS  120000u
#define CLAUDE_STALE_MS  120000ull      /* donnees a relire apres 2 min */
#define CLAUDE_KEEP_MS   1800000ull     /* une erreur n'efface pas des donnees reussies de moins de 30 min */
#define DELAY_UPDATE_FIRST 60000u
#define DELAY_UPDATE_DAY   86400000u
#define DELAY_OLD_EXIT_MS  10000         /* attente de l'ancien exe apres une mise a jour */
#define DELAY_OLD_EXIT_EXTRA_MS 30000    /* puis attente du verrou d'instance qu'il libere */
#define DELAY_RESCAN_MS  500
#define DELAY_OBS_MS     10000
#define DELAY_ALERT_MS   1500
#define MAX_RETRIES      5              /* nouvelles recherches apres une perte, sans branchement entre-temps */
#define ICON_TRAY_DARK   2              /* Neo blanc : barre des taches sombre */
#define ICON_TRAY_LIGHT  3              /* Neo fonce : barre des taches claire */
                                        /* 4 et 5 : les memes avec le point rouge d'une mise a jour */
#define RES_ACT_FIRST    201            /* icones d'action : ouvrir, raccourci, scene, enregistrement,
                                           stream, son, dossier */
#define ACT_ICONS        7
#define TOUCH_PREV       8              /* touche tactile de gauche : page precedente
                                           (si l'essai montre l'inverse, mettre 9) */

enum { IDM_AUTOSTART = 100, IDM_QUIT, IDM_UPDATE, IDM_CHECK };

#define KEY_SETTINGS     L"Software\\DriverSD-Neo Custom"
#define KEY_RUN          L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define VALUE_RUN        L"DriverSD-Neo Custom"
#define VALUE_FIRSTRUN   L"FirstRun"

static const GUID HID_GUID = { 0x4d1e55b2, 0xf16f, 0x11cf, { 0x88, 0xcb, 0x00, 0x11, 0x11, 0x00, 0x00, 0x30 } };

/* ---- Etat global ---- */

typedef struct {
    char plugin[128];
    char action[64];
    int state;          /* etat affiche (index dans les etats de l'action) */
    plrun *run;         /* script en cours lance depuis cette touche, ou NULL */
} plslot;

static HINSTANCE   g_inst;
static HWND        g_hwnd;
static UINT        g_msg_taskbar_created;
static HDEVNOTIFY  g_devnotify;
static wchar_t     g_dir[MAX_PATH];
static deck_config g_cfg;
static int         g_page;
static obs_state   g_obs;
static int         g_obs_timer;
static int         g_removed, g_resumed, g_quitting, g_retries;
static int         g_alert[PAGE_KEYS];
static struct { unsigned short vk[4]; int count; } g_held[PAGE_KEYS];
static struct { unsigned char *jpeg; size_t len; } g_sent[PAGE_KEYS + 1];   /* ce qu'affiche le Neo ; [8] : Infobar */
static int g_touch_sent = -1;   /* eclairage des boutons de page envoye au Neo ; -1 : inconnu (remise a zero) */
static plslot      g_pl[MAX_PAGES][PAGE_KEYS];
static icon96      g_act[ACT_ICONS];
static int         g_act_ok[ACT_ICONS];                                       /* 0 a charger, 1 pret, -1 absent */
static char       *g_prev[MAX_PAGES][PAGE_KEYS];                              /* apercus pour la page de reglage */
static struct { char token[32]; wchar_t staging[MAX_PATH]; char id[128]; } g_pending;
static upd_info   *g_update;                                                  /* version plus recente publiee, ou NULL */
static int         g_updating;
static int         g_checking, g_check_manual;                                /* recherche en cours ; lancee depuis le menu */
static wchar_t     g_updated[32], g_moved[MAX_PATH];                          /* arguments apres une mise a jour */

static void push_state(void);
static void tray_update(void);

/* ---- Reglages (registre) ---- */

static void autostart_write(void)
{
    wchar_t exe[MAX_PATH], cmd[MAX_PATH + 3];
    DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);
    HKEY key;
    if (n == 0 || n >= MAX_PATH) return;
    swprintf(cmd, MAX_PATH + 3, L"\"%ls\"", exe);
    if (RegCreateKeyExW(HKEY_CURRENT_USER, KEY_RUN, 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL) != ERROR_SUCCESS)
        return;
    RegSetValueExW(key, VALUE_RUN, 0, REG_SZ, (const BYTE *)cmd, (DWORD)((wcslen(cmd) + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
}

static BOOL autostart_enabled(void)
{
    HKEY key;
    LONG r;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, KEY_RUN, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return FALSE;
    r = RegQueryValueExW(key, VALUE_RUN, NULL, NULL, NULL, NULL);
    RegCloseKey(key);
    return r == ERROR_SUCCESS;
}

static void autostart_set(BOOL on)
{
    HKEY key;
    if (on) {
        autostart_write();
        return;
    }
    if (RegOpenKeyExW(HKEY_CURRENT_USER, KEY_RUN, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return;
    RegDeleteValueW(key, VALUE_RUN);
    RegCloseKey(key);
}

/* Premier lancement (valeur FirstRun absente) : demarrage automatique active. */
static void first_run(void)
{
    HKEY key;
    DWORD one = 1;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, KEY_SETTINGS, 0, NULL, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, NULL, &key,
                        NULL) != ERROR_SUCCESS)
        return;
    if (RegQueryValueExW(key, VALUE_FIRSTRUN, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) {
        autostart_set(TRUE);
        RegSetValueExW(key, VALUE_FIRSTRUN, 0, REG_DWORD, (const BYTE *)&one, (DWORD)sizeof one);
    }
    RegCloseKey(key);
}

/* ---- Messages vers la page de reglage ---- */

static void ui_error(const char *msg)
{
    jbuf b;
    char *s;
    if (!ui_is_open()) return;
    jb_init(&b);
    jb_obj_begin(&b);
    jb_key(&b, "t"); jb_str(&b, "error");
    jb_key(&b, "message"); jb_str(&b, msg);
    jb_obj_end(&b);
    s = jb_take(&b);
    jb_free(&b);
    if (s) ui_post(s);
    free(s);
}

/* ---- Plugins : etat affiche par touche ---- */

/* Case de la touche ; remise a l'etat 0 si la touche porte maintenant une autre action. */
static plslot *pslot(int p, int k)
{
    const deck_key *key = &g_cfg.pages[p].keys[k];
    plslot *s = &g_pl[p][k];
    if (strcmp(s->plugin, key->plugin) != 0 || strcmp(s->action, key->action) != 0) {
        if (s->run) plugins_kill(s->run);
        s->run = NULL;
        memcpy(s->plugin, key->plugin, sizeof s->plugin);
        memcpy(s->action, key->action, sizeof s->action);
        s->state = 0;
    }
    return s;
}

static void kill_plugin_runs(const char *id)
{
    int p, k;
    for (p = 0; p < MAX_PAGES; p++)
        for (k = 0; k < PAGE_KEYS; k++)
            if (g_pl[p][k].run && strcmp(g_pl[p][k].plugin, id) == 0) plugins_kill(g_pl[p][k].run);
}

/* ---- Rendu ---- */

static const icon96 *act_icon(int i)
{
    if (!g_act_ok[i]) {
        HRSRC r = FindResourceW(g_inst, MAKEINTRESOURCEW(RES_ACT_FIRST + i), (LPCWSTR)RT_RCDATA);
        HGLOBAL h = r ? LoadResource(g_inst, r) : NULL;
        const unsigned char *d = h ? (const unsigned char *)LockResource(h) : NULL;
        unsigned char *px = NULL;
        int w = 0, ht = 0;
        g_act_ok[i] = -1;
        if (d && render_decode(d, SizeofResource(g_inst, r), &w, &ht, &px) == 0) {
            if (w == 96 && ht == 96) {
                memcpy(g_act[i].px, px, sizeof g_act[i].px);
                g_act_ok[i] = 1;
            }
            free(px);
        }
    }
    return g_act_ok[i] > 0 ? &g_act[i] : NULL;
}

/* Liseré : scene a l'antenne en bleu ; enregistrement, direct et son coupe en rouge. */
static int lit_flags(const deck_key *k)
{
    if (k->kind != ACT_OBS || !obs_is_lit(&g_obs, k->obs, k->obs_name)) return 0;
    return k->obs == OBS_SCENE ? RK_LIT_BLUE : RK_LIT_RED;
}

/* ---- Consommation Claude ---- */

static struct {
    int have;                           /* une reponse est arrivee */
    int err;                            /* US_E_* affiche ; US_E_NONE : donnees */
    us_data data;                       /* dernieres donnees reussies */
    ULONGLONG at, ok_at;                /* GetTickCount64 de la derniere reponse, de la derniere reussite */
    int timer;
} g_claude;

static int claude_on_page(void)
{
    int k;
    for (k = 0; k < PAGE_KEYS; k++)
        if (g_cfg.pages[g_page].keys[k].kind == ACT_CLAUDE) return 1;
    return 0;
}

/* Minuteur seulement si le Neo est connecte et qu'une touche est sur la page affichee ; donnees relues si perimees. */
static void claude_timer_update(void)
{
    int need = neo_is_open() && claude_on_page();
    if (need) {
        if (!g_claude.timer) SetTimer(g_hwnd, TIMER_CLAUDE, DELAY_CLAUDE_MS, NULL);
        g_claude.timer = 1;
        if (!g_claude.have || GetTickCount64() - g_claude.at > CLAUDE_STALE_MS) claude_fetch(g_hwnd);
    } else if (g_claude.timer) {
        KillTimer(g_hwnd, TIMER_CLAUDE);
        g_claude.timer = 0;
    }
}

static void claude_done(claude_result *r)
{
    ULONGLONG now = GetTickCount64();
    g_claude.have = 1;
    g_claude.at = now;
    if (r->err == US_E_NONE) {
        g_claude.err = US_E_NONE;
        g_claude.data = r->data;
        g_claude.ok_at = now;
    } else if (!(g_claude.ok_at && now - g_claude.ok_at < CLAUDE_KEEP_MS)) {
        g_claude.err = r->err;          /* sinon l'erreur est oubliee : les donnees recentes restent */
    }
}

static int render_claude(int w, int flags, unsigned char **jpeg, size_t *len)
{
    const char *label = w == US_WEEK ? "7 J" : "5 H", *l1, *l2;
    const us_win *win = &g_claude.data.w[w == US_WEEK ? US_WEEK : US_SESSION];
    if (!g_claude.have) return render_usage_msg(label, NULL, NULL, flags, jpeg, len);
    if (g_claude.err == US_E_NONE && win->present) {
        char reset[24] = "";
        if (win->resets_at > 0) {       /* heure de reinitialisation, en heure locale */
            ULONGLONG t = (ULONGLONG)win->resets_at * 10000000ull + 116444736000000000ull;
            FILETIME ft;
            SYSTEMTIME utc, loc;
            ft.dwLowDateTime = (DWORD)t;
            ft.dwHighDateTime = (DWORD)(t >> 32);
            if (FileTimeToSystemTime(&ft, &utc) && SystemTimeToTzSpecificLocalTime(NULL, &utc, &loc))
                us_reset_text(w, loc.wDayOfWeek, loc.wHour, loc.wMinute, reset);
        }
        return render_usage(win->pct, label, reset, flags, jpeg, len);
    }
    us_error_lines(g_claude.err == US_E_NONE ? US_E_DATA : g_claude.err, &l1, &l2);
    return render_usage_msg(label, l1, l2, flags, jpeg, len);
}

static int render_slot(int p, int k, int flags, unsigned char **jpeg, size_t *len)
{
    const deck_key *key = &g_cfg.pages[p].keys[k];
    const icon96 *icon = NULL;
    icon96 ic;
    if (key->kind == ACT_NONE) return render_key(NULL, NULL, flags, jpeg, len);
    if (key->kind == ACT_CLAUDE) return render_claude(key->claude, flags, jpeg, len);   /* ni titre ni icone */
    if (key->kind == ACT_PLUGIN) {                 /* image de l'etat du plugin */
        wchar_t dir[MAX_PATH], path[MAX_PATH];
        const pl_action *a = plugins_action(key->plugin, key->action, dir);
        if (a && a->state_count > 0) {
            int st = pslot(p, k)->state;
            wchar_t *img = u8_to_w(a->states[st >= 0 && st < a->state_count ? st : 0].image), *c;
            if (img) {
                for (c = img; *c; c++) if (*c == L'/') *c = L'\\';
                swprintf(path, MAX_PATH, L"%ls\\%ls", dir, img);
                free(img);
                if (icon_from_file(path, &ic) == 0) icon = &ic;
            }
        }
    }
    if (!icon && key->icon && icon_from_b64(key->icon, &ic) == 0) icon = &ic;
    if (!icon) {
        int i = key->kind == ACT_OPEN ? 0 : key->kind == ACT_HOTKEY ? 1 : key->kind == ACT_OBS ? 2 + (int)key->obs
              : key->kind == ACT_FOLDER ? 6 : -1;
        if (i >= 0) icon = act_icon(i);
    }
    return render_key(icon, key->title, flags | lit_flags(key), jpeg, len);
}

static int render_bar(int flags, unsigned char **jpeg, size_t *len)
{
    if (g_cfg.bar == BAR_CLOCK) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        return render_bar_clock(&t, &g_cfg.items[BAR_TIME], &g_cfg.items[BAR_DATE], flags, jpeg, len);
    }
    return render_bar_page(g_cfg.pages[g_page].name, g_page, g_cfg.page_count, &g_cfg.items[BAR_NAME],
                           &g_cfg.items[BAR_DOTS], flags, jpeg, len);
}

/* Envoie l'image si le Neo affiche autre chose ; garde l'image envoyee (prend jpeg). */
static void send_slot(int slot, unsigned char *jpeg, size_t len)
{
    if (g_sent[slot].jpeg && g_sent[slot].len == len && memcmp(g_sent[slot].jpeg, jpeg, len) == 0) {
        free(jpeg);
        return;
    }
    if ((slot < PAGE_KEYS ? neo_set_key(slot, jpeg, len) : neo_set_bar(jpeg, len)) == 0) {
        free(g_sent[slot].jpeg);
        g_sent[slot].jpeg = jpeg;
        g_sent[slot].len = len;
    } else {
        free(jpeg);
    }
}

static void forget_sent(void)
{
    int i;
    for (i = 0; i <= PAGE_KEYS; i++) {
        free(g_sent[i].jpeg);
        g_sent[i].jpeg = NULL;
        g_sent[i].len = 0;
    }
    g_touch_sent = -1;
}

static void refresh_bar(void)
{
    unsigned char *j;
    size_t n;
    if (neo_is_open() && render_bar(0, &j, &n) == 0) send_slot(PAGE_KEYS, j, n);
}

static void refresh_device(void)
{
    int k;
    unsigned char *j;
    size_t n;
    for (k = 0; k < PAGE_KEYS && neo_is_open(); k++)
        if (render_slot(g_page, k, g_alert[k] ? RK_ALERT : 0, &j, &n) == 0) send_slot(k, j, n);
    refresh_bar();
    if (neo_is_open() && g_touch_sent != g_cfg.touch_light && neo_set_touch_light(g_cfg.touch_light) == 0)
        g_touch_sent = g_cfg.touch_light;
}

/* ---- Minuteurs ---- */

static void clock_arm(void)
{
    SYSTEMTIME t;
    if (g_cfg.bar != BAR_CLOCK || !neo_is_open()) {
        KillTimer(g_hwnd, TIMER_CLOCK);
        return;
    }
    GetLocalTime(&t);
    SetTimer(g_hwnd, TIMER_CLOCK, 60000u - (t.wSecond * 1000u + t.wMilliseconds), NULL);
}

/* Reconnexion a OBS toutes les 10 s, seulement si une touche OBS est affichee et qu'OBS n'est pas joint. */
static void obs_timer_update(void)
{
    int k, need = 0;
    if (neo_is_open() && !obs_connected())
        for (k = 0; k < PAGE_KEYS; k++)
            if (g_cfg.pages[g_page].keys[k].kind == ACT_OBS) need = 1;
    if (need && !g_obs_timer) {
        obs_connect_async();
        SetTimer(g_hwnd, TIMER_OBS, DELAY_OBS_MS, NULL);
        g_obs_timer = 1;
    } else if (!need && g_obs_timer) {
        KillTimer(g_hwnd, TIMER_OBS);
        g_obs_timer = 0;
    }
}

static void alert(int k)
{
    g_alert[k] = 1;
    refresh_device();
    SetTimer(g_hwnd, TIMER_ALERT, DELAY_ALERT_MS, NULL);
}

/* ---- Pages ---- */

static void show_page(void)
{
    memset(g_alert, 0, sizeof g_alert);
    KillTimer(g_hwnd, TIMER_ALERT);
    refresh_device();
    obs_timer_update();
    claude_timer_update();
}

static void watch_mutes(void)
{
    int p, k;
    for (p = 0; p < g_cfg.page_count; p++)
        for (k = 0; k < PAGE_KEYS; k++)
            if (g_cfg.pages[p].keys[k].kind == ACT_OBS && g_cfg.pages[p].keys[k].obs == OBS_MUTE)
                obs_watch_input(g_cfg.pages[p].keys[k].obs_name);
}

static void obs_apply_config(void)
{
    char *pwd = NULL;
    if (g_cfg.obs_secret) secret_unprotect(g_cfg.obs_secret, &pwd);
    obs_configure(g_cfg.obs_host, g_cfg.obs_port, pwd ? pwd : "");
    if (pwd) {
        SecureZeroMemory(pwd, strlen(pwd));
        free(pwd);
    }
}

/* La configuration a change : enregistrement (sauf apres un import, deja enregistre), Neo, fenetre. */
static void changed(int save)
{
    if (save && cfgfile_save(g_dir, &g_cfg) != 0)
        ui_error("Enregistrement impossible : la modification sera perdue au prochain d\xC3\xA9marrage.");
    watch_mutes();
    clock_arm();
    refresh_device();
    obs_timer_update();
    claude_timer_update();
    push_state();
}

/* ---- Etat pousse vers la page de reglage ---- */

static char *jpeg_b64(unsigned char *jpeg, size_t len)
{
    size_t cap = (len + 2) / 3 * 4 + 1;
    char *s = (char *)malloc(cap);
    if (s && !b64_encode(jpeg, len, s, cap)) {
        free(s);
        s = NULL;
    }
    free(jpeg);
    return s;
}

static const char *prev_img(int p, int k, void *ctx)
{
    (void)ctx;
    return g_prev[p][k];
}

static void push_state(void)
{
    um_extra x;
    char *bar = NULL, *pl, *s;
    unsigned char *j;
    size_t n;
    int p, k;
    if (!ui_is_open()) return;
    for (p = 0; p < g_cfg.page_count; p++)
        for (k = 0; k < PAGE_KEYS; k++)
            if (g_cfg.pages[p].keys[k].kind != ACT_NONE && render_slot(p, k, RK_NOFLIP, &j, &n) == 0)
                g_prev[p][k] = jpeg_b64(j, n);
    if (render_bar(RK_NOFLIP, &j, &n) == 0) bar = jpeg_b64(j, n);
    pl = plugins_summary_json();
    memset(&x, 0, sizeof x);
    x.connected = neo_is_open();
    x.obs_connected = obs_connected();
    x.plugins_json = pl;
    x.img = prev_img;
    x.bar_img = bar;
    x.version = APP_VERSION;
    x.update = g_update ? g_update->version : NULL;
    x.updating = g_updating;
    s = um_state_json(&g_cfg, g_page, &x);
    if (s) ui_post(s);
    free(s);
    free(pl);
    free(bar);
    for (p = 0; p < MAX_PAGES; p++)
        for (k = 0; k < PAGE_KEYS; k++) {
            free(g_prev[p][k]);
            g_prev[p][k] = NULL;
        }
}

/* ---- Touches du Neo ---- */

static void release_held(void)
{
    int k;
    for (k = 0; k < PAGE_KEYS; k++)
        if (g_held[k].count) {
            act_hotkey(g_held[k].vk, g_held[k].count, 0);
            g_held[k].count = 0;
        }
}

static void press_plugin(int k)
{
    const deck_key *key = &g_cfg.pages[g_page].keys[k];
    plslot *s = pslot(g_page, k);
    wchar_t dir[MAX_PATH];
    const pl_action *a;
    if (s->run) {                       /* nouvel appui pendant le script : arret, etat 0 */
        plugins_kill(s->run);
        s->run = NULL;
        s->state = 0;
        refresh_device();
        push_state();
        return;
    }
    a = plugins_action(key->plugin, key->action, dir);
    if (!a || plugins_run(key->plugin, key->action, g_hwnd, g_page, k, &s->run) != 0) {
        s->run = NULL;
        alert(k);
        return;
    }
    if (a->next_state && a->state_count > 0) {
        s->state = (s->state + 1) % a->state_count;
        refresh_device();
        push_state();
    }
}

static void on_input(int i, int down)
{
    const deck_key *key;
    if (i >= PAGE_KEYS) {               /* touches tactiles : page precedente ou suivante */
        if (down && g_cfg.page_count > 1) {
            g_page = cfg_step_page(&g_cfg, g_page, i == TOUCH_PREV ? -1 : 1);
            show_page();
            push_state();
        }
        return;
    }
    if (!down) {
        if (g_held[i].count) {
            act_hotkey(g_held[i].vk, g_held[i].count, 0);
            g_held[i].count = 0;
        }
        return;
    }
    key = &g_cfg.pages[g_page].keys[i];
    switch (key->kind) {
    case ACT_OPEN:
        if (act_open(key->target) != 0) alert(i);
        break;
    case ACT_HOTKEY:
        if (key->vk_count > 0 && !g_held[i].count) {
            memcpy(g_held[i].vk, key->vk, sizeof g_held[i].vk);
            g_held[i].count = key->vk_count;
            act_hotkey(key->vk, key->vk_count, 1);
        }
        break;
    case ACT_OBS:
        obs_press(key->obs, key->obs_name, g_page, i);
        break;
    case ACT_FOLDER:
        if (key->folder >= 0 && key->folder < g_cfg.page_count) {
            g_page = key->folder;
            show_page();
            push_state();
        }
        break;
    case ACT_PLUGIN:
        press_plugin(i);
        break;
    case ACT_CLAUDE:                    /* un appui force la mise a jour */
        claude_fetch(g_hwnd);
        break;
    default:
        break;
    }
}

static void neo_found(void)
{
    forget_sent();
    show_page();
    clock_arm();
    tray_update();
    push_state();
}

static void neo_lost(void)
{
    release_held();
    forget_sent();
    obs_timer_update();
    claude_timer_update();
    clock_arm();
    tray_update();
    push_state();
}

/* Ferme le Neo et retire les messages de la session fermee : ils ne doivent pas atteindre la suivante. */
static void neo_shut(void)
{
    MSG m;
    neo_close();
    while (PeekMessageW(&m, g_hwnd, WM_APP_NEO_INPUT, WM_APP_NEO_STATE, PM_REMOVE)) {}
}

static int is_neo_path(const wchar_t *name)
{
    wchar_t low[512];
    size_t i;
    for (i = 0; name[i] && i < 511; i++) low[i] = (wchar_t)towlower(name[i]);
    low[i] = 0;
    return wcsstr(low, L"vid_0fd9&pid_009a") != NULL;
}

/* ---- Fenetre de reglage ---- */

static const COMDLG_FILTERSPEC F_OPEN[] = {
    { L"Applications et raccourcis", L"*.exe;*.lnk;*.url" }, { L"Tous les fichiers", L"*.*" } };
static const COMDLG_FILTERSPEC F_ICON[] = {
    { L"Images", L"*.png;*.jpg;*.jpeg;*.ico;*.bmp;*.gif" } };
static const COMDLG_FILTERSPEC F_JSON[] = { { L"Configuration", L"*.json" } };

/* Chemin choisi (alloue), ou NULL. */
static wchar_t *file_dialog(int save, const COMDLG_FILTERSPEC *f, UINT nf, const wchar_t *name)
{
    IFileDialog *d = NULL;
    IShellItem *it = NULL;
    PWSTR p = NULL;
    FILEOPENDIALOGOPTIONS o = 0;
    wchar_t *out = NULL;
    if (FAILED(CoCreateInstance(save ? &CLSID_FileSaveDialog : &CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER,
                                save ? &IID_IFileSaveDialog : &IID_IFileOpenDialog, (void **)&d)))
        return NULL;
    IFileDialog_GetOptions(d, &o);
    IFileDialog_SetOptions(d, o | FOS_FORCEFILESYSTEM | FOS_NODEREFERENCELINKS);
    IFileDialog_SetFileTypes(d, nf, f);
    if (name) {
        IFileDialog_SetFileName(d, name);
        IFileDialog_SetDefaultExtension(d, L"json");
    }
    if (SUCCEEDED(IFileDialog_Show(d, ui_window())) && SUCCEEDED(IFileDialog_GetResult(d, &it))) {
        if (SUCCEEDED(IShellItem_GetDisplayName(it, SIGDN_FILESYSPATH, &p))) {
            out = _wcsdup(p);
            CoTaskMemFree(p);
        }
        IShellItem_Release(it);
    }
    IFileDialog_Release(d);
    return out;
}

/* Ouvrir une application : cible, titre et icone proposes. */
static void set_open(int p, int k, const wchar_t *path)
{
    deck_key *key = &g_cfg.pages[p].keys[k];
    char *u = w_to_u8(path), title[64] = "", *icon = NULL;
    if (!u || strlen(u) >= sizeof key->target) {
        free(u);
        ui_error("Chemin trop long.");
        return;
    }
    act_propose(path, title, &icon);
    cfg_clear_key(key);
    key->kind = ACT_OPEN;
    memcpy(key->target, u, strlen(u) + 1);
    utf8_copy(key->title, sizeof key->title, title);
    key->icon = icon;
    free(u);
    changed(1);
}

static void set_icon(int p, int k, const wchar_t *path)
{
    deck_key *key = &g_cfg.pages[p].keys[k];
    icon96 ic;
    char *b = NULL;
    const wchar_t *ext = wcsrchr(path, L'.');
    if (key->kind == ACT_NONE) {
        ui_error("Choisis d'abord une action pour cette touche.");
        return;
    }
    if (ext && _wcsicmp(ext, L".svg") == 0) {
        ui_error("Les images SVG ne sont pas prises en charge : utilise un PNG, JPG ou ICO.");
        return;
    }
    if (icon_from_file(path, &ic) != 0 || icon_to_b64(&ic, &b) != 0) {
        ui_error("Image illisible : utilise un fichier PNG, JPG ou ICO.");
        return;
    }
    free(key->icon);
    key->icon = b;
    changed(1);
}

static void discard_pending(void)
{
    wchar_t stg[MAX_PATH + 2];
    SHFILEOPSTRUCTW op;
    if (!g_pending.token[0]) return;
    memset(stg, 0, sizeof stg);
    swprintf(stg, MAX_PATH, L"%ls\\staging", g_dir);   /* double NUL final : tampon mis a zero */
    memset(&op, 0, sizeof op);
    op.wFunc = FO_DELETE;
    op.pFrom = stg;
    op.fFlags = FOF_NO_UI;
    SHFileOperationW(&op);
    memset(&g_pending, 0, sizeof g_pending);
}

/* Plugin depose : verification, puis confirmation dans la page avec la commande qui sera lancee. */
static void stage_plugin(const wchar_t *zip)
{
    pl_manifest m;
    wchar_t staging[MAX_PATH], fin[MAX_PATH], *wid;
    char err[256], *all = NULL, *s;
    size_t len = 0;
    jbuf b;
    int i;
    discard_pending();
    if (plugins_stage_zip(g_dir, zip, &m, staging, err, sizeof err) != 0) {
        ui_error(err[0] ? err : "Plug-in illisible.");
        return;
    }
    snprintf(g_pending.token, sizeof g_pending.token, "%llu", (unsigned long long)GetTickCount64());
    wcscpy(g_pending.staging, staging);
    utf8_copy(g_pending.id, sizeof g_pending.id, m.id);
    wid = u8_to_w(m.id);
    swprintf(fin, MAX_PATH, L"%ls\\plugins\\%ls", g_dir, wid ? wid : L"");
    free(wid);
    for (i = 0; i < m.action_count; i++) {
        char *c = plugins_command_line(&m.actions[i], fin), *t;
        size_t n = c ? strlen(c) : 0;
        if (c && (t = (char *)realloc(all, len + n + 2)) != NULL) {
            all = t;
            if (len) all[len++] = '\n';
            memcpy(all + len, c, n + 1);
            len += n;
        }
        free(c);
    }
    jb_init(&b);
    jb_obj_begin(&b);
    jb_key(&b, "t"); jb_str(&b, "plugin.confirm");
    jb_key(&b, "token"); jb_str(&b, g_pending.token);
    jb_key(&b, "name"); jb_str(&b, m.name);
    jb_key(&b, "author"); jb_str(&b, m.author);
    jb_key(&b, "version"); jb_str(&b, m.version);
    jb_key(&b, "command"); jb_str(&b, all ? all : "");
    jb_obj_end(&b);
    s = jb_take(&b);
    jb_free(&b);
    if (s) ui_post(s);
    free(s);
    free(all);
    pl_free(&m);
}

/* Boites de dialogue natives : ouvertes depuis la boucle de messages, hors de l'evenement WebView2. */
static void on_dialog(um_effect e, int p, int k)
{
    wchar_t *path = NULL;
    if (e == UM_BROWSE_OPEN || e == UM_BROWSE_ICON) {
        if (p < 0 || p >= g_cfg.page_count || k < 0 || k >= PAGE_KEYS) return;
        path = e == UM_BROWSE_OPEN ? file_dialog(0, F_OPEN, 2, NULL) : file_dialog(0, F_ICON, 1, NULL);
        if (path && e == UM_BROWSE_OPEN) set_open(p, k, path);
        else if (path) set_icon(p, k, path);
    } else if (e == UM_EXPORT) {
        path = file_dialog(1, F_JSON, 1, L"DriverSD-Neo Custom.json");
        if (path && cfgfile_export(&g_cfg, path) != 0) ui_error("Export impossible.");
    } else if (e == UM_IMPORT) {
        path = file_dialog(0, F_JSON, 1, NULL);
        if (path && cfgfile_import(g_dir, &g_cfg, path) != 0) {
            ui_error("Fichier illisible : ce n'est pas une configuration DriverSD-Neo Custom.");
        } else if (path) {
            g_page = 0;
            obs_apply_config();
            changed(0);
        }
    }
    free(path);
}

/* ---- Mise a jour ---- */

static void notify(const wchar_t *text)
{
    NOTIFYICONDATAW nid;
    memset(&nid, 0, sizeof nid);
    nid.cbSize = (DWORD)sizeof nid;
    nid.hWnd = g_hwnd;
    nid.uID = TRAY_UID;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_INFO;
    swprintf(nid.szInfoTitle, ARRAYSIZE(nid.szInfoTitle), L"DriverSD-Neo Custom");
    swprintf(nid.szInfo, ARRAYSIZE(nid.szInfo), L"%ls", text);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

/* Une seule recherche a la fois ; celle du menu repond par une notification. */
static void start_check(void)
{
    if (g_checking) return;
    g_checking = 1;
    if (upd_check_async(g_hwnd, APP_VERSION) == 0) return;
    g_checking = 0;                     /* rien n'est lance : ne pas rester bloque « en cours » */
    if (g_check_manual) {
        g_check_manual = 0;
        notify(L"Recherche impossible : vérifie la connexion à Internet.");
    }
}

static void start_update(void)
{
    if (!g_update || g_updating) return;   /* une seule installation a la fois */
    g_updating = 1;
    upd_install_async(g_hwnd, g_update);
    push_state();
}

/* Le nouvel exe est en place : on le lance, il attendra notre fin, puis on se ferme. */
static void update_ready(wchar_t *path)
{
    wchar_t cur[MAX_PATH], cmd[3 * MAX_PATH + 96], dir[MAX_PATH], *slash;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    int moved = 0;
    DWORD n = GetModuleFileNameW(NULL, cur, MAX_PATH);
    if (n && n < MAX_PATH) {
        wchar_t *a = wcsrchr(cur, L'\\'), *b = wcsrchr(path, L'\\');
        moved = a && b && (a - cur != b - path || _wcsnicmp(cur, path, (size_t)(a - cur)) != 0);
    }
    wcsncpy(dir, path, MAX_PATH - 1);
    dir[MAX_PATH - 1] = 0;
    slash = wcsrchr(dir, L'\\');
    if (slash) *slash = 0;
    if (moved && (slash = wcsrchr(cur, L'\\')) != NULL) *slash = 0;
    swprintf(cmd, ARRAYSIZE(cmd), L"\"%ls\" --after %lu --updated %hs%ls%ls%ls%ls", path, GetCurrentProcessId(),
             g_update ? g_update->version : "", ui_is_open() ? L" --ui" : L"", moved ? L" --moved \"" : L"",
             moved ? cur : L"", moved ? L"\"" : L"");
    memset(&si, 0, sizeof si);
    si.cb = (DWORD)sizeof si;
    if (CreateProcessW(path, cmd, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        DestroyWindow(g_hwnd);
    } else {
        g_updating = 0;
        if (ui_is_open()) ui_error("Mise \xC3\xA0 jour install\xC3\xA9" "e, mais le red\xC3\xA9marrage a \xC3\xA9" "chou\xC3\xA9 : quitte puis relance l'appli.");
        else notify(L"Mise à jour installée, mais le redémarrage a échoué : quitte puis relance l'appli.");
        push_state();
    }
    free(path);
}

static void on_ui_msg(const char *json, wchar_t **files, int nfiles)
{
    um_result r;
    um_apply(&g_cfg, &g_page, json, strlen(json), &r);
    switch (r.effect) {
    case UM_CHANGED:
        changed(1);
        break;
    case UM_HELLO:
        push_state();
        break;
    case UM_SELECT:
        show_page();
        push_state();
        break;
    case UM_BROWSE_OPEN:
    case UM_BROWSE_ICON:
    case UM_EXPORT:
    case UM_IMPORT:
        PostMessageW(g_hwnd, WM_APP_DIALOG, (WPARAM)r.effect, MAKELPARAM((WORD)(short)r.page, (WORD)(short)r.key));
        break;
    case UM_OPEN_TARGET: {             /* adresse ou chemin saisi : titre et icone proposes */
        wchar_t *w = u8_to_w(r.text);
        if (w) set_open(r.page, r.key, w);
        free(w);
        break;
    }
    case UM_FILE_OPEN:
    case UM_FILE_ICON:
        if (nfiles < 1) ui_error("Aucun fichier re\xC3\xA7u.");
        else if (r.effect == UM_FILE_OPEN) set_open(r.page, r.key, files[0]);
        else set_icon(r.page, r.key, files[0]);
        break;
    case UM_OBS_CONN:
        utf8_copy(g_cfg.obs_host, sizeof g_cfg.obs_host, r.text);
        g_cfg.obs_port = r.num;
        if (r.has_text2) {              /* sinon on garde le mot de passe enregistre */
            char *sec = NULL;
            free(g_cfg.obs_secret);
            g_cfg.obs_secret = NULL;
            if (r.text2[0] && secret_protect(r.text2, &sec) == 0) g_cfg.obs_secret = sec;
            else if (r.text2[0]) ui_error("Mot de passe non enregistr\xC3\xA9 : chiffrement impossible.");
            SecureZeroMemory(r.text2, sizeof r.text2);
        }
        obs_apply_config();
        changed(1);
        break;
    case UM_OBS_LISTS:
        obs_request_lists();
        break;
    case UM_PLUGIN_ZIP:
        if (nfiles < 1) ui_error("Aucun fichier re\xC3\xA7u.");
        else stage_plugin(files[0]);
        break;
    case UM_PLUGIN_CONFIRM:
        if (!g_pending.token[0] || strcmp(r.text, g_pending.token) != 0) break;
        if (!r.num) {
            discard_pending();
            break;
        }
        kill_plugin_runs(g_pending.id);
        if (plugins_commit(g_dir, g_pending.staging, g_pending.id) != 0)
            ui_error("Installation impossible : le plug-in est peut-\xC3\xAAtre en cours d'utilisation. R\xC3\xA9" "essaie.");
        memset(&g_pending, 0, sizeof g_pending);
        changed(0);
        break;
    case UM_PLUGIN_UNINSTALL:
        kill_plugin_runs(r.text);
        if (plugins_uninstall(g_dir, r.text) != 0)
            ui_error("D\xC3\xA9sinstallation incompl\xC3\xA8te : r\xC3\xA9" "essaie dans quelques secondes.");
        cfg_clear_plugin(&g_cfg, r.text);
        changed(1);
        break;
    case UM_UPDATE:
        start_update();
        break;
    case UM_ERROR:
        ui_error(r.text);
        break;
    default:
        break;
    }
}

/* ---- Icone de notification ---- */

static int tray_icon_id(void)
{
    DWORD light = 0, size = (DWORD)sizeof light;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"SystemUsesLightTheme", RRF_RT_REG_DWORD, NULL, &light, &size) != ERROR_SUCCESS)
        light = 0;
    return (light ? ICON_TRAY_LIGHT : ICON_TRAY_DARK) + (g_update ? 2 : 0);
}

static const wchar_t *state_name(void)
{
    return neo_is_open() ? L"Neo connecté" : L"Neo absent";
}

static void tray_fill(NOTIFYICONDATAW *nid)
{
    memset(nid, 0, sizeof *nid);
    nid->cbSize = (DWORD)sizeof *nid;
    nid->hWnd = g_hwnd;
    nid->uID = TRAY_UID;
    nid->uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid->uCallbackMessage = WM_TRAY;
    nid->hIcon = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(tray_icon_id()), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    swprintf(nid->szTip, ARRAYSIZE(nid->szTip), L"DriverSD-Neo Custom · %ls%ls%hs", state_name(),
             g_update ? L" · mise à jour v" : L"", g_update ? g_update->version : "");
}

static void tray_add(void)
{
    NOTIFYICONDATAW nid;
    tray_fill(&nid);
    Shell_NotifyIconW(NIM_ADD, &nid);
    if (nid.hIcon) DestroyIcon(nid.hIcon);
}

static void tray_update(void)
{
    NOTIFYICONDATAW nid;
    tray_fill(&nid);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
    if (nid.hIcon) DestroyIcon(nid.hIcon);
}

static void tray_remove(void)
{
    NOTIFYICONDATAW nid;
    memset(&nid, 0, sizeof nid);
    nid.cbSize = (DWORD)sizeof nid;
    nid.hWnd = g_hwnd;
    nid.uID = TRAY_UID;
    Shell_NotifyIconW(NIM_DELETE, &nid);
}

static void menu_show(HWND hwnd)
{
    HMENU menu = CreatePopupMenu();
    POINT pt;
    UINT cmd;
    if (!menu) return;
    if (g_update) {
        wchar_t up[64];
        if (g_updating) swprintf(up, 64, L"Mise à jour vers v%hs en cours…", g_update->version);
        else swprintf(up, 64, L"Mettre à jour vers v%hs", g_update->version);
        AppendMenuW(menu, MF_STRING | (g_updating ? MF_GRAYED : 0), IDM_UPDATE, up);
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    }
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, state_name());
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING | (g_checking ? MF_GRAYED : 0), IDM_CHECK,
                g_checking ? L"Recherche d'une mise à jour…" : L"Rechercher une mise à jour");
    AppendMenuW(menu, MF_STRING | (autostart_enabled() ? MF_CHECKED : MF_UNCHECKED), IDM_AUTOSTART,
                L"Lancer au démarrage de Windows");
    AppendMenuW(menu, MF_STRING, IDM_QUIT, L"Quitter");
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    cmd = (UINT)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (cmd == IDM_AUTOSTART) autostart_set(!autostart_enabled());
    else if (cmd == IDM_QUIT) DestroyWindow(hwnd);
    else if (cmd == IDM_UPDATE) start_update();
    else if (cmd == IDM_CHECK) { g_check_manual = 1; start_check(); }
}

/* ---- Fenetre cachee ---- */

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == g_msg_taskbar_created && g_msg_taskbar_created != 0) {
        tray_add();                     /* l'Explorateur a redemarre : on remet l'icone */
        return 0;
    }
    switch (msg) {
    case WM_TRAY:
        if (lp == WM_LBUTTONUP) ui_open(g_inst, on_ui_msg);
        else if (lp == WM_RBUTTONUP) menu_show(hwnd);
        return 0;
    case WM_SETTINGCHANGE:
        if (lp && lstrcmpW((LPCWSTR)lp, L"ImmersiveColorSet") == 0) tray_update();
        return 0;
    case WM_APP_NEO_STATE:
        if ((unsigned)lp != neo_session()) return 0;   /* message d'une session deja fermee */
        if (wp == 1) {
            if (neo_is_open()) neo_found();
        } else {                        /* Neo perdu (lecture ou ecriture en echec) : nouvelle recherche bornee */
            if (neo_is_open()) neo_shut();
            neo_lost();
            if (g_retries < MAX_RETRIES) {
                g_retries++;
                SetTimer(hwnd, TIMER_RESCAN, DELAY_RESCAN_MS, NULL);
            }
        }
        return 0;
    case WM_APP_NEO_INPUT:
        if (wp <= PAGE_KEYS + 1) on_input((int)wp, lp != 0);
        return 0;
    case WM_APP_PLUGIN_DONE: {
        plresult *res = (plresult *)lp;
        if (!res) return 0;
        if (g_quitting) {               /* le script a deja ete libere a la fermeture */
            free(res);
            return 0;
        }
        if (res->page >= 0 && res->page < MAX_PAGES && res->key >= 0 && res->key < PAGE_KEYS) {
            plslot *s = &g_pl[res->page][res->key];
            if (s->run == res->run) {
                s->run = NULL;
                if (res->error == 1 || res->error == 2) {
                    s->state = 0;
                    if (res->page == g_page) alert(res->key);
                } else if (res->error == 3) {
                    s->state = 0;
                } else if (res->state >= 0) {
                    s->state = res->state;
                }
            }
        }
        plugins_free_run(res->run);
        free(res);
        refresh_device();
        push_state();
        return 0;
    }
    case WM_APP_OBS_CHANGED:
        obs_copy_state(&g_obs);
        refresh_device();
        obs_timer_update();
        push_state();
        return 0;
    case WM_APP_OBS_LISTS:
        if (lp) {
            ui_post((const char *)lp);
            free((void *)lp);
        }
        return 0;
    case WM_APP_OBS_ERROR:
        if ((int)wp / PAGE_KEYS == g_page) alert((int)wp % PAGE_KEYS);
        return 0;
    case WM_APP_CLAUDE_DONE:
        if (lp) {
            claude_done((claude_result *)lp);
            free((void *)lp);
            if (neo_is_open()) refresh_device();
            push_state();
        }
        return 0;
    case WM_APP_UPDATE: {
        int manual = g_check_manual;
        wchar_t text[128];
        g_checking = g_check_manual = 0;
        if (lp) {                       /* sinon (a jour, ou pas de reseau) : rien ne change */
            free(g_update);
            g_update = (upd_info *)lp;
            tray_update();
            push_state();
        }
        if (manual) {                   /* recherche lancee depuis le menu : reponse visible */
            if (lp) swprintf(text, 128, L"Version v%hs disponible : clic droit sur l'icône pour l'installer.", g_update->version);
            else if (wp == UPD_CHECK_FAILED) swprintf(text, 128, L"Recherche impossible : vérifie la connexion à Internet.");
            else swprintf(text, 128, L"DriverSD-Neo Custom est à jour (v%hs).", APP_VERSION);
            notify(text);
        }
        return 0;
    }
    case WM_APP_UPDATE_DONE:
        if (wp == 0) {
            update_ready((wchar_t *)lp);
        } else {
            char *m = (char *)lp;
            g_updating = 0;
            if (ui_is_open()) ui_error(m);
            else {
                wchar_t *w = u8_to_w(m);
                if (w) notify(w);
                free(w);
            }
            free(m);
            push_state();
        }
        return 0;
    case WM_APP_DIALOG:
        on_dialog((um_effect)wp, (short)LOWORD(lp), (short)HIWORD(lp));
        return 0;
    case WM_TIMER:
        if (wp == TIMER_RESCAN) {
            KillTimer(hwnd, TIMER_RESCAN);
            if (g_removed && neo_is_open()) {
                neo_shut();
                neo_lost();
            }
            if (g_resumed && neo_is_open()) {
                forget_sent();      /* le Neo a pu s'eteindre pendant la veille : tout renvoyer */
                refresh_device();
            }
            g_removed = g_resumed = 0;
            if (!neo_is_open()) neo_rescan();
        } else if (wp == TIMER_CLOCK) {
            refresh_bar();
            clock_arm();
            push_state();
        } else if (wp == TIMER_OBS) {
            obs_connect_async();
        } else if (wp == TIMER_CLAUDE) {
            claude_fetch(hwnd);
        } else if (wp == TIMER_UPDATE) {
            start_check();
            SetTimer(hwnd, TIMER_UPDATE, DELAY_UPDATE_DAY, NULL);
        } else if (wp == TIMER_ALERT) {
            KillTimer(hwnd, TIMER_ALERT);
            memset(g_alert, 0, sizeof g_alert);
            refresh_device();
        }
        return 0;
    case WM_DEVICECHANGE:
        if ((wp == DBT_DEVICEARRIVAL || wp == DBT_DEVICEREMOVECOMPLETE) && lp) {
            const DEV_BROADCAST_DEVICEINTERFACE_W *di = (const DEV_BROADCAST_DEVICEINTERFACE_W *)lp;
            if (di->dbcc_devicetype == DBT_DEVTYP_DEVICEINTERFACE && is_neo_path(di->dbcc_name)) {
                if (wp == DBT_DEVICEREMOVECOMPLETE) g_removed = 1;
                g_retries = 0;
                SetTimer(hwnd, TIMER_RESCAN, DELAY_RESCAN_MS, NULL);
            }
        }
        return TRUE;
    case WM_POWERBROADCAST:
        if (wp == PBT_APMRESUMEAUTOMATIC) {
            g_resumed = 1;
            g_retries = 0;
            SetTimer(hwnd, TIMER_RESCAN, DELAY_RESCAN_MS, NULL);
        }
        return TRUE;
    case WM_DESTROY: {
        int p, k;
        g_quitting = 1;
        ui_close();
        KillTimer(hwnd, TIMER_RESCAN);
        KillTimer(hwnd, TIMER_CLOCK);
        KillTimer(hwnd, TIMER_OBS);
        KillTimer(hwnd, TIMER_ALERT);
        KillTimer(hwnd, TIMER_UPDATE);
        KillTimer(hwnd, TIMER_CLAUDE);
        if (g_devnotify) UnregisterDeviceNotification(g_devnotify);
        g_devnotify = NULL;
        release_held();
        for (p = 0; p < MAX_PAGES; p++)
            for (k = 0; k < PAGE_KEYS; k++)
                if (g_pl[p][k].run) {
                    plugins_kill(g_pl[p][k].run);
                    plugins_free_run(g_pl[p][k].run);   /* attend l'arret du script */
                    g_pl[p][k].run = NULL;
                }
        obs_shutdown();
        claude_shutdown();
        neo_close();
        discard_pending();
        tray_remove();
        PostQuitMessage(0);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show)
{
    WNDCLASSEXW wc;
    HANDLE mutex;
    MSG msg;
    int argc = 0, i, open_ui = 0;
    DWORD after = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    (void)prev; (void)cmdline; (void)show;

    /* Apres une mise a jour : --after <pid> --updated <version> [--ui] [--moved "<ancien dossier>"] */
    for (i = 1; argv && i < argc; i++) {
        if (wcscmp(argv[i], L"--after") == 0 && i + 1 < argc) after = wcstoul(argv[++i], NULL, 10);
        else if (wcscmp(argv[i], L"--updated") == 0 && i + 1 < argc) wcsncpy(g_updated, argv[++i], ARRAYSIZE(g_updated) - 1);
        else if (wcscmp(argv[i], L"--moved") == 0 && i + 1 < argc) wcsncpy(g_moved, argv[++i], ARRAYSIZE(g_moved) - 1);
        else if (wcscmp(argv[i], L"--ui") == 0) open_ui = 1;
    }
    if (argv) LocalFree(argv);
    if (after) {                        /* l'ancien exe libere le Neo et le verrou d'instance */
        HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, after);
        if (h) {
            WaitForSingleObject(h, DELAY_OLD_EXIT_MS);
            CloseHandle(h);
        }
    }

    {   /* Une seule instance. Apres une mise a jour, l'ancien exe peut mettre plus de 10 s a se fermer
           (OBS, script de plugin) : on l'attend encore, sans abandonner en silence. */
        DWORD t0 = GetTickCount();
        int exists;
        for (;;) {
            mutex = CreateMutexW(NULL, FALSE, L"DriverSD-Neo-Custom.Instance");
            exists = mutex && GetLastError() == ERROR_ALREADY_EXISTS;
            if (!exists || !after || GetTickCount() - t0 >= DELAY_OLD_EXIT_EXTRA_MS) break;
            CloseHandle(mutex);
            Sleep(250);
        }
        if (exists) return 0;
    }

    g_inst = inst;
    render_init();                      /* COM (STA) et WIC : rendu, dialogues, WebView2 */
    first_run();
    upd_claim_run(KEY_RUN, VALUE_RUN);   /* la copie qui tourne demarre avec Windows, pas une ancienne */
    if (autostart_enabled()) autostart_write();   /* exe deplace depuis l'activation, ou mis a jour ailleurs */
    {   /* ancien exe laisse par une mise a jour en place */
        wchar_t old[MAX_PATH + 8];
        DWORD n = GetModuleFileNameW(NULL, old, MAX_PATH);
        if (n && n < MAX_PATH) {
            wcscat(old, L".old");
            DeleteFileW(old);
        }
    }

    cfg_default(&g_cfg);
    if (cfgfile_dir(g_dir, MAX_PATH) == 0) {
        cfgfile_load(g_dir, &g_cfg);
        plugins_load_all(g_dir);
    }

    g_msg_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    memset(&wc, 0, sizeof wc);
    wc.cbSize = (UINT)sizeof wc;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.lpszClassName = L"DriverSDNeoCustomWnd";
    if (!RegisterClassExW(&wc)) return 1;
    /* Fenetre ordinaire, jamais affichee (HWND_MESSAGE ne recoit pas TaskbarCreated). */
    g_hwnd = CreateWindowExW(0, wc.lpszClassName, L"DriverSD-Neo Custom", WS_OVERLAPPED, 0, 0, 0, 0, NULL, NULL,
                             inst, NULL);
    if (!g_hwnd) return 1;

    tray_add();
    neo_init(g_hwnd);
    obs_init(g_hwnd);
    obs_apply_config();
    watch_mutes();
    {
        DEV_BROADCAST_DEVICEINTERFACE_W filter;
        memset(&filter, 0, sizeof filter);
        filter.dbcc_size = (DWORD)sizeof filter;
        filter.dbcc_devicetype = DBT_DEVTYP_DEVICEINTERFACE;
        filter.dbcc_classguid = HID_GUID;
        g_devnotify = RegisterDeviceNotificationW(g_hwnd, &filter, DEVICE_NOTIFY_WINDOW_HANDLE);
    }
    neo_rescan();
    SetTimer(g_hwnd, TIMER_UPDATE, DELAY_UPDATE_FIRST, NULL);
    if (g_updated[0]) {
        wchar_t text[256];
        if (g_moved[0])
            swprintf(text, 256, L"Mise à jour vers v%ls installée. L'appli est maintenant dans ton dossier utilisateur : "
                     L"l'ancien dossier %ls peut être supprimé.", g_updated, g_moved);
        else
            swprintf(text, 256, L"Mise à jour vers v%ls installée.", g_updated);
        notify(text);
    }
    if (open_ui) ui_open(g_inst, on_ui_msg);

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    forget_sent();
    cfg_free(&g_cfg);
    free(g_update);
    render_shutdown();
    if (mutex) CloseHandle(mutex);
    return (int)msg.wParam;
}
