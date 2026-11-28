/* neoproto.h - protocole USB du Stream Deck Neo (partie pure, sans Windows).
   Source : python-elgato-streamdeck (MIT), Devices/StreamDeckNeo.py. */
#ifndef SDNEO_NEOPROTO_H
#define SDNEO_NEOPROTO_H

#include <stddef.h>
#include <string.h>

#define NEO_VID          0x0FD9
#define NEO_PID          0x009A
#define NEO_KEYS         8
#define NEO_TOUCH        2
#define NEO_KEY_PX       96
#define NEO_BAR_W        248
#define NEO_BAR_H        58
#define NEO_REPORT_LEN   1024
#define NEO_HEADER_LEN   8
#define NEO_PAYLOAD_LEN  (NEO_REPORT_LEN - NEO_HEADER_LEN)
#define NEO_INPUT_LEN    14
#define NEO_FEATURE_LEN  32
#define NEO_TARGET_BAR   (-1)

/* Nombre de rapports necessaires pour une image. */
static inline size_t neo_report_count(size_t image_len)
{
    return (image_len + NEO_PAYLOAD_LEN - 1) / NEO_PAYLOAD_LEN;
}

/* Rapport n° page d'une image : touche 0..7 (02 07 n) ou Infobar (02 0B 00).
   En-tete : dernier, longueur sur 16 bits, numero de rapport sur 16 bits. */
static inline int neo_build_image_report(unsigned char *buf, size_t buflen, int target,
                                         const unsigned char *img, size_t img_len, size_t page)
{
    size_t count = neo_report_count(img_len), off, n;
    if (buflen < NEO_REPORT_LEN || page >= count) return -1;
    if (target != NEO_TARGET_BAR && (target < 0 || target >= NEO_KEYS)) return -1;
    off = page * NEO_PAYLOAD_LEN;
    n = img_len - off < NEO_PAYLOAD_LEN ? img_len - off : NEO_PAYLOAD_LEN;
    memset(buf, 0, NEO_REPORT_LEN);
    buf[0] = 0x02;
    buf[1] = (unsigned char)(target == NEO_TARGET_BAR ? 0x0B : 0x07);
    buf[2] = (unsigned char)(target == NEO_TARGET_BAR ? 0 : target);
    buf[3] = (unsigned char)(page + 1 == count ? 1 : 0);
    buf[4] = (unsigned char)(n & 0xFF);
    buf[5] = (unsigned char)(n >> 8);
    buf[6] = (unsigned char)(page & 0xFF);
    buf[7] = (unsigned char)((page >> 8) & 0xFF);
    memcpy(buf + NEO_HEADER_LEN, img + off, n);
    return 0;
}

/* Rapport d'entree : octets 4..11 les touches, 12..13 les touches tactiles. */
static inline int neo_parse_input(const unsigned char *buf, size_t len,
                                  unsigned char states[NEO_KEYS + NEO_TOUCH])
{
    int i;
    if (len < NEO_INPUT_LEN) return -1;
    for (i = 0; i < NEO_KEYS + NEO_TOUCH; i++) states[i] = (unsigned char)(buf[4 + i] ? 1 : 0);
    return 0;
}

/* Luminosite : 03 08 pourcentage (borne a 0..100). */
static inline int neo_build_brightness(unsigned char *buf, size_t len, int percent)
{
    if (len < NEO_FEATURE_LEN) return -1;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    memset(buf, 0, NEO_FEATURE_LEN);
    buf[0] = 0x03;
    buf[1] = 0x08;
    buf[2] = (unsigned char)percent;
    return 0;
}

/* Remise a zero de l'affichage : 03 02. */
static inline int neo_build_reset(unsigned char *buf, size_t len)
{
    if (len < NEO_FEATURE_LEN) return -1;
    memset(buf, 0, NEO_FEATURE_LEN);
    buf[0] = 0x03;
    buf[1] = 0x02;
    return 0;
}

static inline unsigned char neo_byte(int v) { return (unsigned char)(v < 0 ? 0 : v > 255 ? 255 : v); }

/* Eclairage d'un bouton tactile : 03 06 touche r g b ; touche 8 (gauche, touch 0) ou 9 (droite, touch 1). */
static inline int neo_build_touch_color(unsigned char *buf, size_t len, int touch, int r, int g, int b)
{
    if (len < NEO_FEATURE_LEN || touch < 0 || touch >= NEO_TOUCH) return -1;
    memset(buf, 0, NEO_FEATURE_LEN);
    buf[0] = 0x03;
    buf[1] = 0x06;
    buf[2] = (unsigned char)(NEO_KEYS + touch);
    buf[3] = neo_byte(r);
    buf[4] = neo_byte(g);
    buf[5] = neo_byte(b);
    return 0;
}

#endif
