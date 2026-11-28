/* plugins.c - plugins installes dans %APPDATA%\DriverSD-Neo Custom\plugins\<id>\. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plugins.h"
#include "winutil.h"
#include "json.h"
#include "b64.h"
#include "model.h"

#define MAX_PLUGINS 32
#define OUT_KEEP (64 * 1024)

typedef struct {
    pl_manifest m;
    wchar_t dir[MAX_PATH];
} installed;

static installed g_pl[MAX_PLUGINS];
static int g_count;

/* ---------- utilitaires fichiers ---------- */

static void rmtree(const wchar_t *path)
{
    wchar_t pat[MAX_PATH], child[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    swprintf(pat, MAX_PATH, L"%ls\\*", path);
    h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            swprintf(child, MAX_PATH, L"%ls\\%ls", path, fd.cFileName);
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
                rmtree(child);
            else {
                SetFileAttributesW(child, FILE_ATTRIBUTE_NORMAL);
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) RemoveDirectoryW(child);
                else DeleteFileW(child);
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(path);
}

static int is_dir(const wchar_t *p)
{
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static int is_file(const wchar_t *p)
{
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* Chemin relatif (UTF-8, / ou \) sous base. */
static void rel_path(wchar_t *out, const wchar_t *base, const char *rel)
{
    wchar_t *w = u8_to_w(rel), *p;
    swprintf(out, MAX_PATH, L"%ls\\%ls", base, w ? w : L"");
    free(w);
    for (p = out; *p; p++) if (*p == L'/') *p = L'\\';
}

static int read_manifest(const wchar_t *pdir, pl_manifest *m, char *err, size_t errlen)
{
    wchar_t mf[MAX_PATH];
    size_t len = 0;
    char *s;
    int rc;
    swprintf(mf, MAX_PATH, L"%ls\\plugin.json", pdir);
    s = file_read(mf, &len);
    if (!s) {
        if (err) snprintf(err, errlen, "plugin.json introuvable dans l'archive.");
        memset(m, 0, sizeof *m);
        return -1;
    }
    rc = pl_parse(m, s, len, err, errlen);
    free(s);
    return rc;
}

/* ---------- plugins installes ---------- */

static void unload_all(void)
{
    int i;
    for (i = 0; i < g_count; i++) pl_free(&g_pl[i].m);
    g_count = 0;
}

int plugins_load_all(const wchar_t *dir)
{
    wchar_t pat[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    unload_all();
    swprintf(pat, MAX_PATH, L"%ls\\plugins\\*", dir);
    h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        installed *p;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        if (g_count >= MAX_PLUGINS) break;
        p = &g_pl[g_count];
        swprintf(p->dir, MAX_PATH, L"%ls\\plugins\\%ls", dir, fd.cFileName);
        if (read_manifest(p->dir, &p->m, NULL, 0) == 0) g_count++;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return g_count;
}

static installed *find(const char *id)
{
    int i;
    for (i = 0; id && i < g_count; i++)
        if (strcmp(g_pl[i].m.id, id) == 0) return &g_pl[i];
    return NULL;
}

const pl_manifest *plugins_find(const char *id)
{
    installed *p = find(id);
    return p ? &p->m : NULL;
}

const pl_action *plugins_action(const char *id, const char *action, wchar_t plugin_dir[MAX_PATH])
{
    installed *p = find(id);
    int i;
    if (!p) return NULL;
    for (i = 0; i < p->m.action_count; i++)
        if (strcmp(p->m.actions[i].id, action) == 0) {
            if (plugin_dir) wcscpy(plugin_dir, p->dir);
            return &p->m.actions[i];
        }
    return NULL;
}

static void icon_url(jbuf *b, const wchar_t *pdir, const char *rel)
{
    wchar_t path[MAX_PATH];
    size_t n = 0, cap;
    char *raw, *url;
    const char *dot = strrchr(rel, '.');
    const char *mime = dot && (_stricmp(dot, ".jpg") == 0 || _stricmp(dot, ".jpeg") == 0) ? "image/jpeg" : "image/png";
    if (!rel[0]) { jb_null(b); return; }
    rel_path(path, pdir, rel);
    raw = file_read(path, &n);
    if (!raw) { jb_null(b); return; }
    cap = 32 + (n + 2) / 3 * 4 + 1;
    url = (char *)malloc(cap);
    if (url) {
        int pre = snprintf(url, cap, "data:%s;base64,", mime);
        b64_encode((unsigned char *)raw, n, url + pre, cap - (size_t)pre);
        jb_str(b, url);
        free(url);
    } else {
        jb_null(b);
    }
    free(raw);
}

char *plugins_summary_json(void)
{
    jbuf b;
    int i, a;
    char *s;
    jb_init(&b);
    jb_arr_begin(&b);
    for (i = 0; i < g_count; i++) {
        const pl_manifest *m = &g_pl[i].m;
        jb_obj_begin(&b);
        jb_key(&b, "id"); jb_str(&b, m->id);
        jb_key(&b, "name"); jb_str(&b, m->name);
        jb_key(&b, "version"); jb_str(&b, m->version);
        jb_key(&b, "author"); jb_str(&b, m->author);
        jb_key(&b, "actions");
        jb_arr_begin(&b);
        for (a = 0; a < m->action_count; a++) {
            const pl_action *ac = &m->actions[a];
            jb_obj_begin(&b);
            jb_key(&b, "id"); jb_str(&b, ac->id);
            jb_key(&b, "name"); jb_str(&b, ac->name);
            jb_key(&b, "description"); jb_str(&b, ac->desc);
            jb_key(&b, "icon"); icon_url(&b, g_pl[i].dir, ac->icon[0] ? ac->icon : ac->states[0].image);
            jb_obj_end(&b);
        }
        jb_arr_end(&b);
        jb_obj_end(&b);
    }
    jb_arr_end(&b);
    s = jb_take(&b);
    jb_free(&b);
    return s;
}

/* ---------- installation ---------- */

static int run_wait(wchar_t *cmd, DWORD timeout_ms, DWORD *code)
{
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) return -1;
    if (WaitForSingleObject(pi.hProcess, timeout_ms) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 1);
    GetExitCodeProcess(pi.hProcess, code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}

/* Le dossier qui contient plugin.json : la racine, ou son unique sous-dossier. */
static int plugin_root(const wchar_t *base, wchar_t out[MAX_PATH])
{
    wchar_t probe[MAX_PATH], pat[MAX_PATH], only[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    int dirs = 0, files = 0;
    swprintf(probe, MAX_PATH, L"%ls\\plugin.json", base);
    if (is_file(probe)) { wcscpy(out, base); return 0; }
    swprintf(pat, MAX_PATH, L"%ls\\*", base);
    h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return -1;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            dirs++;
            swprintf(only, MAX_PATH, L"%ls\\%ls", base, fd.cFileName);
        } else {
            files++;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (dirs != 1 || files != 0) return -1;
    swprintf(probe, MAX_PATH, L"%ls\\plugin.json", only);
    if (!is_file(probe)) return -1;
    wcscpy(out, only);
    return 0;
}

static int check_files(const pl_manifest *m, const wchar_t *root, char *err, size_t errlen)
{
    wchar_t path[MAX_PATH];
    int a, s, i;
    for (a = 0; a < m->action_count; a++) {
        const pl_action *ac = &m->actions[a];
        if (ac->icon[0]) {
            rel_path(path, root, ac->icon);
            if (!is_file(path)) { snprintf(err, errlen, "Fichier manquant : %s", ac->icon); return -1; }
        }
        for (s = 0; s < ac->state_count; s++) {
            rel_path(path, root, ac->states[s].image);
            if (!is_file(path)) { snprintf(err, errlen, "Fichier manquant : %s", ac->states[s].image); return -1; }
        }
        for (i = 0; i < ac->argc; i++) {
            const char *arg = ac->argv[i];
            if (strncmp(arg, "{plugin}", 8) == 0 && (arg[8] == '\\' || arg[8] == '/')) {
                if (!pl_path_safe(arg + 9)) { snprintf(err, errlen, "Chemin refus\xC3\xA9 : %s", arg); return -1; }
                rel_path(path, root, arg + 9);
                if (!is_file(path)) { snprintf(err, errlen, "Fichier manquant : %s", arg + 9); return -1; }
            }
        }
    }
    return 0;
}

int plugins_stage_zip(const wchar_t *dir, const wchar_t *zip, pl_manifest *m, wchar_t staging[MAX_PATH],
                      char *err, size_t errlen)
{
    wchar_t base[MAX_PATH], sys[MAX_PATH], cmd[2048], root[MAX_PATH];
    DWORD code = 1;
    memset(m, 0, sizeof *m);
    err[0] = 0;
    swprintf(base, MAX_PATH, L"%ls\\staging", dir);
    CreateDirectoryW(base, NULL);
    swprintf(base, MAX_PATH, L"%ls\\staging\\%llu", dir, (unsigned long long)GetTickCount64());
    rmtree(base);
    if (!CreateDirectoryW(base, NULL)) { snprintf(err, errlen, "Impossible de pr\xC3\xA9parer l'installation."); return -1; }
    GetSystemDirectoryW(sys, MAX_PATH);
    swprintf(cmd, 2048, L"\"%ls\\tar.exe\" -xf \"%ls\" -C \"%ls\"", sys, zip, base);
    if (run_wait(cmd, 60000, &code) != 0 || code != 0) {
        snprintf(err, errlen, "Archive illisible : ce n'est pas un plug-in au format .zip.");
        rmtree(base);
        return -1;
    }
    if (plugin_root(base, root) != 0) {
        snprintf(err, errlen, "plugin.json introuvable dans l'archive.");
        rmtree(base);
        return -1;
    }
    if (read_manifest(root, m, err, errlen) != 0 || check_files(m, root, err, errlen) != 0) {
        pl_free(m);
        rmtree(base);
        return -1;
    }
    wcscpy(staging, root);
    return 0;
}

int plugins_commit(const wchar_t *dir, const wchar_t *staging, const char *id)
{
    wchar_t target[MAX_PATH], old[MAX_PATH], stg[MAX_PATH];
    wchar_t *wid;
    int rc = 0;
    if (!pl_id_safe(id)) return -1;
    wid = u8_to_w(id);
    swprintf(target, MAX_PATH, L"%ls\\plugins", dir);
    CreateDirectoryW(target, NULL);
    swprintf(target, MAX_PATH, L"%ls\\plugins\\%ls", dir, wid ? wid : L"");
    free(wid);
    if (is_dir(target)) {
        swprintf(old, MAX_PATH, L"%ls.ancien", target);
        rmtree(old);
        if (!MoveFileExW(target, old, 0)) return -1;
        rmtree(old);
    }
    if (!MoveFileExW(staging, target, 0)) rc = -1;
    swprintf(stg, MAX_PATH, L"%ls\\staging", dir);
    rmtree(stg);
    plugins_load_all(dir);
    return rc;
}

int plugins_uninstall(const wchar_t *dir, const char *id)
{
    wchar_t target[MAX_PATH];
    wchar_t *wid;
    if (!pl_id_safe(id) || !find(id)) return -1;
    wid = u8_to_w(id);
    swprintf(target, MAX_PATH, L"%ls\\plugins\\%ls", dir, wid ? wid : L"");
    free(wid);
    rmtree(target);
    plugins_load_all(dir);
    return is_dir(target) ? -1 : 0;
}

/* ---------- ligne de commande ---------- */

/* Ajoute un argument cite selon les regles de CommandLineToArgvW. */
static void put_w(wchar_t *out, size_t cap, size_t *n, wchar_t c, size_t times)
{
    while (times-- && *n + 1 < cap) out[(*n)++] = c;
    out[*n] = 0;
}

static void quote_arg(wchar_t *out, size_t cap, const wchar_t *arg)
{
    size_t n = wcslen(out);
    const wchar_t *p = arg;
    if (n) put_w(out, cap, &n, L' ', 1);
    if (*arg && !wcspbrk(arg, L" \t\"")) {
        for (; *p; p++) put_w(out, cap, &n, *p, 1);
        return;
    }
    put_w(out, cap, &n, L'"', 1);
    for (;; p++) {
        size_t bs = 0;
        while (*p == L'\\') { p++; bs++; }
        if (*p == 0) { put_w(out, cap, &n, L'\\', bs * 2); break; }
        if (*p == L'"') { put_w(out, cap, &n, L'\\', bs * 2 + 1); put_w(out, cap, &n, L'"', 1); }
        else { put_w(out, cap, &n, L'\\', bs); put_w(out, cap, &n, *p, 1); }
    }
    put_w(out, cap, &n, L'"', 1);
}

static wchar_t *build_cmd(const pl_action *a, const wchar_t *plugin_dir)
{
    size_t cap = 8192;
    wchar_t *cmd = (wchar_t *)calloc(cap, sizeof *cmd);
    char *dir8 = w_to_u8(plugin_dir);
    int i;
    if (!cmd || !dir8) { free(cmd); free(dir8); return NULL; }
    for (i = 0; i < a->argc; i++) {
        char *e = pl_expand(a->argv[i], dir8);
        wchar_t *w = u8_to_w(e);
        if (w) quote_arg(cmd, cap, w);
        free(w);
        free(e);
    }
    free(dir8);
    return cmd;
}

char *plugins_command_line(const pl_action *a, const wchar_t *plugin_dir)
{
    wchar_t *cmd = build_cmd(a, plugin_dir);
    char *s = w_to_u8(cmd);
    free(cmd);
    return s;
}

/* ---------- execution ---------- */

struct plrun {
    HWND notify;
    int page, key;
    HANDLE thread, kill, process, job, out_rd;
    DWORD timeout_ms;
    pl_action states;      /* copie des noms d'etats (argv non utilise) */
    char *out;
    size_t out_len;
};

static DWORD WINAPI reader(LPVOID p)
{
    plrun *r = (plrun *)p;
    char buf[4096];
    DWORD got;
    while (ReadFile(r->out_rd, buf, sizeof buf, &got, NULL) && got) {
        if (r->out_len + got > OUT_KEEP) {            /* garde les derniers octets */
            size_t drop = r->out_len + got - OUT_KEEP;
            if (drop > r->out_len) drop = r->out_len;
            memmove(r->out, r->out + drop, r->out_len - drop);
            r->out_len -= drop;
        }
        if (got > OUT_KEEP) got = OUT_KEEP;
        memcpy(r->out + r->out_len, buf, got);
        r->out_len += got;
    }
    return 0;
}

static DWORD WINAPI monitor(LPVOID p)
{
    plrun *r = (plrun *)p;
    HANDLE waits[2] = { r->process, r->kill };
    HANDLE rd = CreateThread(NULL, 0, reader, r, 0, NULL);
    plresult *res = (plresult *)calloc(1, sizeof *res);
    DWORD w = WaitForMultipleObjects(2, waits, FALSE, r->timeout_ms), code = 0;
    int error = 0;
    if (w == WAIT_OBJECT_0) {
        GetExitCodeProcess(r->process, &code);
        error = code ? 1 : 0;
    } else {
        TerminateJobObject(r->job, 1);
        error = w == WAIT_OBJECT_0 + 1 ? 3 : 2;
    }
    /* un enfant qui aurait herite de la sortie ne doit pas bloquer la lecture */
    if (rd && WaitForSingleObject(rd, 1000) == WAIT_TIMEOUT) {
        CancelSynchronousIo(rd);
        WaitForSingleObject(rd, 1000);
    }
    if (rd) CloseHandle(rd);
    if (res) {
        res->page = r->page;
        res->key = r->key;
        res->error = error;
        res->run = r;
        res->state = error ? 0 : pl_state_from_output(&r->states, r->out, r->out_len);
        if (!PostMessageW(r->notify, WM_APP_PLUGIN_DONE, 0, (LPARAM)res)) free(res);
    }
    return 0;
}

int plugins_run(const char *id, const char *action, HWND notify, int page, int key, plrun **out)
{
    wchar_t pdir[MAX_PATH];
    const pl_action *a = plugins_action(id, action, pdir);
    plrun *r;
    wchar_t *cmd;
    SECURITY_ATTRIBUTES sa;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    HANDLE out_wr = NULL, nul;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim;

    *out = NULL;
    if (!a) return -1;
    r = (plrun *)calloc(1, sizeof *r);
    cmd = build_cmd(a, pdir);
    if (!r || !cmd) { free(r); free(cmd); return -1; }
    r->notify = notify;
    r->page = page;
    r->key = key;
    r->timeout_ms = (DWORD)a->timeout_s * 1000;
    memcpy(r->states.states, a->states, sizeof a->states);
    r->states.state_count = a->state_count;
    r->out = (char *)malloc(OUT_KEEP);
    r->kill = CreateEventW(NULL, TRUE, FALSE, NULL);
    r->job = CreateJobObjectW(NULL, NULL);
    memset(&lim, 0, sizeof lim);
    SetInformationJobObject(r->job, JobObjectExtendedLimitInformation, &lim, sizeof lim);

    sa.nLength = sizeof sa;
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;
    nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    if (!r->out || !r->kill || !r->job || !CreatePipe(&r->out_rd, &out_wr, &sa, 0)) goto fail;
    SetHandleInformation(r->out_rd, HANDLE_FLAG_INHERIT, 0);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul;
    si.hStdOutput = out_wr;
    si.hStdError = out_wr;
    if (!CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, pdir, &si, &pi))
        goto fail;
    AssignProcessToJobObject(r->job, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    CloseHandle(out_wr);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    r->process = pi.hProcess;
    free(cmd);
    r->thread = CreateThread(NULL, 0, monitor, r, 0, NULL);
    if (!r->thread) {
        TerminateJobObject(r->job, 1);
        plugins_free_run(r);
        return -1;
    }
    *out = r;
    return 0;
fail:
    if (out_wr) CloseHandle(out_wr);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    free(cmd);
    plugins_free_run(r);
    return -1;
}

void plugins_kill(plrun *r)
{
    if (r && r->kill) SetEvent(r->kill);
}

void plugins_free_run(plrun *r)
{
    if (!r) return;
    if (r->thread) {
        WaitForSingleObject(r->thread, INFINITE);
        CloseHandle(r->thread);
    }
    if (r->process) CloseHandle(r->process);
    if (r->out_rd) CloseHandle(r->out_rd);
    if (r->kill) CloseHandle(r->kill);
    if (r->job) CloseHandle(r->job);
    free(r->out);
    free(r);
}
