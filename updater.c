/* updater.c - voir updater.h. */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include "updater.h"
#include <winhttp.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "winutil.h"

#define API_MAX (2u * 1024 * 1024)

/* GET en https. 0 et corps alloue (borne a maxlen) ; -1 reseau ou corps trop long ; -2 statut different de 200. */
static int http_get(const char *url8, const wchar_t *headers, size_t maxlen, unsigned char **body, size_t *len)
{
    wchar_t *url = u8_to_w(url8), host[256], path[2048];
    URL_COMPONENTS uc;
    HINTERNET ses = NULL, con = NULL, req = NULL;
    DWORD status = 0, sz = sizeof status;
    unsigned char *buf = NULL;
    size_t n = 0;
    int rc = -1;
    *body = NULL;
    *len = 0;
    memset(&uc, 0, sizeof uc);
    uc.dwStructSize = sizeof uc;
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2048;
    if (!url || !WinHttpCrackUrl(url, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) goto out;
    ses = WinHttpOpen(L"DriverSD-Neo-Custom", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                      WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) goto out;
    WinHttpSetTimeouts(ses, 10000, 10000, 10000, 10000);
    con = WinHttpConnect(ses, host, uc.nPort, 0);
    if (con) req = WinHttpOpenRequest(con, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                      WINHTTP_FLAG_SECURE);
    if (!req || !WinHttpSendRequest(req, headers ? headers : WINHTTP_NO_ADDITIONAL_HEADERS, headers ? (DWORD)-1L : 0,
                                    WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
        || !WinHttpReceiveResponse(req, NULL))
        goto out;
    if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                             &status, &sz, WINHTTP_NO_HEADER_INDEX) || status != 200) {
        rc = -2;
        goto out;
    }
    buf = (unsigned char *)malloc(maxlen + 1);
    if (!buf) goto out;
    for (;;) {
        DWORD got = 0;
        if (!WinHttpReadData(req, buf + n, (DWORD)(maxlen + 1 - n), &got)) goto out;
        if (got == 0) break;
        n += got;
        if (n > maxlen) goto out;   /* plus long que prevu : refuse */
    }
    *body = buf;
    *len = n;
    buf = NULL;
    rc = 0;
out:
    free(buf);
    if (req) WinHttpCloseHandle(req);
    if (con) WinHttpCloseHandle(con);
    if (ses) WinHttpCloseHandle(ses);
    free(url);
    return rc;
}

int upd_fetch_latest(upd_info *out)
{
    unsigned char *body = NULL;
    size_t n = 0;
    int rc = http_get(UPD_API, L"Accept: application/vnd.github+json\r\n", API_MAX, &body, &n);
    if (rc == 0 && upd_parse_release((const char *)body, n, out) != 0) rc = -3;
    free(body);
    return rc;
}

int upd_download(const upd_info *info, unsigned char **data, size_t *len)
{
    int rc = http_get(info->url, NULL, info->size, data, len);
    if (rc == 0 && upd_verify(*data, *len, info) != 0) {
        free(*data);
        *data = NULL;
        *len = 0;
        rc = -3;
    }
    return rc;
}

int upd_place(const wchar_t *exe, const unsigned char *data, size_t len, const wchar_t *fallback_dir,
              wchar_t *out, size_t outcap)
{
    wchar_t tmp[MAX_PATH + 8], old[MAX_PATH + 8], dest[MAX_PATH + 32];
    swprintf(tmp, MAX_PATH + 8, L"%ls.new", exe);
    if (file_write(tmp, data, len) == 0) {     /* dossier accessible : remplacement en place */
        swprintf(old, MAX_PATH + 8, L"%ls.old", exe);
        if (!MoveFileExW(exe, old, MOVEFILE_REPLACE_EXISTING)) {
            DeleteFileW(tmp);
            return -1;
        }
        if (!MoveFileExW(tmp, exe, 0)) {
            MoveFileExW(old, exe, 0);           /* on remet l'ancien */
            DeleteFileW(tmp);
            return -1;
        }
        if (wcslen(exe) >= outcap) return -1;
        wcscpy(out, exe);
        return 0;
    }
    /* dossier protege ou absent : dossier de secours de l'utilisateur */
    if (SHCreateDirectoryExW(NULL, fallback_dir, NULL) != ERROR_SUCCESS && GetLastError() != ERROR_ALREADY_EXISTS
        && GetFileAttributesW(fallback_dir) == INVALID_FILE_ATTRIBUTES)
        return -1;
    swprintf(dest, MAX_PATH + 32, L"%ls\\DriverSD-Neo-Custom.exe", fallback_dir);
    swprintf(tmp, MAX_PATH + 8, L"%ls.new", dest);
    if (file_write(tmp, data, len) != 0) return -1;
    if (!MoveFileExW(tmp, dest, MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp);
        return -1;
    }
    if (wcslen(dest) >= outcap) return -1;
    wcscpy(out, dest);
    return 0;
}

