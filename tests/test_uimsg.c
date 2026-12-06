/* Tests des messages de la fenetre de reglage (uimsg.h). */
#include <stdlib.h>
#include "check.h"
#include "uimsg.h"
#include "json.h"

#define A(m) um_apply(&c, &cur, (m), strlen(m), &r)

static const char *img_fn(int page, int key, void *ctx)
{
    (void)ctx;
    return page == 0 && key == 7 ? "QUJD" : NULL;
}

static void test_pages_keys(void)
{
    deck_config c;
    int cur = 0;
    um_result r;
    cfg_default(&c);
    CHECK(A("{\"t\":\"page.add\"}") == UM_CHANGED && c.page_count == 2);
    CHECK(A("{\"t\":\"page.select\",\"page\":1}") == UM_SELECT && cur == 1);
    CHECK(A("{\"t\":\"page.select\",\"page\":5}") == UM_ERROR && cur == 1);
    CHECK(A("{\"t\":\"page.rename\",\"page\":1,\"name\":\"Cr\xC3\xA9" "a\"}") == UM_CHANGED);
    CHECK_STR(c.pages[1].name, "Cr\xC3\xA9" "a");
    CHECK(A("{\"t\":\"page.rename\",\"page\":1,\"name\":\"\"}") == UM_ERROR);
    CHECK(A("{\"t\":\"key.set\",\"page\":1,\"key\":2,\"action\":{\"type\":\"hotkey\",\"vk\":[17,16,83]}}") == UM_CHANGED);
    CHECK(c.pages[1].keys[2].kind == ACT_HOTKEY && c.pages[1].keys[2].vk_count == 3);
    CHECK(A("{\"t\":\"key.title\",\"page\":1,\"key\":2,\"title\":\"Capture\"}") == UM_CHANGED);
    /* changer d'action garde le titre */
    CHECK(A("{\"t\":\"key.set\",\"page\":1,\"key\":2,\"action\":{\"type\":\"obs\",\"op\":\"record\"}}") == UM_CHANGED);
    CHECK(c.pages[1].keys[2].kind == ACT_OBS && strcmp(c.pages[1].keys[2].title, "Capture") == 0);
    CHECK(A("{\"t\":\"key.set\",\"page\":1,\"key\":2,\"action\":{\"type\":\"teleport\"}}") == UM_ERROR);
    CHECK(c.pages[1].keys[2].kind == ACT_OBS);
    CHECK(A("{\"t\":\"key.set\",\"page\":9,\"key\":0,\"action\":{\"type\":\"open\",\"target\":\"x\"}}") == UM_ERROR);
    CHECK(A("{\"t\":\"key.set\",\"page\":0,\"key\":8,\"action\":{\"type\":\"open\",\"target\":\"x\"}}") == UM_ERROR);
    CHECK(A("{\"t\":\"key.title\",\"page\":1,\"key\":3,\"title\":\"Vide\"}") == UM_ERROR);   /* touche vide */
    CHECK(A("{\"t\":\"key.swap\",\"from\":[1,2],\"to\":[0,7]}") == UM_CHANGED && c.pages[0].keys[7].kind == ACT_OBS);
    CHECK(A("{\"t\":\"key.swap\",\"from\":[1,2],\"to\":[0]}") == UM_ERROR);
    CHECK(A("{\"t\":\"key.clear\",\"page\":0,\"key\":7}") == UM_CHANGED && c.pages[0].keys[7].kind == ACT_NONE);
    CHECK(A("{\"t\":\"bar.mode\",\"mode\":\"clock\"}") == UM_CHANGED && c.bar == BAR_CLOCK);
    CHECK(A("{\"t\":\"bar.mode\",\"mode\":\"meteo\"}") == UM_ERROR && c.bar == BAR_CLOCK);
    /* supprimer la page affichee */
    CHECK(A("{\"t\":\"page.delete\",\"page\":1}") == UM_CHANGED && cur == 0 && c.page_count == 1);
    CHECK(A("{\"t\":\"page.delete\",\"page\":0}") == UM_ERROR && r.text[0] != 0);
    /* supprimer une page avant celle affichee : on garde la meme page a l'ecran */
    A("{\"t\":\"page.add\"}"); A("{\"t\":\"page.add\"}");
    A("{\"t\":\"page.select\",\"page\":2}");
    CHECK(A("{\"t\":\"page.delete\",\"page\":0}") == UM_CHANGED && cur == 1);
    while (c.page_count < 10) A("{\"t\":\"page.add\"}");
    CHECK(A("{\"t\":\"page.add\"}") == UM_ERROR);
    CHECK(A("n'importe quoi") == UM_ERROR);
    CHECK(A("{\"t\":\"inconnu\"}") == UM_ERROR);
    cfg_free(&c);
}

