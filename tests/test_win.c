/* Tests des modules Windows (lances en CI sur windows-latest). */
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <stdlib.h>
#include "check.h"
#include "winutil.h"
#include "model.h"
#include "config.h"
#include "render.h"
#include "b64.h"
#include "actions.h"
#include "plugins.h"
#include "obs.h"
#include "updater.h"
#include "claude.h"
#include <shlobj.h>
#include <bcrypt.h>

/* En CI (GitHub Actions), chaque echec devient aussi une annotation, lisible sans jeton. */
static void ci_error(int line, const char *what)
{
    if (getenv("GITHUB_ACTIONS")) printf("::error::test_win.c:%d : %s\n", line, what);
    fflush(stdout);
}

#undef CHECK
#define CHECK(cond) do { if (!(cond)) { \
    printf("ECHEC %s:%d : %s\n", __FILE__, __LINE__, #cond); echecs++; ci_error(__LINE__, #cond); } } while (0)

#undef CHECK_STR
#define CHECK_STR(a, b) do { const char *ca_ = (a), *cb_ = (b); \
    if (!ca_ || !cb_ || strcmp(ca_, cb_) != 0) { \
        printf("ECHEC %s:%d : %s == %s (\"%s\" / \"%s\")\n", __FILE__, __LINE__, #a, #b, \
               ca_ ? ca_ : "(null)", cb_ ? cb_ : "(null)"); echecs++; ci_error(__LINE__, #a " == " #b); } } while (0)

static wchar_t dir[MAX_PATH];

static int exists(const wchar_t *name)
{
    wchar_t p[MAX_PATH];
    swprintf(p, MAX_PATH, L"%ls\\%ls", dir, name);
    return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
}

static void put(const wchar_t *name, const char *text)
{
    wchar_t p[MAX_PATH];
    swprintf(p, MAX_PATH, L"%ls\\%ls", dir, name);
    file_write(p, text, strlen(text));
}

static int contains(const wchar_t *path, const char *needle)
{
    size_t n = 0;
    char *s = file_read(path, &n);
    int found = s && strstr(s, needle) != NULL;
    free(s);
    return found;
}

static void make_dir(void)
{
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    swprintf(dir, MAX_PATH, L"%lssdneo-test-%lu-\x00C9", tmp, GetCurrentProcessId());
    CreateDirectoryW(dir, NULL);
}

static void test_utf(void)
{
    wchar_t *w = u8_to_w("\xC3\x89lite");
    char *u = w_to_u8(w);
    CHECK(w && wcscmp(w, L"\x00C9lite") == 0);
    CHECK_STR(u, "\xC3\x89lite");
    free(w);
    free(u);
    CHECK(u8_to_w(NULL) == NULL && w_to_u8(NULL) == NULL);
}

static void test_config(void)
{
    deck_config c, c2, c3, c4;
    char *b = NULL, *p = NULL;
    wchar_t exp[MAX_PATH];

    CHECK(cfgfile_load(dir, &c) == 2 && c.page_count == 1);
    strcpy(c.pages[0].name, "Cr\xC3\xA9" "a");
    CHECK(cfgfile_save(dir, &c) == 0);
    CHECK(cfgfile_save(dir, &c) == 0 && exists(L"config.prev.json"));
    CHECK(!exists(L"config.json.tmp"));
    CHECK(cfgfile_load(dir, &c2) == 0);
    CHECK_STR(c2.pages[0].name, "Cr\xC3\xA9" "a");
    cfg_free(&c2);

    put(L"config.json", "{ab\xC3\xAEm\xC3\xA9");
    CHECK(cfgfile_load(dir, &c3) == 1 && exists(L"config.bad.json"));
    CHECK_STR(c3.pages[0].name, "Cr\xC3\xA9" "a");
    cfg_free(&c3);

    CHECK(secret_protect("mot-d\xC3\xA9-passe", &b) == 0 && b != NULL);
    CHECK(secret_unprotect(b, &p) == 0);
    CHECK_STR(p, "mot-d\xC3\xA9-passe");
    free(p);

    c.obs_secret = b;
    swprintf(exp, MAX_PATH, L"%ls\\export.json", dir);
    CHECK(cfgfile_export(&c, exp) == 0 && !contains(exp, b) && contains(exp, "Cr\xC3\xA9" "a"));
    cfg_default(&c4);
    c4.obs_secret = (char *)malloc(strlen(b) + 1);
    strcpy(c4.obs_secret, b);
    CHECK(cfgfile_import(dir, &c4, exp) == 0);
    CHECK_STR(c4.obs_secret, b);
    CHECK_STR(c4.pages[0].name, "Cr\xC3\xA9" "a");
    put(L"export.json", "pas du json");
    CHECK(cfgfile_import(dir, &c4, exp) == -1);
    CHECK_STR(c4.pages[0].name, "Cr\xC3\xA9" "a");
    cfg_free(&c4);
    cfg_free(&c);
}

/* ---------- rendu ---------- */

static int decode_size(const unsigned char *j, size_t n, int *w, int *h)
{
    unsigned char *px = NULL;
    int rc = render_decode(j, n, w, h, &px);
    free(px);
    return rc == 0;
}

/* Moyenne du rouge sur les lignes y0..y1 et les colonnes 24..71. */
static int mean_red(const unsigned char *j, size_t n, int y0, int y1)
{
    unsigned char *px = NULL;
    int w = 0, h = 0, x, y;
    long sum = 0, count = 0;
    if (render_decode(j, n, &w, &h, &px) != 0) return -1;
    for (y = y0; y <= y1 && y < h; y++)
        for (x = 24; x < 72 && x < w; x++) { sum += px[(y * w + x) * 4 + 2]; count++; }
    free(px);
    return count ? (int)(sum / count) : -1;
}

static int opaque_pixels(const icon96 *ic)
{
    int i, n = 0;
    for (i = 0; i < 96 * 96; i++) if (ic->px[i * 4 + 3] > 200) n++;
    return n;
}

/* Colonnes extremes contenant un pixel clair (lumiere > 128) entre les lignes y0 et y1 ; 0 si trouve. */
static int bright_cols(const unsigned char *j, size_t n, int y0, int y1, int *minx, int *maxx)
{
    unsigned char *px = NULL;
    int w = 0, h = 0, x, y;
    *minx = 10000;
    *maxx = -1;
    if (render_decode(j, n, &w, &h, &px) != 0) return -1;
    for (y = y0; y <= y1 && y < h; y++)
        for (x = 0; x < w; x++) {
            const unsigned char *p = px + ((size_t)y * w + x) * 4;
            if ((p[0] + p[1] + p[2]) / 3 > 128) {
                if (x < *minx) *minx = x;
                if (x > *maxx) *maxx = x;
            }
        }
    free(px);
    return *maxx >= 0 ? 0 : -1;
}

/* Couleur du pixel (x, y) d'une image encodee, en R, G, B ; 0 si lue. */
static int pixel_at(const unsigned char *j, size_t n, int x, int y, int rgb[3])
{
    unsigned char *px = NULL;
    int w = 0, h = 0, rc = -1;
    if (render_decode(j, n, &w, &h, &px) == 0 && x < w && y < h) {
        const unsigned char *p = px + ((size_t)y * w + x) * 4;
        rgb[0] = p[2]; rgb[1] = p[1]; rgb[2] = p[0];
        rc = 0;
    }
    free(px);
    return rc;
}

/* Plus grand ecart entre canaux (|R - G| ou |G - B|) sur toute l'image, -1 si illisible. */
static int max_tint(const unsigned char *j, size_t n)
{
    unsigned char *px = NULL;
    int w = 0, h = 0, i, m = 0;
    if (render_decode(j, n, &w, &h, &px) != 0) return -1;
    for (i = 0; i < w * h; i++) {
        int b = px[i * 4], g = px[i * 4 + 1], r = px[i * 4 + 2];
        if (abs(r - g) > m) m = abs(r - g);
        if (abs(g - b) > m) m = abs(g - b);
    }
    free(px);
    return m;
}

/* Nombre de pixels clairs (lumiere > 100) dans le rectangle x0..x1, y0..y1 (bornes comprises), -1 si illisible. */
static int bright_count(const unsigned char *j, size_t n, int x0, int y0, int x1, int y1)
{
    unsigned char *px = NULL;
    int w = 0, h = 0, x, y, c = 0;
    if (render_decode(j, n, &w, &h, &px) != 0) return -1;
    for (y = y0; y <= y1 && y < h; y++)
        for (x = x0; x <= x1 && x < w; x++) {
            const unsigned char *p = px + ((size_t)y * w + x) * 4;
            if ((p[0] + p[1] + p[2]) / 3 > 100) c++;
        }
    free(px);
    return c;
}

/* Touche Consommation Claude : jauge en arc (depart en bas a gauche, sens horaire), couleur du niveau. */
static void test_usage_key(void)
{
    unsigned char *j = NULL;
    size_t n = 0;
    int w = 0, h = 0, tint = -1;
    int y70[3] = { -1, -1, -1 }, t70[3] = { -1, -1, -1 }, v30[3] = { -1, -1, -1 }, r100[3] = { -1, -1, -1 };
    int num = -1, gap = -1, lab = -1, bas = -1, tiret = -1, msg = -1;
    CHECK(render_usage(70, "5 H", "18:30", RK_NOFLIP, &j, &n) == 0 && decode_size(j, n, &w, &h) && w == 96 && h == 96);
    if (j) {
        pixel_at(j, n, 25, 67, y70);
        pixel_at(j, n, 71, 67, t70);
        num = bright_count(j, n, 30, 34, 66, 54);   /* pourcentage dans l'arc */
        gap = bright_count(j, n, 36, 56, 60, 63);   /* rien entre le pourcentage et le libelle */
        lab = bright_count(j, n, 36, 64, 60, 74);   /* libelle */
        bas = bright_count(j, n, 20, 80, 76, 93);   /* heure de reinitialisation */
    }
    free(j); j = NULL;
    CHECK(render_usage(30, "5 H", "18:30", RK_NOFLIP, &j, &n) == 0);
    if (j) pixel_at(j, n, 25, 67, v30);
    free(j); j = NULL;
    CHECK(render_usage(150, "7 J", "mer. 11:00", RK_NOFLIP, &j, &n) == 0);   /* borne a 100 : arc complet, rouge */
    if (j) pixel_at(j, n, 71, 67, r100);
    free(j); j = NULL;
    CHECK(render_usage_msg("7 J", "Hors ligne", NULL, RK_NOFLIP, &j, &n) == 0);
    if (j) {
        tint = max_tint(j, n);
        tiret = bright_count(j, n, 36, 40, 60, 52);
        msg = bright_count(j, n, 20, 80, 76, 93);
    }
    free(j); j = NULL;
    printf("%sjauge : 70 %% depart (25,67) = %d,%d,%d ; piste (71,67) = %d,%d,%d ; 30 %% depart = %d,%d,%d ; "
           "150 %% fin (71,67) = %d,%d,%d ; message, ecart max entre canaux = %d ; pixels clairs : nombre %d, "
           "ecart %d, libelle %d, bas %d, tiret %d, message %d\n",
           getenv("GITHUB_ACTIONS") ? "::notice::" : "", y70[0], y70[1], y70[2], t70[0], t70[1], t70[2],
           v30[0], v30[1], v30[2], r100[0], r100[1], r100[2], tint, num, gap, lab, bas, tiret, msg);
    fflush(stdout);
    CHECK(num > 30 && gap == 0 && lab > 5 && bas > 10);                                       /* textes places */
    CHECK(tiret > 3 && msg > 10);
    CHECK(y70[0] > 180 && y70[1] > 160 && y70[2] >= 0 && y70[2] < 110);                       /* jaune */
    CHECK(t70[0] >= 15 && t70[0] <= 90 && abs(t70[0] - t70[1]) < 20 && abs(t70[1] - t70[2]) < 20); /* gris fonce */
    CHECK(v30[1] > 150 && v30[1] > v30[0] + 60);                                              /* vert */
    CHECK(r100[0] > 200 && r100[1] >= 0 && r100[1] < 120);                                    /* rouge */
    CHECK(tint >= 0 && tint < 40);                                                            /* rien de colore */
    /* textes absents, deux lignes, alerte : une image quand meme */
    CHECK(render_usage(-3, NULL, NULL, RK_ALERT, &j, &n) == 0 && n > 0);
    free(j); j = NULL;
    CHECK(render_usage_msg("5 H", "Claude Code", "non connect\xC3\xA9", 0, &j, &n) == 0 && n > 0);
    free(j); j = NULL;
    CHECK(render_usage_msg(NULL, NULL, NULL, 0, &j, &n) == 0 && n > 0);
    free(j);
}

/* Disposition de l'Infobar : l'element est dessine a son ancrage, dans sa police. */
static void test_bar_layout(void)
{
    bar_item it[BAR_ITEMS];
    SYSTEMTIME st;
    unsigned char *j = NULL, *j2 = NULL;
    size_t n = 0, n2 = 0;
    int lo, hi;
    char longname[256];
    memset(&st, 0, sizeof st);
    st.wYear = 2026; st.wMonth = 11; st.wDay = 28; st.wDayOfWeek = 6; st.wHour = 9; st.wMinute = 33;
    cfg_bar_default(it);
    it[BAR_TIME].size = 20; it[BAR_TIME].y = 22;
    it[BAR_DATE].size = 10; it[BAR_DATE].y = 50;
    CHECK(render_bar_clock(&st, &it[BAR_TIME], &it[BAR_DATE], RK_NOFLIP, &j, &n) == 0
          && bright_cols(j, n, 8, 38, &lo, &hi) == 0 && lo >= 14 && lo <= 24);
    free(j);
    it[BAR_TIME].x = 150;
    CHECK(render_bar_clock(&st, &it[BAR_TIME], &it[BAR_DATE], RK_NOFLIP, &j, &n) == 0
          && bright_cols(j, n, 8, 38, &lo, &hi) == 0 && lo >= 140 && lo <= 160);
    free(j);
    it[BAR_TIME].x = 124; it[BAR_TIME].align = ALIGN_CENTER;
    CHECK(render_bar_clock(&st, &it[BAR_TIME], &it[BAR_DATE], RK_NOFLIP, &j, &n) == 0
          && bright_cols(j, n, 8, 38, &lo, &hi) == 0 && lo < 124 && hi > 124);
    free(j);
    it[BAR_TIME].x = 232; it[BAR_TIME].align = ALIGN_RIGHT;
    CHECK(render_bar_clock(&st, &it[BAR_TIME], &it[BAR_DATE], RK_NOFLIP, &j, &n) == 0
          && bright_cols(j, n, 8, 38, &lo, &hi) == 0 && hi >= 222 && hi <= 234);
    free(j);
    /* la police compte */
    strcpy(it[BAR_TIME].font, "Consolas");
    CHECK(render_bar_clock(&st, &it[BAR_TIME], &it[BAR_DATE], RK_NOFLIP, &j, &n) == 0);
    strcpy(it[BAR_TIME].font, "Georgia");
    CHECK(render_bar_clock(&st, &it[BAR_TIME], &it[BAR_DATE], RK_NOFLIP, &j2, &n2) == 0);
    CHECK(n != n2 || memcmp(j, j2, n) != 0);
    free(j);
    free(j2);
    /* points centres sur x = 124 : le point clair (page courante, au milieu des trois) est sur l'axe */
    it[BAR_NAME].y = 10; it[BAR_NAME].size = 10;
    it[BAR_DOTS].x = 124; it[BAR_DOTS].align = ALIGN_CENTER; it[BAR_DOTS].size = 8;
    CHECK(render_bar_page("A", 1, 3, &it[BAR_NAME], &it[BAR_DOTS], RK_NOFLIP, &j, &n) == 0
          && bright_cols(j, n, 26, 32, &lo, &hi) == 0 && lo < 124 && hi > 124 && lo > 114 && hi < 134);
    free(j);
    /* disposition par defaut : un nom long s'arrete avant les points, comme avant (relecture) */
    {
        bar_item d[BAR_ITEMS];
        char nom[64];
        cfg_bar_default(d);
        memset(nom, 'W', 30);
        nom[30] = 0;
        CHECK(render_bar_page(nom, 0, 3, &d[BAR_NAME], &d[BAR_DOTS], RK_NOFLIP, &j, &n) == 0
              && bright_cols(j, n, 14, 44, &lo, &hi) == 0 && lo <= 20);
        free(j);
        CHECK(render_bar_page(nom, 0, 3, &d[BAR_NAME], &d[BAR_DOTS], RK_NOFLIP, &j, &n) == 0);
        {   /* rien de clair entre la fin du nom et les points (colonnes 192 a 200) */
            unsigned char *px = NULL;
            int w = 0, h = 0, x, y, clair = 0;
            if (render_decode(j, n, &w, &h, &px) == 0) {
                for (y = 14; y <= 44; y++)
                    for (x = 192; x <= 200; x++) {
                        const unsigned char *q = px + ((size_t)y * w + x) * 4;
                        if ((q[0] + q[1] + q[2]) / 3 > 128) clair++;
                    }
                free(px);
            }
            CHECK(clair == 0);
        }
        free(j);
    }
    /* nom tres long pose au bord droit : coupe, sans erreur */
    memset(longname, 'W', 200);
    longname[200] = 0;
    it[BAR_NAME].x = 248;
    CHECK(render_bar_page(longname, 0, 3, &it[BAR_NAME], &it[BAR_DOTS], RK_NOFLIP, &j, &n) == 0 && n > 0);
    free(j);
}

static void test_render(void)
{
    static icon96 rouge_haut, ic, ic2;
    unsigned char *j = NULL;
    size_t n = 0;
    int w = 0, h = 0, i;
    char *b = NULL;
    SYSTEMTIME st;
    bar_item bar[BAR_ITEMS];

    CHECK(render_init() == 0);
    for (i = 0; i < 96 * 48; i++) { rouge_haut.px[i * 4 + 2] = 255; rouge_haut.px[i * 4 + 3] = 255; }

    CHECK(render_key(NULL, "\xC3\x89lite", 0, &j, &n) == 0 && decode_size(j, n, &w, &h) && w == 96 && h == 96);
    free(j);
    CHECK(render_key(&rouge_haut, NULL, 0, &j, &n) == 0 && mean_red(j, n, 60, 95) > 150 && mean_red(j, n, 0, 35) < 60);
    free(j);
    CHECK(render_key(&rouge_haut, NULL, RK_NOFLIP, &j, &n) == 0 && mean_red(j, n, 0, 35) > 150);
    free(j);
    CHECK(render_key(NULL, "x", RK_LIT_RED | RK_ALERT | RK_NOFLIP, &j, &n) == 0 && n > 0);
    free(j);
    cfg_bar_default(bar);
    CHECK(render_bar_page("Cr\xC3\xA9" "a", 2, 10, &bar[BAR_NAME], &bar[BAR_DOTS], RK_NOFLIP, &j, &n) == 0
          && decode_size(j, n, &w, &h) && w == 248 && h == 58);
    free(j);
    GetLocalTime(&st);
    CHECK(render_bar_clock(&st, &bar[BAR_TIME], &bar[BAR_DATE], 0, &j, &n) == 0 && decode_size(j, n, &w, &h) && w == 248);
    free(j);
    CHECK(icon_from_file(L"C:\\Windows\\notepad.exe", &ic) == 0 && opaque_pixels(&ic) > 500);
    CHECK(icon_to_b64(&ic, &b) == 0 && b != NULL && icon_from_b64(b, &ic2) == 0);
    free(b);
    CHECK(icon_from_file(L"C:\\nexiste\\pas.png", &ic) != 0);
    CHECK(icon_from_b64("pas du base64 !", &ic) != 0);
    test_bar_layout();
    test_usage_key();
}

/* ---------- actions ---------- */

/* Cree un raccourci .lnk vers notepad. */
static int make_lnk(const wchar_t *path)
{
    IShellLinkW *sl = NULL;
    IPersistFile *pf = NULL;
    HRESULT hr = CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl);
    if (SUCCEEDED(hr)) hr = IShellLinkW_SetPath(sl, L"C:\\Windows\\notepad.exe");
    if (SUCCEEDED(hr)) hr = IShellLinkW_QueryInterface(sl, &IID_IPersistFile, (void **)&pf);
    if (SUCCEEDED(hr)) hr = IPersistFile_Save(pf, path, TRUE);
    if (pf) IPersistFile_Release(pf);
    if (sl) IShellLinkW_Release(sl);
    return SUCCEEDED(hr) ? 0 : -1;
}

static void test_actions(void)
{
    char t[64];
    char *b = NULL;
    wchar_t lnk[MAX_PATH];
    CHECK(act_propose(L"C:\\Windows\\notepad.exe", t, &b) == 0 && b != NULL);
    CHECK_STR(t, "notepad");
    free(b); b = NULL;
    swprintf(lnk, MAX_PATH, L"%ls\\\x00C9lite.lnk", dir);
    CHECK(make_lnk(lnk) == 0);
    CHECK(act_propose(lnk, t, &b) == 0 && b != NULL);
    CHECK_STR(t, "\xC3\x89lite");
    free(b); b = NULL;
    CHECK(act_propose(L"https://www.twitch.tv/ninja", t, &b) == 0);
    CHECK_STR(t, "www.twitch.tv");
    free(b);
    CHECK(act_open("C:\\nexiste\\pas.exe") == -1);
    CHECK(act_open("") == -1);
    {   /* un exe lance par une touche demarre dans son propre dossier (relecture finale) */
        wchar_t sub[MAX_PATH], out[MAX_PATH], cmdf[MAX_PATH];
        char *u;
        int i;
        swprintf(sub, MAX_PATH, L"%ls\\jeu", dir);
        CreateDirectoryW(sub, NULL);
        swprintf(cmdf, MAX_PATH, L"%ls\\lancer.cmd", sub);
        swprintf(out, MAX_PATH, L"%ls\\cwd.txt", sub);
        file_write(cmdf, "@cd > cwd.txt\r\n", 15);
        u = w_to_u8(cmdf);
        CHECK(u && act_open(u) == 0);
        free(u);
        for (i = 0; i < 100 && GetFileAttributesW(out) == INVALID_FILE_ATTRIBUTES; i++) Sleep(100);
        CHECK(GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES);
    }
}

/* ---------- plugins ---------- */

static HWND hwnd_test;

static plresult *wait_done(DWORD ms)
{
    DWORD end = GetTickCount() + ms;
    MSG m;
    while ((int)(end - GetTickCount()) > 0) {
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_APP_PLUGIN_DONE) return (plresult *)m.lParam;
            DispatchMessageW(&m);
        }
        MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT);
    }
    return NULL;
}

