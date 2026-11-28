/* pluginmf.c - lecture et validation de plugin.json. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pluginmf.h"
#include "json.h"
#include "model.h"

static int fail(char *err, size_t n, const char *fmt, const char *arg)
{
    if (err && n) snprintf(err, n, fmt, arg ? arg : "");
    return -1;
}

int pl_id_safe(const char *id)
{
    size_t n = 0;
    int only_dots = 1;
    if (!id) return 0;
    for (; id[n]; n++) {
        char c = id[n];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-'))
            return 0;
        if (c != '.') only_dots = 0;
    }
    return n >= 1 && n <= 127 && !only_dots;
}

int pl_path_safe(const char *rel)
{
    const char *s, *seg;
    if (!rel || !*rel || rel[0] == '/' || rel[0] == '\\' || strchr(rel, ':')) return 0;
    if (strlen(rel) >= 260) return 0;
    seg = rel;
    for (s = rel;; s++) {
        if (*s == '/' || *s == '\\' || *s == 0) {
            size_t n = (size_t)(s - seg);
            if (n == 0 || (n == 2 && seg[0] == '.' && seg[1] == '.')) return 0;
            if (*s == 0) break;
            seg = s + 1;
        }
    }
    return 1;
}

static void free_action(pl_action *a)
{
    int i;
    for (i = 0; i < a->argc; i++) free(a->argv[i]);
    free(a->argv);
    a->argv = NULL;
    a->argc = 0;
}

void pl_free(pl_manifest *m)
{
    int i;
    for (i = 0; i < m->action_count; i++) free_action(&m->actions[i]);
    free(m->actions);
    memset(m, 0, sizeof *m);
}

static char *dupstr(const char *s)
{
    size_t n = strlen(s) + 1;
    char *d = (char *)malloc(n);
    if (d) memcpy(d, s, n);
    return d;
}

static int parse_action(pl_action *a, const jval *j, char *err, size_t n)
{
    const jval *states = json_get(j, "states"), *run = json_get(j, "run");
    const char *id = json_str(json_get(j, "id"), ""), *name = json_str(json_get(j, "name"), "");
    const char *icon = json_str(json_get(j, "icon"), NULL), *on = json_str(json_get(j, "onPress"), "none");
    double timeout = json_num(json_get(j, "timeout"), 45);
    size_t i;

    if (json_type(j) != J_OBJ) return fail(err, n, "Action invalide%s", NULL);
    if (!pl_id_safe(id) || strlen(id) >= sizeof a->id) return fail(err, n, "Identifiant d'action invalide : %s", id);
    if (!*name) return fail(err, n, "Champ manquant : name (action %s)", id);
    utf8_copy(a->id, sizeof a->id, id);
    utf8_copy(a->name, sizeof a->name, name);
    utf8_copy(a->desc, sizeof a->desc, json_str(json_get(j, "description"), ""));
    if (icon) {
        if (!pl_path_safe(icon)) return fail(err, n, "Chemin refus\xC3\xA9 : %s", icon);
        utf8_copy(a->icon, sizeof a->icon, icon);
    }
    if (json_type(states) != J_ARR || json_len(states) < 1 || json_len(states) > 8)
        return fail(err, n, "Champ manquant : states (de 1 \xC3\xA0 8 \xC3\xA9tats)%s", NULL);
    for (i = 0; i < json_len(states); i++) {
        const jval *s = json_at(states, i);
        const char *sn = json_str(json_get(s, "name"), ""), *img = json_str(json_get(s, "image"), "");
        if (!*sn || strlen(sn) >= sizeof a->states[0].name) return fail(err, n, "Nom d'\xC3\xA9tat invalide : %s", sn);
        if (!pl_path_safe(img)) return fail(err, n, "Chemin refus\xC3\xA9 : %s", img);
        utf8_copy(a->states[i].name, sizeof a->states[i].name, sn);
        utf8_copy(a->states[i].image, sizeof a->states[i].image, img);
    }
    a->state_count = (int)json_len(states);
    if (json_type(run) != J_ARR || json_len(run) < 1 || !*json_str(json_at(run, 0), ""))
        return fail(err, n, "Champ manquant : run (action %s)", id);
    a->argv = (char **)calloc(json_len(run), sizeof *a->argv);
    if (!a->argv) return fail(err, n, "M\xC3\xA9moire insuffisante%s", NULL);
    for (i = 0; i < json_len(run); i++) {
        const char *arg = json_str(json_at(run, i), NULL);
        if (!arg) return fail(err, n, "Argument invalide dans run (action %s)", id);
        a->argv[i] = dupstr(arg);
        if (!a->argv[i]) return fail(err, n, "M\xC3\xA9moire insuffisante%s", NULL);
        a->argc = (int)i + 1;
    }
    if (timeout < 1 || timeout > 600) return fail(err, n, "D\xC3\xA9lai invalide (1 \xC3\xA0 600 s) : action %s", id);
    a->timeout_s = (int)timeout;
    if (strcmp(on, "next-state") == 0) a->next_state = 1;
    else if (strcmp(on, "none") != 0) return fail(err, n, "Valeur de onPress invalide : %s", on);
    return 0;
}

int pl_parse(pl_manifest *m, const char *json, size_t len, char *err, size_t errlen)
{
    jval *root = json_parse(json, len);
    const jval *actions;
    const char *id, *name;
    size_t i;
    int rc = 0;

    memset(m, 0, sizeof *m);
    if (err && errlen) err[0] = 0;
    if (json_type(root) != J_OBJ) {
        json_free(root);
        return fail(err, errlen, "plugin.json illisible%s", NULL);
    }
    id = json_str(json_get(root, "id"), "");
    name = json_str(json_get(root, "name"), "");
    actions = json_get(root, "actions");
    if (!pl_id_safe(id)) rc = fail(err, errlen, "Identifiant de plug-in invalide : %s", id);
    else if (!*name) rc = fail(err, errlen, "Champ manquant : name%s", NULL);
    else if (json_type(actions) != J_ARR || json_len(actions) == 0)
        rc = fail(err, errlen, "Champ manquant : actions%s", NULL);
    if (rc == 0) {
        utf8_copy(m->id, sizeof m->id, id);
        utf8_copy(m->name, sizeof m->name, name);
        utf8_copy(m->version, sizeof m->version, json_str(json_get(root, "version"), ""));
        utf8_copy(m->author, sizeof m->author, json_str(json_get(root, "author"), ""));
        m->actions = (pl_action *)calloc(json_len(actions), sizeof *m->actions);
        if (!m->actions) rc = fail(err, errlen, "M\xC3\xA9moire insuffisante%s", NULL);
    }
    for (i = 0; rc == 0 && i < json_len(actions); i++) {
        m->action_count = (int)i + 1;
        rc = parse_action(&m->actions[i], json_at(actions, i), err, errlen);
    }
    json_free(root);
    if (rc != 0) pl_free(m);
    return rc;
}

int pl_state_from_output(const pl_action *a, const char *out, size_t len)
{
    size_t i = len, start, end;
    if (!out || !len) return -1;
    /* derniere ligne de la forme ETAT:<nom>, en remontant depuis la fin */
    while (i > 0) {
        end = i;
        while (i > 0 && out[i - 1] != '\n') i--;
        start = i;
        if (i > 0) i--;
        while (end > start && out[end - 1] == '\r') end--;
        if (end - start >= 5 && memcmp(out + start, "ETAT:", 5) == 0) {
            size_t n = end - start - 5;
            int s;
            for (s = 0; s < a->state_count; s++)
                if (n && strlen(a->states[s].name) == n && memcmp(a->states[s].name, out + start + 5, n) == 0)
                    return s;
            return -1;
        }
    }
    return -1;
}

char *pl_expand(const char *arg, const char *plugin_dir)
{
    const char *tok = "{plugin}", *p;
    size_t tl = strlen(tok), dl = strlen(plugin_dir), count = 0;
    char *out, *o;
    for (p = arg; (p = strstr(p, tok)) != NULL; p += tl) count++;
    out = (char *)malloc(strlen(arg) + count * dl + 1);
    if (!out) return NULL;
    o = out;
    for (p = arg; *p;) {
        if (strncmp(p, tok, tl) == 0) { memcpy(o, plugin_dir, dl); o += dl; p += tl; }
        else *o++ = *p++;
    }
    *o = 0;
    return out;
}
