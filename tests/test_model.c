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
    case ACT_CLAUDE: return a->claude == b->claude;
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
    k = &c->pages[1].keys[0];
    k->kind = ACT_CLAUDE; k->claude = 1; strcpy(k->title, "Semaine");
    k->icon = strdup("/9j/4AAQ");
    k = &c->pages[1].keys[1];
    k->kind = ACT_CLAUDE; k->claude = 0;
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
                   "{\"action\":{\"type\":\"claude\",\"window\":\"mois\"}},"
                   "{\"action\":{\"type\":\"claude\"}},"
                   "\"bizarre\"]}]}") == 0);
    CHECK(c.pages[0].keys[0].kind == ACT_NONE && c.pages[0].keys[1].kind == ACT_NONE);
    CHECK(c.pages[0].keys[2].kind == ACT_NONE && c.pages[0].keys[3].kind == ACT_NONE);
    CHECK(c.pages[0].keys[4].kind == ACT_NONE && c.pages[0].keys[5].kind == ACT_NONE);
    CHECK(c.pages[0].keys[6].kind == ACT_NONE && c.pages[0].keys[7].kind == ACT_NONE);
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

/* Disposition de l'Infobar : defauts, aller-retour JSON, tolerance champ par champ. */
static int item_is(const bar_item *it, int x, int y, int size, bar_align a, const char *font)
{
    return it->x == x && it->y == y && it->size == size && it->align == a && strcmp(it->font, font) == 0;
}

static void test_bar(void)
{
    deck_config c, d;
    char *s;
    cfg_default(&c);
    CHECK(item_is(&c.items[BAR_TIME], 16, 29, 30, ALIGN_LEFT, "Segoe UI"));
    CHECK(item_is(&c.items[BAR_DATE], 232, 29, 14, ALIGN_RIGHT, "Segoe UI"));
    CHECK(item_is(&c.items[BAR_NAME], 16, 29, 22, ALIGN_LEFT, "Segoe UI"));
    CHECK(item_is(&c.items[BAR_DOTS], 232, 29, 6, ALIGN_RIGHT, "Segoe UI"));
    CHECK(BAR_FONT_COUNT == 10 && strcmp(BAR_FONTS[0], "Segoe UI") == 0 && strcmp(BAR_FONTS[9], "Consolas") == 0);
    CHECK(bar_font_valid("Bahnschrift") && !bar_font_valid("Comic Sans MS") && !bar_font_valid(NULL));
    CHECK(bar_item_index("time") == BAR_TIME && bar_item_index("dots") == BAR_DOTS && bar_item_index("logo") == -1);
    /* aller-retour */
    c.items[BAR_TIME].x = 200; c.items[BAR_TIME].y = 10; c.items[BAR_TIME].size = 40;
    c.items[BAR_TIME].align = ALIGN_CENTER; strcpy(c.items[BAR_TIME].font, "Consolas");
    c.items[BAR_DOTS].size = 12;
    s = cfg_to_json(&c, 1);
    CHECK(s && from(&d, s) == 0);
    CHECK(item_is(&d.items[BAR_TIME], 200, 10, 40, ALIGN_CENTER, "Consolas"));
    CHECK(d.items[BAR_DOTS].size == 12 && item_is(&d.items[BAR_DATE], 232, 29, 14, ALIGN_RIGHT, "Segoe UI"));
    free(s);
    cfg_free(&c);
    cfg_free(&d);
    /* champs fautifs : chacun reprend son defaut */
    CHECK(from(&c, "{\"bar\":{\"time\":{\"x\":900,\"y\":12,\"size\":\"a\",\"align\":\"haut\",\"font\":\"Comic\"},"
                   "\"date\":{\"size\":9},\"name\":{\"size\":49,\"align\":\"center\"},\"dots\":5},\"pages\":[{}]}") == 0);
    CHECK(item_is(&c.items[BAR_TIME], 16, 12, 30, ALIGN_LEFT, "Segoe UI"));
    CHECK(c.items[BAR_DATE].size == 14 && c.items[BAR_NAME].size == 22 && c.items[BAR_NAME].align == ALIGN_CENTER);
    CHECK(item_is(&c.items[BAR_DOTS], 232, 29, 6, ALIGN_RIGHT, "Segoe UI"));
    cfg_free(&c);
    CHECK(from(&c, "{\"bar\":{\"dots\":{\"size\":3}},\"pages\":[{}]}") == 0 && c.items[BAR_DOTS].size == 6);
    cfg_free(&c);
    CHECK(from(&c, "{\"pages\":[{}]}") == 0 && item_is(&c.items[BAR_DATE], 232, 29, 14, ALIGN_RIGHT, "Segoe UI"));
    cfg_free(&c);
}

/* Eclairage des boutons de page : allume par defaut, enregistre. */
static void test_touch_light(void)
{
    deck_config c, d;
    char *s;
    cfg_default(&c);
    CHECK(c.touch_light == 1);
    c.touch_light = 0;
    s = cfg_to_json(&c, 1);
    CHECK(s && from(&d, s) == 0 && d.touch_light == 0);
    free(s);
    cfg_free(&c);
    cfg_free(&d);
    CHECK(from(&c, "{\"pages\":[{}]}") == 0 && c.touch_light == 1);   /* configuration d'avant ce reglage */
    cfg_free(&c);
    CHECK(from(&c, "{\"touchLight\":\"oui\",\"pages\":[{}]}") == 0 && c.touch_light == 1);
    cfg_free(&c);
    CHECK(from(&c, "{\"touchLight\":false,\"pages\":[{}]}") == 0 && c.touch_light == 0);
    cfg_free(&c);
}

int main(void)
{
    test_default();
    test_roundtrip();
    test_secret();
    test_tolerance();
    test_pages();
    test_bar();
    test_touch_light();
    FIN("test_model");
}
