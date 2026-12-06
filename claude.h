/* claude.h - consommation Claude : lecture de l'usage et renouvellement du jeton, sur un fil a part.
   Identite : la connexion Claude Code du PC (%USERPROFILE%\.claude\.credentials.json). */
#ifndef SDNEO_CLAUDE_H
#define SDNEO_CLAUDE_H

#include <windows.h>
#include "usage.h"

#define WM_APP_CLAUDE_DONE (WM_APP + 11)   /* lParam : claude_result* alloue, libere par le destinataire (free) */

typedef struct {
    int err;        /* US_E_* */
    int status;     /* statut HTTP si err == US_E_HTTP */
    us_data data;   /* valable si err == US_E_NONE */
} claude_result;

/* Lance la lecture sur un fil si aucune n'est en cours : 0 lancee, 1 deja en cours, -1 echec. */
int claude_fetch(HWND notify);
/* Attend la fin du fil en cours (20 s au plus) ; un resultat arrive ensuite n'est pas poste. */
void claude_shutdown(void);
/* Reecrit le fichier par un fichier temporaire du meme dossier puis ReplaceFileW ; 0 ou -1
   (en cas d'echec, le fichier d'origine reste intact). */
int claude_write_creds(const wchar_t *path, const char *text);
/* %USERPROFILE%\.claude\.credentials.json ; 0 ou -1. */
int claude_creds_path(wchar_t *out, size_t cap);

/* Pour les tests : echange HTTPS (corps rendu par malloc) et chemin des identifiants remplaces ;
   NULL rend les valeurs normales. Remet aussi a zero l'heure du dernier refus. */
typedef int (*claude_https_fn)(const wchar_t *method, const char *url, const wchar_t *headers, const char *body,
                               DWORD blen, char **out, size_t *olen, int *status);
void claude_test_hooks(claude_https_fn fn, const wchar_t *creds_path);

#endif
