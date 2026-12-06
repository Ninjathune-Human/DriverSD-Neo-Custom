/* Tests du module usage (usage.h). */
#include <stdlib.h>
#include "check.h"
#include "json.h"
#include "usage.h"

#define S(x) x, strlen(x)

static void test_usage(void)
{
    us_data d;
    const char *ok = "{\"five_hour\":{\"utilization\":70,\"resets_at\":\"2026-12-06T17:30:00Z\"},"
                     "\"seven_day\":{\"utilization\":63.5,\"resets_at\":\"2026-12-09T10:00:00+00:00\"}}";
    CHECK(us_parse_usage(S(ok), &d) == 0);
    CHECK(d.w[US_SESSION].present && d.w[US_SESSION].pct == 70.0);
    CHECK(d.w[US_SESSION].resets_at == 1796578200LL);
    CHECK(d.w[US_WEEK].present && d.w[US_WEEK].pct == 63.5);
    CHECK(d.w[US_WEEK].resets_at == 1796810400LL);

    CHECK(us_parse_usage(S("{\"five_hour\":null,\"seven_day\":{\"utilization\":10}}"), &d) == 0);
    CHECK(!d.w[US_SESSION].present && d.w[US_WEEK].present);
    CHECK(d.w[US_WEEK].resets_at == 0);

    CHECK(us_parse_usage(S("{\"limits\":[{\"kind\":\"session\",\"percent\":12,"
                           "\"resets_at\":\"2026-12-06T17:30:00Z\"},"
                           "{\"kind\":\"weekly_all\",\"percent\":40}]}"), &d) == 0);
    CHECK(d.w[US_SESSION].present && d.w[US_SESSION].pct == 12.0);
    CHECK(d.w[US_SESSION].resets_at == 1796578200LL);
    CHECK(d.w[US_WEEK].present && d.w[US_WEEK].pct == 40.0);

    CHECK(us_parse_usage(S("{\"five_hour\":{\"utilization\":150},\"seven_day\":{\"utilization\":-3}}"), &d) == 0);
    CHECK(d.w[US_SESSION].pct == 100.0 && d.w[US_WEEK].pct == 0.0);

    CHECK(us_parse_usage(S("{\"five_hour\":{\"utilization\":\"abc\"}}"), &d) == -1);
    CHECK(us_parse_usage(S("{}"), &d) == -1);
    CHECK(us_parse_usage(S("pas du json"), &d) == -1);
}

static void test_level(void)
{
    CHECK(us_level(0) == 0);
    CHECK(us_level(69.9) == 0);
    CHECK(us_level(70) == 1);
    CHECK(us_level(89.9) == 1);
    CHECK(us_level(90) == 2);
    CHECK(us_level(99.9) == 2);
    CHECK(us_level(100) == 3);
}

static void test_iso(void)
{
    long long a = 0, b = 0, c = 0;
    CHECK(us_parse_iso("2026-12-06T17:30:00Z", &a) == 0);
    CHECK(a == 1796578200LL);
    CHECK(us_parse_iso("2026-12-06T18:30:00.123+01:00", &b) == 0);
    CHECK(b == a);
    CHECK(us_parse_iso("2026-12-06T12:30:00-05:00", &c) == 0);
    CHECK(c == a);
    CHECK(us_parse_iso("1970-01-01T00:00:00Z", &c) == 0 && c == 0);
    CHECK(us_parse_iso("2024-02-29T00:00:00Z", &c) == 0 && c == 1709164800LL);
    CHECK(us_parse_iso("", &c) == -1);
    CHECK(us_parse_iso("hier", &c) == -1);
    CHECK(us_parse_iso("2026-13-06T17:30:00Z", &c) == -1);
}

static const char *CREDS =
    "{\"claudeAiOauth\":{\"accessToken\":\"AT1\",\"refreshToken\":\"RT1\",\"expiresAt\":1780000000000,"
    "\"scopes\":[\"user:inference\",\"user:profile\"],\"subscriptionType\":\"max\"},"
    "\"mcpOAuth\":{\"srv\":{\"tok\":\"x\",\"n\":1.5}},\"autre\":true}";

static void test_creds(void)
{
    us_creds c;
    CHECK(us_parse_creds(S(CREDS), &c) == 0);
    CHECK_STR(c.access, "AT1");
    CHECK_STR(c.refresh, "RT1");
    CHECK(c.expires_ms == 1780000000000.0);
    CHECK(us_parse_creds(S("{\"autre\":1}"), &c) == -1);
    CHECK(us_parse_creds(S("{\"claudeAiOauth\":{\"accessToken\":\"\"}}"), &c) == -1);
    CHECK(us_parse_creds(S("{\"claudeAiOauth\":{}}"), &c) == -1);
    CHECK(us_parse_creds(S("n'importe quoi"), &c) == -1);
}

static void test_refresh_body(void)
{
    char *s = us_refresh_body("RT\"9");
    jval *v;
    CHECK(s != NULL);
    v = json_parse(s, strlen(s));
    CHECK(v != NULL);
    CHECK_STR(json_str(json_get(v, "grant_type"), ""), "refresh_token");
    CHECK_STR(json_str(json_get(v, "refresh_token"), ""), "RT\"9");
    CHECK_STR(json_str(json_get(v, "client_id"), ""), "9d1c250a-e61b-44d9-88ed-5944d1962f5e");
    json_free(v);
    free(s);
}

