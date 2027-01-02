# Yo-kai Watch 2 on PS Vita, open beta (a port of Clockwork)

*[Français plus bas](#francais)*

*Yo-kai Watch 2* (3DS) running **natively** on the PS Vita, tried with the European *Psychic Specters*. This is not an emulator: the game's code is translated to C by
[Clockwork](https://github.com/watchmakerers/clockwork), then compiled for the Vita, with a display, controls and a renderer rebuilt for a single screen.

> **No game file is provided here, and none ever will be.** The application (`.vpk`) contains nothing from the game: no ROM, no picture, no sound, none of its code.
> You add two files made from **your own** cartridge: its copy, and the game's code, which your PC makes from that copy. **Share neither of them.**
> A fan project, not affiliated with LEVEL-5 or Nintendo.

## Screenshots

| | |
|---|---|
| <img src="docs/captures/exploration.jpg" width="420" alt="Exploring: map, radar and shortcuts over the scene"><br>Exploring: map, radar and shortcuts over the scene | <img src="docs/captures/combat.jpg" width="420" alt="A battle: orders on the left, your team at the bottom"><br>A battle: orders on the left, your team at the bottom |
| <img src="docs/captures/mini-jeu.jpg" width="420" alt="A touch mini-game, in the dial"><br>A touch mini-game, in the dial | <img src="docs/captures/victoire.jpg" width="420" alt="The end of a battle"><br>The end of a battle |
| <img src="docs/captures/boutique.jpg" width="420" alt="A shop"><br>A shop | <img src="docs/captures/inventaire.jpg" width="420" alt="Menus: both 3DS screens side by side"><br>Menus: both 3DS screens side by side |

*Composed on a PC by the same display code as on the Vita, at 960 x 544, its highest resolution. The game is shown in French here; it plays in English too. Characters and scenery © LEVEL-5.*

## What works

| | State |
|---|---|
| Story, exploring, dialogues, shops, quests | playable; 28 to 30 frames per second in the street. The story hasn't been played to its end on a Vita yet |
| Battles, Soultimate, Target, Purify, Items, Model Zero watch, x2 speed | playable, 25 to 30 frames per second; everything happens over the scene |
| Yo-kai Watch Blasters, alone | playable, around 30 frames per second: missions, results, back to the lobby and the street |
| Yo-kai Lens, radar, bike, minimap | playable |
| Yo-kai Pad, medals, inventory, saving | both 3DS screens side by side |
| Saves | those of a real 3DS load as they are |
| Languages | English, French, German, Spanish, Italian, Dutch, Russian |
| Resolution | from 640 x 368 to 960 x 544, adjusted automatically to the load |

## Known issues

- **Opening a menu or changing areas** takes about half a second: the game is loading. The picture stays still meanwhile.
- **First sessions**: the console compiles each graphics program the first time it meets it, then keeps it. Until then, something new may look too plain for a moment.
- **Large battles** (bosses, many effects): the resolution goes down, and the speed may drop to around 25 frames per second.
- A few hitches of a fifteenth of a second when new scenery loads.
- **No multiplayer** (local, StreetPass, online): Blasters is played alone. No camera or QR codes, no stereoscopic 3D.
- Only the **European Psychic Specters** has been tried. The application accepts every version of Yo-kai Watch 2 (see below), but **nobody has played the others on a
  Vita yet**: some screens might not be recognised properly. Feedback is welcome. PS TV: not tried.
- Not every screen of the game has been seen yet. If one looks wrong, **SELECT** shows the whole bottom screen.

To report a problem: what you were doing, a photo, and `ux0:data/ykw2/log.txt` (there is nothing personal in it).

## Controls

| Everywhere | |
|---|---|
| Confirm / cancel | **Circle** / **Cross** |
| X and Y of the 3DS | **Triangle** and **Square** |
| Whole bottom screen, and back | **SELECT** |
| Pause: resume, quit to the title screen | **START**, then the D-pad and Circle, or a finger |
| Language of the game, on the title screen | **SELECT**, or the language button at the bottom right |

| Exploring | |
|---|---|
| Move / turn the camera | left stick / **L** and **R** |
| Yo-kai Pad | **Triangle** |
| Yo-kai Lens | **Square** or **D-pad right** |
| Radar / bike | **D-pad up** / **D-pad down** |
| Minimap zoom | **D-pad left** |

| Battle (panel on the left; on the right against a boss, whose health bar is on the left) | |
|---|---|
| Pick Soultimate, Target, Purify or Items | **D-pad up / down** or the stick, then **Circle** |
| **M0** (Model Zero watch, once you have it) | **Square** |
| **x2 speed** | **Triangle** |
| Pause | **START** |
| Turn the Yo-kai wheel | **L** and **R** |
| Mini-games, choosing a Yo-kai | a finger, on the dial |
| Aim (Target) | the stick or a sliding finger, then Circle |

| Blasters | |
|---|---|
| The two attacks | **Circle** and **Triangle** |
| The item you hold | **Square** |

Everything shown on screen can also be touched.

## Install

**You need**
- a PS Vita with HENkaku or Ensō, and VitaShell;
- the **ShaRKBR33D** homebrew, installed and run once on the Vita: it sets up Sony's shader compiler;
- your cartridge, copied with GodMode9 and **decrypted** (`.3ds`);
- **4 GB free on the Vita's memory card** (details below);
- a PC with Windows 10 or 11, and 1.2 GB free besides your copy. Nothing else to install on it.

**Three steps**
1. **On the PC**, download [`Installer-Yokai-Watch-2-Vita.exe`](../../releases) and double-click it.
2. **Choose your copy of the game**, say how to reach the Vita (Wi-Fi or cable), then press **Install**. The tool does all the rest: half an hour to prepare the game, about an hour to
   send it over Wi-Fi, both at the same time. If it is interrupted, it picks up where it was.
3. **On the Vita**, in VitaShell, open `ux0:`, install `yokai-watch-2-vita.vpk`, and start the game.

<img src="docs/installer.png" width="400" alt="The installer: your copy of the game, your PS Vita, Install"> <img src="docs/installer-working.png" width="400" alt="The installer at work: it prepares the game and sends it at the same time">

Windows may say that it "protected your PC", because the tool isn't signed: *More info*, then *Run anyway*. Its source is in [`vita/installer`](vita/installer).
Nothing from the game is sent anywhere but to your Vita.

- **Any version of Yo-kai Watch 2** will do: the tool recognises it. If you have both Bony Spirits **and** Fleshy Souls, it offers to do the two at once.
- **Bringing a save from a 3DS** (Checkpoint, JKSM): with the game closed, copy `head.yw`, `game1.yw`, `game2.yw` and `game3.yw` to `ux0:data/ykw2/games/00040000001b2900/save/`. Always keep a backup.
- **If you already had a version** that kept everything in `ux0:data/clockwork`: don't move anything, the game and the tool find your copy and your saves there.
- **Without the tool**, or on another system: [doing it all by hand](docs/INSTALL_BY_HAND.md).

**Room on the card**, with *Psychic Specters* (Europe):

| | |
|---|---|
| Your copy of the game | 3.91 GB (the useful part of the cartridge; the padding isn't sent) |
| The game's code | 10 MB |
| The application | 1.6 MB |
| Saves and cached graphics programs | 2 to 3 MB |
| **In all** | **3.92 GB** |

On the PC, the tool takes about 500 MB while it prepares the game, then 120 MB, in `%LOCALAPPDATA%\YokaiWatch2Vita`. That folder can be deleted once the game is installed.

## Language of the game

The game starts in the PS Vita's language (in English if it doesn't have it), without asking. The application reads which languages your copy contains: seven for the European
*Psychic Specters*. If there is only one, there is no button.

- **To change it**: on the title screen, **SELECT** or the language button. The game restarts in the language you picked, and keeps it. Your save isn't touched.

  <img src="docs/captures/langue.png" width="260" alt="The language menu, on the title screen">

- **With a file**: a line `language=en` in `ux0:data/ykw2/config.txt`, with `en`, `fr`, `de`, `es`, `it`, `nl` or `ru` if your version has it, or `auto` for the console's.

## Settings

In `ux0:data/ykw2/config.txt`, one per line:

| Line | Effect |
|---|---|
| `clocks=full` | highest clock speeds all the time (worth trying if the sound crackles); uses more battery |
| `detail=0` to `detail=4` | fixed resolution, from 400 x 240 to 960 x 544 |
| `hud=off` | the 3DS screens whole, one at a time |
| `battle=bottom` | in battle, start with the whole wheel |
| `orders=left` or `orders=right` | the battle panel always on the same side |
| `log=full` | a more detailed log |
| `copy=` and a file name | which one to use, if there are several copies in `rom/` |

Your own pictures for the home screen: `vita/tools/livearea_from.ps1`, `vita/tools/indexed_png.py`, then `-Art <folder>` in `build_game.ps1`. They go in a second
file, `yokai-watch-2-vita-mine.vpk`, which is for you alone if you didn't make them.

## More

- [PORT_NOTES.md](PORT_NOTES.md) (in French): everything that was changed for the Vita, the measurements and the tests.
- [docs/CLOCKWORK_PC.md](docs/CLOCKWORK_PC.md): the original README of Clockwork, the PC version.

MIT license ([LICENSE](LICENSE)), as Clockwork, for which all credit goes to [watchmakerers](https://github.com/watchmakerers/clockwork).
The application's screens are drawn with the DejaVu Sans font. *Yo-kai Watch* belongs to LEVEL-5.

---

<a name="francais"></a>

# Yo-kai Watch 2 sur PS Vita, bêta ouverte (portage de Clockwork)

*[English above](#yo-kai-watch-2-on-ps-vita-open-beta-a-port-of-clockwork)*

*Yo-kai Watch 2* (3DS) qui tourne **nativement** sur PS Vita, essayé avec *Spectres Psychiques*, version européenne. Ce n'est pas un émulateur : le code du jeu est
traduit en C par [Clockwork](https://github.com/watchmakerers/clockwork), puis compilé pour la Vita, avec un affichage, des commandes et un moteur
graphique refaits pour un seul écran.

> **Aucun fichier du jeu n'est fourni ici, et aucun ne le sera.** L'application (`.vpk`) ne contient rien du jeu : ni ROM, ni image, ni son, ni son code.
> Chacun ajoute deux fichiers faits avec **sa** cartouche : sa copie, et le code du jeu, que votre PC fabrique à partir d'elle. **Ne partagez ni l'un ni l'autre.**
> Projet de fans, sans lien avec LEVEL-5 ni Nintendo.

## En images

| | |
|---|---|
| <img src="docs/captures/exploration.jpg" width="420" alt="Exploration : carte, radar et raccourcis par-dessus la scène"><br>Exploration : carte, radar et raccourcis par-dessus la scène | <img src="docs/captures/combat.jpg" width="420" alt="Combat : les ordres à gauche, l'équipe en bas"><br>Combat : les ordres à gauche, l'équipe en bas |
| <img src="docs/captures/mini-jeu.jpg" width="420" alt="Mini-jeu au doigt, dans le cadran"><br>Mini-jeu au doigt, dans le cadran | <img src="docs/captures/victoire.jpg" width="420" alt="Fin d'un combat"><br>Fin d'un combat |
| <img src="docs/captures/boutique.jpg" width="420" alt="Boutique"><br>Boutique | <img src="docs/captures/inventaire.jpg" width="420" alt="Les menus : les deux écrans de la 3DS côte à côte"><br>Les menus : les deux écrans de la 3DS côte à côte |

*Images composées sur PC par le même code d'affichage que sur la Vita, en 960 x 544, sa résolution la plus haute. Personnages et décors © LEVEL-5.*

## Ce qui fonctionne

| | État |
|---|---|
| Histoire, exploration, dialogues, boutiques, quêtes | jouable ; 28 à 30 images par seconde dans la rue. L'histoire n'a pas encore été jouée jusqu'au bout sur Vita |
| Combats, Âmultime, Cible, Purifier, Objets, montre Modèle Zéro, vitesse x2 | jouable, 25 à 30 images par seconde ; tout se joue par-dessus la scène |
| Yo-kai Watch Blasters, seul | jouable, autour de 30 images par seconde : missions, résultats, retour au salon et dans la rue |
| Loupe Yo-kai, radar, vélo, mini-carte | jouable |
| Yo-kai Pad, médailles, inventaire, sauvegarde | les deux écrans de la 3DS côte à côte |
| Sauvegardes | celles d'une vraie 3DS se chargent telles quelles |
| Langues | anglais, français, allemand, espagnol, italien, néerlandais, russe |
| Résolution | de 640 x 368 à 960 x 544, réglée toute seule selon la charge |

## Bugs connus

- **Ouvrir un menu ou changer de lieu** prend environ une demi-seconde : le jeu charge. L'image reste fixe pendant ce temps.
- **Premières parties** : la console compile chaque programme graphique la première fois qu'elle le rencontre, puis le garde. D'ici là, un objet neuf peut paraître trop simple un instant.
- **Gros combats** (boss, effets nombreux) : la résolution descend, et la vitesse peut passer vers 25 images par seconde.
- Quelques à-coups d'un quinzième de seconde quand un nouveau décor se charge.
- **Pas de multijoueur** (local, StreetPass, en ligne) : Blasters se joue seul. Pas de caméra ni de codes QR, pas de 3D stéréoscopique.
- Seule la version **européenne de Spectres Psychiques** a été essayée. L'application accepte toutes celles de Yo-kai Watch 2 (voir plus bas), mais **personne n'a encore
  joué aux autres sur Vita** : certains écrans pourraient y être mal reconnus. Vos retours sont les bienvenus. PS TV : pas essayée.
- Tous les écrans du jeu n'ont pas encore été vus. S'il y en a un d'inconnu, **SELECT** montre l'écran du bas entier.

Pour signaler un problème : ce que vous faisiez, une photo, et `ux0:data/ykw2/log.txt` (il ne contient rien de personnel).

## Touches

| Partout | |
|---|---|
| Valider / annuler | **Rond** / **Croix** |
| X et Y de la 3DS | **Triangle** et **Carré** |
| Écran du bas entier, puis retour | **SELECT** |
| Pause : reprendre, quitter vers l'écran titre | **START**, puis croix directionnelle et Rond, ou le doigt |
| Langue du jeu, sur l'écran titre | **SELECT**, ou le bouton « Langue » en bas à droite |

| Exploration | |
|---|---|
| Se déplacer / tourner la caméra | stick gauche / **L** et **R** |
| Yo-kai Pad | **Triangle** |
| Loupe Yo-kai | **Carré** ou **Croix droite** |
| Radar / vélo | **Croix haut** / **Croix bas** |
| Zoom de la mini-carte | **Croix gauche** |

| Combat (panneau à gauche ; à droite contre un boss, dont la barre de vie est à gauche) | |
|---|---|
| Choisir Âmultime, Cible, Purifier ou Objet | **Croix haut / bas** ou stick, puis **Rond** |
| **M0** (montre Modèle Zéro, quand on l'a) | **Carré** |
| **Vitesse x2** | **Triangle** |
| Pause | **START** |
| Tourner la roue des Yo-kai | **L** et **R** |
| Mini-jeux, choix d'un Yo-kai | au doigt, sur le cadran |
| Viser (Cible) | stick ou glisser le doigt, puis Rond |

| Blasters | |
|---|---|
| Les deux attaques | **Rond** et **Triangle** |
| L'objet que l'on tient | **Carré** |

Tout ce qui est affiché peut aussi être touché.

## Installer

**Il vous faut**
- une PS Vita avec HENkaku ou Ensō, et VitaShell ;
- l'application **ShaRKBR33D**, installée et lancée une fois sur la Vita : elle met en place le compilateur graphique de Sony ;
- votre cartouche, copiée avec GodMode9 et **déchiffrée** (`.3ds`) ;
- **4 Go libres sur la carte de la Vita** (détail plus bas) ;
- un PC sous Windows 10 ou 11, avec 1,2 Go libres en plus de votre copie. Rien d'autre à y installer.

**Trois étapes**
1. **Sur le PC**, téléchargez [`Installer-Yokai-Watch-2-Vita.exe`](../../releases) et double-cliquez dessus. Il s'ouvre en anglais : le lien **Français**, en haut à droite, le met en français.
2. **Choisissez votre copie du jeu**, dites comment joindre la Vita (Wi-Fi ou câble), puis **Installer**. L'outil fait tout le reste : une demi-heure pour préparer le jeu, une heure environ pour
   l'envoyer par Wi-Fi, les deux en même temps. S'il est interrompu, il reprend où il en était.
3. **Sur la Vita**, dans VitaShell, ouvrez `ux0:`, installez `yokai-watch-2-vita.vpk`, et lancez le jeu.

<img src="docs/installer-fr.png" width="400" alt="L'installateur : votre copie du jeu, votre PS Vita, Installer"> <img src="docs/installer-working-fr.png" width="400" alt="L'installateur au travail : il prépare le jeu et l'envoie en même temps">

Windows peut dire qu'il a « protégé votre ordinateur », parce que l'outil n'est pas signé : *Informations complémentaires*, puis *Exécuter quand même*. Son code est dans [`vita/installer`](vita/installer).
Rien du jeu n'est envoyé ailleurs que sur votre Vita.

- **N'importe quelle version de Yo-kai Watch 2** convient : l'outil la reconnaît. Si vous avez Esprits farceurs **et** Fantômes bouffis, il propose de faire les deux d'un coup.
- **Reprendre une sauvegarde de 3DS** (Checkpoint, JKSM) : jeu fermé, copiez `head.yw`, `game1.yw`, `game2.yw` et `game3.yw` dans `ux0:data/ykw2/games/00040000001b2900/save/`. Gardez toujours une copie.
- **Vous aviez déjà une version** qui rangeait tout dans `ux0:data/clockwork` : ne déplacez rien, le jeu et l'outil y trouvent votre copie et vos sauvegardes.
- **Sans l'outil**, ou sous un autre système : [tout faire à la main](docs/INSTALL_BY_HAND.md).

**Place sur la carte**, avec *Spectres Psychiques* (Europe) :

| | |
|---|---|
| Votre copie du jeu | 3,91 Go (la partie utile de la cartouche ; le remplissage n'est pas envoyé) |
| Le code du jeu | 10 Mo |
| L'application | 1,6 Mo |
| Sauvegardes et programmes graphiques gardés | 2 à 3 Mo |
| **En tout** | **3,92 Go** |

Sur le PC, l'outil prend environ 500 Mo le temps de la préparation, puis 120 Mo, dans `%LOCALAPPDATA%\YokaiWatch2Vita`. Ce dossier peut être effacé une fois le jeu installé.

## Langue du jeu

Le jeu démarre dans la langue de la PS Vita (en anglais s'il ne l'a pas), sans rien demander. L'application lit dans votre copie les langues qu'elle contient : sept pour
*Spectres Psychiques* en Europe. S'il n'y en a qu'une, il n'y a pas de bouton.

- **Pour en changer** : sur l'écran titre, **SELECT** ou le bouton « Langue ». Le jeu redémarre dans la langue choisie, et la garde. Votre partie n'est pas touchée.

  <img src="docs/captures/langue.png" width="260" alt="Le menu des langues, sur l'écran titre">

- **Par fichier** : une ligne `language=fr` dans `ux0:data/ykw2/config.txt`, avec `en`, `fr`, `de`, `es`, `it`, `nl`, `ru` si votre version l'a, ou `auto` pour celle de la console.

## Réglages

Dans `ux0:data/ykw2/config.txt`, un par ligne :

| Ligne | Effet |
|---|---|
| `clocks=full` | fréquences au maximum tout le temps (à essayer si le son grésille) ; consomme plus |
| `detail=0` à `detail=4` | résolution fixe, de 400 x 240 à 960 x 544 |
| `hud=off` | les écrans de la 3DS entiers, un à la fois |
| `battle=bottom` | en combat, commencer par la roue entière |
| `orders=left` ou `orders=right` | le panneau de combat toujours du même côté |
| `log=full` | un journal plus détaillé |
| `copy=` et un nom de fichier | laquelle prendre, s'il y a plusieurs copies dans `rom/` |

Vos propres images pour l'écran d'accueil : `vita/tools/livearea_from.ps1`, `vita/tools/indexed_png.py`, puis `-Art <dossier>` dans `build_game.ps1`. Elles vont dans un second
fichier, `yokai-watch-2-vita-mine.vpk`, qui n'est que pour vous si elles ne sont pas de vous.

## Pour aller plus loin

- [PORT_NOTES.md](PORT_NOTES.md) : tout ce qui a été changé pour la Vita, les mesures et les essais.
- [docs/CLOCKWORK_PC.md](docs/CLOCKWORK_PC.md) : le README d'origine de Clockwork, la version PC.

Licence MIT ([LICENSE](LICENSE)), celle de Clockwork, dont tout le mérite revient à [watchmakerers](https://github.com/watchmakerers/clockwork).
Les écrans de l'application sont écrits avec la police DejaVu Sans. *Yo-kai Watch* appartient à LEVEL-5.