static void done_free(plresult *r)
{
    if (!r) return;
    plugins_free_run(r->run);
    free(r);
}

static void zip(const wchar_t *out, const wchar_t *base, const wchar_t *what)
{
    wchar_t cmd[2048];
    swprintf(cmd, 2048, L"tar.exe -a -cf \"%ls\" -C \"%ls\" %ls", out, base, what);
    _wsystem(cmd);
}

static void test_plugins(void)
{
    wchar_t fix[MAX_PATH], z[MAX_PATH], stg[MAX_PATH], tmp[MAX_PATH], cmd[2048];
    pl_manifest m;
    char err[256];
    plrun *r = NULL;
    plresult *res;
    char *s;

    hwnd_test = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
    GetFullPathNameW(L"tests\\fixtures", MAX_PATH, fix, NULL);

    swprintf(z, MAX_PATH, L"%ls\\ok.zip", dir);
    zip(z, L"tests\\fixtures\\plug-ok", L".");
    CHECK(plugins_stage_zip(dir, z, &m, stg, err, sizeof err) == 0);
    CHECK_STR(m.id, "test.ok");
    CHECK(plugins_commit(dir, stg, m.id) == 0 && plugins_find("test.ok") != NULL);
    pl_free(&m);
    s = plugins_summary_json();
    CHECK(s && strstr(s, "\"id\":\"test.ok\"") && strstr(s, "data:image/png;base64,"));
    free(s);

    /* zip avec un dossier racine */
    swprintf(z, MAX_PATH, L"%ls\\racine.zip", dir);
    zip(z, fix, L"plug-ok");
    CHECK(plugins_stage_zip(dir, z, &m, stg, err, sizeof err) == 0);
    pl_free(&m);

    /* image manquante */
    swprintf(tmp, MAX_PATH, L"%ls\\sans-image", dir);
    swprintf(cmd, 2048, L"xcopy /E /I /Q \"%ls\\plug-ok\" \"%ls\" >NUL && del \"%ls\\imgs\\b.png\"", fix, tmp, tmp);
    _wsystem(cmd);
    swprintf(z, MAX_PATH, L"%ls\\sans-image.zip", dir);
    zip(z, tmp, L".");
    CHECK(plugins_stage_zip(dir, z, &m, stg, err, sizeof err) != 0 && strstr(err, "imgs/b.png") != NULL);

    /* pas de manifeste */
    swprintf(z, MAX_PATH, L"%ls\\sans-manifeste.zip", dir);
    zip(z, L"tests\\fixtures\\plug-ok", L"imgs");
    CHECK(plugins_stage_zip(dir, z, &m, stg, err, sizeof err) != 0 && err[0] != 0);

    /* execution : run.cmd ecrit ETAT:B */
    CHECK(plugins_run("test.ok", "act", hwnd_test, 3, 5, &r) == 0);
    res = wait_done(20000);
    CHECK(res && res->page == 3 && res->key == 5 && res->state == 1 && res->error == 0);
    done_free(res);

    /* delai depasse */
    CHECK(plugins_run("test.ok", "lente", hwnd_test, 0, 0, &r) == 0);
    res = wait_done(15000);
    CHECK(res && res->error == 2 && res->state == 0);
    done_free(res);

    /* arret demande */
    CHECK(plugins_run("test.ok", "lente", hwnd_test, 0, 1, &r) == 0);
    plugins_kill(r);
    res = wait_done(15000);
    CHECK(res && res->error == 3 && res->key == 1);
    done_free(res);

    CHECK(plugins_run("absent", "act", hwnd_test, 0, 0, &r) != 0);
    {
        const char *j = "{\"id\":\"q.q\",\"name\":\"Q\",\"actions\":[{\"id\":\"a\",\"name\":\"A\","
                        "\"states\":[{\"name\":\"S\",\"image\":\"s.png\"}],"
                        "\"run\":[\"cmd.exe\",\"a b\",\"x\\\"y\",\"c:\\\\d e\\\\\",\"{plugin}\\\\s.ps1\",\"\"]}]}";
        pl_manifest q;
        char e2[128], *cl;
        CHECK(pl_parse(&q, j, strlen(j), e2, sizeof e2) == 0);
        cl = plugins_command_line(&q.actions[0], L"C:\\P l");
        CHECK_STR(cl, "cmd.exe \"a b\" \"x\\\"y\" \"c:\\d e\\\\\" \"C:\\P l\\s.ps1\" \"\"");
        free(cl);
        pl_free(&q);
    }
    CHECK(plugins_uninstall(dir, "test.ok") == 0 && plugins_find("test.ok") == NULL);
}

