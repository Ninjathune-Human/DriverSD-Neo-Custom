/* updater.h - mise a jour depuis GitHub : verification et telechargement (WinHTTP, dans un fil),
   mise en place du nouvel exe. */
#ifndef SDNEO_UPDATER_H
#define SDNEO_UPDATER_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "update.h"

#define WM_APP_UPDATE      (WM_APP + 9)    /* lParam : upd_info* alloue si une version plus recente existe, sinon NULL */
#define UPD_CHECK_DONE   0   /* wParam de WM_APP_UPDATE : recherche faite (lParam : upd_info* si plus recente, sinon 0) */
#define UPD_CHECK_FAILED 1   /* wParam de WM_APP_UPDATE : recherche impossible (reseau, reponse refusee) */
#define WM_APP_UPDATE_DONE (WM_APP + 10)   /* wParam 0 : lParam = wchar_t* alloue (nouvel exe) ;
                                              wParam 1 : lParam = message UTF-8 alloue */

int upd_fetch_latest(upd_info *out);       /* 0 ; -1 reseau ; -2 statut HTTP ; -3 reponse refusee */
int upd_download(const upd_info *info, unsigned char **data, size_t *len);   /* 0 si telecharge et verifie ; -3 empreinte */
/* Met le nouvel exe a la place de exe (l'ancien devient exe.old), ou dans fallback_dir si le dossier de exe
   n'est pas accessible en ecriture. 0 ; out = chemin du nouvel exe. */
int upd_place(const wchar_t *exe, const unsigned char *data, size_t len, const wchar_t *fallback_dir,
              wchar_t *out, size_t outcap);
/* Demarrage avec Windows active (valeur presente sous HKCU\key) : la valeur pointe desormais vers cet exe,
   pour qu'une ancienne copie, ou celle d'avant une mise a jour deplacee, ne demarre plus a sa place.
   1 repris ; 0 desactive ; -1 erreur. */
int upd_claim_run(const wchar_t *key, const wchar_t *value);
/* 0 : recherche lancee, WM_APP_UPDATE suivra ; -1 : rien n'est lance (aucun message ne viendra). */
int upd_check_async(HWND notify, const char *current);
void upd_install_async(HWND notify, const upd_info *info);

#endif
