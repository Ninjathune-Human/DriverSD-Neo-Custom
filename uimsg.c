/* uimsg.c - application des messages de la page au modele, et etat renvoye a la page. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "uimsg.h"
#include "json.h"

static int err(um_result *r, const char *msg)
{
    r->effect = UM_ERROR;
    utf8_copy(r->text, sizeof r->text, msg);
    return UM_ERROR;
}

static int get_int(const jval *v, const char *k, int *out)
{
    const jval *n = json_get(v, k);
    double d = json_num(n, -1e9);
    if (json_type(n) != J_NUM || d != (double)(int)d) return -1;
    *out = (int)d;
    return 0;
}

static int page_key(const deck_config *c, const jval *v, um_result *r)
{
    if (get_int(v, "page", &r->page) || r->page < 0 || r->page >= c->page_count) return -1;
    if (get_int(v, "key", &r->key) || r->key < 0 || r->key >= PAGE_KEYS) return -1;
    return 0;
}

static int pair(const deck_config *c, const jval *a, int *p, int *k)
{
    double dp = json_num(json_at(a, 0), -1), dk = json_num(json_at(a, 1), -1);
    if (json_type(a) != J_ARR || json_len(a) != 2) return -1;
    if (dp < 0 || dp >= c->page_count || dk < 0 || dk >= PAGE_KEYS) return -1;
    *p = (int)dp;
    *k = (int)dk;
    return 0;
}

static int apply(deck_config *c, int *current, const jval *v, um_result *r)
{
    const char *t = json_str(json_get(v, "t"), "");

    if (strcmp(t, "hello") == 0) return r->effect = UM_HELLO;
    if (strcmp(t, "obs.lists") == 0) return r->effect = UM_OBS_LISTS;
    if (strcmp(t, "plugin.zip") == 0) return r->effect = UM_PLUGIN_ZIP;
    if (strcmp(t, "update.install") == 0) return r->effect = UM_UPDATE;
    if (strcmp(t, "config.export") == 0) return r->effect = UM_EXPORT;
    if (strcmp(t, "config.import") == 0) return r->effect = UM_IMPORT;

    if (strcmp(t, "page.select") == 0) {
        if (get_int(v, "page", &r->page) || r->page < 0 || r->page >= c->page_count)
            return err(r, "Page inconnue.");
        *current = r->page;
        return r->effect = UM_SELECT;
    }
    if (strcmp(t, "page.add") == 0) {
        if (cfg_add_page(c) < 0) return err(r, "10 pages au plus.");
        return r->effect = UM_CHANGED;
    }
    if (strcmp(t, "page.rename") == 0) {
        const char *name = json_str(json_get(v, "name"), "");
        if (get_int(v, "page", &r->page) || r->page < 0 || r->page >= c->page_count)
            return err(r, "Page inconnue.");
        if (!*name) return err(r, "Le nom de la page ne peut pas \xC3\xAAtre vide.");
        utf8_copy(c->pages[r->page].name, sizeof c->pages[r->page].name, name);
        return r->effect = UM_CHANGED;
    }
    if (strcmp(t, "page.delete") == 0) {
        if (get_int(v, "page", &r->page) || cfg_delete_page(c, r->page) != 0)
            return err(r, "Impossible de supprimer la derni\xC3\xA8re page.");
        if (r->page < *current) (*current)--;
        if (*current >= c->page_count) *current = c->page_count - 1;
        return r->effect = UM_CHANGED;
    }
    if (strcmp(t, "bar.mode") == 0) {
        const char *m = json_str(json_get(v, "mode"), "");
        if (strcmp(m, "page") == 0) c->bar = BAR_PAGE;
        else if (strcmp(m, "clock") == 0) c->bar = BAR_CLOCK;
        else return err(r, "Affichage de l'Infobar inconnu.");
        return r->effect = UM_CHANGED;
    }
    if (strcmp(t, "touch.light") == 0) {   /* eclairage des deux boutons de page */
        const jval *on = json_get(v, "on");
        if (json_type(on) != J_BOOL) return err(r, "R\xC3\xA9glage d'\xC3\xA9" "clairage invalide.");
        c->touch_light = json_bool(on, 1);
        return r->effect = UM_CHANGED;
    }
    if (strcmp(t, "bar.item") == 0) {   /* disposition d'un element de l'Infobar */
        int i = bar_item_index(json_str(json_get(v, "item"), NULL)), x, y, size;
        int a = bar_align_index(json_str(json_get(v, "align"), NULL));
        const char *font = json_str(json_get(v, "font"), NULL);
        if (i < 0) return err(r, "\xC3\x89l\xC3\xA9ment de l'Infobar inconnu.");
        if (get_int(v, "x", &x) || get_int(v, "y", &y) || x < 0 || x > BAR_W || y < 0 || y > BAR_H)
            return err(r, "Position hors de l'Infobar.");
        if (get_int(v, "size", &size) || !bar_size_valid(i, size)) return err(r, "Taille hors limites.");
        if (a < 0) return err(r, "Alignement inconnu.");
        if (i != BAR_DOTS && !bar_font_valid(font)) return err(r, "Police non propos\xC3\xA9" "e.");
        c->items[i].x = x;
        c->items[i].y = y;
        c->items[i].size = size;
        c->items[i].align = (bar_align)a;
        if (i != BAR_DOTS) memcpy(c->items[i].font, font, strlen(font) + 1);
        return r->effect = UM_CHANGED;
    }
    if (strcmp(t, "key.swap") == 0) {
        int pa, ka, pb, kb;
        if (pair(c, json_get(v, "from"), &pa, &ka) || pair(c, json_get(v, "to"), &pb, &kb))
            return err(r, "Touche inconnue.");
        cfg_swap_keys(c, pa, ka, pb, kb);
        return r->effect = UM_CHANGED;
    }
    if (strcmp(t, "obs.conn") == 0) {
        const char *host = json_str(json_get(v, "host"), "");
        if (!*host || get_int(v, "port", &r->num) || r->num < 1 || r->num > 65535)
            return err(r, "Adresse ou port d'OBS invalide.");
        utf8_copy(r->text, sizeof r->text, host);
        r->has_text2 = json_type(json_get(v, "password")) == J_STR;
        utf8_copy(r->text2, sizeof r->text2, json_str(json_get(v, "password"), ""));
        return r->effect = UM_OBS_CONN;
    }
    if (strcmp(t, "plugin.confirm") == 0) {
        utf8_copy(r->text, sizeof r->text, json_str(json_get(v, "token"), ""));
        r->num = json_bool(json_get(v, "ok"), 0);
        return r->effect = UM_PLUGIN_CONFIRM;
    }
    if (strcmp(t, "plugin.uninstall") == 0) {
        const char *id = json_str(json_get(v, "id"), "");
        if (!*id) return err(r, "Plug-in inconnu.");
        utf8_copy(r->text, sizeof r->text, id);
        return r->effect = UM_PLUGIN_UNINSTALL;
    }

    /* messages qui visent une touche */
    if (strcmp(t, "key.set") == 0 || strcmp(t, "key.title") == 0 || strcmp(t, "key.clear") == 0
        || strcmp(t, "open.browse") == 0 || strcmp(t, "icon.browse") == 0
        || strcmp(t, "open.file") == 0 || strcmp(t, "icon.file") == 0 || strcmp(t, "open.target") == 0) {
        deck_key *k;
        if (page_key(c, v, r)) return err(r, "Touche inconnue.");
        k = &c->pages[r->page].keys[r->key];
        if (strcmp(t, "open.browse") == 0) return r->effect = UM_BROWSE_OPEN;
        if (strcmp(t, "icon.browse") == 0) return r->effect = UM_BROWSE_ICON;
        if (strcmp(t, "open.file") == 0) return r->effect = UM_FILE_OPEN;
        if (strcmp(t, "icon.file") == 0) return r->effect = UM_FILE_ICON;
        if (strcmp(t, "open.target") == 0) {   /* adresse ou chemin saisi : titre et icone proposes par l'exe */
            const char *target = json_str(json_get(v, "target"), "");
            if (!*target || strlen(target) >= sizeof k->target) return err(r, "Cible invalide.");
            utf8_copy(r->text, sizeof r->text, target);
            return r->effect = UM_OPEN_TARGET;
        }
        if (strcmp(t, "key.clear") == 0) {
            cfg_clear_key(k);
            return r->effect = UM_CHANGED;
        }
        if (strcmp(t, "key.title") == 0) {
            if (k->kind == ACT_NONE) return err(r, "La touche est vide.");
            utf8_copy(k->title, sizeof k->title, json_str(json_get(v, "title"), ""));
            return r->effect = UM_CHANGED;
        }
        {
            deck_key n;
            memset(&n, 0, sizeof n);
            if (cfg_parse_action(&n, json_get(v, "action"), c->page_count) != 0)
                return err(r, "Action invalide.");
            memcpy(n.title, k->title, sizeof n.title);
            if (!n.title[0]) {   /* titre propose : nom de la scene, de la source ou de la page */
                const char *d = n.kind == ACT_FOLDER ? c->pages[n.folder].name
                              : n.kind != ACT_OBS ? ""
                              : n.obs == OBS_RECORD ? "Enregistrer" : n.obs == OBS_STREAM ? "Stream" : n.obs_name;
                utf8_copy(n.title, sizeof n.title, d);
            }
            n.icon = k->icon;
            *k = n;
            return r->effect = UM_CHANGED;
        }
    }
    return err(r, "Message inconnu.");
}

