# Mise à jour de l'appli : conception courte

Validée par l'utilisateur le 28/11/2026.

## Intention

L'appli se met à jour comme une appli de téléphone. Une pastille signale la nouvelle version ; un clic la télécharge, l'installe et redémarre l'appli ; tous les réglages sont conservés.

## Ce qui change

- **Numéro de version** : le workflow inscrit dans l'exe son numéro, `1.0.<numéro du workflow>`, le même que celui de la version publiée (tag `v1.0.N`). Une compilation locale porte `0.0.0`.
- **Vérification** :
  - une minute après le démarrage, puis toutes les 24 h ;
  - l'appli lit la dernière version publiée sur l'API GitHub : `repos/Ninjathune-Human/DriverSD-Neo-Custom/releases/latest`, sans compte ;
  - sans réseau, ou si la réponse est inattendue, elle ne dit rien et réessaie au tour suivant.
- **Pastille**, quand la version publiée est plus récente que celle de l'exe :
  - un point rouge sur l'icône de la zone de notification ;
  - « Mettre à jour vers v1.0.N » en tête de son menu ;
  - l'infobulle de l'icône le mentionne ;
  - un bouton « Mettre à jour » dans l'en-tête de la fenêtre, placé à gauche d'« Enregistré » pour que rien d'autre ne bouge.
- **Installation**, en un clic sur la ligne du menu ou sur le bouton :
  1. Téléchargement de `DriverSD-Neo-Custom.exe` de cette version.
  2. Contrôle de sa taille et de son empreinte SHA-256, publiées par GitHub (`digest` de l'asset).
  3. Mise en place :
     - si le dossier de l'exe est accessible en écriture, l'exe en cours est renommé en `.old` et le nouveau prend sa place ;
     - sinon (par exemple `C:\Program Files`), le nouvel exe est installé dans `%LOCALAPPDATA%\Programs\DriverSD-Neo Custom`.
  4. L'appli lance le nouvel exe et se ferme. Le nouvel exe attend la fin de l'ancien, et rouvre la fenêtre si elle était ouverte.
  5. Le nouvel exe supprime `.old`, remet le lancement au démarrage sur son propre chemin, et affiche une notification : « Mise à jour vers v1.0.N installée ». Après un changement de dossier, la notification précise que l'ancien dossier peut être supprimé.
  - Pendant le téléchargement, le bouton montre qu'il travaille.
  - En cas d'échec (réseau, empreinte, écriture), rien n'est remplacé et un message dit pourquoi.
- **Réglages** : intacts. Ils sont dans `%APPDATA%\DriverSD-Neo Custom`, hors de l'exe.
- **README** : l'emplacement conseillé devient `%LOCALAPPDATA%\Programs\DriverSD-Neo Custom`, et une section décrit les mises à jour.

## Approches

- **Retenue** : remplacement de l'exe par l'appli elle-même, avec un dossier utilisateur si celui de l'exe est protégé. Aucune fenêtre d'autorisation de Windows.
- **Écartée** : rester dans Program Files et demander l'autorisation de Windows à chaque mise à jour.
- **Écartée** : un programme de mise à jour séparé. Ce serait un second exe à maintenir, alors que l'exe se remplace très bien lui-même.

## Contraintes

- L'URL de téléchargement doit commencer par `https://github.com/Ninjathune-Human/DriverSD-Neo-Custom/releases/download/`.
- Un fichier dont la taille ou l'empreinte diffère est refusé.
- Au repos : une seule requête par jour, et rien d'autre.
- Le plug-in Dictée Claude n'est pas concerné.

## Laissé au constructeur

- Le dessin du point rouge.
- Les textes exacts des messages d'erreur.
- Le délai d'attente du nouvel exe (10 s au plus).
