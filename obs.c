/* obs.c - client obs-websocket 5 : un fil de gestion (connexion, envois), un fil de reception. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "obs.h"
#include "json.h"
#include "winutil.h"

#define MAX_WATCH 32
#define MAX_PENDING 16
#define MSG_MAX (4 * 1024 * 1024)

typedef struct req {
    char *json;
    char id[300];
    int slot;              /* page * 8 + touche, ou -1 */
    struct req *next;
} req;

static HWND g_notify;
static CRITICAL_SECTION g_lk;
static HANDLE g_mgr, g_rcv, g_work, g_quit;
static HINTERNET g_ses, g_con, g_ws;
static volatile LONG g_connected, g_dead;
static int g_want_connect, g_reconfig;
static char g_host[256] = "127.0.0.1", g_pwd[256];
static int g_port = 4455;
static obs_state g_st;
static req *g_head, *g_tail;
static char g_watch[MAX_WATCH][256];
static int g_watch_count;
static struct { char id[300]; int slot; } g_pending[MAX_PENDING];
static int g_lists_wanted;
static char *g_lists_scenes;

/* ---------- file d'attente ---------- */

static void push(const char *type, const char *id, const char *data, int slot)
{
    req *r = (req *)calloc(1, sizeof *r);
    if (!r) return;
    r->json = obs_request_msg(type, id, data);
    utf8_copy(r->id, sizeof r->id, id);
    r->slot = slot;
    if (!r->json) { free(r); return; }
    if (g_tail) g_tail->next = r; else g_head = r;
    g_tail = r;
}

static req *pop(void)
{
    req *r = g_head;
    if (r) { g_head = r->next; if (!g_head) g_tail = NULL; }
    return r;
}

static void post_error(int slot)
{
    if (slot >= 0) PostMessageW(g_notify, WM_APP_OBS_ERROR, (WPARAM)slot, 0);
}

static void post_lists_error(const char *msg)
{
    jbuf b;
    char *s;
    jb_init(&b);
    jb_obj_begin(&b);
    jb_key(&b, "t"); jb_str(&b, "obs.lists");
    jb_key(&b, "error"); jb_str(&b, msg);
    jb_obj_end(&b);
    s = jb_take(&b);
    jb_free(&b);
    if (s && !PostMessageW(g_notify, WM_APP_OBS_LISTS, 0, (LPARAM)s)) free(s);
}

/* ---------- WebSocket ---------- */

/* Recoit un message texte complet (fragments reassembles). Chaine allouee, ou NULL si ferme.
   patient : un delai de reception depasse n'est pas une fermeture (OBS peut rester muet longtemps). */
static char *ws_receive(HINTERNET ws, int patient)
{
    size_t cap = 16384, len = 0;
    char *buf = (char *)malloc(cap);
    for (;;) {
        DWORD got = 0, e;
        WINHTTP_WEB_SOCKET_BUFFER_TYPE type;
        if (!buf) return NULL;
        if (len + 4096 > cap) {
            char *nb;
            if (cap >= MSG_MAX) { free(buf); return NULL; }
            nb = (char *)realloc(buf, cap * 2);
            if (!nb) { free(buf); return NULL; }
            buf = nb;
            cap *= 2;
        }
        e = WinHttpWebSocketReceive(ws, buf + len, (DWORD)(cap - len - 1), &got, &type);
        if (e == ERROR_WINHTTP_TIMEOUT && patient) continue;
        if (e != NO_ERROR || type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
            free(buf);
            return NULL;
        }
        len += got;
        if (type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE || type == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE) {
            buf[len] = 0;
            return buf;
        }
    }
}

static int ws_send(const char *s)
{
    HINTERNET ws = g_ws;
    if (!ws || g_dead) return -1;
    return WinHttpWebSocketSend(ws, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, (void *)s, (DWORD)strlen(s))
           == NO_ERROR ? 0 : -1;
}

static void close_all(void)
{
    if (g_ws) { WinHttpCloseHandle(g_ws); g_ws = NULL; }
    if (g_con) { WinHttpCloseHandle(g_con); g_con = NULL; }
    if (g_ses) { WinHttpCloseHandle(g_ses); g_ses = NULL; }
}