/* OBS : un service qui accepte la connexion sans jamais repondre ne bloque pas la touche (relecture finale). */
static void test_obs_silent(void)
{
    WSADATA w;
    SOCKET s;
    struct sockaddr_in a;
    int len = (int)sizeof a, got = 0;
    DWORD end;
    MSG m;
    WSAStartup(MAKEWORD(2, 2), &w);
    s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CHECK(bind(s, (struct sockaddr *)&a, sizeof a) == 0 && listen(s, 4) == 0
          && getsockname(s, (struct sockaddr *)&a, &len) == 0);
    obs_init(hwnd_test);
    obs_configure("127.0.0.1", ntohs(a.sin_port), "");
    obs_press(OBS_RECORD, NULL, 0, 3);
    end = GetTickCount() + 8000;
    while (!got && (int)(end - GetTickCount()) > 0) {
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_APP_OBS_ERROR && m.wParam == 3) got = 1;
            else if (m.message == WM_APP_OBS_LISTS) free((void *)m.lParam);
            else DispatchMessageW(&m);
        }
        MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT);
    }
    CHECK(got);
    closesocket(s);
}

/* ---------- OBS simule : poignee de main, puis 5 s de silence, puis un evenement ---------- */

static SOCKET fake_listen;
static HANDLE fake_done;

