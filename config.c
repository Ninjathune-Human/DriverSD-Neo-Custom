/* config.c - lecture, enregistrement atomique, export, import et secrets DPAPI. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <wincrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "winutil.h"
#include "b64.h"

static void join(wchar_t *out, const wchar_t *dir, const wchar_t *name)
{
    swprintf(out, MAX_PATH, L"%ls\\%ls", dir, name);
}

int cfgfile_dir(wchar_t *out, size_t n)
{
    PWSTR base = NULL;
    int rc = -1;
    if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_RoamingAppData, 0, NULL, &base))) {
        if (swprintf(out, n, L"%ls\\DriverSD-Neo Custom", base) > 0) {
            CreateDirectoryW(out, NULL);
            DWORD a = GetFileAttributesW(out);
            rc = a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) ? 0 : -1;
        }
        CoTaskMemFree(base);
    }
    return rc;
}

/* 0 si le fichier est lu et valide, -1 s'il est illisible, -2 s'il n'existe pas. */
static int load_file(const wchar_t *path, deck_config *c)
{
    size_t len = 0;
    char *s = file_read(path, &len);
    int rc;
    if (!s) {
        cfg_default(c);
        return GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES ? -2 : -1;
    }
    rc = cfg_from_json(c, s, len);
    free(s);
    return rc;
}

int cfgfile_load(const wchar_t *dir, deck_config *c)
{
    wchar_t cur[MAX_PATH], prev[MAX_PATH], bad[MAX_PATH];
    int rc;
    join(cur, dir, L"config.json");
    join(prev, dir, L"config.prev.json");
    join(bad, dir, L"config.bad.json");
    rc = load_file(cur, c);
    if (rc == 0) return 0;
    if (rc == -1) MoveFileExW(cur, bad, MOVEFILE_REPLACE_EXISTING);
    cfg_free(c);
    if (load_file(prev, c) == 0) return 1;
    cfg_free(c);
    cfg_default(c);
    return 2;
}

static int write_json(const wchar_t *path, char *json)
{
    int rc;
    if (!json) return -1;
    rc = file_write(path, json, strlen(json));
    free(json);
    return rc;
}

int cfgfile_save(const wchar_t *dir, const deck_config *c)
{
    wchar_t cur[MAX_PATH], prev[MAX_PATH], tmp[MAX_PATH];
    join(cur, dir, L"config.json");
    join(prev, dir, L"config.prev.json");
    join(tmp, dir, L"config.json.tmp");
    if (write_json(tmp, cfg_to_json(c, 1)) != 0) {
        DeleteFileW(tmp);
        return -1;
    }
    if (GetFileAttributesW(cur) != INVALID_FILE_ATTRIBUTES)
        MoveFileExW(cur, prev, MOVEFILE_REPLACE_EXISTING);
    return MoveFileExW(tmp, cur, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) ? 0 : -1;
}

int cfgfile_export(const deck_config *c, const wchar_t *path)
{
    return write_json(path, cfg_to_json(c, 0));
}

int cfgfile_import(const wchar_t *dir, deck_config *c, const wchar_t *path)
{
    deck_config n;
    size_t len = 0;
    char *s = file_read(path, &len);
    if (!s) return -1;
    if (cfg_from_json(&n, s, len) != 0) {
        free(s);
        cfg_free(&n);
        return -1;
    }
    free(s);
    free(n.obs_secret);
    n.obs_secret = c->obs_secret;   /* le secret DPAPI ne voyage pas avec l'export */
    c->obs_secret = NULL;
    cfg_free(c);
    *c = n;
    return cfgfile_save(dir, c);
}

int secret_protect(const char *plain, char **b64)
{
    DATA_BLOB in, out;
    size_t cap;
    *b64 = NULL;
    in.pbData = (BYTE *)plain;
    in.cbData = (DWORD)strlen(plain);
    if (!CryptProtectData(&in, L"DriverSD-Neo Custom", NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out))
        return -1;
    cap = (out.cbData + 2) / 3 * 4 + 1;
    *b64 = (char *)malloc(cap);
    if (*b64 && b64_encode(out.pbData, out.cbData, *b64, cap) == 0) {
        free(*b64);
        *b64 = NULL;
    }
    LocalFree(out.pbData);
    return *b64 ? 0 : -1;
}

int secret_unprotect(const char *b64, char **plain)
{
    DATA_BLOB in, out;
    size_t n = strlen(b64), got = 0;
    unsigned char *raw = (unsigned char *)malloc(n);
    *plain = NULL;
    if (!raw || b64_decode(b64, raw, n, &got) != 0) { free(raw); return -1; }
    in.pbData = raw;
    in.cbData = (DWORD)got;
    if (!CryptUnprotectData(&in, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        free(raw);
        return -1;
    }
    free(raw);
    *plain = (char *)malloc(out.cbData + 1);
    if (*plain) {
        memcpy(*plain, out.pbData, out.cbData);
        (*plain)[out.cbData] = 0;
    }
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return *plain ? 0 : -1;
}
