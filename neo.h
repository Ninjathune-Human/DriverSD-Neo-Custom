/* neo.h - liaison USB (HID) avec le Stream Deck Neo. */
#ifndef SDNEO_NEO_H
#define SDNEO_NEO_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stddef.h>

#define WM_APP_NEO_INPUT (WM_APP + 2)   /* wParam : 0..9, lParam : 1 appuye, 0 relache */
#define WM_APP_NEO_STATE (WM_APP + 3)   /* wParam : 1 connecte, 0 deconnecte ; lParam : neo_session() de l'evenement */

void neo_init(HWND notify);
void neo_rescan(void);
void neo_close(void);          /* ne publie rien : l'appelant sait que le Neo est ferme */
int neo_is_open(void);
/* Numero de la derniere session ouverte : un message d'etat d'une autre session est perime. */
unsigned neo_session(void);
int neo_set_key(int key, const unsigned char *jpeg, size_t len);
int neo_set_bar(const unsigned char *jpeg, size_t len);
/* Boutons tactiles eclaires en blanc (on) ou eteints. 0 si les deux reglages sont passes ;
   un echec ne ferme pas le Neo (reessai au prochain rafraichissement). */
int neo_set_touch_light(int on);

#endif
