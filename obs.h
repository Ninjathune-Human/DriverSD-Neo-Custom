/* obs.h - client obs-websocket 5 (WinHTTP). Aucun appel ne bloque l'appelant sur le reseau. */
#ifndef SDNEO_OBS_H
#define SDNEO_OBS_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "obsproto.h"

#define WM_APP_OBS_CHANGED (WM_APP + 5)   /* wParam : masque OBS_CH_*, 0xFF a la (de)connexion */
#define WM_APP_OBS_LISTS   (WM_APP + 6)   /* lParam : char * JSON alloue {"t":"obs.lists",...} */
#define WM_APP_OBS_ERROR   (WM_APP + 7)   /* wParam : page * 8 + touche de l'appui qui a echoue */

void obs_init(HWND notify);
void obs_shutdown(void);
void obs_configure(const char *host, int port, const char *password);
void obs_connect_async(void);
void obs_press(obs_op op, const char *name, int page, int key);
void obs_watch_input(const char *name);
void obs_request_lists(void);
int obs_connected(void);
void obs_copy_state(obs_state *out);

#endif