static void test_apply_refresh(void)
{
    const char *resp = "{\"access_token\":\"AT2\",\"refresh_token\":\"RT2\",\"expires_in\":3600}";
    char *s = us_apply_refresh(S(CREDS), S(resp), 1000.0);
    jval *v;
    const jval *o;
    CHECK(s != NULL);
    if (s) {
        v = json_parse(s, strlen(s));
        CHECK(v != NULL);
        o = json_get(v, "claudeAiOauth");
        CHECK_STR(json_str(json_get(o, "accessToken"), ""), "AT2");
        CHECK_STR(json_str(json_get(o, "refreshToken"), ""), "RT2");
        CHECK(json_num(json_get(o, "expiresAt"), 0) == 1000.0 + 3600.0 * 1000.0);
        CHECK_STR(json_str(json_get(o, "subscriptionType"), ""), "max");
        CHECK(json_len(json_get(o, "scopes")) == 2);
        CHECK_STR(json_str(json_at(json_get(o, "scopes"), 1), ""), "user:profile");
        CHECK(json_bool(json_get(v, "autre"), 0) == 1);
        CHECK_STR(json_str(json_get(json_get(json_get(v, "mcpOAuth"), "srv"), "tok"), ""), "x");
        CHECK(json_num(json_get(json_get(json_get(v, "mcpOAuth"), "srv"), "n"), 0) == 1.5);
        /* ordre des cles de la racine et de claudeAiOauth conserve */
        CHECK_STR(json_key_at(v, 0), "claudeAiOauth");
        CHECK_STR(json_key_at(v, 1), "mcpOAuth");
        CHECK_STR(json_key_at(o, 0), "accessToken");
        CHECK_STR(json_key_at(o, 3), "scopes");
        json_free(v);
        free(s);
    }

    /* sans refresh_token : l'ancien est garde */
    s = us_apply_refresh(S(CREDS), S("{\"access_token\":\"AT3\",\"expires_in\":60}"), 0.0);
    CHECK(s != NULL);
    if (s) {
        us_creds c;
        CHECK(us_parse_creds(S(s), &c) == 0);
        CHECK_STR(c.access, "AT3");
        CHECK_STR(c.refresh, "RT1");
        CHECK(c.expires_ms == 60000.0);
        free(s);
    }

    CHECK(us_apply_refresh(S(CREDS), S("{\"expires_in\":60}"), 0.0) == NULL);
    CHECK(us_apply_refresh(S(CREDS), S("{\"access_token\":\"A\"}"), 0.0) == NULL);
    CHECK(us_apply_refresh(S(CREDS), S("zzz"), 0.0) == NULL);
    CHECK(us_apply_refresh(S(CREDS), S("{\"access_token\":\"A\",\"expires_in\":0}"), 0.0) == NULL);
    CHECK(us_apply_refresh(S(CREDS), S("{\"access_token\":\"A\",\"expires_in\":-5}"), 0.0) == NULL);
    CHECK(us_apply_refresh(S(CREDS), S("{\"access_token\":\"A\",\"expires_in\":1e300}"), 0.0) == NULL);
    CHECK(us_apply_refresh(S(CREDS), S("{\"access_token\":\"A\",\"expires_in\":1e999}"), 0.0) == NULL);
    CHECK(us_apply_refresh(S("{\"autre\":1}"), S(resp), 0.0) == NULL);
}

static void test_reset_text(void)
{
    char o[24];
    us_reset_text(US_SESSION, 3, 18, 30, o);
    CHECK_STR(o, "18:30");
    us_reset_text(US_WEEK, 3, 11, 0, o);
    CHECK_STR(o, "mer. 11:00");
    us_reset_text(US_SESSION, 0, 9, 5, o);
    CHECK_STR(o, "09:05");
    us_reset_text(US_WEEK, 0, 9, 5, o);
    CHECK_STR(o, "dim. 09:05");
    us_reset_text(US_WEEK, 6, 23, 59, o);
    CHECK_STR(o, "sam. 23:59");
    us_reset_text(US_WEEK, 9, 1, 2, o);
    CHECK(strlen(o) < 24);
}

static void test_errors(void)
{
    const char *a, *b;
    us_error_lines(US_E_CREDS, &a, &b);   CHECK_STR(a, "Claude Code"); CHECK_STR(b, "non connect\xC3\xA9");
    us_error_lines(US_E_EXPIRED, &a, &b); CHECK_STR(a, "Session");     CHECK_STR(b, "expir\xC3\xA9" "e");
    us_error_lines(US_E_OFFLINE, &a, &b); CHECK_STR(a, "Hors ligne");  CHECK_STR(b, "");
    us_error_lines(US_E_RATE, &a, &b);    CHECK_STR(a, "API satur\xC3\xA9" "e"); CHECK_STR(b, "");
    us_error_lines(US_E_HTTP, &a, &b);    CHECK_STR(a, "Erreur API");  CHECK_STR(b, "");
    us_error_lines(US_E_DATA, &a, &b);    CHECK_STR(a, "Donn\xC3\xA9" "es"); CHECK_STR(b, "absentes");
    us_error_lines(US_E_NONE, &a, &b);    CHECK_STR(a, "");            CHECK_STR(b, "");
    us_error_lines(99, &a, &b);           CHECK_STR(a, "");            CHECK_STR(b, "");
}

int main(void)
{
    test_usage();
    test_level();
    test_iso();
    test_creds();
    test_refresh_body();
    test_apply_refresh();
    test_reset_text();
    test_errors();
    FIN("test_usage");
}