static void frame_send(SOCKET c, const char *s)
{
    unsigned char h[4];
    size_t n = strlen(s);
    int hl = 2;
    h[0] = 0x81;
    if (n < 126) h[1] = (unsigned char)n;
    else { h[1] = 126; h[2] = (unsigned char)(n >> 8); h[3] = (unsigned char)n; hl = 4; }
    send(c, (const char *)h, hl, 0);
    send(c, s, (int)n, 0);
}

static int recv_all(SOCKET c, unsigned char *b, int n)
{
    int got = 0, r;
    while (got < n && (r = recv(c, (char *)b + got, n - got, 0)) > 0) got += r;
    return got == n ? 0 : -1;
}

static void frame_skip(SOCKET c)           /* trame masquee du client, contenu ignore */
{
    unsigned char h[8], tmp[512];
    size_t n;
    if (recv_all(c, h, 2) != 0) return;
    n = h[1] & 0x7F;
    if (n == 126) { if (recv_all(c, h, 2) != 0) return; n = ((size_t)h[0] << 8) | h[1]; }
    if (recv_all(c, h, 4) != 0) return;
    while (n > 0) {
        int k = n > sizeof tmp ? (int)sizeof tmp : (int)n;
        if (recv_all(c, tmp, k) != 0) return;
        n -= (size_t)k;
    }
}

