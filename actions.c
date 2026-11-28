/* actions.c - ShellExecuteExW, SendInput, proposition de titre et d'icone. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <stdlib.h>
#include <string.h>
#include "actions.h"
#include "render.h"
#include "winutil.h"
#include "model.h"

/* Adresse de la forme schema:... (au moins 2 lettres, pour ne pas confondre avec C:\). */
static int is_url(const wchar_t *s)
{
    const wchar_t *p = s;
    while ((*p >= L'a' && *p <= L'z') || (*p >= L'A' && *p <= L'Z') || (*p >= L'0' && *p <= L'9')
           || *p == L'+' || *p == L'-' || *p == L'.') p++;
    return *p == L':' && p - s >= 2;
}

int act_open(const char *target)
{
    wchar_t *w, *dir = NULL;
    SHELLEXECUTEINFOW sei;
    BOOL ok;
    if (!target || !*target) return -1;
    w = u8_to_w(target);
    if (!w) return -1;
    if (!is_url(w) && GetFileAttributesW(w) == INVALID_FILE_ATTRIBUTES) { free(w); return -1; }
    memset(&sei, 0, sizeof sei);
    sei.cbSize = sizeof sei;
    sei.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    sei.lpFile = w;                       /* verbe par defaut du type de fichier */
    sei.nShow = SW_SHOWNORMAL;
    if (!is_url(w)) {                     /* un exe demarre dans son dossier ; .lnk et .url ont le leur */
        const wchar_t *ext = wcsrchr(w, L'.');
        if (!ext || (_wcsicmp(ext, L".lnk") != 0 && _wcsicmp(ext, L".url") != 0)) {
            wchar_t *cut;
            dir = _wcsdup(w);
            cut = dir ? wcsrchr(dir, L'\\') : NULL;
            if (cut && cut > dir) {
                cut[cut[-1] == L':' ? 1 : 0] = 0;   /* C:\jeu.exe -> C:\ */
                sei.lpDirectory = dir;
            }
        }
    }
    ok = ShellExecuteExW(&sei);
    free(dir);
    free(w);
    return ok ? 0 : -1;
}

static int is_extended(unsigned short vk)
{
    switch (vk) {
    case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN: case VK_INSERT: case VK_DELETE:
    case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT: case VK_RCONTROL: case VK_RMENU:
    case VK_LWIN: case VK_RWIN: case VK_DIVIDE: case VK_NUMLOCK: case VK_SNAPSHOT:
        return 1;
    }
    return 0;
}

void act_hotkey(const unsigned short *vk, int count, int down)
{
    INPUT in[4];
    int i, n = 0;
    if (count < 1 || count > 4) return;
    memset(in, 0, sizeof in);
    for (i = 0; i < count; i++) {
        unsigned short k = vk[down ? i : count - 1 - i];
        in[n].type = INPUT_KEYBOARD;
        in[n].ki.wVk = k;
        in[n].ki.wScan = (WORD)MapVirtualKeyW(k, MAPVK_VK_TO_VSC);
        in[n].ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (is_extended(k) ? KEYEVENTF_EXTENDEDKEY : 0);
        n++;
    }
    SendInput((UINT)n, in, sizeof in[0]);
}

int act_propose(const wchar_t *path, char title[64], char **icon_b64)
{
    *icon_b64 = NULL;
    title[0] = 0;
    if (!path || !*path) return -1;
    if (is_url(path) && GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
        /* hote de l'adresse : apres "//" jusqu'au premier "/" ; sinon le schema */
        const wchar_t *h = wcsstr(path, L"//");
        wchar_t host[64];
        size_t n = 0;
        char *u;
        if (h) h += 2; else h = path;
        while (h[n] && h[n] != L'/' && h[n] != L'?' && h[n] != L'#' && n < 63) { host[n] = h[n]; n++; }
        if (!h[0] || !n) {                       /* steam://rungameid/... -> "steam" */
            n = 0;
            while (path[n] && path[n] != L':' && n < 63) { host[n] = path[n]; n++; }
        }
        host[n] = 0;
        u = w_to_u8(host);
        utf8_copy(title, 64, u);
        free(u);
        return 0;
    }
    {
        const wchar_t *base = wcsrchr(path, L'\\');
        wchar_t name[MAX_PATH];
        wchar_t *dot;
        char *u;
        icon96 ic;
        base = base ? base + 1 : path;
        wcsncpy(name, base, MAX_PATH - 1);
        name[MAX_PATH - 1] = 0;
        dot = wcsrchr(name, L'.');
        if (dot && dot != name) *dot = 0;
        u = w_to_u8(name);
        utf8_copy(title, 64, u);
        free(u);
        if (icon_from_file(path, &ic) == 0) icon_to_b64(&ic, icon_b64);
    }
    return GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES ? -1 : 0;
}
