/* Tests du format des plugins (pluginmf.h). */
#include <stdio.h>
#include <stdlib.h>
#include "check.h"
#include "pluginmf.h"

static const char *DICTEE =
"{\n"
"  \"id\": \"ninjathune.dictee-claude\",\n"
"  \"name\": \"Dict\xC3\xA9" "e Claude\",\n"
"  \"version\": \"1.2.0\",\n"
"  \"author\": \"Ninjathune\",\n"
"  \"actions\": [\n"
"    {\n"
"      \"id\": \"dicter\",\n"
"      \"name\": \"Dicter\",\n"
"      \"description\": \"1er appui : dict\xC3\xA9" "e. 2e appui : arr\xC3\xAA" "t et envoi.\",\n"
"      \"icon\": \"imgs/action.png\",\n"
"      \"states\": [\n"
"        { \"name\": \"IDLE\", \"image\": \"imgs/key.png\" },\n"
"        { \"name\": \"REC\", \"image\": \"imgs/key-rec.png\" }\n"
"      ],\n"
"      \"run\": [\"powershell.exe\", \"-NoProfile\", \"-ExecutionPolicy\", \"Bypass\", \"-File\", \"{plugin}\\\\claude-dictee.ps1\"],\n"
"      \"timeout\": 45,\n"
"      \"onPress\": \"next-state\"\n"
"    }\n"
"  ]\n"
"}\n";

#define OUT(a, s) pl_state_from_output((a), (s), strlen(s))

static int parse(pl_manifest *m, const char *s, char *err, size_t n)
{
    return pl_parse(m, s, strlen(s), err, n);
}

static void test_dictee(void)
{
    pl_manifest m;
    char err[160] = "";
    char *x;
    CHECK(parse(&m, DICTEE, err, sizeof err) == 0);
    CHECK_STR(m.id, "ninjathune.dictee-claude");
    CHECK(m.action_count == 1);
    CHECK(m.actions[0].state_count == 2 && m.actions[0].timeout_s == 45 && m.actions[0].next_state == 1);
    CHECK(m.actions[0].argc == 6);
    CHECK_STR(m.actions[0].argv[0], "powershell.exe");
    CHECK_STR(m.actions[0].argv[5], "{plugin}\\claude-dictee.ps1");
    CHECK_STR(m.actions[0].states[1].image, "imgs/key-rec.png");
    x = pl_expand("{plugin}\\a.ps1", "C:\\P\\x");
    CHECK_STR(x, "C:\\P\\x\\a.ps1");
    free(x);
    x = pl_expand("-NoProfile", "C:\\P");
    CHECK_STR(x, "-NoProfile");
    free(x);
    pl_free(&m);
}

static void test_defaults(void)
{
    pl_manifest m;
    char err[160];
    CHECK(parse(&m, "{\"id\":\"a.b\",\"name\":\"A\",\"actions\":[{\"id\":\"x\",\"name\":\"X\","
                    "\"states\":[{\"name\":\"S\",\"image\":\"s.png\"}],\"run\":[\"cmd.exe\"]}]}",
                err, sizeof err) == 0);
    CHECK(m.actions[0].timeout_s == 45 && m.actions[0].next_state == 0);
    pl_free(&m);
}

static void test_rejects(void)
{
    pl_manifest m;
    char err[160];
    const char *base_ok_action = "\"states\":[{\"name\":\"S\",\"image\":\"s.png\"}],\"run\":[\"cmd.exe\"]";
    char buf[1024];

    CHECK(parse(&m, "{\"id\":\"a.b\",\"name\":\"A\",\"actions\":[{\"id\":\"x\",\"name\":\"X\","
                    "\"states\":[{\"name\":\"S\",\"image\":\"s.png\"}]}]}", err, sizeof err) == -1);
    CHECK(strstr(err, "run") != NULL);

    CHECK(parse(&m, "{\"id\":\"a.b\",\"name\":\"A\",\"actions\":[{\"id\":\"x\",\"name\":\"X\","
                    "\"states\":[{\"name\":\"S\",\"image\":\"../x.png\"}],\"run\":[\"cmd.exe\"]}]}",
                err, sizeof err) == -1);
    CHECK(strstr(err, "../x.png") != NULL);

    snprintf(buf, sizeof buf, "{\"id\":\"Ninja Thune\",\"name\":\"A\",\"actions\":[{\"id\":\"x\",\"name\":\"X\",%s}]}", base_ok_action);
    CHECK(parse(&m, buf, err, sizeof err) == -1);
    snprintf(buf, sizeof buf, "{\"id\":\"a.b\",\"name\":\"A\",\"actions\":[]}");
    CHECK(parse(&m, buf, err, sizeof err) == -1);
    snprintf(buf, sizeof buf, "{\"id\":\"a.b\",\"name\":\"\",\"actions\":[{\"id\":\"x\",\"name\":\"X\",%s}]}", base_ok_action);
    CHECK(parse(&m, buf, err, sizeof err) == -1);
    snprintf(buf, sizeof buf, "{\"id\":\"a.b\",\"name\":\"A\",\"actions\":[{\"id\":\"x\",\"name\":\"X\",%s,\"timeout\":900}]}", base_ok_action);
    CHECK(parse(&m, buf, err, sizeof err) == -1);
    snprintf(buf, sizeof buf, "{\"id\":\"a.b\",\"name\":\"A\",\"actions\":[{\"id\":\"x\",\"name\":\"X\",%s,\"onPress\":\"vole\"}]}", base_ok_action);
    CHECK(parse(&m, buf, err, sizeof err) == -1);
    snprintf(buf, sizeof buf, "{\"id\":\"a.b\",\"name\":\"A\",\"actions\":[{\"id\":\"x\",\"name\":\"X\","
             "\"states\":[],\"run\":[\"cmd.exe\"]}]}");
    CHECK(parse(&m, buf, err, sizeof err) == -1);
    snprintf(buf, sizeof buf, "{\"id\":\"a.b\",\"name\":\"A\",\"actions\":[{\"id\":\"x\",\"name\":\"X\","
             "\"states\":[{\"name\":\"S\",\"image\":\"s.png\"}],\"run\":[\"\"]}]}");
    CHECK(parse(&m, buf, err, sizeof err) == -1);
    snprintf(buf, sizeof buf, "{\"id\":\"a.b\",\"name\":\"A\",\"actions\":[{\"id\":\"x\",\"name\":\"X\",%s,\"icon\":\"C:\\\\i.png\"}]}", base_ok_action);
    CHECK(parse(&m, buf, err, sizeof err) == -1);
    CHECK(parse(&m, "pas du json", err, sizeof err) == -1 && err[0] != 0);
}