int um_apply(deck_config *c, int *current, const char *json, size_t len, um_result *r)
{
    jval *v = json_parse(json, len);
    int rc;
    memset(r, 0, sizeof *r);
    r->page = r->key = -1;
    if (json_type(v) != J_OBJ) {
        json_free(v);
        return err(r, "Message illisible.");
    }
    rc = apply(c, current, v, r);
    json_free(v);
    return rc;
}

static void data_url(jbuf *b, const char *b64)
{
    static const char prefix[] = "data:image/jpeg;base64,";
    size_t n = strlen(b64);
    char *s = (char *)malloc(sizeof prefix + n);
    if (!s) { jb_null(b); return; }
    memcpy(s, prefix, sizeof prefix - 1);
    memcpy(s + sizeof prefix - 1, b64, n + 1);
    jb_str(b, s);
    free(s);
}

char *um_state_json(const deck_config *c, int current, const um_extra *x)
{
    jbuf b;
    int p, k;
    char *s;
    jb_init(&b);
    jb_obj_begin(&b);
    jb_key(&b, "t"); jb_str(&b, "state");
    jb_key(&b, "connected"); jb_bool(&b, x && x->connected);
    jb_key(&b, "page"); jb_int(&b, current);
    jb_key(&b, "version"); jb_str(&b, x && x->version ? x->version : "0.0.0");
    jb_key(&b, "update"); jb_str(&b, x ? x->update : NULL);
    jb_key(&b, "updating"); jb_bool(&b, x && x->updating);
    jb_key(&b, "infobar"); jb_str(&b, c->bar == BAR_CLOCK ? "clock" : "page");
    jb_key(&b, "touchLight"); jb_bool(&b, c->touch_light);
    jb_key(&b, "bar");
    cfg_write_bar(&b, c->items);
    jb_key(&b, "fonts");
    jb_arr_begin(&b);
    for (p = 0; p < BAR_FONT_COUNT; p++) jb_str(&b, BAR_FONTS[p]);
    jb_arr_end(&b);
    jb_key(&b, "barImg");
    if (x && x->bar_img) data_url(&b, x->bar_img); else jb_null(&b);
    jb_key(&b, "pages");
    jb_arr_begin(&b);
    for (p = 0; p < c->page_count; p++) {
        jb_obj_begin(&b);
        jb_key(&b, "name"); jb_str(&b, c->pages[p].name);
        jb_key(&b, "keys");
        jb_arr_begin(&b);
        for (k = 0; k < PAGE_KEYS; k++) {
            const deck_key *key = &c->pages[p].keys[k];
            const char *img = x && x->img ? x->img(p, k, x->ctx) : NULL;
            if (key->kind == ACT_NONE) { jb_null(&b); continue; }
            jb_obj_begin(&b);
            jb_key(&b, "title"); jb_str(&b, key->title);
            jb_key(&b, "action"); cfg_write_action(&b, key);
            jb_key(&b, "img");
            if (img) data_url(&b, img); else jb_null(&b);
            jb_obj_end(&b);
        }
        jb_arr_end(&b);
        jb_obj_end(&b);
    }
    jb_arr_end(&b);
    jb_key(&b, "plugins"); jb_raw(&b, x && x->plugins_json ? x->plugins_json : "[]");
    jb_key(&b, "obs");
    jb_obj_begin(&b);
    jb_key(&b, "host"); jb_str(&b, c->obs_host);
    jb_key(&b, "port"); jb_int(&b, c->obs_port);
    jb_key(&b, "hasPassword"); jb_bool(&b, c->obs_secret != NULL);
    jb_key(&b, "connected"); jb_bool(&b, x && x->obs_connected);
    jb_obj_end(&b);
    jb_obj_end(&b);
    s = jb_take(&b);
    jb_free(&b);
    return s;
}
