/* plugins.h - installation et execution des plugins (un script par appui). */
#ifndef SDNEO_PLUGINS_H
#define SDNEO_PLUGINS_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "pluginmf.h"

#define WM_APP_PLUGIN_DONE (WM_APP + 4)

typedef struct plrun plrun;

typedef struct {
    int page, key;
    int state;          /* index de l'etat annonce par ETAT:, ou -1 */
    int error;          /* 0 ok, 1 code de sortie non nul, 2 delai depasse, 3 arret demande */
    plrun *run;
} plresult;

int plugins_load_all(const wchar_t *dir);
const pl_manifest *plugins_find(const char *id);
const pl_action *plugins_action(const char *id, const char *action, wchar_t plugin_dir[MAX_PATH]);
char *plugins_summary_json(void);

int plugins_stage_zip(const wchar_t *dir, const wchar_t *zip, pl_manifest *m, wchar_t staging[MAX_PATH],
                      char *err, size_t errlen);
int plugins_commit(const wchar_t *dir, const wchar_t *staging, const char *id);
int plugins_uninstall(const wchar_t *dir, const char *id);
char *plugins_command_line(const pl_action *a, const wchar_t *plugin_dir);

/* Lance le script ; le resultat arrive par WM_APP_PLUGIN_DONE (lParam = plresult * alloue). */
int plugins_run(const char *id, const char *action, HWND notify, int page, int key, plrun **out);
void plugins_kill(plrun *r);
/* A appeler apres reception du resultat (attend la fin du fil, libere tout). */
void plugins_free_run(plrun *r);

#endif