static void test_effects(void)
{
    deck_config c;
    int cur = 0;
    um_result r;
    cfg_default(&c);
    CHECK(A("{\"t\":\"hello\"}") == UM_HELLO);
    CHECK(A("{\"t\":\"open.browse\",\"page\":0,\"key\":3}") == UM_BROWSE_OPEN && r.page == 0 && r.key == 3);
    CHECK(A("{\"t\":\"icon.browse\",\"page\":0,\"key\":4}") == UM_BROWSE_ICON && r.key == 4);
    CHECK(A("{\"t\":\"open.file\",\"page\":0,\"key\":5}") == UM_FILE_OPEN && r.key == 5);
    CHECK(A("{\"t\":\"icon.file\",\"page\":0,\"key\":6}") == UM_FILE_ICON && r.key == 6);
    CHECK(A("{\"t\":\"open.browse\",\"page\":3,\"key\":3}") == UM_ERROR);
    /* adresse ou chemin saisi pour une touche vide (relecture finale) */
    CHECK(A("{\"t\":\"open.target\",\"page\":0,\"key\":2,\"target\":\"steam://rungameid/1\"}") == UM_OPEN_TARGET);
    CHECK(r.page == 0 && r.key == 2 && strcmp(r.text, "steam://rungameid/1") == 0);
    CHECK(A("{\"t\":\"open.target\",\"page\":0,\"key\":2,\"target\":\"\"}") == UM_ERROR);
    CHECK(A("{\"t\":\"open.target\",\"page\":0,\"key\":9,\"target\":\"x\"}") == UM_ERROR);
    CHECK(A("{\"t\":\"obs.conn\",\"host\":\"h\",\"port\":4455,\"password\":\"p\"}") == UM_OBS_CONN);
    CHECK(strcmp(r.text, "h") == 0 && r.num == 4455 && strcmp(r.text2, "p") == 0 && r.has_text2 == 1);
    CHECK(A("{\"t\":\"obs.conn\",\"host\":\"h\",\"port\":4455}") == UM_OBS_CONN && r.has_text2 == 0);
    CHECK(A("{\"t\":\"obs.conn\",\"host\":\"h\",\"port\":70000}") == UM_ERROR);
    CHECK(A("{\"t\":\"obs.lists\"}") == UM_OBS_LISTS);
    CHECK(A("{\"t\":\"plugin.zip\"}") == UM_PLUGIN_ZIP);
    CHECK(A("{\"t\":\"plugin.confirm\",\"token\":\"tk1\",\"ok\":true}") == UM_PLUGIN_CONFIRM && strcmp(r.text, "tk1") == 0 && r.num == 1);
    CHECK(A("{\"t\":\"plugin.confirm\",\"token\":\"tk1\",\"ok\":false}") == UM_PLUGIN_CONFIRM && r.num == 0);
    CHECK(A("{\"t\":\"plugin.uninstall\",\"id\":\"ninjathune.dictee-claude\"}") == UM_PLUGIN_UNINSTALL);
    CHECK_STR(r.text, "ninjathune.dictee-claude");
    CHECK(A("{\"t\":\"config.export\"}") == UM_EXPORT);
    CHECK(A("{\"t\":\"config.import\"}") == UM_IMPORT);
    cfg_free(&c);
}