static DWORD WINAPI fake_obs(LPVOID unused)
{
    SOCKET c = accept(fake_listen, NULL, NULL);
    char req[4096], key[128] = "", resp[256], acc[64];
    unsigned char sha[20];
    int n = 0, r;
    BCRYPT_ALG_HANDLE alg = NULL;
    (void)unused;
    if (c == INVALID_SOCKET) return 0;
    while (n < (int)sizeof req - 1 && (r = recv(c, req + n, (int)sizeof req - 1 - n, 0)) > 0) {
        n += r;
        req[n] = 0;
        if (strstr(req, "\r\n\r\n")) break;
    }
    {
        const char *k = strstr(req, "Sec-WebSocket-Key:");
        if (k) {
            size_t i = 0;
            k += 18;
            while (*k == ' ') k++;
            while (k[i] && k[i] != '\r' && i < 60) { key[i] = k[i]; i++; }
            key[i] = 0;
        }
    }
    strcat(key, "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
    BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA1_ALGORITHM, NULL, 0);
    BCryptHash(alg, NULL, 0, (PUCHAR)key, (ULONG)strlen(key), sha, 20);
    BCryptCloseAlgorithmProvider(alg, 0);
    b64_encode(sha, 20, acc, sizeof acc);
    snprintf(resp, sizeof resp, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
             "Sec-WebSocket-Accept: %s\r\n\r\n", acc);
    send(c, resp, (int)strlen(resp), 0);
    frame_send(c, "{\"op\":0,\"d\":{\"obsWebSocketVersion\":\"5.0.0\",\"rpcVersion\":1}}");
    frame_skip(c);                                         /* Identify */
    frame_send(c, "{\"op\":2,\"d\":{\"negotiatedRpcVersion\":1}}");
    Sleep(5000);                                           /* plus long que le delai de la poignee de main */
    frame_send(c, "{\"op\":5,\"d\":{\"eventType\":\"CurrentProgramSceneChanged\",\"eventIntent\":4,"
                  "\"eventData\":{\"sceneName\":\"Jeu\"}}}");
    WaitForSingleObject(fake_done, 15000);
    closesocket(c);
    return 0;
}

