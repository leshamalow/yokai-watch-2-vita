# Yo-kai Watch 2 sur PS Vita, bêta ouverte (portage de Clockwork)

*[English below](#english)*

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
- **Pas de multijoueur** (local, StreetPass, en ligne), pas de caméra ni de codes QR, pas de 3D stéréoscopique.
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

Tout ce qui est affiché peut aussi être touché.

## Installer

**Il vous faut**
- une PS Vita avec HENkaku ou Ensō, et VitaShell ;
- l'application **ShaRKBR33D**, installée et lancée une fois sur la Vita : elle met en place le compilateur graphique de Sony ;
- votre cartouche, copiée avec GodMode9 et **déchiffrée** (`.3ds`) ;
- **4 Go libres sur la carte de la Vita** (détail plus bas) ;
- un PC sous Windows 10 ou 11, avec 1 Go libre en plus de votre copie. Rien d'autre à y installer.

**Trois étapes**
1. **Sur le PC**, téléchargez [`Installer-Yokai-Watch-2-Vita.exe`](../../releases) et double-cliquez dessus.
2. **Choisissez votre copie du jeu**, dites comment joindre la Vita (Wi-Fi ou câble), puis **Installer**. L'outil fait tout le reste : une demi-heure pour préparer le jeu, une heure environ pour
   l'envoyer par Wi-Fi, les deux en même temps. S'il est interrompu, il reprend où il en était.
3. **Sur la Vita**, dans VitaShell, ouvrez `ux0:`, installez `yokai-watch-2-vita.vpk`, et lancez le jeu.

<img src="docs/installateur.png" width="400" alt="L'installateur : votre copie du jeu, votre PS Vita, Installer"> <img src="docs/installateur-en-cours.png" width="400" alt="L'installateur au travail : il prépare le jeu et l'envoie en même temps">

Windows peut dire qu'il a « protégé votre ordinateur », parce que l'outil n'est pas signé : *Informations complémentaires*, puis *Exécuter quand même*. Son code est dans [`vita/installer`](vita/installer).
Rien du jeu n'est envoyé ailleurs que sur votre Vita.

- **N'importe quelle version de Yo-kai Watch 2** convient : l'outil la reconnaît. Si vous avez Esprits farceurs **et** Fantômes bouffis, il propose de faire les deux d'un coup.
- **Reprendre une sauvegarde de 3DS** (Checkpoint, JKSM) : jeu fermé, copiez `head.yw`, `game1.yw`, `game2.yw` et `game3.yw` dans `ux0:data/ykw2/games/00040000001b2900/save/`. Gardez toujours une copie.
- **Vous aviez déjà une version** qui rangeait tout dans `ux0:data/clockwork` : ne déplacez rien, le jeu et l'outil y trouvent votre copie et vos sauvegardes.
- **Sans l'outil**, ou sous un autre système : [tout faire à la main](docs/INSTALLER_A_LA_MAIN.md).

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

---

<a name="english"></a>

# Yo-kai Watch 2 on the PS Vita, open beta (a port of Clockwork)

*Yo-kai Watch 2* (3DS) running **natively** on the PS Vita, tried with the European *Psychic Specters*. It is not an emulator: the game's code is translated to C by
[Clockwork](https://github.com/watchmakerers/clockwork) and compiled for the Vita, with a display, controls and a renderer made for one screen.

> **No file of the game is here, nor will be.** Nothing of it is in the application (`.vpk`): no ROM, picture or sound, nor its code. You add two files made from
> **your** cartridge: its copy, and the game's code, which your PC makes from that. **Share neither.** A fan project, not affiliated with LEVEL-5 or Nintendo.

**Works**: the story, exploring (28 to 30 pictures a second), battles over one screen (25 to 30) with Soultimate, Target, Purify, Items, Model Zero and x2
speed, the Yo-kai Lens, the Yo-kai Pad with both screens side by side, saves from a real 3DS as they are, and seven languages.

**Known problems**: opening a menu or going elsewhere takes about half a second, on a still picture; at first new things may look too plain
for a moment, while the console compiles a program for them, once; large battles lower the
resolution and may drop to about 25 pictures a second; no multiplayer, StreetPass, camera or QR codes; only the European Psychic Specters has been tried
on a Vita: the application takes every version of Yo-kai Watch 2, but nobody has played the others there yet. If a screen looks wrong, **SELECT** shows the whole bottom screen. Reports: what you did, a photo, and `ux0:data/ykw2/log.txt`.

| Controls | |
|---|---|
| A / B / X / Y | **Circle** / **Cross** / **Triangle** / **Square** |
| Whole bottom screen, and back | **SELECT** |
| Pause | **START** |
| Language of the game, on its title | **SELECT**, or the button in the lower right corner |
| Exploring: Pad, Lens, radar, bike, map size | **Triangle**, **Square** or **Right**, **Up**, **Down**, **Left** |
| Battle: pick an order, give it | **Up / Down** or the stick, **Circle** |
| Battle: Model Zero (M0), x2 speed, turn the wheel | **Square**, **Triangle**, **L** and **R** |
| Mini-games | a finger on the round at the side |

| | |
|---|---|
| <img src="docs/captures/exploration.jpg" width="420" alt="Exploring: map, radar and shortcuts over the scene"><br>Exploring: map, radar and shortcuts over the scene | <img src="docs/captures/combat.jpg" width="420" alt="A battle: orders on the left, the team below"><br>A battle: orders on the left, the team below |
| <img src="docs/captures/inventaire.jpg" width="420" alt="Menus: both of the 3DS's screens side by side"><br>Menus: both of the 3DS's screens side by side | <img src="docs/captures/boutique.jpg" width="420" alt="A shop"><br>A shop |

*Pictures composed on a PC by the display code the Vita runs, in French here. Characters and scenery © LEVEL-5.*

**Install**: you need a Vita with HENkaku or Ensō and VitaShell, the **ShaRKBR33D** homebrew run once on it (it sets up Sony's shader compiler), 4 GB free on the card (3.92 GB in all for the European *Psychic Specters*), your cartridge copied with GodMode9
and decrypted, and a PC with Windows 10 or 11, with nothing else to install.

1. On the PC, download [`Installer-Yokai-Watch-2-Vita.exe`](../../releases) and double-click it. Windows may say that it protected your PC, since the tool isn't signed: *More info*, *Run anyway*. Its code is in [`vita/installer`](vita/installer).
2. Choose your copy of the game, say how to reach the Vita (Wi-Fi or a cable), and press **Install**. It takes half an hour to make the game's code and about an hour to send it all over Wi-Fi, both at once. If it is stopped, it goes on from there.
3. On the Vita, in VitaShell, open `ux0:`, install `yokai-watch-2-vita.vpk`, and start the game.

Any version of Yo-kai Watch 2 will do. Nothing of the game is sent anywhere but to your Vita. Saves of a 3DS go in `ux0:data/ykw2/games/00040000001b2900/save/`. Without the tool: [by hand](docs/INSTALLER_A_LA_MAIN.md) (in French).

**Language**: the console's own. To choose another, press **SELECT** on the title screen, or its button: the game starts again with it, and keeps it. Or write
`language=fr` in `ux0:data/ykw2/config.txt`: `en fr de es it nl ru auto`. Only the languages that are in your copy are offered. Your save stays as it is.

MIT license, as Clockwork, whose authors deserve the credit. *Yo-kai Watch* belongs to LEVEL-5.
