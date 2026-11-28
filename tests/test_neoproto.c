/* Tests du protocole du Neo (neoproto.h) - aucune dependance Windows. */
#include "check.h"
#include "neoproto.h"

static unsigned char img[3000];

static void test_report_count(void)
{
    CHECK(neo_report_count(0) == 0);
    CHECK(neo_report_count(1) == 1);
    CHECK(neo_report_count(1016) == 1);
    CHECK(neo_report_count(1017) == 2);
    CHECK(neo_report_count(3000) == 3);
}

static void test_key_reports(void)
{
    unsigned char buf[1024];
    memset(buf, 0xAA, sizeof buf);
    CHECK(neo_build_image_report(buf, 1024, 3, img, 1500, 0) == 0);
    CHECK(buf[0] == 0x02 && buf[1] == 0x07 && buf[2] == 3 && buf[3] == 0);
    CHECK(buf[4] == (1016 & 0xFF) && buf[5] == (1016 >> 8) && buf[6] == 0 && buf[7] == 0);
    CHECK(memcmp(buf + 8, img, 1016) == 0);

    memset(buf, 0xAA, sizeof buf);
    CHECK(neo_build_image_report(buf, 1024, 3, img, 1500, 1) == 0);
    CHECK(buf[3] == 1 && buf[4] == (484 & 0xFF) && buf[5] == (484 >> 8) && buf[6] == 1 && buf[7] == 0);
    CHECK(memcmp(buf + 8, img + 1016, 484) == 0 && buf[8 + 484] == 0 && buf[1023] == 0);
}

static void test_bar_report(void)
{
    unsigned char buf[1024];
    CHECK(neo_build_image_report(buf, 1024, NEO_TARGET_BAR, img, 100, 0) == 0);
    CHECK(buf[0] == 0x02 && buf[1] == 0x0B && buf[2] == 0x00 && buf[3] == 1);
    CHECK(buf[4] == 100 && buf[5] == 0);
}

static void test_rejects(void)
{
    unsigned char buf[1024];
    CHECK(neo_build_image_report(buf, 1023, 0, img, 100, 0) == -1);
    CHECK(neo_build_image_report(buf, 1024, 8, img, 100, 0) == -1);
    CHECK(neo_build_image_report(buf, 1024, -2, img, 100, 0) == -1);
    CHECK(neo_build_image_report(buf, 1024, 0, img, 100, 1) == -1);
    CHECK(neo_build_image_report(buf, 1024, 0, img, 0, 0) == -1);
}

static void test_input(void)
{
    unsigned char in[14] = {1,0,0,0, 1,0,0,0,0,0,0,0, 0,1};
    unsigned char st[NEO_KEYS + NEO_TOUCH];
    CHECK(neo_parse_input(in, 14, st) == 0);
    CHECK(st[0] == 1 && st[1] == 0 && st[7] == 0 && st[8] == 0 && st[9] == 1);
    in[5] = 0x7F;
    CHECK(neo_parse_input(in, 14, st) == 0 && st[1] == 1);
    CHECK(neo_parse_input(in, 13, st) == -1);
}

static void test_features(void)
{
    unsigned char f[32];
    memset(f, 0xAA, sizeof f);
    CHECK(neo_build_brightness(f, 32, 150) == 0 && f[0] == 0x03 && f[1] == 0x08 && f[2] == 100 && f[31] == 0);
    CHECK(neo_build_brightness(f, 32, -5) == 0 && f[2] == 0);
    CHECK(neo_build_brightness(f, 31, 50) == -1);
    memset(f, 0xAA, sizeof f);
    CHECK(neo_build_reset(f, 32) == 0 && f[0] == 0x03 && f[1] == 0x02 && f[2] == 0 && f[31] == 0);
    /* eclairage des boutons tactiles : 03 06 touche r g b, touches 8 et 9 */
    memset(f, 0xAA, sizeof f);
    CHECK(neo_build_touch_color(f, 32, 0, 255, 255, 255) == 0);
    CHECK(f[0] == 0x03 && f[1] == 0x06 && f[2] == 8 && f[3] == 0xFF && f[4] == 0xFF && f[5] == 0xFF && f[6] == 0 && f[31] == 0);
    CHECK(neo_build_touch_color(f, 32, 1, 0, 0, 0) == 0 && f[2] == 9 && f[3] == 0 && f[5] == 0);
    CHECK(neo_build_touch_color(f, 32, 1, 300, -4, 7) == 0 && f[3] == 255 && f[4] == 0 && f[5] == 7);
    CHECK(neo_build_touch_color(f, 32, 2, 255, 255, 255) == -1);
    CHECK(neo_build_touch_color(f, 32, -1, 255, 255, 255) == -1);
    CHECK(neo_build_touch_color(f, 31, 0, 255, 255, 255) == -1);
}

int main(void)
{
    size_t i;
    for (i = 0; i < sizeof img; i++) img[i] = (unsigned char)(i * 7 + 1);
    test_report_count();
    test_key_reports();
    test_bar_report();
    test_rejects();
    test_input();
    test_features();
    FIN("test_neoproto");
}