static void test_state(void)
{
    deck_config c;
    um_extra x;
    char *s;
    jval *v;
    const jval *keys;
    cfg_default(&c);
    c.bar = BAR_CLOCK;
    c.pages[0].keys[7].kind = ACT_OPEN;
    strcpy(c.pages[0].keys[7].target, "C:\\x.exe");
    strcpy(c.pages[0].keys[7].title, "\xC3\x89lite");
    c.pages[0].keys[6].kind = ACT_CLAUDE;
    c.pages[0].keys[6].claude = 1;
    c.obs_secret = (char *)malloc(5);
    strcpy(c.obs_secret, "QUJD");
    memset(&x, 0, sizeof x);
    x.connected = 1;
    x.plugins_json = "[{\"id\":\"p\"}]";
    x.img = img_fn;
    x.bar_img = "QkFS";
    s = um_state_json(&c, 0, &x);
    CHECK(s != NULL);
    CHECK(strstr(s, "\"type\":\"claude\",\"window\":\"week\""));
    CHECK(strstr(s, "\"t\":\"state\"") && strstr(s, "\"infobar\":\"clock\""));
    CHECK(strstr(s, "data:image/jpeg;base64,QUJD") && strstr(s, "data:image/jpeg;base64,QkFS"));
    CHECK(strstr(s, "QUJD\"") && strstr(s, "\"secret\"") == NULL);
    v = json_parse(s, strlen(s));
    CHECK(v != NULL);
    CHECK(json_bool(json_get(v, "connected"), 0) == 1);
    CHECK(json_bool(json_get(json_get(v, "obs"), "hasPassword"), 0) == 1);
    CHECK(json_num(json_get(json_get(v, "obs"), "port"), 0) == 4455);
    CHECK_STR(json_str(json_get(json_at(json_get(v, "plugins"), 0), "id"), ""), "p");
    keys = json_get(json_at(json_get(v, "pages"), 0), "keys");
    CHECK(json_len(keys) == 8 && json_type(json_at(keys, 0)) == J_NULL);
    CHECK_STR(json_str(json_get(json_at(keys, 7), "title"), ""), "\xC3\x89lite");
    CHECK_STR(json_str(json_get(json_get(json_at(keys, 7), "action"), "type"), ""), "open");
    json_free(v);
    free(s);
    cfg_free(&c);
}

