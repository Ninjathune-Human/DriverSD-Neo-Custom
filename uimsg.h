/* uimsg.h - messages entre la page de reglage et l'exe. Sans Windows. */
#ifndef SDNEO_UIMSG_H
#define SDNEO_UIMSG_H

#include <stddef.h>
#include "model.h"

typedef enum {
    UM_NONE, UM_CHANGED, UM_HELLO, UM_SELECT, UM_BROWSE_OPEN, UM_BROWSE_ICON, UM_FILE_OPEN,
    UM_FILE_ICON, UM_OBS_CONN, UM_OBS_LISTS, UM_PLUGIN_ZIP, UM_PLUGIN_CONFIRM,
    UM_PLUGIN_UNINSTALL, UM_EXPORT, UM_IMPORT, UM_OPEN_TARGET, UM_UPDATE, UM_ERROR
} um_effect;

typedef struct {
    um_effect effect;
    int page, key;
    char text[1024];
    char text2[256];
    int has_text2;      /* obs.conn : 1 si un mot de passe est fourni (sinon on garde l'ancien) */
    int num;
} um_result;

/* Applique un message de la page. Ne modifie c que pour UM_CHANGED et UM_SELECT. */
int um_apply(deck_config *c, int *current, const char *json, size_t len, um_result *r);

typedef const char *(*um_img_fn)(int page, int key, void *ctx);

typedef struct {
    int connected;
    int obs_connected;
    const char *plugins_json;   /* tableau JSON, ou NULL */
    um_img_fn img;              /* apercu JPEG base64 d'une touche, ou NULL */
    void *ctx;
    const char *bar_img;        /* apercu JPEG base64 de l'Infobar, ou NULL */
    const char *version;        /* version de l'exe, ou NULL */
    const char *update;         /* version plus recente publiee, ou NULL */
    int updating;               /* installation en cours */
} um_extra;

char *um_state_json(const deck_config *c, int current, const um_extra *x);

#endif
