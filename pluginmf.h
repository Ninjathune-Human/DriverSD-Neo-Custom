/* pluginmf.h - format des plugins (plugin.json) et protocole de sortie ETAT:. Sans Windows. */
#ifndef SDNEO_PLUGINMF_H
#define SDNEO_PLUGINMF_H

#include <stddef.h>

typedef struct {
    char name[32];
    char image[260];
} pl_state;

typedef struct {
    char id[64];
    char name[64];
    char desc[160];
    char icon[260];
    pl_state states[8];
    int state_count;
    char **argv;
    int argc;
    int timeout_s;
    int next_state;       /* 1 : onPress "next-state" */
} pl_action;

typedef struct {
    char id[128];
    char name[64];
    char version[32];
    char author[64];
    pl_action *actions;
    int action_count;
} pl_manifest;

/* 0, ou -1 avec un message en francais dans err. */
int pl_parse(pl_manifest *m, const char *json, size_t len, char *err, size_t errlen);
void pl_free(pl_manifest *m);
int pl_id_safe(const char *id);
int pl_path_safe(const char *rel);
/* Index de l'etat nomme par la derniere ligne ETAT:<nom>, ou -1. */
int pl_state_from_output(const pl_action *a, const char *out, size_t len);
/* Remplace {plugin} par plugin_dir. Chaine allouee. */
char *pl_expand(const char *arg, const char *plugin_dir);

#endif
