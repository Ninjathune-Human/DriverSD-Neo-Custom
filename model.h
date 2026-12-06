/* model.h - configuration : pages, touches, Infobar, connexion OBS. Sans Windows. */
#ifndef SDNEO_MODEL_H
#define SDNEO_MODEL_H

#include <stddef.h>
#include "json.h"

#define MAX_PAGES 10
#define PAGE_KEYS 8

typedef enum { ACT_NONE, ACT_OPEN, ACT_HOTKEY, ACT_OBS, ACT_FOLDER, ACT_PLUGIN, ACT_CLAUDE } act_kind;
typedef enum { OBS_SCENE, OBS_RECORD, OBS_STREAM, OBS_MUTE } obs_op;
typedef enum { BAR_PAGE, BAR_CLOCK } bar_mode;

/* Disposition de l'Infobar (248 x 58) : chaque element a un point d'ancrage, une taille et une police. */
#define BAR_W 248
#define BAR_H 58
enum { BAR_TIME, BAR_DATE, BAR_NAME, BAR_DOTS, BAR_ITEMS };
typedef enum { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT } bar_align;
typedef struct {
    int x, y;            /* x : bord gauche, centre ou bord droit selon align ; y : milieu vertical */
    int size;            /* texte : hauteur en px (10 a 48) ; points : diametre (4 a 16) */
    bar_align align;
    char font[32];       /* une des BAR_FONTS (inutilisee pour les points) */
} bar_item;
#define BAR_FONT_COUNT 10
extern const char *const BAR_FONTS[BAR_FONT_COUNT];
extern const char *const BAR_ITEM_IDS[BAR_ITEMS];   /* "time", "date", "name", "dots" */
extern const char *const BAR_ALIGNS[3];             /* "left", "center", "right" */

typedef struct {
    act_kind kind;
    char title[64];
    char *icon;               /* JPEG 96 x 96 en base64, alloue, ou NULL */
    char target[1024];        /* ACT_OPEN */
    unsigned short vk[4];     /* ACT_HOTKEY : codes de touches virtuelles */
    int vk_count;
    obs_op obs;               /* ACT_OBS */
    char obs_name[256];
    int folder;               /* ACT_FOLDER : index de page */
    char plugin[128];         /* ACT_PLUGIN */
    char action[64];
    int claude;               /* ACT_CLAUDE : 0 = session 5 h, 1 = semaine 7 j */
} deck_key;

typedef struct {
    char name[64];
    deck_key keys[PAGE_KEYS];
} deck_page;

typedef struct {
    int page_count;
    deck_page pages[MAX_PAGES];
    bar_mode bar;
    bar_item items[BAR_ITEMS];
    int touch_light;          /* boutons de page eclaires (1) ou eteints (0) */
    char obs_host[256];
    int obs_port;
    char *obs_secret;         /* mot de passe chiffre (DPAPI) en base64, ou NULL */
} deck_config;

void cfg_default(deck_config *c);
void cfg_bar_default(bar_item items[BAR_ITEMS]);
int bar_font_valid(const char *font);     /* 1 si la police est dans BAR_FONTS */
int bar_item_index(const char *id);       /* BAR_TIME..BAR_DOTS, ou -1 */
int bar_align_index(const char *id);      /* ALIGN_LEFT..ALIGN_RIGHT, ou -1 */
int bar_size_valid(int item, int size);
void cfg_free(deck_config *c);
void cfg_clear_key(deck_key *k);

/* 0 si lu, -1 si illisible (c reste alors dans l'etat cfg_default). */
int cfg_from_json(deck_config *c, const char *text, size_t len);
/* Chaine allouee. with_secret = 0 : sans obs.secret (export). */
char *cfg_to_json(const deck_config *c, int with_secret);
/* Ecrit l'objet "bar" (disposition de l'Infobar), pour config.json et l'etat envoye a la page. */
void cfg_write_bar(jbuf *b, const bar_item items[BAR_ITEMS]);

int cfg_add_page(deck_config *c);
int cfg_delete_page(deck_config *c, int p);
int cfg_page_has_keys(const deck_config *c, int p);
void cfg_swap_keys(deck_config *c, int pa, int ka, int pb, int kb);
int cfg_step_page(const deck_config *c, int from, int dir);
int cfg_clear_plugin(deck_config *c, const char *plugin_id);

/* Lit l'objet "action" de config.json dans k (champs d'action seulement). 0 ou -1. */
int cfg_parse_action(deck_key *k, const jval *a, int page_count);
/* Ecrit l'objet "action" de k. */
void cfg_write_action(jbuf *b, const deck_key *k);

/* Copie UTF-8 tronquee sans couper de caractere (utilitaire partage). */
void utf8_copy(char *dst, size_t size, const char *src);

#endif
