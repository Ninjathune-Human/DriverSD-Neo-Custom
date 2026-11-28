/* Tests des modules Windows (lances en CI sur windows-latest). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdlib.h>
#include "check.h"
#include "winutil.h"
#include "model.h"
#include "config.h"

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

int main(void)
{
    make_dir();
    test_utf();
    test_config();
    FIN("test_win");
}
