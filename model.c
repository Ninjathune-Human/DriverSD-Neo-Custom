/* model.c - configuration et format config.json. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "model.h"
#include "json.h"

static char *dupstr(const char *s)
{
    size_t n;
    char *d;
    if (!s) return NULL;
    n = strlen(s) + 1;
    d = (char *)malloc(n);
    if (d) memcpy(d, s, n);
    return d;
}

void utf8_copy(char *dst, size_t size, const char *src)
{
    size_t n;
    if (!size) return;
    if (!src) src = "";
    n = strlen(src);
    if (n >= size) {
        n = size - 1;
        /* recule tant que l'octet suivant est un octet de continuation */
        while (n > 0 && ((unsigned char)src[n] & 0xC0) == 0x80) n--;
    }
    memcpy(dst, src, n);
    dst[n] = 0;
}

static void page_name(deck_page *p, int index)
{
    snprintf(p->name, sizeof p->name, "Page %d", index + 1);
}

void cfg_clear_key(deck_key *k)
{
    free(k->icon);
    memset(k, 0, sizeof *k);
}

const char *const BAR_FONTS[BAR_FONT_COUNT] = { "Segoe UI", "Bahnschrift", "Calibri", "Corbel", "Arial", "Verdana",
                                                "Trebuchet MS", "Georgia", "Cambria", "Consolas" };
const char *const BAR_ITEM_IDS[BAR_ITEMS] = { "time", "date", "name", "dots" };
const char *const BAR_ALIGNS[3] = { "left", "center", "right" };

void cfg_bar_default(bar_item items[BAR_ITEMS])
{
    static const bar_item def[BAR_ITEMS] = {
        { 16, 29, 30, ALIGN_LEFT, "Segoe UI" }, { 232, 29, 14, ALIGN_RIGHT, "Segoe UI" },
        { 16, 29, 22, ALIGN_LEFT, "Segoe UI" }, { 232, 29, 6, ALIGN_RIGHT, "Segoe UI" } };
    memcpy(items, def, sizeof def);
}

static int index_of(const char *const *list, int n, const char *s)
{
    int i;
    for (i = 0; s && i < n; i++)
        if (strcmp(list[i], s) == 0) return i;
    return -1;
}

int bar_font_valid(const char *font) { return index_of(BAR_FONTS, BAR_FONT_COUNT, font) >= 0; }
int bar_item_index(const char *id) { return index_of(BAR_ITEM_IDS, BAR_ITEMS, id); }
int bar_align_index(const char *id) { return index_of(BAR_ALIGNS, 3, id); }

int bar_size_valid(int item, int size)
{
    return item == BAR_DOTS ? size >= 4 && size <= 16 : size >= 10 && size <= 48;
}

/* Lit un element : chaque champ absent ou invalide garde sa valeur par defaut. */
static void read_bar_item(bar_item *it, int item, const jval *j)
{
    double x = json_num(json_get(j, "x"), -1), y = json_num(json_get(j, "y"), -1), sz = json_num(json_get(j, "size"), 0);
    int a = bar_align_index(json_str(json_get(j, "align"), NULL));
    const char *f = json_str(json_get(j, "font"), NULL);
    if (json_type(j) != J_OBJ) return;
    if (x >= 0 && x <= BAR_W) it->x = (int)x;
    if (y >= 0 && y <= BAR_H) it->y = (int)y;
    if (sz >= 4 && sz <= 48 && bar_size_valid(item, (int)sz)) it->size = (int)sz;
    if (a >= 0) it->align = (bar_align)a;
    if (bar_font_valid(f)) memcpy(it->font, f, strlen(f) + 1);
}

void cfg_default(deck_config *c)
{
    memset(c, 0, sizeof *c);
    c->page_count = 1;
    page_name(&c->pages[0], 0);
    c->bar = BAR_PAGE;
    cfg_bar_default(c->items);
    c->touch_light = 1;
    strcpy(c->obs_host, "127.0.0.1");
    c->obs_port = 4455;
}

