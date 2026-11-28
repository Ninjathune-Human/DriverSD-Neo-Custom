/* Tests du modele de configuration (model.h). */
#include <stdlib.h>
#include "check.h"
#include "model.h"

static int from(deck_config *c, const char *s) { return cfg_from_json(c, s, strlen(s)); }

static int same_key(const deck_key *a, const deck_key *b)
{
    if (a->kind != b->kind || strcmp(a->title, b->title) != 0) return 0;
    if ((a->icon == NULL) != (b->icon == NULL)) return 0;
    if (a->icon && strcmp(a->icon, b->icon) != 0) return 0;
    switch (a->kind) {
    case ACT_OPEN: return strcmp(a->target, b->target) == 0;
    case ACT_HOTKEY: return a->vk_count == b->vk_count && memcmp(a->vk, b->vk, sizeof a->vk) == 0;
    case ACT_OBS: return a->obs == b->obs && strcmp(a->obs_name, b->obs_name) == 0;
    case ACT_FOLDER: return a->folder == b->folder;
    case ACT_PLUGIN: return strcmp(a->plugin, b->plugin) == 0 && strcmp(a->action, b->action) == 0;
    default: return 1;
    }
}

static void fill(deck_config *c)
{
    deck_key *k;
    cfg_default(c);
    cfg_add_page(c);
    strcpy(c->pages[0].name, "Jeux");
    strcpy(c->pages[1].name, "Cr\xC3\xA9" "a");
    k = &c->pages[0].keys[0];
    k->kind = ACT_OPEN; strcpy(k->title, "\xC3\x89lite"); strcpy(k->target, "C:\\Jeux\\\xC3\x89lite.lnk");
    k->icon = strdup("/9j/4AAQ");
    k = &c->pages[0].keys[1];
    k->kind = ACT_HOTKEY; strcpy(k->title, "Copier"); k->vk[0] = 17; k->vk[1] = 67; k->vk_count = 2;
    k = &c->pages[0].keys[2];
    k->kind = ACT_OBS; k->obs = OBS_MUTE; strcpy(k->obs_name, "Mic/Aux");
    k = &c->pages[0].keys[3];
    k->kind = ACT_FOLDER; k->folder = 1;
    k = &c->pages[1].keys[7];
    k->kind = ACT_PLUGIN; strcpy(k->plugin, "ninjathune.dictee-claude"); strcpy(k->action, "dicter");
    c->bar = BAR_CLOCK;
    strcpy(c->obs_host, "192.168.1.10");
    c->obs_port = 4460;
}

static void test_default(void)
{
    deck_config c;
    int i;
    cfg_default(&c);
    CHECK(c.page_count == 1);
    CHECK_STR(c.pages[0].name, "Page 1");
    for (i = 0; i < 8; i++) CHECK(c.pages[0].keys[i].kind == ACT_NONE && c.pages[0].keys[i].icon == NULL);
    CHECK(c.bar == BAR_PAGE && c.obs_port == 4455 && c.obs_secret == NULL);
    CHECK_STR(c.obs_host, "127.0.0.1");
    cfg_free(&c);
}

static void test_roundtrip(void)
{
    deck_config c, d;
    char *j;
    int p, k;
    fill(&c);
    j = cfg_to_json(&c, 1);
    CHECK(j != NULL);
    CHECK(from(&d, j) == 0);
    CHECK(d.page_count == 2 && d.bar == BAR_CLOCK && d.obs_port == 4460);
    CHECK_STR(d.obs_host, "192.168.1.10");
    CHECK_STR(d.pages[1].name, "Cr\xC3\xA9" "a");
    for (p = 0; p < 2; p++)
        for (k = 0; k < 8; k++) CHECK(same_key(&c.pages[p].keys[k], &d.pages[p].keys[k]));
    free(j);
    cfg_free(&d);
    cfg_free(&c);
}

static void test_secret(void)
{
    deck_config c;
    char *a, *b;
    cfg_default(&c);
    c.obs_secret = strdup("QUJD");
    a = cfg_to_json(&c, 0);
    b = cfg_to_json(&c, 1);
    CHECK(strstr(a, "secret") == NULL && strstr(a, "QUJD") == NULL);
    CHECK(strstr(b, "\"secret\":\"QUJD\"") != NULL);
    free(a);
    free(b);
    cfg_free(&c);
}

