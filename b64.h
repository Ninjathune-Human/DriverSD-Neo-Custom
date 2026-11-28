/* b64.h - base64 standard (RFC 4648, avec =), portable. */
#ifndef SDNEO_B64_H
#define SDNEO_B64_H

#include <stddef.h>

static const char B64_ALPHA[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/* Nombre de caracteres ecrits (hors NUL), ou 0 si le tampon est trop petit. */
static inline size_t b64_encode(const unsigned char *in, size_t len, char *out, size_t outlen)
{
    size_t need = (len + 2) / 3 * 4, i, o = 0;
    if (outlen < need + 1) return 0;
    for (i = 0; i + 2 < len; i += 3) {
        unsigned v = ((unsigned)in[i] << 16) | ((unsigned)in[i + 1] << 8) | in[i + 2];
        out[o++] = B64_ALPHA[(v >> 18) & 63]; out[o++] = B64_ALPHA[(v >> 12) & 63];
        out[o++] = B64_ALPHA[(v >> 6) & 63]; out[o++] = B64_ALPHA[v & 63];
    }
    if (i < len) {
        unsigned v = (unsigned)in[i] << 16;
        if (i + 1 < len) v |= (unsigned)in[i + 1] << 8;
        out[o++] = B64_ALPHA[(v >> 18) & 63];
        out[o++] = B64_ALPHA[(v >> 12) & 63];
        out[o++] = i + 1 < len ? B64_ALPHA[(v >> 6) & 63] : '=';
        out[o++] = '=';
    }
    out[o] = 0;
    return o;
}

static inline int b64_val(char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

/* 0, ou -1 si l'entree est invalide ou le tampon trop petit. */
static inline int b64_decode(const char *in, unsigned char *out, size_t outlen, size_t *written)
{
    size_t o = 0;
    unsigned acc = 0;
    int bits = 0, pad = 0;
    for (; *in; in++) {
        int v;
        if (*in == '=') { pad++; continue; }
        if (pad) return -1;
        v = b64_val(*in);
        if (v < 0) return -1;
        acc = (acc << 6) | (unsigned)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (o >= outlen) return -1;
            out[o++] = (unsigned char)(acc >> bits);
            acc &= (1u << bits) - 1;
        }
    }
    if (pad > 2) return -1;
    if (written) *written = o;
    return 0;
}

#endif