/* Titre propose quand une touche sans titre recoit une action OBS ou Dossier. */
static void test_default_titles(void)
{
    deck_config c;
    int cur = 0;
    um_result r;
    cfg_default(&c);
    A("{\"t\":\"page.add\"}");
    A("{\"t\":\"page.rename\",\"page\":1,\"name\":\"Jeux\"}");
    CHECK(A("{\"t\":\"key.set\",\"page\":0,\"key\":0,\"action\":{\"type\":\"obs\",\"op\":\"scene\",\"name\":\"Sc\xC3\xA8ne Jeu\"}}") == UM_CHANGED);
    CHECK_STR(c.pages[0].keys[0].title, "Sc\xC3\xA8ne Jeu");
    CHECK(A("{\"t\":\"key.set\",\"page\":0,\"key\":1,\"action\":{\"type\":\"obs\",\"op\":\"record\"}}") == UM_CHANGED);
    CHECK_STR(c.pages[0].keys[1].title, "Enregistrer");
    CHECK(A("{\"t\":\"key.set\",\"page\":0,\"key\":2,\"action\":{\"type\":\"obs\",\"op\":\"stream\"}}") == UM_CHANGED);
    CHECK_STR(c.pages[0].keys[2].title, "Stream");
    CHECK(A("{\"t\":\"key.set\",\"page\":0,\"key\":3,\"action\":{\"type\":\"obs\",\"op\":\"mute\",\"name\":\"Micro\"}}") == UM_CHANGED);
    CHECK_STR(c.pages[0].keys[3].title, "Micro");
    CHECK(A("{\"t\":\"key.set\",\"page\":0,\"key\":4,\"action\":{\"type\":\"folder\",\"page\":1}}") == UM_CHANGED);
    CHECK_STR(c.pages[0].keys[4].title, "Jeux");
    /* consommation Claude : touche reglee, fenetre invalide refusee */
    CHECK(A("{\"t\":\"key.set\",\"page\":0,\"key\":6,\"action\":{\"type\":\"claude\",\"window\":\"week\"}}") == UM_CHANGED);
    CHECK(c.pages[0].keys[6].kind == ACT_CLAUDE && c.pages[0].keys[6].claude == 1);
    CHECK(A("{\"t\":\"key.set\",\"page\":0,\"key\":6,\"action\":{\"type\":\"claude\",\"window\":\"mois\"}}") == UM_ERROR);
    /* raccourci : pas de titre propose ; un titre existant est garde */
    CHECK(A("{\"t\":\"key.set\",\"page\":0,\"key\":5,\"action\":{\"type\":\"hotkey\",\"vk\":[17,67]}}") == UM_CHANGED);
    CHECK_STR(c.pages[0].keys[5].title, "");
    A("{\"t\":\"key.title\",\"page\":0,\"key\":1,\"title\":\"Rec\"}");
    CHECK(A("{\"t\":\"key.set\",\"page\":0,\"key\":1,\"action\":{\"type\":\"obs\",\"op\":\"stream\"}}") == UM_CHANGED);
    CHECK_STR(c.pages[0].keys[1].title, "Rec");
    cfg_free(&c);
}

/* Message bar.item et etat de l'Infobar. */
static void test_bar_item(void)
{
    deck_config c;
    int cur = 0;
    um_result r;
    char *s;
    jval *v;
    cfg_default(&c);
    CHECK(A("{\"t\":\"bar.item\",\"item\":\"time\",\"x\":20,\"y\":30,\"size\":34,\"align\":\"center\",\"font\":\"Bahnschrift\"}") == UM_CHANGED);
    CHECK(c.items[BAR_TIME].x == 20 && c.items[BAR_TIME].y == 30 && c.items[BAR_TIME].size == 34);
    CHECK(c.items[BAR_TIME].align == ALIGN_CENTER && strcmp(c.items[BAR_TIME].font, "Bahnschrift") == 0);
    CHECK(A("{\"t\":\"bar.item\",\"item\":\"dots\",\"x\":240,\"y\":50,\"size\":16,\"align\":\"right\"}") == UM_CHANGED);
    CHECK(c.items[BAR_DOTS].size == 16 && c.items[BAR_DOTS].x == 240);
    /* refus : rien ne change */
    CHECK(A("{\"t\":\"bar.item\",\"item\":\"time\",\"x\":20,\"y\":30,\"size\":34,\"align\":\"left\",\"font\":\"Comic Sans MS\"}") == UM_ERROR);
    CHECK(A("{\"t\":\"bar.item\",\"item\":\"time\",\"x\":249,\"y\":30,\"size\":34,\"align\":\"left\",\"font\":\"Arial\"}") == UM_ERROR);
    CHECK(A("{\"t\":\"bar.item\",\"item\":\"time\",\"x\":20,\"y\":59,\"size\":34,\"align\":\"left\",\"font\":\"Arial\"}") == UM_ERROR);
    CHECK(A("{\"t\":\"bar.item\",\"item\":\"time\",\"x\":20,\"y\":30,\"size\":9,\"align\":\"left\",\"font\":\"Arial\"}") == UM_ERROR);
    CHECK(A("{\"t\":\"bar.item\",\"item\":\"dots\",\"x\":20,\"y\":30,\"size\":17,\"align\":\"left\"}") == UM_ERROR);
    CHECK(A("{\"t\":\"bar.item\",\"item\":\"logo\",\"x\":20,\"y\":30,\"size\":20,\"align\":\"left\",\"font\":\"Arial\"}") == UM_ERROR);
    CHECK(A("{\"t\":\"bar.item\",\"item\":\"time\",\"x\":20,\"y\":30,\"size\":20,\"align\":\"bas\",\"font\":\"Arial\"}") == UM_ERROR);
    CHECK(c.items[BAR_TIME].x == 20 && c.items[BAR_TIME].size == 34 && strcmp(c.items[BAR_TIME].font, "Bahnschrift") == 0);
    /* etat */
    s = um_state_json(&c, 0, NULL);
    v = s ? json_parse(s, strlen(s)) : NULL;
    CHECK(v != NULL);
    CHECK(json_num(json_get(json_get(json_get(v, "bar"), "time"), "size"), 0) == 34);
    CHECK_STR(json_str(json_get(json_get(json_get(v, "bar"), "time"), "align"), ""), "center");
    CHECK_STR(json_str(json_get(json_get(json_get(v, "bar"), "time"), "font"), ""), "Bahnschrift");
    CHECK(json_num(json_get(json_get(json_get(v, "bar"), "dots"), "x"), 0) == 240);
    CHECK(json_len(json_get(v, "fonts")) == 10);
    CHECK_STR(json_str(json_at(json_get(v, "fonts"), 0), ""), "Segoe UI");
    json_free(v);
    free(s);
    cfg_free(&c);
}