static void test_tolerance(void)
{
    deck_config c;
    char big[8192];
    int i;
    CHECK(from(&c, "[]") == -1 && c.page_count == 1);
    cfg_free(&c);
    CHECK(from(&c, "{\"pages\":[]}") == -1 && c.page_count == 1);
    cfg_free(&c);
    CHECK(from(&c, "{pas du json") == -1);
    cfg_free(&c);
    /* 11 pages, la premiere avec 9 touches */
    strcpy(big, "{\"pages\":[{\"name\":\"A\",\"keys\":[null,null,null,null,null,null,null,null,{\"title\":\"9e\"}]}");
    for (i = 0; i < 10; i++) strcat(big, ",{\"name\":\"B\"}");
    strcat(big, "]}");
    CHECK(from(&c, big) == 0 && c.page_count == 10);
    CHECK_STR(c.pages[9].name, "B");
    cfg_free(&c);
    /* type inconnu, dossier hors plage, champs du mauvais type */
    CHECK(from(&c, "{\"infobar\":42,\"obs\":{\"port\":\"x\"},\"pages\":[{\"name\":5,\"keys\":["
                   "{\"title\":\"T\",\"action\":{\"type\":\"teleport\"}},"
                   "{\"action\":{\"type\":\"folder\",\"page\":7}},"
                   "{\"action\":{\"type\":\"hotkey\",\"vk\":[17,\"a\",999999]}},"
                   "{\"action\":{\"type\":\"obs\",\"op\":\"danse\",\"name\":\"x\"}},"
                   "{\"action\":{\"type\":\"plugin\"}},"
                   "\"bizarre\"]}]}") == 0);
    CHECK(c.pages[0].keys[0].kind == ACT_NONE && c.pages[0].keys[1].kind == ACT_NONE);
    CHECK(c.pages[0].keys[2].kind == ACT_NONE && c.pages[0].keys[3].kind == ACT_NONE);
    CHECK(c.pages[0].keys[4].kind == ACT_NONE && c.pages[0].keys[5].kind == ACT_NONE);
    CHECK(c.bar == BAR_PAGE && c.obs_port == 4455);
    CHECK_STR(c.pages[0].name, "Page 1");
    cfg_free(&c);
    /* titre trop long : tronque sans couper un caractere UTF-8 */
    strcpy(big, "{\"pages\":[{\"name\":\"A\",\"keys\":[{\"title\":\"");
    for (i = 0; i < 50; i++) strcat(big, "\xC3\xA9");
    strcat(big, "\"}]}]}");
    CHECK(from(&c, big) == 0 && strlen(c.pages[0].keys[0].title) < 64);
    CHECK(strlen(c.pages[0].keys[0].title) % 2 == 0);
    cfg_free(&c);
}

static void test_pages(void)
{
    deck_config c, d;
    int i;
    deck_key *to3, *to5;
    char ancien[64];
    cfg_default(&c);
    for (i = 1; i < 10; i++) CHECK(cfg_add_page(&c) == i);
    CHECK(cfg_add_page(&c) == -1 && c.page_count == 10);
    CHECK_STR(c.pages[9].name, "Page 10");
    CHECK(cfg_step_page(&c, 9, +1) == 0 && cfg_step_page(&c, 0, -1) == 9 && cfg_step_page(&c, 4, +1) == 5);
    cfg_default(&d);
    CHECK(cfg_step_page(&d, 0, +1) == 0);
    CHECK(cfg_delete_page(&d, 0) == -1);
    cfg_free(&d);

    to3 = &c.pages[0].keys[0]; to3->kind = ACT_FOLDER; to3->folder = 3;
    to5 = &c.pages[0].keys[1]; to5->kind = ACT_FOLDER; to5->folder = 5;
    c.pages[4].keys[2].kind = ACT_OPEN; strcpy(c.pages[4].keys[2].target, "x");
    CHECK(cfg_page_has_keys(&c, 4) == 1 && cfg_page_has_keys(&c, 3) == 0);
    CHECK(cfg_delete_page(&c, 3) == 0 && c.page_count == 9);
    CHECK(to3->kind == ACT_NONE && to5->folder == 4);
    CHECK(c.pages[3].keys[2].kind == ACT_OPEN);          /* l'ancienne page 4 a glisse */
    CHECK(cfg_delete_page(&c, 12) == -1);

    strcpy(c.pages[0].keys[1].title, "Dossier 5");
    strcpy(ancien, c.pages[0].keys[1].title);
    cfg_swap_keys(&c, 0, 1, 2, 7);
    CHECK_STR(c.pages[2].keys[7].title, ancien);
    CHECK(c.pages[0].keys[1].kind == ACT_NONE);

    c.pages[1].keys[0].kind = ACT_PLUGIN;
    strcpy(c.pages[1].keys[0].plugin, "ninjathune.dictee-claude");
    c.pages[1].keys[1].kind = ACT_PLUGIN;
    strcpy(c.pages[1].keys[1].plugin, "autre.plugin");
    CHECK(cfg_clear_plugin(&c, "ninjathune.dictee-claude") == 1);
    CHECK(c.pages[1].keys[0].kind == ACT_NONE && c.pages[1].keys[1].kind == ACT_PLUGIN);
    cfg_free(&c);
}

int main(void)
{
    test_default();
    test_roundtrip();
    test_secret();
    test_tolerance();
    test_pages();
    FIN("test_model");
}