static SOCKET listen_local(int *port)
{
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    struct sockaddr_in a;
    int len = (int)sizeof a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (struct sockaddr *)&a, sizeof a) != 0 || listen(s, 4) != 0
        || getsockname(s, (struct sockaddr *)&a, &len) != 0)
        return INVALID_SOCKET;
    *port = ntohs(a.sin_port);
    return s;
}

/* Une connexion etablie survit a un silence d'OBS plus long que le delai de la poignee de main. */
static void test_obs_live(void)
{
    int port = 0, scene = 0, drops = 0;
    DWORD end;
    MSG m;
    HANDLE th;
    obs_state st;
    fake_listen = listen_local(&port);
    CHECK(fake_listen != INVALID_SOCKET);
    fake_done = CreateEventW(NULL, TRUE, FALSE, NULL);
    th = CreateThread(NULL, 0, fake_obs, NULL, 0, NULL);
    obs_configure("127.0.0.1", port, "");
    obs_connect_async();
    end = GetTickCount() + 15000;
    while (!scene && (int)(end - GetTickCount()) > 0) {
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_APP_OBS_CHANGED && m.wParam == OBS_CH_SCENE) scene = 1;
            else if (m.message == WM_APP_OBS_CHANGED && m.wParam == 0xFF && !obs_connected()) drops++;
            else if (m.message == WM_APP_OBS_LISTS) free((void *)m.lParam);
            else DispatchMessageW(&m);
        }
        MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT);
    }
    CHECK(scene && drops == 0 && obs_connected());
    obs_copy_state(&st);
    CHECK_STR(st.scene, "Jeu");
    SetEvent(fake_done);
    WaitForSingleObject(th, 5000);
    CloseHandle(th);
    closesocket(fake_listen);
}

/* ---------- mise a jour : mise en place du nouvel exe, et vrai telechargement depuis GitHub ---------- */

static int content_is(const wchar_t *path, const char *want)
{
    size_t n = 0;
    char *c = file_read(path, &n);
    int ok = c && n == strlen(want) && memcmp(c, want, n) == 0;
    free(c);
    return ok;
}