void cfg_free(deck_config *c)
{
    int p, k;
    for (p = 0; p < MAX_PAGES; p++)
        for (k = 0; k < PAGE_KEYS; k++) cfg_clear_key(&c->pages[p].keys[k]);
    free(c->obs_secret);
    c->obs_secret = NULL;
}

/* ---------- lecture ---------- */

static const char *OBS_OPS[] = { "scene", "record", "stream", "mute" };

int cfg_parse_action(deck_key *k, const jval *a, int page_count)
{
    const char *type = json_str(json_get(a, "type"), "");
    if (strcmp(type, "open") == 0) {
        const char *t = json_str(json_get(a, "target"), "");
        if (!*t) return -1;
        utf8_copy(k->target, sizeof k->target, t);
        k->kind = ACT_OPEN;
        return 0;
    }
    if (strcmp(type, "hotkey") == 0) {
        const jval *vk = json_get(a, "vk");
        size_t i, n = json_len(vk);
        if (json_type(vk) != J_ARR || n < 1 || n > 4) return -1;
        for (i = 0; i < n; i++) {
            double v = json_num(json_at(vk, i), -1);
            if (v < 1 || v > 254 || v != (double)(int)v) return -1;
            k->vk[i] = (unsigned short)v;
        }
        k->vk_count = (int)n;
        k->kind = ACT_HOTKEY;
        return 0;
    }
    if (strcmp(type, "obs") == 0) {
        const char *op = json_str(json_get(a, "op"), "");
        int i;
        for (i = 0; i < 4; i++) if (strcmp(op, OBS_OPS[i]) == 0) break;
        if (i == 4) return -1;
        k->obs = (obs_op)i;
        utf8_copy(k->obs_name, sizeof k->obs_name, json_str(json_get(a, "name"), ""));
        if ((k->obs == OBS_SCENE || k->obs == OBS_MUTE) && !k->obs_name[0]) return -1;
        k->kind = ACT_OBS;
        return 0;
    }
    if (strcmp(type, "folder") == 0) {
        double p = json_num(json_get(a, "page"), -1);
        if (p < 0 || p >= page_count || p != (double)(int)p) return -1;
        k->folder = (int)p;
        k->kind = ACT_FOLDER;
        return 0;
    }
    if (strcmp(type, "plugin") == 0) {
        const char *pl = json_str(json_get(a, "plugin"), "");
        const char *ac = json_str(json_get(a, "action"), "");
        if (!*pl || !*ac) return -1;
        utf8_copy(k->plugin, sizeof k->plugin, pl);
        utf8_copy(k->action, sizeof k->action, ac);
        k->kind = ACT_PLUGIN;
        return 0;
    }
    if (strcmp(type, "claude") == 0) {
        const char *w = json_str(json_get(a, "window"), "");
        if (strcmp(w, "session") == 0) k->claude = 0;
        else if (strcmp(w, "week") == 0) k->claude = 1;
        else return -1;
        k->kind = ACT_CLAUDE;
        return 0;
    }
    return -1;
}

static void read_key(deck_key *k, const jval *j, int page_count)
{
    const char *icon;
    if (json_type(j) != J_OBJ) return;
    if (cfg_parse_action(k, json_get(j, "action"), page_count) != 0) {
        cfg_clear_key(k);
        return;
    }
    utf8_copy(k->title, sizeof k->title, json_str(json_get(j, "title"), ""));
    icon = json_str(json_get(j, "icon"), NULL);
    if (icon && *icon) k->icon = dupstr(icon);
}

