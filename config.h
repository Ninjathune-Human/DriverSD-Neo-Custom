/* config.h - configuration sur disque (%APPDATA%\DriverSD-Neo Custom) et secrets DPAPI. */
#ifndef SDNEO_CONFIG_H
#define SDNEO_CONFIG_H

#include <wchar.h>
#include "model.h"

/* Dossier des donnees, cree si absent. 0 ou -1. */
int cfgfile_dir(wchar_t *out, size_t n);
/* 0 lu, 1 recupere depuis config.prev.json, 2 configuration par defaut. */
int cfgfile_load(const wchar_t *dir, deck_config *c);
int cfgfile_save(const wchar_t *dir, const deck_config *c);
int cfgfile_export(const deck_config *c, const wchar_t *path);
/* Remplace c (en gardant son secret OBS) puis enregistre. -1 si le fichier est illisible. */
int cfgfile_import(const wchar_t *dir, deck_config *c, const wchar_t *path);

int secret_protect(const char *plain, char **b64);
int secret_unprotect(const char *b64, char **plain);

#endif
