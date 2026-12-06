![DriverSD-Neo Custom](banner.png)

# DriverSD-Neo Custom

**FR** · Pilote le **Stream Deck Neo** d'Elgato à la place du logiciel Stream Deck : lancer des jeux et des applications, envoyer des raccourcis, commander OBS, suivre sa consommation Claude (session de 5 h, semaine), faire tourner des plugins comme **Dictée Claude**. Un seul exécutable Windows de moins de 500 Ko, sans installation ni droits administrateur. Pas encore vérifié sur un Neo réel.

**EN** · Drives Elgato's **Stream Deck Neo** instead of the Stream Deck software: launch games and apps, send hotkeys, control OBS, track Claude usage (5-hour session, week), run plugins such as **Dictée Claude**. A single Windows executable under 500 KB, no install, no admin rights. Not yet tested on a real Neo.

Téléchargement · Download : [Releases](../../releases/latest)

## Fonctionnement · How it works

```
Neo ──USB (HID)──> DriverSD-Neo Custom ──> ouvrir, raccourci, dossier / open, hotkey, folder
                        │   ├──WebSocket──> OBS (obs-websocket 5)
                        │   └──script──> plugins (Dictée Claude…)
                        └── réglages / settings (WebView2, à la demande / on demand)
```

**FR**
1. L'application attend le Neo sans boucle d'interrogation. Dès qu'il est branché, elle lui envoie les 8 touches et l'Infobar de la page affichée.
2. Un seul fil lit les appuis. L'action part à l'enfoncement, et un raccourci reste enfoncé tant que la touche l'est.
3. Seules les touches dont l'image a changé sont renvoyées au Neo.
4. Un plugin est un zip (`plugin.json`, images, script). Chaque appui lance son script, dont la dernière ligne `ETAT:<nom>` choisit l'image de la touche. Dictée Claude lance la dictée de Claude Desktop au 1er appui, l'arrête et envoie le message au 2e.
5. Une touche Consommation Claude lit les chiffres de la page Utilisation avec la connexion Claude Code du PC, toutes les 2 minutes et seulement quand elle est affichée ; un appui force la lecture.

**EN**
1. The app waits for the Neo without polling. As soon as it is plugged in, it sends it the 8 keys and the Infobar of the current page.
2. A single thread reads key presses. The action fires on key down, and a hotkey stays held as long as the key is.
3. Only keys whose image changed are sent again to the Neo.
4. A plugin is a zip (`plugin.json`, images, script). Each press runs its script, whose last line `ETAT:<name>` picks the key image. Dictée Claude starts Claude Desktop dictation on the 1st press, stops it and sends the message on the 2nd.
5. A Claude usage key reads the figures of the Usage page with the PC's Claude Code sign-in, every 2 minutes and only while it is shown; a press forces a read.

## Licences · Licenses

| Composant · Component | Licence · License |
|---|---|
| DriverSD-Neo Custom, plugin Dictée Claude | [MIT](LICENSE) |
| [WebView2 SDK](https://www.nuget.org/packages/Microsoft.Web.WebView2) (chargeur inclus · loader bundled) | BSD 3-Clause |
| [Instrument Sans](https://github.com/Instrument/instrument-sans) (police · font) | SIL Open Font License 1.1 |
| [python-elgato-streamdeck](https://github.com/abcminiuser/python-elgato-streamdeck) (protocole du Neo · Neo protocol) | Licence permissive · permissive license |
| [obs-websocket](https://github.com/obsproject/obs-websocket) (protocole d'OBS · OBS protocol) | GPLv2 |

Elgato et Stream Deck sont des marques de leur propriétaire ; projet indépendant, non affilié. · Elgato and Stream Deck are trademarks of their owner; independent project, not affiliated.