static void test_updater(void)
{
    wchar_t sub[MAX_PATH], exe[MAX_PATH], old[MAX_PATH], fb[MAX_PATH], miss[MAX_PATH], out[MAX_PATH], want[MAX_PATH];
    upd_info info;
    unsigned char *data = NULL;
    size_t len = 0;
    int rc;
    swprintf(sub, MAX_PATH, L"%ls\\maj", dir);
    CreateDirectoryW(sub, NULL);
    swprintf(exe, MAX_PATH, L"%ls\\app.exe", sub);
    swprintf(old, MAX_PATH, L"%ls\\app.exe.old", sub);
    swprintf(fb, MAX_PATH, L"%ls\\secours\\Programs\\DriverSD-Neo Custom", sub);
    file_write(exe, "OLD", 3);
    /* en place : l'exe devient .old, le nouveau prend sa place */
    CHECK(upd_place(exe, (const unsigned char *)"NEW", 3, fb, out, MAX_PATH) == 0 && wcscmp(out, exe) == 0);
    CHECK(content_is(exe, "NEW") && content_is(old, "OLD"));
    /* un .old reste d'une mise a jour precedente : remplace */
    CHECK(upd_place(exe, (const unsigned char *)"NEW2", 4, fb, out, MAX_PATH) == 0 && wcscmp(out, exe) == 0);
    CHECK(content_is(exe, "NEW2") && content_is(old, "NEW"));
    /* dossier inaccessible : installation dans le dossier de secours (cree au besoin) */
    swprintf(miss, MAX_PATH, L"%ls\\absent\\app.exe", sub);
    swprintf(want, MAX_PATH, L"%ls\\DriverSD-Neo-Custom.exe", fb);
    CHECK(upd_place(miss, (const unsigned char *)"NEW", 3, fb, out, MAX_PATH) == 0 && wcscmp(out, want) == 0);
    CHECK(content_is(want, "NEW"));
    /* reseau : derniere version publiee, telechargee et verifiee */
    rc = upd_fetch_latest(&info);
    if (rc == 0) {
        CHECK(upd_download(&info, &data, &len) == 0 && len == info.size);
        free(data);
    } else if (rc == -1 || rc == -2) {
        printf("test_updater : reseau ignore (%d)\n", rc);
    } else {
        CHECK(rc == 0);
    }
}

/* Recherche en arriere-plan : « a jour » et « echec » se distinguent (recherche lancee a la main). */
static int wait_update(HWND h, WPARAM *wp, LPARAM *lp)
{
    DWORD end = GetTickCount() + 20000;
    MSG m;
    while ((int)(end - GetTickCount()) > 0) {
        while (PeekMessageW(&m, h, 0, 0, PM_REMOVE)) {
            if (m.message == WM_APP_UPDATE) { *wp = m.wParam; *lp = m.lParam; return 0; }
            DispatchMessageW(&m);
        }
        MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT);
    }
    return -1;
}

static void test_check_async(void)
{
    HWND h = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
    WPARAM wp = 99;
    LPARAM lp = 0;
    CHECK(h != NULL);
    CHECK(upd_check_async(h, "999.0.0") == 0);   /* recherche lancee : une reponse viendra */
    CHECK(wait_update(h, &wp, &lp) == 0);
    if (wp == UPD_CHECK_FAILED) {
        printf("test_check_async : reseau ignore\n");
    } else {
        CHECK(wp == UPD_CHECK_DONE && lp == 0);        /* a jour */
        upd_check_async(h, "0.0.1");
        wp = 99;
        CHECK(wait_update(h, &wp, &lp) == 0 && wp == UPD_CHECK_DONE && lp != 0);   /* plus recente */
        free((void *)lp);
    }
    DestroyWindow(h);
}