static void test_paths_ids(void)
{
    CHECK(pl_path_safe("imgs/a.png") == 1);
    CHECK(pl_path_safe("imgs\\a.png") == 1);
    CHECK(pl_path_safe("C:\\a.png") == 0);
    CHECK(pl_path_safe("\\a") == 0);
    CHECK(pl_path_safe("/a") == 0);
    CHECK(pl_path_safe("a/../b") == 0);
    CHECK(pl_path_safe("..") == 0);
    CHECK(pl_path_safe("") == 0);
    CHECK(pl_path_safe("a..b.png") == 1);
    CHECK(pl_id_safe("ninjathune.dictee-claude") == 1);
    CHECK(pl_id_safe("Ninja Thune") == 0);
    CHECK(pl_id_safe("") == 0);
    CHECK(pl_id_safe("..") == 0);
}

static void test_output(void)
{
    pl_manifest m;
    char err[160];
    char *big;
    const pl_action *a;
    CHECK(parse(&m, DICTEE, err, sizeof err) == 0);
    a = &m.actions[0];
    CHECK(OUT(a, "x\r\nETAT:REC\r\n") == 1);
    CHECK(OUT(a, "ETAT:REC\nETAT:IDLE\n") == 0);
    CHECK(OUT(a, "Dictee demarree.\nETAT:REC") == 1);
    /* la derniere ligne ETAT: compte, meme suivie d'autres lignes (relecture finale) */
    CHECK(OUT(a, "ETAT:REC\nTermine.\n") == 1);
    CHECK(OUT(a, "ETAT:REC\r\nAvertissement\r\n\r\n") == 1);
    CHECK(OUT(a, "ETAT:IDLE\nETAT:REC\nfin") == 1);
    CHECK(OUT(a, "ETAT:AUTRE\n") == -1);
    CHECK(OUT(a, "rien\n") == -1);
    CHECK(OUT(a, "ETAT:\n") == -1);
    CHECK(pl_state_from_output(a, "", 0) == -1);
    big = (char *)malloc(65536);
    memset(big, 'x', 65536);
    CHECK(pl_state_from_output(a, big, 65536) == -1);
    free(big);
    pl_free(&m);
}

/* Le plugin publie avec l'appli (plugins/dictee-claude) : plugin.json reel, images et script presents. */
static void test_published(void)
{
    static const char *files[] = { "plugins/dictee-claude/imgs/key.png", "plugins/dictee-claude/imgs/key-rec.png",
                                   "plugins/dictee-claude/imgs/action.png", "plugins/dictee-claude/claude-dictee.ps1" };
    FILE *f = fopen("plugins/dictee-claude/plugin.json", "rb");
    char buf[8192], err[160];
    size_t n = 0;
    pl_manifest m;
    unsigned i;
    CHECK(f != NULL);
    if (!f) return;
    n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    CHECK(pl_parse(&m, buf, n, err, sizeof err) == 0);
    CHECK_STR(m.id, "ninjathune.dictee-claude");
    CHECK(m.action_count == 1 && m.actions[0].state_count == 2 && m.actions[0].next_state == 1);
    CHECK_STR(m.actions[0].states[0].name, "IDLE");
    CHECK_STR(m.actions[0].states[1].name, "REC");
    CHECK(m.actions[0].timeout_s == 45);
    pl_free(&m);
    for (i = 0; i < sizeof files / sizeof files[0]; i++) {
        FILE *g = fopen(files[i], "rb");
        CHECK(g != NULL);
        if (g) fclose(g);
    }
}

int main(void)
{
    test_dictee();
    test_defaults();
    test_rejects();
    test_paths_ids();
    test_output();
    test_published();
    FIN("test_pluginmf");
}
