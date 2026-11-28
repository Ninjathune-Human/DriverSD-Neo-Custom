/* obsproto.h - protocole obs-websocket 5 : authentification, messages, etat. Sans Windows. */
#ifndef SDNEO_OBSPROTO_H
#define SDNEO_OBSPROTO_H

#include <stddef.h>
#include "model.h"

#define OBS_SUBSCRIPTIONS 76    /* Scenes 4 + Inputs 8 + Outputs 64 */
#define OBS_CH_SCENE  1
#define OBS_CH_RECORD 2
#define OBS_CH_STREAM 4
#define OBS_CH_MUTE   8

typedef struct {
    char scene[256];
    int recording, streaming;
    struct { char name[256]; int muted; } mutes[64];
    int mute_count;
} obs_state;

int obs_auth(const char *password, const char *salt, const char *challenge, char out[45]);
int obs_parse_hello(const char *json, size_t len, int *needs_auth, char salt[128], char challenge[128]);
char *obs_identify_msg(const char *auth);
char *obs_request_msg(const char *type, const char *id, const char *data_json);
void obs_state_reset(obs_state *s);
/* Masque OBS_CH_*, 0 si rien n'a change, -1 si illisible. */
int obs_apply(obs_state *s, const char *json, size_t len);
int obs_is_lit(const obs_state *s, obs_op op, const char *name);

#endif
