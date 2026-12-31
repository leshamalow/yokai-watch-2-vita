# Yo-kai Watch 2 sur PS Vita, bêta ouverte (portage de Clockwork)

*[English below](#english)*

*Yo-kai Watch 2* (3DS) qui tourne **nativement** sur PS Vita, essayé avec *Spectres Psychiques*, version européenne. Ce n'est pas un émulateur : le code du jeu est
traduit en C par [Clockwork](https://github.com/watchmakerers/clockwork), puis compilé pour la Vita, avec un affichage, des commandes et un moteur
graphique refaits pour un seul écran.

> **Aucun fichier du jeu n'est fourni ici, et aucun ne le sera.** L'application (`.vpk`) ne contient rien du jeu : ni ROM, ni image, ni son, ni son code.
> Chacun ajoute deux fichiers faits avec **sa** cartouche : sa copie, et le code du jeu, que votre PC fabrique à partir d'elle. **Ne partagez ni l'un ni l'autre.**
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

**Il faut** : une PS Vita avec HENkaku ou Ensō, VitaShell et le compilateur graphique de Sony (`libshacccg.suprx`, que l'application ShaRKBR33D installe
depuis votre console) ; 4 Go libres sur la carte ; votre cartouche, copiée avec GodMode9 et **déchiffrée** (`.3ds`) ; un PC sous Windows avec
[VitaSDK](https://vitasdk.org), [Rust](https://rustup.rs) (qui demande les Build Tools de Visual Studio), CMake 3.24 ou plus et Ninja.

Sur la console, tout ce qui vient de vous va dans un seul dossier :

```
ux0:data/ykw2/
    rom/
        yw2_eur.3ds      la copie de votre cartouche, entière ou en morceaux (.000, .001...) ; le nom est libre
        yw2_eur.suprx    le code de cette version, fait sur votre PC à partir de cette copie
        programs.bin     facultatif : les programmes graphiques à préparer d'avance
    config.txt           vos réglages, dont la langue
    games/               vos sauvegardes
    log.txt              le journal de la dernière partie
```

1. **Installer l'application** (`yokai-watch-2-vita.vpk`, 1,2 Mo) avec VitaShell. C'est la même pour toutes les versions du jeu. Pour la fabriquer vous-même, sans dump, en deux minutes :

   ```powershell
   powershell -ExecutionPolicy Bypass -File vita\build_game.ps1 -ApplicationOnly -VitaSdk "C:\vitasdk"
   ```
2. **Fabriquer le code du jeu** (20 à 30 minutes, une seule fois). La Vita n'a pas de compilateur : cette étape se fait sur PC.

   ```powershell
   powershell -ExecutionPolicy Bypass -File vita\build_game.ps1 -Dump "D:\dumps\yw2.3ds" -VitaSdk "C:\vitasdk"
   ```

   Le script reconnaît la version, lit le dump sans le modifier et n'envoie rien. Il écrit `ykw2\rom\yw2_eur.suprx` (ou un autre nom, selon la version) dans
   `clockwork-build`, dans votre dossier personnel, et refait aussi l'application.
3. **Copier les deux fichiers** dans `ux0:data/ykw2/rom/`. Par Wi-Fi, avec le FTP de VitaShell ouvert ; l'envoi du dump se fait en morceaux et reprend s'il est coupé :

   ```powershell
   python vita\tools\send_dump.py <IP de la Vita> "D:\dumps\yw2.3ds" yw2_eur.3ds
   ```
   ```powershell
   python vita\tools\send_dump.py <IP de la Vita> "$HOME\clockwork-build\ykw2\rom\yw2_eur.suprx" yw2_eur.suprx
   ```
4. **Lancer le jeu.** Il reconnaît votre version et charge son code. S'il manque un fichier, ou si le dump est chiffré, l'écran dit lequel et où il va.

| Version | Fichier de code |
|---|---|
| Spectres Psychiques : Europe, États-Unis, Japon, Corée | `yw2_eur`, `yw2`, `yw2_jpn`, `yw2_kor` |
| Esprits farceurs et Fantômes bouffis : Europe, États-Unis, Japon, Corée | `yw2bf_eur`, `yw2bf`, `yw2bf_jpn`, `yw2bf_kor` |

Esprits farceurs et Fantômes bouffis d'une même région ont presque le même code. Si vous avez les deux, donnez-les ensemble pour un seul fichier :
`-Dump "farceurs.3ds" -Also "bouffis.3ds"`. Avec plusieurs copies sur la carte, le jeu prend la première qui a son code, ou celle que nomme la ligne `copy=` de `config.txt`.

**Vous aviez déjà une version** qui rangeait tout dans `ux0:data/clockwork` : le dump et les sauvegardes y sont trouvés, ne déplacez rien. Il ne manque que
`yw2_eur.suprx`, dans `ux0:data/ykw2/rom/`.

**Reprendre une sauvegarde de 3DS** (Checkpoint, JKSM) : jeu fermé, copier `head.yw`, `game1.yw`, `game2.yw` et `game3.yw` dans
`ux0:data/ykw2/games/00040000001b2900/save/`. Gardez toujours une copie.

## Langue du jeu

Le jeu démarre dans la langue de la PS Vita (en anglais s'il ne l'a pas), sans rien demander. L'application lit dans votre copie les langues qu'elle contient : sept pour
*Spectres Psychiques* en Europe. S'il n'y en a qu'une, il n'y a pas de bouton.

- **Pour en changer** : sur l'écran titre, **SELECT** ou le bouton « Langue ». Le jeu redémarre dans la langue choisie, et la garde. Votre partie n'est pas touchée.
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

**Install**: a Vita with HENkaku or Ensō, VitaShell and Sony's shader compiler (`libshacccg.suprx`, which the ShaRKBR33D homebrew installs from your own
console); 4 GB free; your own decrypted dump; a Windows PC with VitaSDK, Rust (with Visual Studio's Build Tools), CMake 3.24+ and Ninja. Then:

```powershell
powershell -ExecutionPolicy Bypass -File vita\build_game.ps1 -Dump "D:\dumps\yw2.3ds" -VitaSdk "C:\vitasdk"
```

It makes `yokai-watch-2-vita.vpk`, the application, the same for every version of the game, to install with VitaShell (with `-ApplicationOnly` instead of `-Dump`, that alone, in two minutes and without a dump), and
`ykw2\rom\yw2_eur.suprx`, the code of your version (20 to 30 minutes, once; `yw2` in the USA, `yw2bf_eur` for Bony Spirits and Fleshy Souls, and so on).
Bony Spirits and Fleshy Souls of one region nearly share their code: with both, `-Dump "bony.3ds" -Also "fleshy.3ds"` makes one file for the two. Then copy both of your files to the console (`vita\tools\send_dump.py` sends them over Wi-Fi):

```
ux0:data/ykw2/rom/yw2_eur.3ds      your dump, whole or in parts (.000, .001...), under any name
ux0:data/ykw2/rom/yw2_eur.suprx    the code of your version
```

The application tells your version by itself. If a file is missing, or the dump is encrypted, the first screen says which and where it goes. What an earlier version kept in `ux0:data/clockwork`, saves and dump, is
used where it is. Saves of a 3DS go in `ux0:data/ykw2/games/00040000001b2900/save/`.

**Language**: the console's own. To choose another, press **SELECT** on the title screen, or its button: the game starts again with it, and keeps it. Or write
`language=fr` in `ux0:data/ykw2/config.txt`: `en fr de es it nl ru auto`. Only the languages that are in your copy are offered. Your save stays as it is.

MIT license, as Clockwork, whose authors deserve the credit. *Yo-kai Watch* belongs to LEVEL-5.