/* ---------- fils ---------- */

typedef struct {
    HWND hwnd;
    char current[32];
    upd_info info;
} job;

static void post_error(HWND h, const char *msg)
{
    char *m = _strdup(msg);
    if (!m || !PostMessageW(h, WM_APP_UPDATE_DONE, 1, (LPARAM)m)) free(m);
}

static DWORD WINAPI check_thread(LPVOID p)
{
    job *j = (job *)p;
    upd_info *i = (upd_info *)malloc(sizeof *i);
    int ok = i && upd_fetch_latest(i) == 0;
    if (ok && ver_cmp(i->version, j->current) > 0) {
        if (!PostMessageW(j->hwnd, WM_APP_UPDATE, UPD_CHECK_DONE, (LPARAM)i)) free(i);
    } else {
        free(i);
        PostMessageW(j->hwnd, WM_APP_UPDATE, ok ? UPD_CHECK_DONE : UPD_CHECK_FAILED, 0);
    }
    free(j);
    return 0;
}

static DWORD WINAPI install_thread(LPVOID p)
{
    job *j = (job *)p;
    unsigned char *data = NULL;
    size_t len = 0;
    wchar_t exe[MAX_PATH], fb[MAX_PATH], out[MAX_PATH], local[MAX_PATH];
    int rc = upd_download(&j->info, &data, &len);
    if (rc == -3) {
        post_error(j->hwnd, "Mise \xC3\xA0 jour refus\xC3\xA9" "e : le fichier t\xC3\xA9l\xC3\xA9" "charg\xC3\xA9 ne correspond pas \xC3\xA0 celui publi\xC3\xA9.");
    } else if (rc != 0) {
        post_error(j->hwnd, "T\xC3\xA9l\xC3\xA9" "chargement impossible : v\xC3\xA9rifie la connexion, puis r\xC3\xA9" "essaie.");
    } else {
        DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);
        DWORD m = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
        if (n == 0 || n >= MAX_PATH || m == 0 || m >= MAX_PATH - 40) {
            post_error(j->hwnd, "Installation impossible : chemin de l'appli introuvable.");
        } else {
            swprintf(fb, MAX_PATH, L"%ls\\Programs\\DriverSD-Neo Custom", local);
            if (upd_place(exe, data, len, fb, out, MAX_PATH) != 0) {
                post_error(j->hwnd, "Installation impossible : le dossier de l'appli n'est pas accessible en \xC3\xA9" "criture.");
            } else {
                wchar_t *w = _wcsdup(out);
                if (!w || !PostMessageW(j->hwnd, WM_APP_UPDATE_DONE, 0, (LPARAM)w)) free(w);
            }
        }
    }
    free(data);
    free(j);
    return 0;
}

static int start(LPTHREAD_START_ROUTINE fn, HWND notify, const char *current, const upd_info *info)
{
    job *j = (job *)calloc(1, sizeof *j);
    HANDLE t;
    if (!j) return -1;
    j->hwnd = notify;
    if (current) snprintf(j->current, sizeof j->current, "%s", current);
    if (info) j->info = *info;
    t = CreateThread(NULL, 0, fn, j, 0, NULL);
    if (!t) {
        free(j);
        return -1;
    }
    CloseHandle(t);
    return 0;
}

int upd_check_async(HWND notify, const char *current) { return start(check_thread, notify, current, NULL); }
void upd_install_async(HWND notify, const upd_info *info) { start(install_thread, notify, NULL, info); }

int upd_claim_run(const wchar_t *key, const wchar_t *value)
{
    wchar_t exe[MAX_PATH], cmd[MAX_PATH + 3];
    DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);
    HKEY k;
    LONG r;
    if (n == 0 || n >= MAX_PATH) return -1;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &k) != ERROR_SUCCESS) return 0;
    if (RegQueryValueExW(k, value, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) {
        RegCloseKey(k);
        return 0;
    }
    swprintf(cmd, MAX_PATH + 3, L"\"%ls\"", exe);
    r = RegSetValueExW(k, value, 0, REG_SZ, (const BYTE *)cmd, (DWORD)((wcslen(cmd) + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
    return r == ERROR_SUCCESS ? 1 : -1;
}
