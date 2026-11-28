/* actions.h - actions Ouvrir une application et Raccourci. */
#ifndef SDNEO_ACTIONS_H
#define SDNEO_ACTIONS_H

#include <wchar.h>

/* Ouvre un fichier, un raccourci, un dossier ou une adresse. 0, ou -1 si la cible n'existe pas. */
int act_open(const char *target);
/* Enfonce (down = 1) ou relache (down = 0) une combinaison de touches virtuelles. */
void act_hotkey(const unsigned short *vk, int count, int down);
/* Titre (nom sans extension, ou hote d'une adresse) et icone proposes pour une cible. */
int act_propose(const wchar_t *path, char title[64], char **icon_b64);

#endif