int cfg_from_json(deck_config *c, const char *text, size_t len)
{
    jval *root = json_parse(text, len);
    const jval *pages, *obs;
    int p, k, count;
    cfg_default(c);
    pages = json_get(root, "pages");
    if (json_type(root) != J_OBJ || json_type(pages) != J_ARR || json_len(pages) == 0) {
        json_free(root);
        return -1;
    }
    count = (int)json_len(pages);
    if (count > MAX_PAGES) count = MAX_PAGES;
    c->page_count = count;
    for (p = 0; p < count; p++) {
        const jval *pg = json_at(pages, (size_t)p);
        const jval *keys = json_get(pg, "keys");
        const char *name = json_str(json_get(pg, "name"), NULL);
        if (name && *name) utf8_copy(c->pages[p].name, sizeof c->pages[p].name, name);
        else page_name(&c->pages[p], p);
        for (k = 0; k < PAGE_KEYS && k < (int)json_len(keys); k++)
            read_key(&c->pages[p].keys[k], json_at(keys, (size_t)k), count);
    }
    if (strcmp(json_str(json_get(root, "infobar"), ""), "clock") == 0) c->bar = BAR_CLOCK;
    for (k = 0; k < BAR_ITEMS; k++)
        read_bar_item(&c->items[k], k, json_get(json_get(root, "bar"), BAR_ITEM_IDS[k]));
    c->touch_light = json_bool(json_get(root, "touchLight"), 1);
    obs = json_get(root, "obs");
    if (json_type(obs) == J_OBJ) {
        const char *host = json_str(json_get(obs, "host"), "");
        double port = json_num(json_get(obs, "port"), 0);
        const char *secret = json_str(json_get(obs, "secret"), NULL);
        if (*host) utf8_copy(c->obs_host, sizeof c->obs_host, host);
        if (port >= 1 && port <= 65535) c->obs_port = (int)port;
        if (secret && *secret) c->obs_secret = dupstr(secret);
    }
    json_free(root);
    return 0;
}

/* ---------- ecriture ---------- */

void cfg_write_action(jbuf *b, const deck_key *k)
{
    int i;
    jb_obj_begin(b);
    jb_key(b, "type");
    switch (k->kind) {
    case ACT_OPEN:
        jb_str(b, "open"); jb_key(b, "target"); jb_str(b, k->target);
        break;
    case ACT_HOTKEY:
        jb_str(b, "hotkey"); jb_key(b, "vk"); jb_arr_begin(b);
        for (i = 0; i < k->vk_count && i < 4; i++) jb_int(b, k->vk[i]);
        jb_arr_end(b);
        break;
    case ACT_OBS:
        jb_str(b, "obs"); jb_key(b, "op"); jb_str(b, OBS_OPS[k->obs]);
        jb_key(b, "name"); jb_str(b, k->obs_name);
        break;
    case ACT_FOLDER:
        jb_str(b, "folder"); jb_key(b, "page"); jb_int(b, k->folder);
        break;
    case ACT_PLUGIN:
        jb_str(b, "plugin"); jb_key(b, "plugin"); jb_str(b, k->plugin);
        jb_key(b, "action"); jb_str(b, k->action);
        break;
    case ACT_CLAUDE:
        jb_str(b, "claude"); jb_key(b, "window"); jb_str(b, k->claude ? "week" : "session");
        break;
    default:
        jb_str(b, "none");
    }
    jb_obj_end(b);
}

static void write_key(jbuf *b, const deck_key *k)
{
    if (k->kind == ACT_NONE) { jb_null(b); return; }
    jb_obj_begin(b);
    jb_key(b, "title"); jb_str(b, k->title);
    if (k->icon) { jb_key(b, "icon"); jb_str(b, k->icon); }
    jb_key(b, "action");
    cfg_write_action(b, k);
    jb_obj_end(b);
}

void cfg_write_bar(jbuf *b, const bar_item items[BAR_ITEMS])
{
    int i;
    jb_obj_begin(b);
    for (i = 0; i < BAR_ITEMS; i++) {
        jb_key(b, BAR_ITEM_IDS[i]);
        jb_obj_begin(b);
        jb_key(b, "x"); jb_int(b, items[i].x);
        jb_key(b, "y"); jb_int(b, items[i].y);
        jb_key(b, "size"); jb_int(b, items[i].size);
        jb_key(b, "align"); jb_str(b, BAR_ALIGNS[items[i].align]);
        if (i != BAR_DOTS) { jb_key(b, "font"); jb_str(b, items[i].font); }
        jb_obj_end(b);
    }
    jb_obj_end(b);
}