/* Connexion et poignee de main (Hello, Identify, Identified). 0 ou -1. */
static int connect_obs(void)
{
    char host[256], pwd[256], salt[128], ch[128], auth[45];
    int port, needs = 0, rc = -1;
    wchar_t *whost;
    HINTERNET req_h = NULL;
    char *m = NULL, *id = NULL;

    EnterCriticalSection(&g_lk);
    memcpy(host, g_host, sizeof host);
    memcpy(pwd, g_pwd, sizeof pwd);
    port = g_port;
    LeaveCriticalSection(&g_lk);

    whost = u8_to_w(host);
    g_ses = WinHttpOpen(L"DriverSD-Neo Custom", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME,
                        WINHTTP_NO_PROXY_BYPASS, 0);
    if (g_ses) WinHttpSetTimeouts(g_ses, 2000, 2000, 2000, 2000);   /* poignee de main bornee a 2 s */
    if (g_ses && whost) g_con = WinHttpConnect(g_ses, whost, (INTERNET_PORT)port, 0);
    free(whost);
    if (g_con) req_h = WinHttpOpenRequest(g_con, L"GET", L"/", NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
    if (req_h) {   /* un service qui accepte sans repondre ne bloque pas plus de 2 s (la reception reste infinie) */
        DWORD ms = 2000;
        WinHttpSetOption(req_h, WINHTTP_OPTION_RECEIVE_RESPONSE_TIMEOUT, &ms, sizeof ms);
    }
    if (req_h && WinHttpSetOption(req_h, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, NULL, 0)
        && WinHttpSendRequest(req_h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, NULL, 0, 0, 0)
        && WinHttpReceiveResponse(req_h, NULL))
        g_ws = WinHttpWebSocketCompleteUpgrade(req_h, 0);
    if (req_h) WinHttpCloseHandle(req_h);
    if (!g_ws) goto out;

    m = ws_receive(g_ws, 0);
    if (!m || obs_parse_hello(m, strlen(m), &needs, salt, ch) != 0) goto out;
    if (needs && obs_auth(pwd, salt, ch, auth) != 0) goto out;
    id = obs_identify_msg(needs ? auth : NULL);
    if (!id || ws_send(id) != 0) goto out;
    free(m);
    m = ws_receive(g_ws, 0);                    /* Identified, ou fermeture si mot de passe refuse */
    if (m) {
        jval *v = json_parse(m, strlen(m));
        if (json_num(json_get(v, "op"), -1) == 2) rc = 0;
        json_free(v);
    }
    if (rc == 0) {   /* connecte : plus de delai de reception, OBS peut rester muet */
        DWORD inf = 0xFFFFFFFF;
        WinHttpSetOption(g_ws, WINHTTP_OPTION_RECEIVE_TIMEOUT, &inf, sizeof inf);
    }
out:
    SecureZeroMemory(pwd, sizeof pwd);
    free(m);
    free(id);
    if (rc != 0) close_all();
    return rc;
}

/* ---------- reception ---------- */

static void lists_response(const char *id, const jval *data)
{
    const jval *arr;
    jbuf b;
    size_t i;
    char *s;
    if (strcmp(id, "Lists:GetSceneList") == 0) {
        arr = json_get(data, "scenes");
        jb_init(&b);
        jb_arr_begin(&b);
        for (i = json_len(arr); i > 0; i--)     /* OBS liste les scenes du bas vers le haut */
            jb_str(&b, json_str(json_get(json_at(arr, i - 1), "sceneName"), ""));
        jb_arr_end(&b);
        free(g_lists_scenes);
        g_lists_scenes = jb_take(&b);
        jb_free(&b);
        return;
    }
    /* Lists:GetInputList : on envoie tout */
    arr = json_get(data, "inputs");
    jb_init(&b);
    jb_obj_begin(&b);
    jb_key(&b, "t"); jb_str(&b, "obs.lists");
    jb_key(&b, "scenes"); jb_raw(&b, g_lists_scenes ? g_lists_scenes : "[]");
    jb_key(&b, "inputs");
    jb_arr_begin(&b);
    for (i = 0; i < json_len(arr); i++) jb_str(&b, json_str(json_get(json_at(arr, i), "inputName"), ""));
    jb_arr_end(&b);
    jb_obj_end(&b);
    s = jb_take(&b);
    jb_free(&b);
    if (s && !PostMessageW(g_notify, WM_APP_OBS_LISTS, 0, (LPARAM)s)) free(s);
}

static void handle(const char *m)
{
    jval *v = json_parse(m, strlen(m));
    const jval *d = json_get(v, "d");
    int ch;
    if (json_num(json_get(v, "op"), -1) == 7) {
        const char *id = json_str(json_get(d, "requestId"), "");
        int ok = json_bool(json_get(json_get(d, "requestStatus"), "result"), 0), i;
        if (strncmp(id, "Lists:", 6) == 0) {
            if (ok) lists_response(id, json_get(d, "responseData"));
            else post_lists_error("OBS a refus\xC3\xA9 la demande de liste.");
        }
        EnterCriticalSection(&g_lk);
        for (i = 0; i < MAX_PENDING; i++)
            if (g_pending[i].id[0] && strcmp(g_pending[i].id, id) == 0) {
                if (!ok) post_error(g_pending[i].slot);
                g_pending[i].id[0] = 0;
                break;
            }
        LeaveCriticalSection(&g_lk);
    }
    json_free(v);
    EnterCriticalSection(&g_lk);
    ch = obs_apply(&g_st, m, strlen(m));
    LeaveCriticalSection(&g_lk);
    if (ch > 0) PostMessageW(g_notify, WM_APP_OBS_CHANGED, (WPARAM)ch, 0);
}

static DWORD WINAPI receiver(LPVOID unused)
{
    char *m;
    (void)unused;
    while ((m = ws_receive(g_ws, 1)) != NULL) {
        handle(m);
        free(m);
    }
    InterlockedExchange(&g_dead, 1);
    SetEvent(g_work);
    return 0;
}

/* ---------- gestion ---------- */

static void disconnect(void)
{
    req *r;
    int i;
    /* Shutdown envoie la trame de fermeture sans attendre celle d'OBS ; fermer les poignees
       debloque la reception en cours. */
    if (g_ws && !g_dead) WinHttpWebSocketShutdown(g_ws, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, NULL, 0);
    close_all();
    if (g_rcv) { WaitForSingleObject(g_rcv, INFINITE); CloseHandle(g_rcv); g_rcv = NULL; }
    EnterCriticalSection(&g_lk);
    InterlockedExchange(&g_connected, 0);
    obs_state_reset(&g_st);
    for (i = 0; i < MAX_PENDING; i++) g_pending[i].id[0] = 0;
    while ((r = pop()) != NULL) { post_error(r->slot); free(r->json); free(r); }
    LeaveCriticalSection(&g_lk);
    PostMessageW(g_notify, WM_APP_OBS_CHANGED, 0xFF, 0);
}

static void after_connect(void)
{
    int i;
    EnterCriticalSection(&g_lk);
    push("GetSceneList", "GetSceneList", NULL, -1);
    push("GetRecordStatus", "GetRecordStatus", NULL, -1);
    push("GetStreamStatus", "GetStreamStatus", NULL, -1);
    for (i = 0; i < g_watch_count; i++) {
        char id[300], data[300];
        jbuf b;
        char *d;
        snprintf(id, sizeof id, "GetInputMute:%s", g_watch[i]);
        jb_init(&b); jb_obj_begin(&b); jb_key(&b, "inputName"); jb_str(&b, g_watch[i]); jb_obj_end(&b);
        d = jb_take(&b); jb_free(&b);
        if (d) { utf8_copy(data, sizeof data, d); free(d); push("GetInputMute", id, data, -1); }
    }
    LeaveCriticalSection(&g_lk);
}

static DWORD WINAPI manager(LPVOID unused)
{
    HANDLE waits[2];
    (void)unused;
    waits[0] = g_quit;
    waits[1] = g_work;
    for (;;) {
        int want, reconfig;
        req *r;
        if (WaitForMultipleObjects(2, waits, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) break;
        EnterCriticalSection(&g_lk);
        reconfig = g_reconfig;
        g_reconfig = 0;
        want = g_want_connect || g_head || g_lists_wanted;
        LeaveCriticalSection(&g_lk);
        if (g_connected && (g_dead || reconfig)) disconnect();
        if (!g_connected && want) {
            InterlockedExchange(&g_dead, 0);
            if (connect_obs() == 0) {
                InterlockedExchange(&g_connected, 1);
                g_rcv = CreateThread(NULL, 0, receiver, NULL, 0, NULL);
                PostMessageW(g_notify, WM_APP_OBS_CHANGED, 0xFF, 0);
                after_connect();
            } else {
                EnterCriticalSection(&g_lk);
                while ((r = pop()) != NULL) { post_error(r->slot); free(r->json); free(r); }
                if (g_lists_wanted)
                    post_lists_error("OBS injoignable : v\xC3\xA9rifie qu'OBS est ouvert, que son serveur WebSocket "
                                     "est activ\xC3\xA9 (menu Outils), puis l'adresse et le mot de passe.");
                g_lists_wanted = 0;
                LeaveCriticalSection(&g_lk);
            }
            EnterCriticalSection(&g_lk);
            g_want_connect = 0;
            LeaveCriticalSection(&g_lk);
        }
        if (g_connected) {
            EnterCriticalSection(&g_lk);
            if (g_lists_wanted) {
                push("GetSceneList", "Lists:GetSceneList", NULL, -1);
                push("GetInputList", "Lists:GetInputList", NULL, -1);
                g_lists_wanted = 0;
            }
            LeaveCriticalSection(&g_lk);
            for (;;) {
                int i;
                EnterCriticalSection(&g_lk);
                r = pop();
                if (r && r->slot >= 0)
                    for (i = 0; i < MAX_PENDING; i++)
                        if (!g_pending[i].id[0]) {
                            memcpy(g_pending[i].id, r->id, sizeof r->id);
                            g_pending[i].slot = r->slot;
                            break;
                        }
                LeaveCriticalSection(&g_lk);
                if (!r) break;
                if (ws_send(r->json) != 0) post_error(r->slot);
                free(r->json);
                free(r);
            }
        }
    }
    if (g_connected) disconnect();
    return 0;
}

/* ---------- interface ---------- */

void obs_init(HWND notify)
{
    g_notify = notify;
    InitializeCriticalSection(&g_lk);
    g_work = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_quit = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_mgr = CreateThread(NULL, 0, manager, NULL, 0, NULL);
}

void obs_shutdown(void)
{
    if (!g_mgr) return;
    SetEvent(g_quit);
    WaitForSingleObject(g_mgr, 5000);
    CloseHandle(g_mgr);
    g_mgr = NULL;
}

void obs_configure(const char *host, int port, const char *password)
{
    EnterCriticalSection(&g_lk);
    utf8_copy(g_host, sizeof g_host, host && *host ? host : "127.0.0.1");
    g_port = port > 0 && port < 65536 ? port : 4455;
    utf8_copy(g_pwd, sizeof g_pwd, password ? password : "");
    g_reconfig = 1;
    LeaveCriticalSection(&g_lk);
    SetEvent(g_work);
}

void obs_connect_async(void)
{
    EnterCriticalSection(&g_lk);
    g_want_connect = 1;
    LeaveCriticalSection(&g_lk);
    SetEvent(g_work);
}

void obs_press(obs_op op, const char *name, int page, int key)
{
    char id[300], data[300] = "";
    const char *type = op == OBS_SCENE ? "SetCurrentProgramScene" : op == OBS_RECORD ? "ToggleRecord"
                     : op == OBS_STREAM ? "ToggleStream" : "ToggleInputMute";
    if (op == OBS_SCENE || op == OBS_MUTE) {
        jbuf b;
        char *d;
        jb_init(&b);
        jb_obj_begin(&b);
        jb_key(&b, op == OBS_SCENE ? "sceneName" : "inputName");
        jb_str(&b, name ? name : "");
        jb_obj_end(&b);
        d = jb_take(&b);
        jb_free(&b);
        if (d) { utf8_copy(data, sizeof data, d); free(d); }
        snprintf(id, sizeof id, "%s:%s", type, name ? name : "");
    } else {
        snprintf(id, sizeof id, "%s", type);
    }
    EnterCriticalSection(&g_lk);
    push(type, id, data[0] ? data : NULL, page * 8 + key);
    LeaveCriticalSection(&g_lk);
    SetEvent(g_work);
}

void obs_watch_input(const char *name)
{
    int i, found = 0;
    if (!name || !*name) return;
    EnterCriticalSection(&g_lk);
    for (i = 0; i < g_watch_count; i++) if (strcmp(g_watch[i], name) == 0) found = 1;
    if (!found && g_watch_count < MAX_WATCH) {
        utf8_copy(g_watch[g_watch_count++], sizeof g_watch[0], name);
        if (g_connected) {
            char id[300];
            jbuf b;
            char *d;
            snprintf(id, sizeof id, "GetInputMute:%s", name);
            jb_init(&b); jb_obj_begin(&b); jb_key(&b, "inputName"); jb_str(&b, name); jb_obj_end(&b);
            d = jb_take(&b); jb_free(&b);
            if (d) { push("GetInputMute", id, d, -1); free(d); }
        }
    }
    LeaveCriticalSection(&g_lk);
    SetEvent(g_work);
}

void obs_request_lists(void)
{
    EnterCriticalSection(&g_lk);
    g_lists_wanted = 1;
    LeaveCriticalSection(&g_lk);
    SetEvent(g_work);
}

int obs_connected(void)
{
    return g_connected != 0;
}

void obs_copy_state(obs_state *out)
{
    EnterCriticalSection(&g_lk);
    *out = g_st;
    LeaveCriticalSection(&g_lk);
}