/* La copie qui tourne reprend le demarrage avec Windows s'il est active (une ancienne copie y restait). */
static void test_claim_run(void)
{
    const wchar_t *k = L"Software\\DriverSD-Neo-Custom-Test\\Run", *v = L"DriverSD-Neo Custom";
    const wchar_t *autre = L"\"C:\\Program Files\\DriverSD-Neo-Custom\\DriverSD-Neo-Custom.exe\"";
    wchar_t exe[MAX_PATH], want[MAX_PATH + 3], got[MAX_PATH + 3];
    DWORD n = sizeof got;
    HKEY key;
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\DriverSD-Neo-Custom-Test");
    /* desactive : rien n'est cree */
    CHECK(upd_claim_run(k, v) == 0);
    CHECK(RegGetValueW(HKEY_CURRENT_USER, k, v, RRF_RT_REG_SZ, NULL, NULL, NULL) != ERROR_SUCCESS);
    /* active vers une autre copie : la valeur pointe desormais vers cet exe */
    CHECK(RegCreateKeyExW(HKEY_CURRENT_USER, k, 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL) == ERROR_SUCCESS);
    RegSetValueExW(key, v, 0, REG_SZ, (const BYTE *)autre, (DWORD)((wcslen(autre) + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    CHECK(upd_claim_run(k, v) == 1);
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    swprintf(want, MAX_PATH + 3, L"\"%ls\"", exe);
    CHECK(RegGetValueW(HKEY_CURRENT_USER, k, v, RRF_RT_REG_SZ, NULL, got, &n) == ERROR_SUCCESS && wcscmp(got, want) == 0);
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\DriverSD-Neo-Custom-Test");
}

/* Connexion Claude Code : reecriture sure du fichier d'identifiants, chemin du fichier. */
static void test_claude_creds(void)
{
    wchar_t tdir[MAX_PATH], path[MAX_PATH], pattern[MAX_PATH], bad[MAX_PATH], cp[MAX_PATH];
    const char *ancien = "{\"claudeAiOauth\":{\"accessToken\":\"A\"}}";
    const char *neuf = "{\"claudeAiOauth\":{\"accessToken\":\"B\"},\"autre\":1}";
    char *got;
    size_t n = 0;
    WIN32_FIND_DATAW fd;
    HANDLE f;
    int autres = 0;
    GetTempPathW(MAX_PATH, tdir);
    wcscat(tdir, L"sdneo-claude-test");
    CreateDirectoryW(tdir, NULL);
    swprintf(path, MAX_PATH, L"%ls\\.credentials.json", tdir);
    file_write(path, ancien, strlen(ancien));
    CHECK(claude_write_creds(path, neuf) == 0);
    got = file_read(path, &n);
    CHECK(got && n == strlen(neuf) && memcmp(got, neuf, n) == 0);
    free(got);
    swprintf(pattern, MAX_PATH, L"%ls\\*", tdir);              /* aucun fichier temporaire ne reste */
    f = FindFirstFileW(pattern, &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") && wcscmp(fd.cFileName, L"..") && wcscmp(fd.cFileName, L".credentials.json"))
                autres++;
        } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    CHECK(autres == 0);
    swprintf(bad, MAX_PATH, L"%ls\\inexistant\\.credentials.json", tdir);
    CHECK(claude_write_creds(bad, neuf) == -1);
    DeleteFileW(path);
    RemoveDirectoryW(tdir);
    CHECK(claude_creds_path(cp, MAX_PATH) == 0);
    CHECK(wcslen(cp) > 26 && wcscmp(cp + wcslen(cp) - 26, L"\\.claude\\.credentials.json") == 0);
}

/* Serveur simule : l'API d'usage refuse toujours (401), le renouvellement est accepte. */
static volatile LONG g_posts;
static const char *g_post_resp;
static wchar_t g_fake_path[MAX_PATH];
static int g_fake_lock;
static HANDLE g_lock;

static DWORD WINAPI unlock_later(LPVOID p)
{
    (void)p;
    Sleep(300);
    CloseHandle(g_lock);
    return 0;
}

static int fake_https(const wchar_t *method, const char *url, const wchar_t *headers, const char *body, DWORD blen,
                      char **out, size_t *olen, int *status)
{
    const char *r = "{}";
    (void)url; (void)headers; (void)body; (void)blen;
    *status = 401;
    if (wcscmp(method, L"POST") == 0) {
        InterlockedIncrement(&g_posts);
        r = g_post_resp;
        *status = 200;
        if (g_fake_lock) {              /* un autre programme tient le fichier un instant */
            g_lock = CreateFileW(g_fake_path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
            CloseHandle(CreateThread(NULL, 0, unlock_later, NULL, 0, NULL));
        }
    }
    *olen = strlen(r);
    *out = _strdup(r);
    return 0;
}

/* Une lecture complete ; le resultat en 10 s au plus, sinon -2. */
static int fetch_sync(HWND w)
{
    DWORD t0 = GetTickCount();
    MSG m;
    int err;
    while (claude_fetch(w) == 1) Sleep(10);
    while (GetTickCount() - t0 < 10000) {
        if (PeekMessageW(&m, w, WM_APP_CLAUDE_DONE, WM_APP_CLAUDE_DONE, PM_REMOVE)) {
            err = ((claude_result *)m.lParam)->err;
            free((void *)m.lParam);
            return err;
        }
        Sleep(5);
    }
    return -2;
}

static void test_claude_renew(void)
{
    static char resp_long[2400];
    char tok[2101], *got;
    const char *loin = "{\"claudeAiOauth\":{\"accessToken\":\"old\",\"refreshToken\":\"r1\",\"expiresAt\":99999999999999},\"autre\":1}";
    const char *perime = "{\"claudeAiOauth\":{\"accessToken\":\"old\",\"refreshToken\":\"r1\",\"expiresAt\":1000},\"autre\":1}";
    wchar_t tdir[MAX_PATH];
    size_t n = 0;
    HWND w = CreateWindowExW(0, L"STATIC", NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
    CHECK(w != NULL);
    GetTempPathW(MAX_PATH, tdir);
    wcscat(tdir, L"sdneo-renew-test");
    CreateDirectoryW(tdir, NULL);
    swprintf(g_fake_path, MAX_PATH, L"%ls\\.credentials.json", tdir);
    g_post_resp = "{\"access_token\":\"new\",\"refresh_token\":\"r2\",\"expires_in\":3600}";

    /* 401 qui persiste apres un renouvellement reussi : un seul renouvellement, pas un toutes les 2 min */
    claude_test_hooks(fake_https, g_fake_path);
    file_write(g_fake_path, loin, strlen(loin));
    g_posts = 0;
    CHECK(fetch_sync(w) == US_E_EXPIRED);
    CHECK(fetch_sync(w) == US_E_EXPIRED);
    CHECK(g_posts == 1);

    /* fichier en lecture seule : pas de renouvellement, le nouveau jeton serait perdu */
    claude_test_hooks(fake_https, g_fake_path);
    file_write(g_fake_path, perime, strlen(perime));
    SetFileAttributesW(g_fake_path, FILE_ATTRIBUTE_READONLY);
    g_posts = 0;
    CHECK(fetch_sync(w) == US_E_EXPIRED);
    CHECK(g_posts == 0);
    SetFileAttributesW(g_fake_path, FILE_ATTRIBUTE_NORMAL);

    /* fichier tenu un instant par un autre programme : l'ecriture est retentee */
    claude_test_hooks(fake_https, g_fake_path);
    file_write(g_fake_path, perime, strlen(perime));
    g_fake_lock = 1;
    fetch_sync(w);
    g_fake_lock = 0;
    got = file_read(g_fake_path, &n);
    CHECK(got && strstr(got, "\"refreshToken\":\"r2\"") && strstr(got, "\"autre\":1"));
    free(got);

    /* jeton recu trop long pour nos tampons : le fichier est quand meme ecrit pour Claude Code */
    memset(tok, 'a', 2100);
    tok[2100] = 0;
    snprintf(resp_long, sizeof resp_long, "{\"access_token\":\"%s\",\"refresh_token\":\"r3\",\"expires_in\":3600}", tok);
    g_post_resp = resp_long;
    claude_test_hooks(fake_https, g_fake_path);
    file_write(g_fake_path, perime, strlen(perime));
    fetch_sync(w);
    got = file_read(g_fake_path, &n);
    CHECK(got && strstr(got, "\"refreshToken\":\"r3\""));
    free(got);

    claude_test_hooks(NULL, NULL);
    DeleteFileW(g_fake_path);
    RemoveDirectoryW(tdir);
    DestroyWindow(w);
}

int main(void)
{
    make_dir();
    test_utf();
    test_config();
    test_render();
    test_actions();
    test_plugins();
    test_obs_silent();
    test_obs_live();
    test_updater();
    test_claim_run();
    test_check_async();
    test_claude_creds();
    test_claude_renew();
    obs_shutdown();
    WSACleanup();
    FIN("test_win");
}
