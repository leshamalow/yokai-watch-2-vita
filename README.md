# Yo-kai Watch 2 sur PS Vita, bêta ouverte (portage de Clockwork)

*[English below](#english)*

*Yo-kai Watch 2 : Spectres Psychiques* (version européenne, 3DS) qui tourne **nativement** sur PS Vita. Ce n'est pas un émulateur : le code du jeu est
traduit en C par [Clockwork](https://github.com/watchmakerers/clockwork), puis compilé pour la Vita, avec un affichage, des commandes et un moteur
graphique refaits pour un seul écran.

> **Aucun fichier du jeu n'est fourni ici, et aucun ne le sera.** Ni ROM, ni image, ni son, ni sauvegarde, ni VPK prêt à installer : un VPK
> contient tout le code du jeu, traduit. Vous fabriquez le vôtre, sur votre PC, avec **votre** cartouche. Ne partagez ni votre dump ni votre VPK.
> Projet de fans, sans lien avec LEVEL-5 ni Nintendo.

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
- Seule la version **européenne de Spectres Psychiques** a été essayée sur Vita. Les autres se compilent, sans garantie. PS TV : pas essayée.
- Tous les écrans du jeu n'ont pas encore été vus. S'il y en a un d'inconnu, **SELECT** montre l'écran du bas entier.

Pour signaler un problème : ce que vous faisiez, une photo, et `ux0:data/clockwork/log.txt` (il ne contient rien de personnel).

## Touches

| Partout | |
|---|---|
| Valider / annuler | **Rond** / **Croix** |
| X et Y de la 3DS | **Triangle** et **Carré** |
| Écran du bas entier, puis retour | **SELECT** |
| Pause : reprendre, quitter vers l'écran titre | **START**, puis croix directionnelle et Rond, ou le doigt |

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

**Il faut** : une PS Vita avec HENkaku ou Ensō, VitaShell et le compilateur graphique de Sony (`libshacccg.suprx`, que l'application ShaRKBR33D installe
depuis votre console) ; 4 Go libres sur la carte ; votre cartouche, copiée avec GodMode9 et **déchiffrée** (`.3ds`) ; un PC sous Windows avec
[VitaSDK](https://vitasdk.org), [Rust](https://rustup.rs) (qui demande les Build Tools de Visual Studio), CMake 3.24 ou plus et Ninja.

1. **Fabriquer le VPK** (20 à 30 minutes) :

   ```powershell
   powershell -ExecutionPolicy Bypass -File vita\build_game.ps1 -Dump "D:\dumps\yw2.3ds" -VitaSdk "C:\vitasdk"
   ```

   Le script lit le dump sans le modifier, n'envoie rien, et écrit `yw2_eur.vpk` dans `clockwork-build`, dans votre dossier personnel.
2. **L'installer** avec VitaShell.
3. **Copier le dump** dans `ux0:data/clockwork/dump/`. Par Wi-Fi, avec le FTP de VitaShell ouvert, ce script l'envoie en morceaux et reprend s'il est coupé :

   ```powershell
   python vita\tools\send_dump.py <IP de la Vita> "D:\dumps\yw2.3ds" yw2_eur.3ds
   ```
4. **Lancer le jeu**, et choisir sa langue.

**Reprendre une sauvegarde de 3DS** (Checkpoint, JKSM) : jeu fermé, copier `head.yw`, `game1.yw`, `game2.yw` et `game3.yw` dans
`ux0:data/clockwork/games/00040000001b2900/save/`. Gardez toujours une copie.

## Langue du jeu

Au premier lancement, un écran demande la langue ; celle de la console est déjà choisie. Haut / bas puis Rond, ou le doigt.

- **Pour changer** : maintenez **SELECT** pendant le lancement, l'écran revient. Votre partie n'est pas touchée.
- **Par fichier** : `ux0:data/clockwork/lang.txt` contient un seul mot :

| `en` `fr` `de` `es` `it` `nl` `ru` | la langue |
|---|---|
| `auto` | celle de la PS Vita, relue à chaque lancement (anglais si le jeu ne l'a pas) |
| `ask` | demander au prochain lancement |

## Réglages

Dans `ux0:data/clockwork/layouts.txt`, un par ligne :

| Ligne | Effet |
|---|---|
| `clocks=full` | fréquences au maximum tout le temps (à essayer si le son grésille) ; consomme plus |
| `detail=0` à `detail=4` | résolution fixe, de 400 x 240 à 960 x 544 |
| `hud=off` | les écrans de la 3DS entiers, un à la fois |
| `battle=bottom` | en combat, commencer par la roue entière |
| `orders=left` ou `orders=right` | le panneau de combat toujours du même côté |
| `log=full` | un journal plus détaillé |

Vos propres images pour l'écran d'accueil : `vita/tools/livearea_from.ps1`, `vita/tools/indexed_png.py`, puis `-Art <dossier>` dans `build_game.ps1`.

## Pour aller plus loin

- [PORT_NOTES.md](PORT_NOTES.md) : tout ce qui a été changé pour la Vita, les mesures et les essais.
- [docs/CLOCKWORK_PC.md](docs/CLOCKWORK_PC.md) : le README d'origine de Clockwork, la version PC.

Licence MIT ([LICENSE](LICENSE)), celle de Clockwork, dont tout le mérite revient à [watchmakerers](https://github.com/watchmakerers/clockwork).
Les mots de l'écran de langue sont dessinés avec la police DejaVu Sans. *Yo-kai Watch* appartient à LEVEL-5.

---

<a name="english"></a>

# Yo-kai Watch 2 on the PS Vita, open beta (a port of Clockwork)

*Yo-kai Watch 2: Psychic Specters* (European 3DS release) running **natively** on the PS Vita. It is not an emulator: the game's code is translated to C by
[Clockwork](https://github.com/watchmakerers/clockwork) and compiled for the Vita, with a display, controls and a renderer made for one screen.

> **No file of the game is here, nor will be.** No ROM, picture, sound or save, and no ready-made VPK either: a VPK holds all of the game's code,
> translated. You make your own, on your PC, from **your** cartridge. Share neither your dump nor your VPK. A fan project, not affiliated with LEVEL-5 or Nintendo.

**Works**: the story, exploring (28 to 30 pictures a second), battles over one screen (25 to 30) with Soultimate, Target, Purify, Items, Model Zero and x2
speed, the Yo-kai Lens, the Yo-kai Pad with both screens side by side, saves from a real 3DS as they are, and seven languages.

**Known problems**: opening a menu or going elsewhere takes about half a second, on a still picture; at first new things may look too plain
for a moment, while the console compiles a program for them, once; large battles lower the
resolution and may drop to about 25 pictures a second; no multiplayer, StreetPass, camera or QR codes; only the European Psychic Specters has been tried
on a Vita. If a screen looks wrong, **SELECT** shows the whole bottom screen. Reports: what you did, a photo, and `ux0:data/clockwork/log.txt`.

| Controls | |
|---|---|
| A / B / X / Y | **Circle** / **Cross** / **Triangle** / **Square** |
| Whole bottom screen, and back | **SELECT** |
| Pause | **START** |
| Exploring: Pad, Lens, radar, bike, map size | **Triangle**, **Square** or **Right**, **Up**, **Down**, **Left** |
| Battle: pick an order, give it | **Up / Down** or the stick, **Circle** |
| Battle: Model Zero (M0), x2 speed, turn the wheel | **Square**, **Triangle**, **L** and **R** |
| Mini-games | a finger on the round at the side |

**Install**: a Vita with HENkaku or Ensō, VitaShell and Sony's shader compiler (`libshacccg.suprx`, which the ShaRKBR33D homebrew installs from your own
console); 4 GB free; your own decrypted dump; a Windows PC with VitaSDK, Rust (with Visual Studio's Build Tools), CMake 3.24+ and Ninja. Then:

```powershell
powershell -ExecutionPolicy Bypass -File vita\build_game.ps1 -Dump "D:\dumps\yw2.3ds" -VitaSdk "C:\vitasdk"
```

Install the `yw2_eur.vpk` it makes with VitaShell, and copy the dump to `ux0:data/clockwork/dump/` (`vita\tools\send_dump.py` sends it over Wi-Fi).
Saves of a 3DS go in `ux0:data/clockwork/games/00040000001b2900/save/`.

**Language**: asked at the first start. Hold **SELECT** while the game starts to choose again, or write one of `en fr de es it nl ru auto ask` in
`ux0:data/clockwork/lang.txt`. Changing it leaves your save alone.

MIT license, as Clockwork, whose authors deserve the credit. *Yo-kai Watch* belongs to LEVEL-5.
