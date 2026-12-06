/* Tests du lecteur et de l'ecrivain JSON (json.h). */
#include <stdlib.h>
#include "check.h"
#include "json.h"

static jval *P(const char *s) { return json_parse(s, strlen(s)); }

static void test_parse_values(void)
{
    jval *v = P("{\"a\":[1,-1.5e3,true,null,\"\\u00e9\\n\\\"\"],\"b\":{}}");
    const jval *a;
    CHECK(v != NULL);
    CHECK(json_type(json_get(v, "b")) == J_OBJ);
    a = json_get(v, "a");
    CHECK(json_type(a) == J_ARR && json_len(a) == 5);
    CHECK(json_num(json_at(a, 0), 0) == 1.0);
    CHECK(json_num(json_at(a, 1), 0) == -1500.0);
    CHECK(json_bool(json_at(a, 2), 0) == 1);
    CHECK(json_type(json_at(a, 3)) == J_NULL);
    CHECK_STR(json_str(json_at(a, 4), ""), "\xC3\xA9\n\"");
    CHECK(json_at(a, 5) == NULL);
    CHECK_STR(json_str(json_get(v, "zz"), "def"), "def");
    CHECK(json_num(json_get(v, "b"), 7) == 7);
    CHECK(json_len(v) == 2);
    CHECK_STR(json_key_at(v, 1), "b");
    json_free(v);
}

static void test_parse_unicode(void)
{
    jval *e = P("\"\\ud83c\\udfae\"");
    CHECK_STR(json_str(e, ""), "\xF0\x9F\x8E\xAE");
    json_free(e);
    e = P("\"\xC3\x89lite\"");                       /* UTF-8 brut conserve */
    CHECK_STR(json_str(e, ""), "\xC3\x89lite");
    json_free(e);
    CHECK(P("\"\\ud83c\"") == NULL);                  /* surrogate seule */
    CHECK(P("\"\\u00\"") == NULL);
}

static void test_parse_errors(void)
{
    char deep[200];
    int i;
    CHECK(P("[1,]") == NULL);
    CHECK(P("\"abc") == NULL);
    CHECK(P("{\"a\":1,}") == NULL);
    CHECK(P("{\"a\" 1}") == NULL);
    CHECK(P("[1] x") == NULL);
    CHECK(P("") == NULL);
    CHECK(P("tru") == NULL);
    CHECK(P("\"a\x01\"") == NULL);                   /* caractere de controle brut */
    for (i = 0; i < 65; i++) deep[i] = '[';
    for (i = 0; i < 65; i++) deep[65 + i] = ']';
    deep[130] = 0;
    CHECK(P(deep) == NULL);
    for (i = 0; i < 64; i++) deep[64 + i] = ']';        /* 64 niveaux : accepte */
    deep[128] = 0;
    {
        jval *ok = P(deep);
        CHECK(ok != NULL);
        json_free(ok);
    }
    {
        jval *b = json_parse("\xEF\xBB\xBF{}", 5);
        CHECK(b != NULL && json_type(b) == J_OBJ);
        json_free(b);
    }
    CHECK(json_type(NULL) == J_NULL);
}

static void test_write(void)
{
    jbuf b;
    char *s;
    jb_init(&b);
    jb_obj_begin(&b);
    jb_key(&b, "t"); jb_str(&b, "\xC3\xA9\"\x01");
    jb_key(&b, "n"); jb_arr_begin(&b); jb_int(&b, 1); jb_int(&b, 2); jb_arr_end(&b);
    jb_key(&b, "x"); jb_null(&b);
    jb_key(&b, "y"); jb_bool(&b, 1);
    jb_key(&b, "z"); jb_num(&b, 0.5);
    jb_key(&b, "r"); jb_raw(&b, "{\"k\":[]}");
    jb_key(&b, "s"); jb_str(&b, NULL);
    jb_obj_end(&b);
    s = jb_take(&b);
    CHECK_STR(s, "{\"t\":\"\xC3\xA9\\\"\\u0001\",\"n\":[1,2],\"x\":null,\"y\":true,\"z\":0.5,\"r\":{\"k\":[]},\"s\":null}");
    {
        jval *back = json_parse(s, strlen(s));
        CHECK(back != NULL && json_num(json_get(back, "z"), 0) == 0.5);
        CHECK_STR(json_str(json_get(back, "t"), ""), "\xC3\xA9\"\x01");
        json_free(back);
    }
    free(s);
    jb_free(&b);
}

static void test_value_copy(void)
{
    const char *src = "{\"z\":1,\"a\":[1,2.5,-3,true,false,null,\"x\\\"\xC3\xA9\"],"
                      "\"n\":{\"k\":null,\"b\":{}},\"big\":1780000000000,\"s\":\"\"}";
    jval *v = json_parse(src, strlen(src)), *w;
    jbuf b;
    char *out;
    size_t i;
    CHECK(v != NULL);
    jb_init(&b);
    jb_value(&b, v);
    out = jb_take(&b);
    CHECK(out != NULL);
    w = json_parse(out, strlen(out));
    CHECK(w != NULL);
    CHECK(json_len(w) == json_len(v));
    for (i = 0; i < json_len(v); i++) CHECK_STR(json_key_at(w, i), json_key_at(v, i));
    CHECK_STR(json_key_at(w, 0), "z");
    CHECK(json_num(json_get(w, "z"), 0) == 1);
    CHECK(json_len(json_get(w, "a")) == 7);
    CHECK(json_num(json_at(json_get(w, "a"), 1), 0) == 2.5);
    CHECK(json_num(json_at(json_get(w, "a"), 2), 0) == -3);
    CHECK(json_bool(json_at(json_get(w, "a"), 3), 0) == 1);
    CHECK(json_type(json_at(json_get(w, "a"), 4)) == J_BOOL && json_bool(json_at(json_get(w, "a"), 4), 1) == 0);
    CHECK(json_type(json_at(json_get(w, "a"), 5)) == J_NULL);
    CHECK_STR(json_str(json_at(json_get(w, "a"), 6), ""), "x\"\xC3\xA9");
    CHECK(json_type(json_get(json_get(w, "n"), "k")) == J_NULL);
    CHECK(json_type(json_get(json_get(w, "n"), "b")) == J_OBJ);
    CHECK(json_num(json_get(w, "big"), 0) == 1780000000000.0);
    CHECK_STR(json_str(json_get(w, "s"), "?"), "");
    json_free(w);
    json_free(v);
    free(out);
    jb_free(&b);
}

static void test_value_nonfinite(void)
{
    const char *src = "[1e999,-1e999,1e30,9223372036854775808]";
    jval *v = json_parse(src, strlen(src));
    jbuf b;
    char *out;
    jval *w;
    CHECK(v != NULL);
    jb_init(&b);
    jb_value(&b, v);
    out = jb_take(&b);
    CHECK(out != NULL);
    if (out) {
        CHECK(strstr(out, "inf") == NULL && strstr(out, "nan") == NULL);
        w = json_parse(out, strlen(out));
        CHECK(w != NULL && json_len(w) == 4);
        CHECK(json_type(json_at(w, 0)) == J_NULL);
        CHECK(json_type(json_at(w, 1)) == J_NULL);
        CHECK(json_num(json_at(w, 2), 0) == 1e30);
        json_free(w);
        free(out);
    }
    json_free(v);
    jb_free(&b);
}

int main(void)
{
    test_parse_values();
    test_parse_unicode();
    test_parse_errors();
    test_write();
    test_value_copy();
    test_value_nonfinite();
    FIN("test_json");
}
