/* render.h - dessin des touches (96 x 96) et de l'Infobar (248 x 58), encodage JPEG par WIC. */
#ifndef SDNEO_RENDER_H
#define SDNEO_RENDER_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stddef.h>
#include "model.h"

typedef struct {
    unsigned char px[96 * 96 * 4];   /* BGRA premultiplie, ligne par ligne depuis le haut */
} icon96;

#define RK_LIT_RED  1
#define RK_LIT_BLUE 2
#define RK_ALERT    4
#define RK_NOFLIP   8

int render_init(void);
void render_shutdown(void);

int icon_from_file(const wchar_t *path, icon96 *out);
int icon_from_b64(const char *b64, icon96 *out);
int icon_to_b64(const icon96 *in, char **b64);

int render_key(const icon96 *icon, const char *title, int flags, unsigned char **jpeg, size_t *len);
/* Consommation Claude : jauge en arc de pct (borne a 0..100), couleur du niveau (us_level), libelle
   (5 H, 7 J), heure de reinitialisation en bas (NULL ou "" : pas de ligne). Memes drapeaux que render_key. */
int render_usage(double pct, const char *label, const char *reset, int flags, unsigned char **jpeg, size_t *len);
/* Meme touche sans valeur : tiret a la place du pourcentage, une ou deux lignes en bas (NULL ou "" possibles). */
int render_usage_msg(const char *label, const char *line1, const char *line2, int flags,
                     unsigned char **jpeg, size_t *len);
/* Infobar : chaque element est dessine a son ancrage, dans sa police et sa taille (model.h, bar_item). */
int render_bar_page(const char *name, int page, int count, const bar_item *name_it, const bar_item *dots_it,
                    int flags, unsigned char **jpeg, size_t *len);
int render_bar_clock(const SYSTEMTIME *t, const bar_item *time_it, const bar_item *date_it,
                     int flags, unsigned char **jpeg, size_t *len);

/* Decode une image (JPEG, PNG...) en BGRA 32 bits allouee. 0 ou -1. */
int render_decode(const unsigned char *data, size_t len, int *w, int *h, unsigned char **bgra);

#endif