char *cfg_to_json(const deck_config *c, int with_secret)
{
    jbuf b;
    int p, k;
    jb_init(&b);
    jb_obj_begin(&b);
    jb_key(&b, "version"); jb_int(&b, 1);
    jb_key(&b, "infobar"); jb_str(&b, c->bar == BAR_CLOCK ? "clock" : "page");
    jb_key(&b, "bar");
    cfg_write_bar(&b, c->items);
    jb_key(&b, "touchLight"); jb_bool(&b, c->touch_light);
    jb_key(&b, "obs");
    jb_obj_begin(&b);
    jb_key(&b, "host"); jb_str(&b, c->obs_host);
    jb_key(&b, "port"); jb_int(&b, c->obs_port);
    if (with_secret && c->obs_secret) { jb_key(&b, "secret"); jb_str(&b, c->obs_secret); }
    jb_obj_end(&b);
    jb_key(&b, "pages");
    jb_arr_begin(&b);
    for (p = 0; p < c->page_count; p++) {
        jb_obj_begin(&b);
        jb_key(&b, "name"); jb_str(&b, c->pages[p].name);
        jb_key(&b, "keys");
        jb_arr_begin(&b);
        for (k = 0; k < PAGE_KEYS; k++) write_key(&b, &c->pages[p].keys[k]);
        jb_arr_end(&b);
        jb_obj_end(&b);
    }
    jb_arr_end(&b);
    jb_obj_end(&b);
    {
        char *s = jb_take(&b);
        jb_free(&b);
        return s;
    }
}

/* ---------- operations ---------- */

int cfg_add_page(deck_config *c)
{
    int i = c->page_count;
    if (i >= MAX_PAGES) return -1;
    memset(&c->pages[i], 0, sizeof c->pages[i]);
    page_name(&c->pages[i], i);
    c->page_count++;
    return i;
}

int cfg_delete_page(deck_config *c, int p)
{
    int i, k;
    if (c->page_count <= 1 || p < 0 || p >= c->page_count) return -1;
    for (k = 0; k < PAGE_KEYS; k++) cfg_clear_key(&c->pages[p].keys[k]);
    for (i = p; i < c->page_count - 1; i++) c->pages[i] = c->pages[i + 1];
    memset(&c->pages[c->page_count - 1], 0, sizeof c->pages[0]);
    c->page_count--;
    for (i = 0; i < c->page_count; i++)
        for (k = 0; k < PAGE_KEYS; k++) {
            deck_key *key = &c->pages[i].keys[k];
            if (key->kind != ACT_FOLDER) continue;
            if (key->folder == p) cfg_clear_key(key);
            else if (key->folder > p) key->folder--;
        }
    return 0;
}

int cfg_page_has_keys(const deck_config *c, int p)
{
    int k;
    if (p < 0 || p >= c->page_count) return 0;
    for (k = 0; k < PAGE_KEYS; k++)
        if (c->pages[p].keys[k].kind != ACT_NONE) return 1;
    return 0;
}

void cfg_swap_keys(deck_config *c, int pa, int ka, int pb, int kb)
{
    deck_key t;
    if (pa < 0 || pa >= c->page_count || pb < 0 || pb >= c->page_count) return;
    if (ka < 0 || ka >= PAGE_KEYS || kb < 0 || kb >= PAGE_KEYS) return;
    t = c->pages[pa].keys[ka];
    c->pages[pa].keys[ka] = c->pages[pb].keys[kb];
    c->pages[pb].keys[kb] = t;
}

int cfg_step_page(const deck_config *c, int from, int dir)
{
    int n = c->page_count;
    if (n <= 1) return 0;
    return ((from + (dir < 0 ? -1 : 1)) % n + n) % n;
}

int cfg_clear_plugin(deck_config *c, const char *plugin_id)
{
    int p, k, n = 0;
    for (p = 0; p < c->page_count; p++)
        for (k = 0; k < PAGE_KEYS; k++) {
            deck_key *key = &c->pages[p].keys[k];
            if (key->kind == ACT_PLUGIN && strcmp(key->plugin, plugin_id) == 0) {
                cfg_clear_key(key);
                n++;
            }
        }
    return n;
}
