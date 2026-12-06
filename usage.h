/* usage.h - consommation Claude : lecture de la reponse d'usage, des identifiants Claude Code,
   reconstruction du fichier apres renouvellement du jeton, textes. Code pur, sans Windows. */
#ifndef SDNEO_USAGE_H
#define SDNEO_USAGE_H

#include <stddef.h>

enum { US_SESSION = 0, US_WEEK = 1 };
enum { US_E_NONE, US_E_CREDS, US_E_EXPIRED, US_E_OFFLINE, US_E_RATE, US_E_HTTP, US_E_DATA };

typedef struct { int present; double pct; long long resets_at; } us_win;
typedef struct { us_win w[2]; } us_data;

int us_parse_usage(const char *json, size_t len, us_data *d);
int us_level(double pct);
int us_parse_iso(const char *s, long long *epoch);

typedef struct { char access[2048]; char refresh[2048]; double expires_ms; } us_creds;

int us_parse_creds(const char *json, size_t len, us_creds *c);
char *us_refresh_body(const char *refresh_token);
char *us_apply_refresh(const char *creds, size_t len, const char *resp, size_t rlen, double now_ms);
void us_reset_text(int window, int wday, int hour, int minute, char out[24]);
void us_error_lines(int err, const char **l1, const char **l2);

#endif
