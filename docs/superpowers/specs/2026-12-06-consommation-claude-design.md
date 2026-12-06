# Consommation Claude sur le Neo : conception courte

Validée par Ninjathune le 06/12/2026 (« Oui »).

## Intention

Ninjathune veut surveiller sur le Neo ce que montre la page Utilisation de l'appli Claude : la session actuelle (fenêtre de 5 h) et la limite hebdomadaire « Tous les modèles ». Il le faisait avec son plugin Elgato « Consommation Claude » (`fr.ninjathune.claude-usage`, Node.js), que DriverSD ne peut pas faire tourner. Il a laissé la forme à Claude (« à ta sauce ») : deux touches.

## Ce qui est construit

- Une action intégrée « Consommation Claude », dans l'onglet Touches, rubrique Autres, sous OBS et Dossier. Deux boutons choisissent la fenêtre : « Session · 5 h » ou « Semaine · 7 j ».
- La touche montre une jauge en arc (270°), le pourcentage, le libellé `5 H` ou `7 J`, et en bas l'heure de réinitialisation (`18:30` pour la session, `mer. 11:00` pour la semaine).
- Couleurs : vert sous 70 %, jaune à partir de 70 %, orange à partir de 90 %, rouge à 100 %.
- Mise à jour toutes les 2 minutes, seulement quand le Neo est connecté et qu'une touche Consommation Claude est sur la page affichée. Un appui sur la touche force la mise à jour. Une seule requête sert toutes les touches.
- En cas de problème, la touche remplace la jauge par un message : « Claude Code / non connecté », « Session / expirée », « Hors ligne », « API saturée », « Erreur API », « Données / absentes ». Une erreur n'efface pas des valeurs réussies de moins de 30 minutes.
- Avant la première réponse, la touche montre un tiret à la place du pourcentage.

## Données

- `GET https://api.anthropic.com/api/oauth/usage`, en-têtes `Authorization: Bearer <accessToken>` et `anthropic-beta: oauth-2025-04-20`.
- Session : `five_hour.utilization` (0 à 100) et `five_hour.resets_at` (ISO 8601). Semaine : `seven_day.*`. Repli, comme le plugin : tableau `limits`, entrées `kind` = `session` ou `weekly_all`, champs `percent` et `resets_at`.
- Identité : la connexion Claude Code du PC, `%USERPROFILE%\.claude\.credentials.json`, objet `claudeAiOauth` (`accessToken`, `refreshToken`, `expiresAt` en millisecondes).
- Renouvellement, comme le plugin : si le jeton expire dans moins de 60 s, ou si l'API répond 401, DriverSD relit d'abord le fichier (Claude Code l'a peut-être déjà renouvelé). Sinon il envoie `POST https://console.anthropic.com/v1/oauth/token` avec `{"grant_type":"refresh_token","refresh_token":…,"client_id":"9d1c250a-e61b-44d9-88ed-5944d1962f5e"}` et réécrit le fichier en gardant tous ses autres champs (`ReplaceFileW`, qui garde les droits du fichier). Après un refus (statut 4xx), pas de nouvel essai avant 15 minutes.
- Délais réseau : 15 s. Les requêtes tournent sur un fil à part ; le résultat revient à la fenêtre principale par message.

## Approches

- Écartée : étendre le format de plugin de DriverSD (rafraîchissement et image dessinée à partir de valeurs). Proposée par Claude, Ninjathune a changé de stratégie.
- Écartée : faire tourner le plugin Elgato. Il faut Node.js, anti-objectif de la conception.
- **Retenue : action intégrée en C**, réseau par WinHTTP, dessin GDI comme les autres touches, aucun processus lancé.

## Changement de la conception principale

Anti-objectifs : le minuteur de 2 minutes de la Consommation Claude rejoint les exceptions bornées (seulement Neo connecté et touche affichée).

## Hors périmètre

La barre « Fable uniquement » (troisième choix possible plus tard), les réglages du plugin Elgato (format de date, accent orange, seuils, rafraîchissement, chemin des identifiants), l'affichage dans l'Infobar.