/* Mise a jour : message et etat. */
static void test_update_msg(void)
{
    deck_config c;
    int cur = 0;
    um_result r;
    um_extra x;
    char *s;
    jval *v;
    cfg_default(&c);
    CHECK(A("{\"t\":\"update.install\"}") == UM_UPDATE);
    memset(&x, 0, sizeof x);
    x.version = "1.0.22";
    s = um_state_json(&c, 0, &x);
    v = s ? json_parse(s, strlen(s)) : NULL;
    CHECK(v && strcmp(json_str(json_get(v, "version"), ""), "1.0.22") == 0);
    CHECK(v && json_type(json_get(v, "update")) == J_NULL && json_bool(json_get(v, "updating"), 1) == 0);
    json_free(v);
    free(s);
    x.update = "1.0.23";
    x.updating = 1;
    s = um_state_json(&c, 0, &x);
    v = s ? json_parse(s, strlen(s)) : NULL;
    CHECK(v && strcmp(json_str(json_get(v, "update"), ""), "1.0.23") == 0 && json_bool(json_get(v, "updating"), 0) == 1);
    json_free(v);
    free(s);
    cfg_free(&c);
}

/* Eclairage des boutons de page : message et etat. */
static void test_touch_light_msg(void)
{
    deck_config c;
    int cur = 0;
    um_result r;
    char *s;
    jval *v;
    cfg_default(&c);
    CHECK(A("{\"t\":\"touch.light\",\"on\":false}") == UM_CHANGED && c.touch_light == 0);
    CHECK(A("{\"t\":\"touch.light\"}") == UM_ERROR && c.touch_light == 0);
    CHECK(A("{\"t\":\"touch.light\",\"on\":1}") == UM_ERROR && c.touch_light == 0);
    s = um_state_json(&c, 0, NULL);
    v = s ? json_parse(s, strlen(s)) : NULL;
    CHECK(v && json_type(json_get(v, "touchLight")) == J_BOOL && json_bool(json_get(v, "touchLight"), 1) == 0);
    json_free(v);
    free(s);
    CHECK(A("{\"t\":\"touch.light\",\"on\":true}") == UM_CHANGED && c.touch_light == 1);
    cfg_free(&c);
}

int main(void)
{
    test_pages_keys();
    test_effects();
    test_state();
    test_default_titles();
    test_bar_item();
    test_update_msg();
    test_touch_light_msg();
    FIN("test_uimsg");
}
