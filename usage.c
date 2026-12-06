/* usage.c - consommation Claude : analyse des reponses, identifiants, textes. Code pur. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "json.h"
#include "usage.h"

#define US_CLIENT_ID "9d1c250a-e61b-44d9-88ed-5944d1962f5e"

int us_level(double pct)
{
    if (pct >= 100.0) return 3;
    if (pct >= 90.0) return 2;
    if (pct >= 70.0) return 1;
    return 0;
}

/* Jours depuis 1970-01-01 pour une date civile (algorithme de H. Hinnant). */
static long long days_from_civil(long long y, int m, int d)
{
    long long era, yoe, doy, doe;
    y -= m <= 2;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static int digits(const char **p, int n, int *out)
{
    int i, v = 0;
    for (i = 0; i < n; i++) {
        if ((*p)[i] < '0' || (*p)[i] > '9') return -1;
        v = v * 10 + ((*p)[i] - '0');
    }
    *p += n;
    *out = v;
    return 0;
}

int us_parse_iso(const char *s, long long *epoch)
{
    int Y, M, D, h, mi, se, oh = 0, om = 0, sign = 0;
    if (!s || !epoch) return -1;
    if (digits(&s, 4, &Y) || *s++ != '-' || digits(&s, 2, &M) || *s++ != '-' || digits(&s, 2, &D)) return -1;
    if (*s != 'T' && *s != ' ') return -1;
    s++;
    if (digits(&s, 2, &h) || *s++ != ':' || digits(&s, 2, &mi) || *s++ != ':' || digits(&s, 2, &se)) return -1;
    if (M < 1 || M > 12 || D < 1 || D > 31 || h > 23 || mi > 59 || se > 60) return -1;
    if (*s == '.') {
        s++;
        if (*s < '0' || *s > '9') return -1;
        while (*s >= '0' && *s <= '9') s++;
    }
    if (*s == 'Z' || *s == 'z') {
        s++;
    } else if (*s == '+' || *s == '-') {
        sign = *s == '+' ? 1 : -1;
        s++;
        if (digits(&s, 2, &oh)) return -1;
        if (*s == ':') s++;
        if (digits(&s, 2, &om)) return -1;
        if (oh > 23 || om > 59) return -1;
    }
    if (*s) return -1;
    *epoch = days_from_civil(Y, M, D) * 86400LL + h * 3600LL + mi * 60LL + se
             - sign * (oh * 3600LL + om * 60LL);
    return 0;
}

static double clamp_pct(double v)
{
    if (!(v > 0.0)) return 0.0;
    if (v > 100.0) return 100.0;
    return v;
}

/* Lit une fenetre : nombre dans `num_key`, date facultative dans resets_at. */
static void read_win(const jval *o, const char *num_key, us_win *w)
{
    const jval *n, *r;
    long long t;
    if (!o || json_type(o) != J_OBJ) return;
    n = json_get(o, num_key);
    if (!n || json_type(n) != J_NUM) return;
    w->present = 1;
    w->pct = clamp_pct(json_num(n, 0));
    w->resets_at = 0;
    r = json_get(o, "resets_at");
    if (r && json_type(r) == J_STR && us_parse_iso(json_str(r, ""), &t) == 0) w->resets_at = t;
}

int us_parse_usage(const char *json, size_t len, us_data *d)
{
    jval *v;
    const jval *lim;
    size_t i;
    int ok;
    memset(d, 0, sizeof *d);
    v = json_parse(json, len);
    if (!v) return -1;
    if (json_type(v) != J_OBJ) { json_free(v); return -1; }
    read_win(json_get(v, "five_hour"), "utilization", &d->w[US_SESSION]);
    read_win(json_get(v, "seven_day"), "utilization", &d->w[US_WEEK]);
    lim = json_get(v, "limits");
    if (lim && json_type(lim) == J_ARR) {
        for (i = 0; i < json_len(lim); i++) {
            const jval *e = json_at(lim, i);
            const char *k = json_str(json_get(e, "kind"), "");
            if (strcmp(k, "session") == 0 && !d->w[US_SESSION].present)
                read_win(e, "percent", &d->w[US_SESSION]);
            else if (strcmp(k, "weekly_all") == 0 && !d->w[US_WEEK].present)
                read_win(e, "percent", &d->w[US_WEEK]);
        }
    }
    ok = d->w[US_SESSION].present || d->w[US_WEEK].present;
    json_free(v);
    return ok ? 0 : -1;
}

int us_parse_creds(const char *json, size_t len, us_creds *c)
{
    jval *v;
    const jval *o;
    const char *a, *r;
    int rc = -1;
    memset(c, 0, sizeof *c);
    v = json_parse(json, len);
    if (!v) return -1;
    o = json_get(v, "claudeAiOauth");
    if (o && json_type(o) == J_OBJ) {
        a = json_str(json_get(o, "accessToken"), "");
        r = json_str(json_get(o, "refreshToken"), "");
        if (*a && strlen(a) < sizeof c->access && strlen(r) < sizeof c->refresh) {
            strcpy(c->access, a);
            strcpy(c->refresh, r);
            c->expires_ms = json_num(json_get(o, "expiresAt"), 0);
            rc = 0;
        }
    }
    json_free(v);
    return rc;
}

char *us_refresh_body(const char *refresh_token)
{
    jbuf b;
    jb_init(&b);
    jb_obj_begin(&b);
    jb_key(&b, "grant_type"); jb_str(&b, "refresh_token");
    jb_key(&b, "refresh_token"); jb_str(&b, refresh_token ? refresh_token : "");
    jb_key(&b, "client_id"); jb_str(&b, US_CLIENT_ID);
    jb_obj_end(&b);
    return jb_take(&b);
}

char *us_apply_refresh(const char *creds, size_t len, const char *resp, size_t rlen, double now_ms)
{
    jval *cv = NULL, *rv = NULL;
    const jval *o, *at, *ei, *rt;
    const char *new_rt;
    jbuf b;
    char *out = NULL;
    size_t i;
    int seen_a = 0, seen_r = 0, seen_e = 0;

    rv = json_parse(resp, rlen);
    if (!rv) return NULL;
    at = json_get(rv, "access_token");
    ei = json_get(rv, "expires_in");
    rt = json_get(rv, "refresh_token");
    if (!at || json_type(at) != J_STR || !*json_str(at, "") || !ei || json_type(ei) != J_NUM) goto fin;
    /* duree finie, > 0 et raisonnable (borne ~31 ans) : evite tout cast indefini */
    if (!(json_num(ei, 0) > 0.0 && json_num(ei, 0) <= 1e9)) goto fin;
    new_rt = rt && json_type(rt) == J_STR ? json_str(rt, "") : "";
    cv = json_parse(creds, len);
    if (!cv || json_type(cv) != J_OBJ) goto fin;
    o = json_get(cv, "claudeAiOauth");
    if (!o || json_type(o) != J_OBJ) goto fin;

    jb_init(&b);
    jb_obj_begin(&b);
    for (i = 0; i < json_len(cv); i++) {
        const char *k = json_key_at(cv, i);
        jb_key(&b, k);
        if (strcmp(k, "claudeAiOauth") != 0) { jb_value(&b, json_at(cv, i)); continue; }
        jb_obj_begin(&b);
        for (size_t j = 0; j < json_len(o); j++) {
            const char *ok = json_key_at(o, j);
            jb_key(&b, ok);
            if (strcmp(ok, "accessToken") == 0) { jb_str(&b, json_str(at, "")); seen_a = 1; }
            else if (strcmp(ok, "expiresAt") == 0) {
                jb_int(&b, (long long)(now_ms + json_num(ei, 0) * 1000.0)); seen_e = 1;
            } else if (strcmp(ok, "refreshToken") == 0) {
                if (*new_rt) jb_str(&b, new_rt); else jb_value(&b, json_at(o, j));
                seen_r = 1;
            } else jb_value(&b, json_at(o, j));
        }
        if (!seen_a) { jb_key(&b, "accessToken"); jb_str(&b, json_str(at, "")); }
        if (!seen_e) { jb_key(&b, "expiresAt"); jb_int(&b, (long long)(now_ms + json_num(ei, 0) * 1000.0)); }
        if (!seen_r && *new_rt) { jb_key(&b, "refreshToken"); jb_str(&b, new_rt); }
        jb_obj_end(&b);
    }
    jb_obj_end(&b);
    out = jb_take(&b);
    jb_free(&b);
fin:
    json_free(cv);
    json_free(rv);
    return out;
}

void us_reset_text(int window, int wday, int hour, int minute, char out[24])
{
    static const char *const jours[7] = { "dim.", "lun.", "mar.", "mer.", "jeu.", "ven.", "sam." };
    if (window == US_WEEK) {
        if (wday < 0 || wday > 6) wday = 0;
        snprintf(out, 24, "%s %02d:%02d", jours[wday], hour % 100, minute % 100);
    } else {
        snprintf(out, 24, "%02d:%02d", hour % 100, minute % 100);
    }
}

void us_error_lines(int err, const char **l1, const char **l2)
{
    switch (err) {
    case US_E_CREDS:   *l1 = "Claude Code"; *l2 = "non connecté"; break;
    case US_E_EXPIRED: *l1 = "Session"; *l2 = "expirée"; break;
    case US_E_OFFLINE: *l1 = "Hors ligne"; *l2 = ""; break;
    case US_E_RATE:    *l1 = "API saturée"; *l2 = ""; break;
    case US_E_HTTP:    *l1 = "Erreur API"; *l2 = ""; break;
    case US_E_DATA:    *l1 = "Données"; *l2 = "absentes"; break;
    default:           *l1 = ""; *l2 = ""; break;
    }
}
