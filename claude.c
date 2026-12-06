/* claude.c - consommation Claude : requetes HTTPS (WinHTTP) sur un fil a part, renouvellement du jeton
   de Claude Code comme le faisait le plugin Elgato. Le jeton n'est jamais journalise. */
#include <windows.h>
#include <winhttp.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "claude.h"
#include "winutil.h"

#define USAGE_URL  "https://api.anthropic.com/api/oauth/usage"
#define TOKEN_URL  "https://console.anthropic.com/v1/oauth/token"
#define BODY_MAX   (64 * 1024)
#define NET_MS     15000
#define SOON_MS    60000.0            /* jeton qui expire dans moins de 60 s : renouveler */
#define REFUSED_MS (15 * 60 * 1000.0) /* apres un refus, pas de nouvel essai avant 15 min */
#define WRITE_TRIES 5                 /* fichier tenu par un autre programme : nouvel essai toutes les 200 ms */
#define DRY_RESP   "{\"access_token\":\"x\",\"refresh_token\":\"y\",\"expires_in\":3600}"

static volatile LONG g_busy, g_stop;
static HANDLE g_thread;
static double g_refused_ms;           /* heure du dernier refus de renouvellement ; seul le fil y touche */

static double now_ms(void)
{
    FILETIME ft;
    ULARGE_INTEGER u;
    GetSystemTimeAsFileTime(&ft);
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    return (double)(u.QuadPart - 116444736000000000ULL) / 10000.0;
}

/* Echange HTTPS : 0 si une reponse est arrivee (statut dans *status, corps borne a BODY_MAX ;
   au-dela, statut 0), -1 si le reseau a echoue. */
static int https(const wchar_t *method, const char *url8, const wchar_t *headers, const char *body, DWORD blen,
                 char **out, size_t *olen, int *status)
{
    wchar_t *url = u8_to_w(url8), host[256], path[1024];
    URL_COMPONENTS uc;
    HINTERNET ses = NULL, con = NULL, req = NULL;
    DWORD st = 0, sz = sizeof st;
    char *buf = NULL;
    size_t n = 0;
    int rc = -1;
    *out = NULL;
    *olen = 0;
    *status = 0;
    memset(&uc, 0, sizeof uc);
    uc.dwStructSize = sizeof uc;
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 1024;
    if (!url || !WinHttpCrackUrl(url, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) goto out;
    ses = WinHttpOpen(L"DriverSD-Neo-Custom", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                      WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) goto out;
    WinHttpSetTimeouts(ses, NET_MS, NET_MS, NET_MS, NET_MS);
    con = WinHttpConnect(ses, host, uc.nPort, 0);
    if (con) req = WinHttpOpenRequest(con, method, path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                      WINHTTP_FLAG_SECURE);
    if (!req || !WinHttpSendRequest(req, headers, (DWORD)-1L, (LPVOID)body, blen, blen, 0)
        || !WinHttpReceiveResponse(req, NULL)
        || !WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &st, &sz, WINHTTP_NO_HEADER_INDEX))
        goto out;
    buf = (char *)malloc(BODY_MAX + 1);
    if (!buf) goto out;
    for (;;) {
        DWORD got = 0;
        if (!WinHttpReadData(req, buf + n, (DWORD)(BODY_MAX + 1 - n), &got)) goto out;
        if (got == 0) break;
        n += got;
        if (n > BODY_MAX) {                 /* plus long que prevu : reponse refusee */
            st = 0;
            n = 0;
            break;
        }
    }
    buf[n] = 0;
    *out = buf;
    *olen = n;
    *status = (int)st;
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

static claude_https_fn g_https = https;
static wchar_t g_test_path[MAX_PATH];

void claude_test_hooks(claude_https_fn fn, const wchar_t *creds_path)
{
    g_https = fn ? fn : https;
    g_test_path[0] = 0;
    if (creds_path) swprintf(g_test_path, MAX_PATH, L"%ls", creds_path);
    g_refused_ms = 0;
}

int claude_creds_path(wchar_t *out, size_t cap)
{
    PWSTR home = NULL;
    int n;
    if (FAILED(SHGetKnownFolderPath(&FOLDERID_Profile, 0, NULL, &home))) return -1;
    n = swprintf(out, cap, L"%ls\\.claude\\.credentials.json", home);
    CoTaskMemFree(home);
    return n > 0 && (size_t)n < cap ? 0 : -1;
}

int claude_write_creds(const wchar_t *path, const char *text)
{
    wchar_t tmp[MAX_PATH + 16];
    size_t len = strlen(text);
    DWORD put = 0;
    HANDLE h;
    BOOL ok;
    if (swprintf(tmp, MAX_PATH + 16, L"%ls.sdneo-tmp", path) < 0) return -1;
    h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return -1;
    ok = WriteFile(h, text, (DWORD)len, &put, NULL) && put == (DWORD)len && FlushFileBuffers(h);
    CloseHandle(h);
    /* ReplaceFileW garde les droits et les attributs du fichier d'origine */
    if (!ok || !ReplaceFileW(path, tmp, NULL, REPLACEFILE_IGNORE_MERGE_ERRORS, NULL, NULL)) {
        DeleteFileW(tmp);
        return -1;
    }
    return 0;
}

/* Jeton perime ou refuse : relire le fichier (Claude Code l'a peut-etre renouvele), sinon le renouveler. */
static int renew(const wchar_t *path, us_creds *c)
{
    double now = now_ms();
    size_t n = 0, rlen = 0;
    char *txt = file_read(path, &n), *body, *resp = NULL, *nt;
    us_creds f;
    int status = 0, rc, i;
    DWORD attr;
    if (!txt || us_parse_creds(txt, n, &f) != 0) {
        free(txt);
        return US_E_CREDS;
    }
    if (strcmp(f.access, c->access) != 0 && (f.expires_ms <= 0 || f.expires_ms - now > SOON_MS)) {
        *c = f;
        free(txt);
        return US_E_NONE;
    }
    if ((g_refused_ms > 0 && now - g_refused_ms < REFUSED_MS) || !f.refresh[0]) {
        free(txt);
        return US_E_EXPIRED;
    }
    /* Le serveur remplace le jeton de renouvellement : ne le demander que si le fichier pourra etre
       reecrit, sinon Claude Code perdrait sa connexion. */
    attr = GetFileAttributesW(path);
    nt = us_apply_refresh(txt, n, DRY_RESP, strlen(DRY_RESP), now);
    rc = nt != NULL;
    if (nt) SecureZeroMemory(nt, strlen(nt));
    free(nt);
    if (!rc || attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_READONLY)) {
        free(txt);
        return US_E_EXPIRED;
    }
    body = us_refresh_body(f.refresh);
    rc = body ? g_https(L"POST", TOKEN_URL, L"Content-Type: application/json\r\n", body, (DWORD)strlen(body),
                      &resp, &rlen, &status)
              : -1;
    if (body) SecureZeroMemory(body, strlen(body));
    free(body);
    if (rc != 0) {
        free(txt);
        return US_E_OFFLINE;
    }
    if (status != 200) {
        free(resp);
        free(txt);
        if (status >= 400 && status < 500) {
            g_refused_ms = now;
            return US_E_EXPIRED;
        }
        return US_E_HTTP;
    }
    nt = us_apply_refresh(txt, n, resp, rlen, now);
    SecureZeroMemory(resp, rlen);
    free(resp);
    free(txt);
    if (!nt) return US_E_EXPIRED;
    /* enregistrer d'abord, meme si le jeton depasse nos tampons : il sert aussi a Claude Code */
    for (i = 0; claude_write_creds(path, nt) != 0 && i < WRITE_TRIES; i++) Sleep(200);
    rc = us_parse_creds(nt, strlen(nt), &f);
    SecureZeroMemory(nt, strlen(nt));
    free(nt);
    if (rc != 0) return US_E_CREDS;
    *c = f;
    return US_E_NONE;
}

static int run(claude_result *r)
{
    wchar_t path[MAX_PATH], hdr[2200];
    us_creds c;
    size_t n = 0, blen = 0;
    char *txt, *body = NULL;
    int e, attempt, status = 0;
    memset(&c, 0, sizeof c);
    if (g_test_path[0]) swprintf(path, MAX_PATH, L"%ls", g_test_path);
    else if (claude_creds_path(path, MAX_PATH) != 0) return US_E_CREDS;
    txt = file_read(path, &n);
    e = txt ? us_parse_creds(txt, n, &c) : -1;
    free(txt);
    if (e != 0) return US_E_CREDS;
    if (c.expires_ms > 0 && c.expires_ms - now_ms() < SOON_MS && (e = renew(path, &c)) != US_E_NONE) return e;
    for (attempt = 0; attempt < 2; attempt++) {
        swprintf(hdr, 2200, L"Authorization: Bearer %hs\r\nanthropic-beta: oauth-2025-04-20\r\n", c.access);
        e = g_https(L"GET", USAGE_URL, hdr, NULL, 0, &body, &blen, &status);
        SecureZeroMemory(hdr, sizeof hdr);
        if (e != 0) return US_E_OFFLINE;
        if (status == 401) {
            free(body);
            body = NULL;
            if (attempt == 1) {             /* refuse meme apres renouvellement : pas d'autre essai avant 15 min */
                g_refused_ms = now_ms();
                return US_E_EXPIRED;
            }
            if ((e = renew(path, &c)) != US_E_NONE) return e;
            continue;
        }
        if (status == 429 || status != 200) {
            free(body);
            r->status = status;
            return status == 429 ? US_E_RATE : US_E_HTTP;
        }
        e = us_parse_usage(body, blen, &r->data) == 0 ? US_E_NONE : US_E_DATA;
        free(body);
        return e;
    }
    return US_E_EXPIRED;                    /* 401 meme apres renouvellement */
}

static DWORD WINAPI fetch_thread(LPVOID p)
{
    HWND notify = (HWND)p;
    claude_result *r = (claude_result *)calloc(1, sizeof *r);
    if (r) {
        r->err = run(r);
        if (g_stop || !PostMessageW(notify, WM_APP_CLAUDE_DONE, 0, (LPARAM)r)) free(r);
    }
    InterlockedExchange(&g_busy, 0);
    return 0;
}

int claude_fetch(HWND notify)
{
    if (g_stop) return -1;
    if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) return 1;
    if (g_thread) {                         /* fil precedent termine : sa poignee n'est plus utile */
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    g_thread = CreateThread(NULL, 0, fetch_thread, notify, 0, NULL);
    if (!g_thread) {
        InterlockedExchange(&g_busy, 0);
        return -1;
    }
    return 0;
}

void claude_shutdown(void)
{
    InterlockedExchange(&g_stop, 1);
    if (g_thread) {
        WaitForSingleObject(g_thread, 20000);
        CloseHandle(g_thread);
        g_thread = NULL;
    }
}
