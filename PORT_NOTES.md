# Portage PS Vita de Clockwork (Yo-kai Watch 2)

Base : [watchmakerers/clockwork](https://github.com/watchmakerers/clockwork), commit `118cdca`
(13 décembre 2026), licence MIT. Travail sur la branche `vita-port` ; `master` est intacte.

## État au 31 décembre 2026

| En bref | |
|---|---|
| La copie de la cartouche | `ux0:data/ykw2/rom/yw2_eur.3ds`, entière ou en morceaux (`.000`, `.001`...) ; le nom est libre |
| Le code du jeu, fait sur PC par `vita\build_game.ps1` | `ux0:data/ykw2/rom/yw2_eur.suprx` ; un nom par version |
| L'application | `yokai-watch-2-vita.vpk`, une seule pour toutes les versions de Yo-kai Watch 2 |
| Tout installer | `Installer-Yokai-Watch-2-Vita.exe`, fait par `vita\installer\build.ps1` |
| Changer de langue | **SELECT** sur l'écran titre, ou le bouton « Langue » ; gardée dans `ux0:data/ykw2/config.txt` |
| Purification | s'affiche en 30 à 50 ms, au lieu de 1 000 ms |

| Élément | État |
|---|---|
| Exécution sur une vraie Vita | Le jeu démarre, charge une partie et se joue dans la rue (essai du joueur, 28 décembre, 23 h 19) |
| Rendu par la puce de la Vita | Fait : 2D, 3D, éclairage, brouillard, sommets. Contrôle au lancement conforme, 100 sur 100 et 25 sur 25 |
| Décors | Complets autour de la maison, confirmé sur console |
| Vitesse dans la rue | **28 à 30 vraies images par seconde** (console, 29 décembre, 18 h 48), 26 à 29 à 21 h dans les endroits les plus chargés, puis **29,5 en moyenne après correction** (23 h 35). Résolution montée depuis, jusqu'à 960 x 544 selon la charge : voir « Optimisation et résolution »  |
| Sauvegarde | Celle du jeu fini est en place et se charge, confirmé sur console |
| Un seul écran | Image du haut sur toute la Vita, avec les signes utiles de l'écran du bas autour (exploration, combat, résultats) ; **SELECT** montre l'écran du bas entier. Exploration, combat et résultats vus sur console. **Nouvelle disposition du 29 décembre au soir** (ordres à gauche, mini-jeux découpés, carte compacte avec zoom) : vérifiée sur PC seulement |
| Loupe Yo-kai | Marche sur console (29 décembre, 11 h 30) : stencil conforme, Yo-kai attrapé. **Fluide, 28,6 à 30 images par seconde** (journal de 17 h 28), contre 17 à 19 avant la correction : voir « Lenteur de la loupe » |
| Combats | **Confirmé sur console** : combats lancés par la loupe, gagnés, résultats, retour dans la rue. 28 à 30 images par seconde (journal de 14 h 35) |
| Dump de plus de 2 Gio ou découpé | Fait, confirmé sur console (59 morceaux, 3,9 Go) |
| Fichiers du jeu | **Aucun dans le VPK** (1,2 Mo). Le dump et le code traduit sont dans `ux0:data/ykw2/rom/` : voir « Fichiers du jeu, hors du VPK » |
| Langue | Celle de la console, ou choisie sur l'écran titre (**SELECT**), sept langues ; confirmée sur console |
| Blasters, seul | Une mission démarre, se joue jusqu'à sa fin et revient au salon puis dans la rue, **confirmé sur console** (1er janvier) : voir « Blasters : « Déconnecté » au lancement » |
| Multijoueur | Non porté ; par où le brancher : même section |

## 1. Audit des projets existants

| Projet | Nature | Utilisable ici ? |
|---|---|---|
| [watchmakerers/clockwork](https://github.com/watchmakerers/clockwork) | Recompilation statique ARM vers C + runtime C++20/SDL3. *Psychic Specters* est le jeu le plus testé (version USA ; l'Europe est reconnue mais récente) | **Oui, retenu** |
| [ChaconMoon/yw2-decompiled](https://github.com/ChaconMoon/yw2-decompiled) | Décompilation « matching » | Non : 164 fonctions sur 18 225 (0,9 %), ne produit pas de jeu |
| [rorodev6/yokai-watch-2-pc-releases](https://github.com/rorodev6/yokai-watch-2-pc-releases) | Portage PC en bêta | Non : source fermée, tous droits réservés |
| [Mujaca/3DS-Recomp-Core](https://github.com/Mujaca/3DS-Recomp-Core), [any3ds](https://github.com/mohammed-hajwani/any3ds), [3ds-nx](https://github.com/Olmectron/3ds-nx) | Recompilateurs 3DS génériques | Non nécessaires, Clockwork cible déjà ce jeu |
| [Grarak/azahar](https://github.com/Grarak/azahar) | Émulateur 3DS sur Vita, exécute le code ARM11 **nativement** grâce à un plugin noyau | Alternative directe (section 6) |

Séparation logique / backend dans Clockwork : bonne. Le code du jeu ne touche au reste que par
`runtime/include/recomp.h`. SDL n'apparaît que dans `frontend/`, `video/gpu/`, `video/upscale.cpp`
et `game_code.cpp`. Un rendu logiciel de secours existe. Sur 38 fichiers du cœur, 33 compilent
pour la Vita sans aucune modification.

## 2. Points bloquants de la Vita

| Point | Constat | Réponse |
|---|---|---|
| Espace d'adressage 32 bits | Clockwork réserve 4 Gio et calcule `base + adresse` | Table d'une entrée par Mio (`recomp_page`) vers quelques blocs contigus |
| RAM | Environ 365 Mo avec `ATTRIBUTE2=12` | Budget ci-dessous |
| JIT | Inutile : le code est traduit à l'avance | - |
| Fichiers de plus de 2 Gio | `off_t` fait 32 bits sur Vita, `std::ifstream` ne peut pas s'y déplacer | `BigFile`, sur `sceIoPread` (64 bits) |
| Taille des fichiers sur carte | FAT32 limite à 4 Gio ; un dump complet de *Psychic Specters* les atteint | Dump découpé en morceaux (`.000`, `.001`...), lus comme un seul fichier |
| SDL_GPU | N'existe pas sur Vita | Remplacé par `gxm/` (`sceGxm`), 2D pour l'instant |
| Processeur | Le C recompilé garde les registres 3DS en mémoire : plus lent que du code ARM natif | À mesurer sur console avant d'aller plus loin |
| Double écran | 400x240 et 320x240 | Un seul à la fois, voir « Affichage sur un seul écran » |

### Mémoire

| Poste | Mo |
|---|---|
| Tas de l'application (`_newlib_heap_size_user`) | 96 |
| Tas du jeu + tas linéaire (2 x 64, le jeu choisit la répartition) | 128 |
| Mémoire partagée, VRAM, pile, pages système | 16 |
| Code et données du jeu dans la mémoire 3DS, `.bss` compris | 9 |
| Code recompilé (`yw2_eur.suprx`, mesuré) | 17,5 |
| L'application elle-même | 2 |
| **Total** | **269**, plus les piles des threads |

Mesuré sur `yw2_eur` : 6,0 Mio de code 3DS donnent 25 Mio de code Vita (facteur 4,2). Le programme de
test, trop petit, laissait croire à 2,8.

## 3. Modifications du code d'origine

Le code partagé change peu. Sans `RECOMP_PAGED_MEMORY` ni `__vita__`, le comportement PC est
identique, sauf la file d'interruptions de `gsp.cpp`, la durée des lectures dans `fs.cpp` et la lumière au bord des silhouettes
dans le rendu logiciel (`raster.cpp`).

| Fichier | Modification | Raison |
|---|---|---|
| `runtime/include/recomp.h` | Accès mémoire via `RECOMP_HOST(a)` ; variante paginée si `RECOMP_PAGED_MEMORY` | Pas de réservation de 4 Gio possible |
| `runtime/src/dump.h` | Alias `HostFile` : `BigFile` sur Vita, `std::ifstream` ailleurs | Dumps de plus de 2 Gio |
| `runtime/src/dump.cpp` | `std::ifstream` remplacé par `HostFile` | Idem |
| `runtime/src/video/pica.cpp` | Si `CLOCKWORK_SHARED_DRAWS`, propose chaque dessin à la puce avant de calculer ses sommets | Rendu GXM |
| `runtime/src/video/raster.cpp` | Si `CLOCKWORK_SHARED_DRAWS`, chaque dessin va à la puce, au processeur, ou aux deux pour comparer | Rendu GXM progressif |
| `runtime/src/kernel/kernel.cpp` | **Sur PC aussi**, les dernières fonctions appelées par adresse sont retenues | Voir « Vitesse dans la rue » |
| `runtime/src/kernel/kernel.{h,cpp}`, `svc.cpp` | **Sur PC aussi**, les interruptions de la puce attendent que le jeu soit dans un appel système | Voir « La puce dessine à côté du jeu » |
| `runtime/src/audio/dsp_hle.cpp` | **Sur PC aussi**, mixage plus rapide, identique au bit près | Idem |
| `runtime/src/video/transfer.cpp` | Sur Vita, `TextureCopy` proposée d'abord à la puce | Voir « Flou d'écran » |
| `runtime/src/video/pica.h` | `SceneInfo::frames` : images de l'écran du haut seulement | Mesure juste de la vitesse |
| `tools/recomp/src/emit.rs` | Un accès proche d'un registre passe par `rd32_by(base, adresse)`, etc. ; sans effet sur PC 64 bits. **Sur PC aussi**, drapeaux suivis d'une fonction à l'autre | Idem |
| `runtime/src/video/internal.h`, `raster.cpp` | **Sur PC aussi**, les trois quaternions d'un triangle prennent le même signe avant d'être mélangés, comme sur la 3DS | Voir « Artefacts » |
| `runtime/src/hle/uds.cpp` | **Sur PC aussi**, le réseau sans fil que crée le jeu lui est annoncé quand il l'attend, et pas avant | Voir « Blasters » |
| `runtime/src/hle/fs.cpp` | **Sur PC aussi**, une lecture du RomFS laisse tourner les autres fils du jeu et dure autant que sur la console | Voir « Décor manquant » |
| `runtime/src/hle/gsp.cpp` | Sur Vita, dessin par un fil à part, et écrans reconvertis seulement après un changement ; **sur PC aussi**, les VBlanks non lus ne remplissent plus la file d'interruptions | Voir « Vitesse » et « Plantages » |
| `runtime/src/log.h`, `runtime/src/log.cpp` | Sur Vita, `LOG` appelle `log_line` ; les messages d'erreur passent par `LOG` | stdio sans verrou, voir « Plantages » |

## 4. Couche Vita (`vita/src`)

| Fichier | Remplace | Contenu |
|---|---|---|
| `memory_paged.cpp` | `memory.cpp` | Blocs contigus et table `recomp_page` |
| `frontend_vita.cpp` | `frontend/` | `sceDisplay`, `sceCtrl`, `sceTouch`, `sceAudioOut` (32 728 vers 48 000 Hz) |
| `main_vita.cpp` | `main.cpp`, lanceur | Horloges, journal, démarrage ; auto-test si aucun jeu n'est choisi à la compilation |
| `home.*`, `notices.*` | - | Où sont les fichiers du joueur ; ce qui manque, dit à l'écran |
| `canvas.*`, `font.inc`, `languages.*`, `config.h` | - | Les écrans de l'application : dessin et texte par le processeur, menu de langue, `config.txt` |
| `hud.*`, `layout.*` | - | Signes de l'écran du bas autour de l'image, choix de l'écran, tri des entrées |
| `gxm/observer.h`, `gxm/compose.*`, `gxm/marks.*` | - | Suivi des dessins plats, montage de l'image, signes des touches |
| `presses.h` | - | Garde un appui bref jusqu'à ce que le jeu l'ait vu, quand il est lent |
| `platform_vita.cpp` | `platform.cpp` | Données dans `ux0:data/ykw2`, ou là où sont déjà les sauvegardes |
| `game_code_vita.cpp`, `game_module.h`, `../module/` | `game_code.cpp` | Charge le code du jeu, un fichier à part |
| `gxm/renderer.*` | `video/gpu/gpu.cpp` | Rendu par la puce : surfaces, profondeur, textures, copies vers les écrans |
| `gxm/combiner.*` | `gpu/shaders/pica.frag` | Un programme par réglage de couleurs du jeu |
| `gxm/lights.*` | `video/lighting.cpp` | Éclairage par pixel, dans ces mêmes programmes |
| `gxm/shapes.*` | `video/shader.cpp` | Programmes de sommets du jeu, traduits en Cg |
| `gxm/textures.*` | - | Textures 3DS vers l'ordre de la puce, tous formats |
| `gxm/backend.h`, `gxm/backend_gxm.cpp` | - | Ce que le rendu demande à une puce, et sa version `sceGxm` |
| `gxm/selfcheck.cpp` | - | Dessins au hasard comparés au rendu logiciel, au lancement |
| `stdio_vita.*` | (rien) | Journal écrit depuis son propre thread ; `fopen` et `fclose` utilisables par plusieurs threads |
| `perf_vita.cpp` | (rien) | Nombre de cœurs annoncé au moteur, relevé de vitesse dans le journal toutes les 5 s |
| `net_stub.cpp` | `net/air.cpp`, `net/online.cpp` | Pas de multijoueur : personne à portée. **C'est ici que viendrait l'ad hoc** (voir « Blasters ») |
| `gxm/device.*` | - | Démarrage de la puce graphique, mémoire, cibles de dessin, affichage. Vérifié sur console avec la mire |
| `gxm/compiler.cpp` | - | Compile les programmes graphiques (Cg) sur la console avec `libshacccg.suprx`, puis les garde dans `shaders/` |
| `big_file.*` | - | Flux de lecture 64 bits, dump entier ou découpé |
| `selftest.*` | - | Vérifications sans jeu |

Commandes : Cercle/Croix/Triangle/Carré = A/B/X/Y, stick gauche = Circle Pad, L/R, croix et Start
directs. SELECT montre l'autre écran : *Yo-kai Watch 2* ne s'en sert pas (manuel de Nintendo, page « Controls »). Le stick droit ne fait rien.

Limite connue : un accès égaré du jeu à une page non allouée **dans** un bloc existant ne plante pas,
contrairement à la version PC.

## 5. Compiler et tester

VitaSDK utilisé : `sdk-snapshot-20261226.1046.1` (GCC 15.2). Il faut aussi CMake 3.24+, Ninja et Rust.

```powershell
# l'auto-test
cmake -S vita -B C:\cwv -G Ninja; ninja -C C:\cwv
# l'application, sans dump : le VPK que l'on peut donner
powershell -ExecutionPolicy Bypass -File vita\build_game.ps1 -ApplicationOnly -VitaSdk "<VitaSDK>"
# la même et le code du jeu, depuis votre propre dump déchiffré
powershell -ExecutionPolicy Bypass -File vita\build_game.ps1 -Dump "<dump.3ds>" -VitaSdk "<VitaSDK>"
```

Sur un PC à 8 threads avec 6 compilations en parallèle, le jeu entier a pris 28 minutes (260 Mo de C,
moins de 300 Mo de RAM par compilation).

Sur la console : installer le VPK avec VitaShell, puis copier le dump et `yw2_eur.suprx` dans `ux0:data/ykw2/rom/`.
Le journal est `ux0:data/ykw2/log.txt`. Une erreur fatale est écrite à l'écran. Pour le
VPK d'auto-test, chaque barre verte est un test réussi.

Tests sur PC (`vita/tests`), avec les Build Tools de Visual Studio :

1. `make_demo.py <dossier>` compile un petit programme 3DS (ARM, Thumb, VFP) ;
2. `recomp emit <dossier> <C généré>` le traduit ;
3. `run_host_test.bat <build> <C généré> <dossier>\code.bin` l'exécute en 32 bits et compare à la
   version native.

Résultat : 6 auto-tests sur 6, et 32 résultats sur 32 identiques. `big_file_test.cpp` vérifie à part la
lecture d'un dump découpé, y compris avec un morceau manquant ou incomplet. `log_test.cpp` vérifie que
8 threads peuvent écrire ensemble dans le journal : 32 000 lignes, aucune abîmée.

Piège rencontré : le recompilateur ne reconnaît pas une forme de table de sauts propre aux GCC récents.
Le programme de test utilise donc celle d'armcc (`table.S`), le compilateur des jeux 3DS.

### Rendu 2D par la puce

Ce que la puce ne prend pas va au rendu logiciel, et les deux se passent l'image par la mémoire du jeu. Pour revenir au rendu logiciel : maintenir **L** au lancement, ou
`gpu=off` dans `ux0:data/ykw2/config.txt`. Au lancement, des dessins au hasard sont comparés au rendu
logiciel ; au-delà d'un sur cinq de faux, la puce est abandonnée d'elle-même.

Vérifié sur PC, avec Direct3D (WARP) à la place de `sceGxm` (`headless.exe ... gpu=verify check=200`) : 198 dessins au hasard
sur 200 conformes, et au plus 0,23 % de pixels différents à l'écran (écart de plus de 12 sur 255) sur le début du jeu.

Premier essai sur console (vidéo du joueur) : l'écran-titre est correct, à 8 images par seconde. Relevé ensuite sur PC
pour cet écran : 3,5 Mo de textures relus par image pour détecter un changement, et 2 Mo de remplissages que personne
ne lit. D'où deux règles :

- Une texture n'est relue que si le jeu a vidé le cache du processeur sur sa mémoire (`FlushDataCache`, commande GX 5),
  comme il doit le faire pour la puce de la 3DS, ou si une copie y a écrit. En mode `verify`, toutes sont relues quand
  même : aucun changement non signalé sur trois parcours. Par prudence, quelques-unes sont relues à chaque liste.
- Un remplissage de mémoire attend que le rendu logiciel ou le jeu en ait besoin. Dans les menus, aucun n'est fait.

Le journal de cet essai a montré plus grave : sur l'écran-titre, le jeu passait de 14 à 2,5 images par seconde avec
des cœurs au repos. **C'était l'écriture du journal** : deux lignes par image, 16 à 180 ms chacune selon l'humeur de
la carte mémoire. Les VBlanks perdus pendant les lignes écrites sous le verrou du noyau donnent la même durée. Le journal
s'écrit donc désormais depuis son propre thread, et n'a plus de ligne par image.

Autres corrections du même relevé : facteurs de mélange à 1 pour minimum et maximum, que `sceGxm` exige (les 2 dessins
de contrôle refusés sur 60 ; les 58 autres sont conformes), et la puce n'est plus attendue à chaque scène (4,5 ms), seulement
quand le processeur touche une image qu'elle utilise.

Effet mesuré sur console : **60 images par seconde sur l'écran-titre** (les deux écrans comptés, soit 30 vraies), 60 dessins de contrôle conformes sur 60. Première
scène 3D : 6,8 images par seconde, soit 147 ms par image, dont 75 ms pour 4 000 sommets, 54 ms de dessin logiciel et
15 ms de copies entre la puce et le jeu. Un sommet 3D coûte 18 µs malgré les threads d'aide, contre 4 à 8 en 2D.

Contenu de la 3D, relevé sur PC par trois parcours au hasard (la scène la plus lourde a 52 dessins, 27 000 triangles et
12 000 sommets par image) : éclairage à 1 ou 2 lampes sans ombre ni relief, test de profondeur, test alpha ; ni brouillard,
ni stencil, ni W-buffer, ni geometry shader. 13 réglages de couleurs et 4 programmes de sommets, de 24 à 132 instructions,
avec des branches simples et des palettes de matrices.

### Rendu 3D par la puce

La puce fait aussi l'éclairage (`gxm/lights.*`, un programme par réglage), le test et l'écriture de profondeur. Le stencil
aussi depuis le 29 décembre (voir « Blocage dans la loupe Yo-kai »). Restent au rendu logiciel : W-buffer, opérations logiques, mélange avec une couleur constante. Pour les sommets,
voir plus bas.

- Les 24 tables de lumière du jeu sont rangées par contenu dans une seule image de 256 lignes : changer de table ne
  demande ni attente ni nouvel envoi.
- Un tampon de profondeur est gardé d'une scène à l'autre, et rendu au jeu si le rendu logiciel en a besoin.

Vérifié sur PC (Direct3D) : 394 dessins au hasard sur 400, dont 176 des 180 éclairés ; profondeur exacte. Dans le jeu,
aucun dessin laissé au processeur, et 0,05 à 0,07 % de pixels différents à l'écran dans les deux scènes 3D atteintes,
dont une de 52 dessins et 18 000 sommets. `headless.exe ... gpu=on compare=<s>` commence la comparaison en cours de route.

Au lancement, 100 dessins sont contrôlés. Si ceux avec lumière ou profondeur sont faux, seule la 3D revient au processeur.
Sur console : écran de choix du personnage correct, modèle 3D compris (vidéo du joueur) ; 100 dessins de contrôle
conformes sur 100. D'après le journal, **13 images par seconde** contre 6,8. (Le compteur affiché, 19-20, compte les
rafraîchissements des deux écrans.) Les sommets, 840 ms par seconde, font alors 95 % du travail de dessin.

### Sommets par la puce

`gxm/shapes.*` traduit en Cg les programmes de sommets que le jeu charge : un par programme, disposition des données et
valeurs booléennes ou de boucle, connues d'avance. Appels et boucles sont dépliés. Un saut qui dépend du sommet n'est pas
traduit, et le dessin garde alors l'interpréteur ; aucun cas rencontré. Les données des sommets sont copiées à chaque dessin,
car la puce ne lit pas la mémoire du jeu. Les plans de coupe de la PICA deviennent des distances de coupe (`CLP0` à `CLP5`).

Vérifié sur PC (Direct3D) : 200 formes de contrôle sur 200 (types, tableaux, bandes, éventails, faces cachées, coupe derrière
l'œil) ; dans le jeu, tous les sommets par la puce, et au plus 0,14 % de pixels différents à l'écran.

Au lancement, 25 formes sont contrôlées ; si elles sont fausses, le processeur reprend les sommets et la puce garde le reste.

Sur console : aucun défaut visible du choix du personnage jusqu'à la rue (quatre vidéos du joueur), 100 dessins et 25 formes
de contrôle conformes. D'après le journal, en images du jeu par seconde et en temps par image :

| Lieu | Images/s | Dessin | Le reste, attentes comprises |
|---|---|---|---|
| Choix du personnage | 60 | 3 ms | 14 ms |
| Chambre | 57 | 5 ms | 12 ms |
| Maison | 32 à 46 | 9 à 12 ms, dont 4 à 7 de textures relues | 14 à 19 ms |
| **Rue** | **1,2** | **792 ms** | 40 ms |

Dans la rue, 19 dessins par image sont refusés par la puce, tous pour la même raison : **le brouillard**, absent des autres
lieux. Ils passent par le rendu logiciel, avec 54 ms de copies en plus. Les chargements n'y sont pour rien.

### Brouillard par la puce

Calculé dans les programmes de couleurs, à partir de la profondeur et d'une table de 128 pas rangée avec celles de lumière.
Au passage, le bord des textures filtrées est devenu exact (la rue l'utilise presque partout), et le contrôle de démarrage
n'est plus faussé par le relevé périodique, qui remettait ses compteurs à zéro.

Vérifié sur PC : 599 dessins sur 600, 150 formes sur 150. **Dans la vraie rue**, atteinte par des promenades au hasard à partir
d'une copie de la sauvegarde du joueur (`headless.exe ... compare=fog`, `<s>:w<degrés>,<durée>` pour marcher) : aucun dessin
refusé, 0,2 à 0,4 % de pixels différents à l'écran, surtout au bord des feuillages découpés. **Sur console** : la rue passe de
1,2 à 24-27 images par seconde, rien n'est laissé au processeur, aucun plantage ; image correcte sur la vidéo du joueur.

Coût attendu dans la rue, d'après le relevé sur PC et le facteur 6 : 27 à 30 ms de calcul du jeu, environ 10 ms de textures
relues (1,1 Mo par image), et la copie de 23 000 sommets. Soit 20 à 25 images par seconde.

### Textures relues pour rien

Relevé sur console dans la rue : 300 ms par seconde à revérifier des textures qui n'avaient pas changé. Cause : pour savoir si
une écriture touchait une texture, sa taille était comptée à 4 octets par point, alors que les formats du jeu en prennent 0,5 à
3. Elle débordait sur ses voisines. La taille exacte est maintenant gardée avec chaque texture. La relecture de sécurité (au cas
où une écriture passerait inaperçue) se fait par morceaux de 64 Ko, un par liste au plus, au lieu d'une texture entière.

Sur PC, dans la rue : de 1 137 à environ 54 Ko relus par image. En mode comparaison, où tout est relu à chaque liste, aucun
changement n'a échappé au suivi. **Sur console** : les vérifications passent de 300 à environ 15 ms par seconde, et la rue tourne
le plus souvent entre 28 et 47 images par seconde.

### Décor manquant (zones grises où l'on tombe)

Signalé par le joueur en vidéo ; c'est le ticket 24 du projet d'origine, sans correction à ce jour. Ni le portage ni le rendu par
la puce n'y sont pour quelque chose : le rendu logiciel montre le même vide.

La ville est découpée en tuiles (`data/map/t101g00/t101gLC.xc`), quatre en mémoire à la fois. Le jeu rend la mémoire d'une
ancienne tuile sur son fil principal, à l'image suivante. Or la simulation gardait le verrou du noyau pendant une lecture du
RomFS : aucun autre fil ne tournait, et la nouvelle tuile était préparée avant que l'ancienne soit rendue. La plus lourde
(`t101g56`, le quartier de la maison) ne trouvait plus de place ; le jeu ignore cette erreur et marque la tuile « installée ».

Correction dans `runtime/src/hle/fs.cpp` (fichier du projet d'origine) : une lecture du RomFS laisse tourner les autres fils et
dure au moins aussi longtemps que sur la console (582 778 ns + 94 ns par octet, valeurs mesurées par les auteurs de Citra).

Vérifié sur PC depuis la sauvegarde du joueur : 4 vides sur 4 passages avant, 0 sur 4 après, puis 12 entrées dans la tuile en
allers-retours sans aucun vide, entre 20 et 35 images par seconde. **Confirmé sur console** : le joueur est revenu à pied dans
la rue de la maison, décor complet (journal du 28 décembre, 23 h 19).

Outils ajoutés à `headless.exe` : `roam=<s>` marche seul (`goal=<x>,<z>` : étapes, `seed=<n>`), `slowfog=<n>`, et la part de
l'écran sans détail (`plain`). La position de la caméra est aussi dans le journal de la console.


### Vitesse dans la rue

**Les « frames/s » des journaux d'avant le 29 décembre comptent les deux écrans : la vraie vitesse est la moitié.** Le jeu est limité à
30 images par seconde. Dans la rue, « 30 » voulait dire 15. Le journal dit maintenant `real frames/s (30 at most)`.

À 15 images par seconde, une image demandait environ 48 ms de calcul, les fils du jeu passant l'un après l'autre : 8 ms à recopier
des sommets, 6 pour le reste du dessin, 34 dans le code du jeu. Il faut moins de 33 ms pour 30 images. Ce qui a été fait :

- **Sommets gardés** (`kept_meshes`, `backend::mesh`) : ceux qui ne changent pas restent dans la mémoire de la puce, sous la même
  surveillance que les textures. Sur PC, 96 à 100 % des dessins de la rue s'en servent, aucun changement manqué.
- **Accès mémoire** : chaque accès du jeu cherchait son bloc de mémoire dans une table. Il se cherche maintenant une fois par registre
  de base (`RECOMP_HOST_BY`, `RECOMP_PAGE_FIXED`) : 10 % d'instructions en moins en moyenne, 30 % dans la fonction la plus chaude, et
  un code 12 % plus petit. La pile et la mémoire partagée, voisines, ne font plus qu'un bloc, et tous les blocs sont réservés avant le
  jeu. **Il faut régénérer le C** (`recomp emit`) et le recompiler.
- **Drapeaux du processeur** (n, z, c, v) : le C traduit les écrivait en mémoire à chaque sortie de fonction, au cas où l'appelant
  les lirait. L'analyse porte maintenant sur tout le programme (`Crossings` dans `emit.rs`) : 1 187 fonctions sur 32 553 en
  rendent peut-être, presque toutes écrites à la main en assembleur ; ailleurs ce sont des variables locales. Les comparaisons
  signées et flottantes ont aussi une forme plus courte. Code du jeu : 21,4 Mo avant, 17,1 après ; 957 fonctions les plus appelées :
  0,90 Mo avant, 0,67 après (1,03 le 28 décembre). `vita/tests/demo/work.h` compare 20 000 séries de conditions (limites, NaN,
  64 bits) au calcul natif.
- **Appels par adresse** : 5 000 par image dans la rue, 16 millions au démarrage, chacun avec une recherche parmi 32 553 fonctions.
  Les 8 192 dernières trouvées sont retenues (99,6 % des cas).
- **Mixage du son** : il se fait verrou du noyau tenu, 27 % d'un cœur, et le jeu l'attend à chaque appel système. Il ne redécode plus
  toute la musique restante à chaque tranche, et saute les sorties muettes (`vita/tests/dsp_test.cpp` : 12 000 tranches identiques).
- **Fonctions rangées** : environ 3 600 des 32 553 fonctions servent en jeu ; `vita/tools/function_order.py` les met côte à côte
  (`-DFUNCTION_ORDER=...`).
- **Cœurs** : les fils du jeu restent sur le premier, le son, l'écran et la compilation ont les deux autres.

**Essayé et abandonné** : mixer hors du verrou, comme la vraie puce du son. Le jeu lit l'état des voix pendant qu'il est écrit, ajoute
deux fois le même tampon à sa liste, et tourne sans fin (blocage en moins d'une minute, à chaque essai).

Sur PC, la rue est passée à 29,5 vraies images par seconde. **Sur console : pas encore mesuré.**

#### Rue moins fluide après la refonte des menus (29 décembre au soir)

**Symptôme** (journal de la console, 21 h) : 26 à 29 images par seconde dans la rue, contre 28 à 30 avant.

**Cause : la puce graphique déborde, et ce n'est pas la refonte qui l'a chargée.** Le processeur a la même charge qu'avant. La puce, elle, est occupée 997 à 999 ms par seconde, et on l'attend 59 à 235 ms au lieu de 12.
- Sur PC, avec la sauvegarde de la console, l'ancienne version (`654765a`) et celle des menus (`6bcf64f`) envoient **la même liste de dessins** au même endroit, et le même travail à 2 % près sur 23 endroits comparés. Rien des menus ne
  tourne dans la rue ; leurs images gardées (8, soit 2,7 Mo sur 64) ne grandissent pas et ne sont pas refaites.
- La puce était déjà à 93-97 % dans la rue. La partie de 21 h se passe dans un coin que les journaux d'avant n'avaient presque pas mesuré, près de l'eau (caméra vers 640, 1000), et il est plus chargé que la place du journal de 18 h 48 (461, 669) :
  28 à 33 ms par image pour l'écran du haut, au lieu de 21 à 26, quand il faut tout faire en 33.
- Ce qui coûte : **le jeu laisse le mélange et le test de transparence allumés pour tout son décor**, murs et routes compris. La puce de la Vita sait ne pas calculer ce qui est caché, mais seulement derrière un dessin déclaré opaque. Elle calculait
  donc 4 à 6 fois l'image, avec un programme de 48 instructions.

**Correction** (`renderer.cpp`, `may_be_plainer` et la suite) :
1. **Ce qui est opaque est dessiné comme tel.** Pour chaque dessin du décor, `least_alpha` calcule la plus petite transparence que ses étages de couleur peuvent donner, à partir de la texture (`covers` : aucun texel transparent), des réglages du jeu et
   des sommets. `how_far` donne ces derniers sans parcourir les sommets : la partie utile du programme de sommets (`Reach`) est évaluée sur les valeurs extrêmes du modèle, mesurées une fois. Si le résultat est toujours 255, ni mélange ni test.
2. **Le bord de texture est retiré du programme quand le modèle ne l'atteint pas** (à un quart de texel près) : 35 instructions au lieu de 48.
3. **Feuillages et clôtures en deux passages** : d'abord où ils sont, avec un programme de 12 instructions, puis la couleur de ce qui est devant. Un seul de ces dessins fait jusqu'à 3,6 fois l'image, couches cachées comprises. La deuxième fois, la profondeur doit être
   exactement la même : la console le vérifie au démarrage (`gpu: drawn twice, 1024 of 1024 depths are the same`) et garde un seul passage sinon.
4. Les programmes nouveaux sont compilés en arrière-plan ; en attendant, le dessin garde le sien.
5. **Rien des menus dans la rue** : ce qui est dans le brouillard d'un décor 3D ne passe plus par le suivi des menus (`takes_apart`), et leurs images gardées ne sont consultées que dans un menu.

**Résultat sur PC** : 20,5 au lieu de 36,1 en moyenne sur 11 endroits de la rue (millions d'instructions par image, en ne comptant que ce qui est visible de l'opaque), soit 43 % de moins ; 23,5 au lieu de 50 à l'endroit le plus chargé. **Même image** : aucun pixel faux sur 331 millions dans les
dessins passés en opaque (rue et loupe). En dessinant une image sur deux de l'ancienne façon, le même écart avec le rendu logiciel : 0,414 contre 0,407 % dans la rue ; en combat, moins de 0,1 point entre deux images voisines sur 239 paires. Une image isolée à 5 ou 6 % d'écart, au début
des combats, apparaît avec les deux façons : elle existait déjà. Le journal dit combien de dessins sont concernés : `... let nothing through, ... drawn in two steps`. **Confirmé sur console** (23 h 35) : écran du haut à 14-23 ms par image au lieu de 28-33, et 29,5 images par seconde en moyenne dans la rue.

Outils : `FRAME_COST=<fichier> headless.exe ...` écrit deux fois par seconde chaque dessin d'une image, ses pixels et son programme, avec la place de la caméra ; `ONE_STEP=1` dessine les feuillages en une fois, pour comparer.

### Optimisation et résolution (nuit du 29 au 30 décembre)

**Point de départ, mesuré sur console** (journal du 29 décembre, 23 h 35, version `2c2f17f`), par image, en moyenne :

| | Exploration | Loupe | Combat |
|---|---|---|---|
| Images par seconde | 29,5 (28,4 à 30) | 29,7 (29,4 à 30) | 28,6 (26 à 29,8) |
| Puce graphique, en tout (33,3 ms disponibles) | 24,7 ms | 31,5 ms | 25,8 ms |
| dont écran du haut / bas / petites images / copies / assemblage 960 x 544 | 18,2 / 1,2 / 0 / 0,8 / 4,4 | 23,6 / 1,0 / 2,9 / 0,9 / 3,0 | 15,6 / 5,4 / 0 / 0,8 / 4,0 |
| Processeur : préparer les dessins, sur le fil de la puce | 8,4 ms | 7,8 ms | 13,2 ms |
| Fil principal du jeu | 35 % d'un cœur | 29 % | 49 % |
| Dessins par image | 52 | 34 | 91 |
| Résolution de la scène | 480 x 400 (deux points par ligne), réduite à 400 x 240, agrandie à 960 x 544 | la même | la même |
| Mémoire vidéo (comptée sur PC), sur 64 Mo | 31 Mo : images 7, textures 23, profondeur 1 | 37 Mo : images 10, textures 26 | - |
| RAM libre | 41 Mo | 41 Mo | 40 Mo |

Le retour a confirmé la correction d'hier soir : écran du haut à 14-23 ms dans la rue au lieu de 28-33, 13-19 ms en combat au lieu de 24-29. **C'est la puce qui limite, pas le processeur**, et surtout dans la loupe.

#### Étape 1 : la puce

- **L'éclairage du décor ne fait rien.** Dans tous les dessins relevés, la lumière diffuse est nulle et l'ambiante est à 100 % : le jeu a peint les ombres dans les couleurs des sommets. La puce calculait quand même une normale, sa longueur et
  un produit par pixel, pour multiplier par 1. `lights_are_white` le voit dans les registres (`WHITE`), et le programme n'a plus rien à calculer. Les personnages, eux, gardent leurs reflets.
- **Textures lues sans calcul.** Le programme retournait la coordonnée (`1 - v`) : la puce de la Vita ne peut alors pas préparer la lecture à l'avance. Les programmes de sommets la retournent maintenant eux-mêmes.
- **Couleurs en 16 bits** (`half`) au lieu de 32. Si le compilateur de la console n'en veut pas, ou si le contrôle au lancement échoue, les programmes sont réécrits en 32 bits (`dialect`, noté dans `gpu_check.txt`).
- **Brouillard** : la table est lue une fois, avec le filtre de la puce, au lieu d'être interpolée à la main. **Test de transparence** : une comparaison au lieu de cinq opérations ; supprimé pour ce qui est translucide et ne garde que l'invisible (`alpha > 0`), qui ne change déjà rien.
- **Hors champ** (`out_of_sight`) : un modèle dont la boîte est tout entière d'un côté de l'image n'est pas envoyé. 1 500 écartés sur deux parcours, aucun n'avait un pixel visible. Pas de limite de distance ajoutée : le jeu en a déjà une, et une plus courte ferait des trous dans le décor.
- **Réglages répétés** : programme, sommets et textures ne sont renvoyés à la puce que s'ils changent. Trier les dessins n'est pas possible sans risque (l'ordre compte pour ce qui est translucide) ; les signes de l'écran sont déjà regroupés, 3 à 8 dessins en tout.
- Ni MSAA, ni effet ajouté par le portage : rien à retirer. Les textures ETC1 sont lues telles quelles par la puce, sans être décompressées.

Sur PC, à l'endroit le plus chargé de la rue : 13 millions d'instructions par image, contre 23,5 hier soir et 50 avant ; dans la loupe, 13,3 contre 22,7. Ce compte ne voit ni le gain des 16 bits ni celui des lectures directes. **Même image** : 0,32 % d'écart avec le rendu logiciel dans la rue
(0,41 avant), aucun par plaques, et 100 dessins sur 100 au contrôle.

#### Étape 2 : le processeur et la mémoire

Il n'est pas ce qui limite (voir le tableau : 13 ms au plus pour préparer les dessins, 49 % d'un cœur pour le jeu), donc rien n'y a été bousculé.

- **Demandes de mémoire** comptées sur PC dans la rue. Le rendu en faisait 12 par image (la liste des remplissages, refaite à chaque fois), la liste des textures de l'écran du bas une ou deux par lecture : plus aucune. Il en reste une
  quarantaine dans le noyau émulé, une par attente avec délai d'un fil du jeu, de 40 octets.
- **Programmes et modèles** cherchés par empreinte (`HashOfProgram`, `HashOfMesh`) au lieu d'un arbre de clés de 80 à 112 octets, deux à quatre fois par dessin.
- **Rien de lent dans la boucle de dessin.** Le journal est écrit par un fil à part (`stdio_vita.cpp`), cinq lignes toutes les cinq secondes. Les lectures sur la carte sont celles du jeu lui-même, sur ses propres fils (175 Ko/s dans la rue). Une texture
  n'est convertie que la première fois, ou quand le jeu la change.
- **Options du compilateur** : le VitaSDK est déjà réglé pour le Cortex-A9 (`-mcpu=cortex-a9 -mfpu=neon`, flottants matériels) et CMake en `Release` donne `-O3`. Ajouté : `-fno-math-errno -fno-trapping-math` pour le portage. **`-ffast-math` écarté** : le code du
  jeu doit arrondir comme la 3DS (il garde `-O2 -ffp-contract=off -fwrapv`), et le tri des dessins opaques compte sur les valeurs non numériques.

#### Étape 3 : la résolution

La scène était dessinée en 480 x 400, réduite à 400 x 240 par une copie, puis agrandie. Elle est maintenant dessinée à la taille voulue et montrée telle quelle : l'image terminée passe à l'écran, et celle qui y était depuis le plus longtemps prend sa place (`display_transfer`, `Surface::moved`). La copie disparaît.

| Palier | Écran du haut | Points, par rapport à avant | Écran du bas |
|---|---|---|---|
| 0 | 480 x 400 réduit à 400 x 240, comme avant | 1 | 320 x 240 |
| 1 | 640 x 368 | 1,2 | 320 x 240 |
| 2 | 720 x 408 | 1,5 | 320 x 240 |
| 3 | 848 x 480 | 2,1 | 320 x 240 |
| 4 | 848 x 480 | 2,1 | 640 x 480 |
| 5 | **960 x 544, natif** | 2,7 | 640 x 480 |

**Le palier est choisi par la console, pas ici** (`detail.cpp`, `Governor`). Un palier fixe aurait été un pari : du simple au double d'une rue à l'autre, et la puce ne se mesure que sur console. Deux fois par seconde, la part du temps où elle travaille dit quoi faire :
- **Monter** d'un palier si le suivant tiendrait dans 84 % du temps, trois mesures de suite, et s'il reste de la mémoire vidéo.
- **Descendre** dès qu'elle ne se repose plus (plus de 95 %) et que le jeu passe sous 28,7 images par seconde. Ce palier est alors interdit 15 secondes, puis 30, 60... jusqu'à 4 minutes : pas de va-et-vient.
- **Chaque sorte de scène a le sien** : rue, loupe, combat, menu. Au premier passage, la rue et le combat commencent à 720 x 408, la loupe à 640 x 368, les menus à 720 x 408 avec l'écran du bas en 640 x 480, car c'est là qu'est leur texte. Une question ou un passage au noir ne changent rien.
- Pour imposer une taille : `detail=0` à `detail=4` dans `ux0:data/ykw2/config.txt` (400 x 240, 640 x 368, 720 x 408, 848 x 480, 960 x 544).

**Les touches, les signes et les bandeaux du portage** sont dessinés à 960 x 544 quel que soit le palier. Ceux qui viennent du jeu (carte, ordres, texte) ont la taille de l'écran du bas : nets en 640 x 480 dans les menus, et ailleurs quand la puce le permet.
La mémoire réservée aux images passe de 64 à 88 Mo, sur les 128 de la puce. Une taille qui n'y tient pas est abandonnée pour celle du jeu.

**Vérifié sur PC** : 254 changements de taille au hasard dans la rue et les menus, 256 sur le trajet de la loupe et dans un combat, sans plantage ni image vide. À chaque taille, l'image finale est bien orientée et cadrée (écart moyen de 1 à 8 sur 255 avec l'ancienne, 30 à 88 si on la retourne), et plus fine :
20 à 40 % de contraste en plus d'un point au suivant. Le choix du palier a son propre test, contre une puce simulée (`detail_test.cpp`).

**Après, sur console** (journal du 30 décembre, 0 h 37, version `b4a3044`). La console monte d'elle-même **au plus haut palier, 960 x 544 avec l'écran du bas en 640 x 480**, une
dizaine de secondes après l'arrivée dans la rue, et y reste :

| | Rue | Boutique | Menu d'achat |
|---|---|---|---|
| Images par seconde | 28,2 à 29,8 ; **22 à 25 pendant les 35 s où des programmes se compilaient** | 29,2 à 30 | 29,4 à 30 |
| Puce occupée | 67 à 74 % (22 à 25 ms par image) | 43 à 67 % | 35 % |
| Fil principal du jeu | 35 à 44 % d'un cœur | 30 à 41 % | 16 % |
| Fil de la puce | 28 à 32 % | 25 à 34 % | 26 % |

C'est 4,3 fois les points affichés la veille (400 x 240) pour le même temps de puce. La baisse à 22-25 venait des programmes compilés en pleine partie, corrigé depuis (voir
« Programmes compilés en arrière-plan »). **Loupe et combat : pas encore mesurés à cette résolution.** Le journal donne la taille toutes les 30 s (`picture: drawn at ...`) et la raison de chaque
changement (`picture: rung ...`).

#### Étape 4 : l'écran d'accueil

`vita/sce_sys` : icône (128 x 128), image de lancement (960 x 544), fond (840 x 500) et bouton (280 x 158) de la page LiveArea, en PNG de 256 couleurs, et `template.xml` (style `a1`). **Rien n'y vient du jeu** : ce sont des formes dessinées par `vita/tools/livearea.ps1`,
puis mises en 256 couleurs par `indexed_png.py`. Le bas droite du fond est laissé calme, là où la console pose le bouton.

- `TITLE_ID` : **`CLKW00002`**, gardé tel quel. Il est valide (quatre majuscules, cinq chiffres, vérifié par CMake), n'est à aucune autre application de la console, et en changer ferait une deuxième bulle à côté de la première. `CLKW00003` est l'auto-test de la puce.
- `TITLE` : « Yo-kai Watch 2 ». `APP_VER` : 01.00. `ATTRIBUTE2=12` : budget de mémoire étendu, comme avant, dont le jeu a besoin.
- `CMakeLists.txt` embarque ces fichiers pour les jeux `yw2_*`. Le VPK a été relu : archive intacte, formats et sommes de contrôle des images, `param.sfo`, et chaque image citée par le modèle est présente.
- **Les images du joueur** : `livearea_from.ps1` tire les quatre visuels d'une seule image (celle fournie le 31 décembre), `indexed_png.py` les met en 256 couleurs, et `-DCLOCKWORK_ART=<dossier>`
  les met dans le VPK à la place de ceux du dépôt. Cette image est celle de LEVEL-5 : elle reste sur le PC du joueur, dans `clockwork-build/visuels`.
  Depuis le 1er janvier, une autre image du joueur : un script fait pour elle (`clockwork-build/visuels-source/accueil.py`, hors du dépôt) garde l'image telle quelle, et **le logo lance le jeu**. La console dessine un cadre
  autour de tout bouton (`gate`) : le style `ad0` n'en a pas. Le logo y est une image à nous (`frame1`, cible `psla:eboot`), posée à partir du centre de sa zone (840 x 414, soit 43 pixels sous le centre de la page : mesuré sur une photo de la console), y vers le haut ; deux applications de cette console font de même.
  Le fond et ce morceau ont les mêmes pixels là où ils se touchent : aucun raccord visible. Confirmé sur console par le joueur (2 janvier), lancement au doigt compris. Son `template.xml` est dans le même dossier : `CLOCKWORK_ART` le prend aussi.
- **La place du bouton ne se règle pas** dans `template.xml` : c'est le style qui la donne : au centre avec `a1` (VPK public), à droite avec `psmobile` (VitaShell), aucun avec `ad0` (celui du joueur). Le fond doit y laisser de la place. Elle écrit elle-même « Démarrer » ou « Reprendre » en bas du bouton :
  rien d'important n'y va, et le mot n'est pas dans l'image. Seul `startup.png` peut être transparent (d'après `Hammerill/livearea-specs`).
- **Page par défaut au lieu de la nôtre** (photo du 1er janvier, 23 h 33, après le passage de `a1` à `psmobile`) : la console montre alors l'icône seule sur un fond à elle. Images et modèle ont la forme de ceux d'applications connues
  (VitaShell, Adrenaline, VitaDB Downloader), et les fichiers installés sont intacts. Mais `ur0:appmeta/CLKW00002` n'a que l'icône, et `tbl_livearea` de `app.db` n'a pas de ligne pour le jeu, seul des applications de cette console dans ce cas.
  Il avait été installé d'abord sans page (28 décembre) : les mises à jour n'ont renouvelé que l'icône. **Supprimer la bulle et réinstaller a suffi** (confirmé par le joueur). Les sauvegardes et le dump n'y sont pas,
  ils sont dans `ux0:data`.
  D'après cette photo, « Démarrer » couvre les lignes 125 à 158 du bouton.
- L'image de lancement reste à l'écran jusqu'à la première image du jeu. Une barre jaune en bas de l'écran titre et des menus montre l'avancement des programmes de la puce que la console compile après une mise à jour.

### Batterie

Jusqu'ici la console tournait toujours au maximum (444 MHz, puce à 222, bus à 222), même dans un menu où le processeur le plus chargé
travaille 26 % du temps et la puce 35 %. `power.h` choisit maintenant les fréquences une fois par seconde, d'après la charge mesurée :

| Ce qui est montré | Processeur | Puce | Bus | Marge gardée |
|---|---|---|---|---|
| Menu, écran-titre, film | 222 MHz au plus bas | 111 | 166 | 40 % du processeur, 25 % de la puce |
| Dialogue, question | 266 | 166 | 166 | 44 %, 35 % |
| Exploration, loupe, combat | 444 ; 333 si le lieu est léger | 222 ; 166 si léger | 222 | 55 %, 40 % |
| Chargement, changement de scène, bouton d'un menu | 444 tout de suite | 222 | 222 | |

- **Le jeu passe avant la batterie.** Une image en retard, 0,12 s sans image ou un changement de scène remettent tout au maximum en 3 ms. Après un
  retard, il y reste 4 s, puis 8, 16, jusqu'à 60 si cela se répète. En jeu, on ne descend que d'un cran à la fois.
- La taille des images (`detail.h`) se règle toujours comme si la puce était à 222 MHz : baisser la fréquence n'enlève rien à la netteté.
- `clocks=full` dans `ux0:data/ykw2/config.txt` garde tout au maximum, comme avant.

**Attentes actives.** Aucune boucle ne tournait à vide : c'est l'affichage (vsync) et le jeu (30 images par seconde) qui donnent le rythme, par de vraies attentes.
En revanche, la bibliothèque pthread de VitaSDK réveille chaque fil qui attend après 0,5 ms, 1, 2... puis toutes les 100 ms, pour voir s'il a été annulé, ce que
personne ne fait ici. Une douzaine de fils étaient concernés. `pte_osSemaphoreCancellablePend` est remplacé à l'édition de liens par une attente simple. Le suivi de la puce
regarde toutes les 3 ms au lieu de 2.

**Carte mémoire.** Le journal écrivait deux à trois fois par seconde. Après la première minute, ses lignes sont regroupées et écrites toutes les 8 s ; le rapport vient toutes les
30 s au lieu de 5 (`log=full` : toutes les 10 s). Les 12 Mo du dump gardés en mémoire évitent de relire les mêmes menus et les mêmes lieux.

Le journal donne maintenant la fréquence moyenne, la charge de la batterie, sa capacité restante en mAh et sa température (`power:`). La règle est testée avec les
charges relevées sur la console (`power_test.cpp`) ; **l'économie réelle reste à mesurer**, par la baisse des mAh sur dix minutes, avec et sans `clocks=full`.

### La puce dessine à côté du jeu

Sur la 3DS, la puce graphique est un autre processeur : le jeu lui confie une liste et continue. Ici, le fil qui la confiait
l'exécutait lui-même et attendait la fin. Un fil à part s'en charge maintenant sur Vita (`CLOCKWORK_GPU_ASIDE`, `gsp.cpp`), sur un
autre cœur. Désactivé d'origine sur PC.

- Les commandes sortent de la file du jeu pendant son appel système, jamais pendant qu'il la modifie.
- **Jamais plus d'une image de retard** : l'appel qui commence une image ne revient qu'une fois les précédentes dessinées. Le jeu écrit ses
  listes et ses sommets dans deux tampons, à tour de rôle, et juge du retard de la puce à ce qui reste dans la file ; ici elle est toujours
  vide. Quand la puce prenait du retard (en ouvrant ou en fermant la loupe), il réécrivait donc des listes pas encore lues : environ 0,7 s
  d'image grise avec des morceaux de l'écran du bas, vus sur la console le 29 décembre. Le défaut date du fil à part.
  Reproduit sur PC avec `CLOCKWORK_GPU_ASIDE=1` et `GPU_SLOW=45` (`headless.cpp`), qui ralentit le fil de dessin : 41 images grises,
  14 relectures de surfaces en 5 s et jusqu'à 25 commandes en attente avant ; aucune image grise, aucune relecture, aucune des près de 6 000 listes
  réécrite après. **Sans ces deux réglages, le PC ne montre pas ce genre de défaut.**
- Le jeu lit et modifie la file des interruptions par lectures et écritures exclusives, que seuls ses propres fils respectent. Une
  interruption qui arrive pendant qu'il calcule attend donc son prochain appel système (`kernel::when_guest_stops`). **Sur PC aussi.**

**En cas de blocage ou d'image abîmée sur console** : garder R enfoncé au lancement, ou écrire `gpu_thread=off` dans
`ux0:data/ykw2/config.txt`. Le journal dit quel mode sert (`gpu: its commands ...`).

### Affichage sur un seul écran

L'image du haut remplit **toute la Vita** (960 x 544, soit 6 % plus large que sur 3DS). Les signes utiles de l'écran du bas sont repris un
par un et ancrés **sur les côtés et les bords**, avec leur propre transparence. Le centre n'est jamais couvert. La disposition s'inspire du
mode à un seul écran de *Yo-kai Watch 3* sur PC (ordres empilés à gauche, mini-jeux découpés à gauche, petite carte en bas à gauche), avec les éléments
de *Yo-kai Watch 2*. Les menus en plein écran mettent les deux écrans **côte à côte** (voir « Menus côte à côte »). L'écran du bas entier ne sert plus que sur demande, avec **SELECT**.

| Le jeu montre | Affiché d'office |
|---|---|
| Exploration | Haut, avec la carte compacte en bas à gauche et quatre raccourcis sous le radar |
| Mission de Blasters | Le même ; la carte monte au-dessus de la barre de vie du joueur, et les trois boutons portent les touches de la Vita |
| Combat | Haut : ordres, bouton M0, pause et vitesse dans un seul panneau à gauche ; Yo-kai et réserve en bas ; rien à droite |
| Avant le combat, avec un message | Le même ; les six Yo-kai passent au-dessus du message |
| Choix d'un Yo-kai, mini-jeu (Âmultime, Âmultime M, Purifier) | Haut, avec le **cadran de la montre découpé** à gauche, sa consigne et Retour. Le combat reste visible |
| Target, et Poke en mode Modèle Zéro | Haut, où se trouve le viseur, avec les boutons du bas : Retour, et épingle pour Target |
| Quelqu'un parle | Haut, seul : les signes s'effacent, bandeau d'objectif compris |
| Entrée ou sortie de la loupe | Haut, seul : les signes s'effacent dès que le jeu assombrit sa carte, et reviennent en 0,15 s |
| Loupe | Haut, avec Retour en bas à gauche |
| Carte entière de la région | Haut, avec la petite carte et le bouton Retour |
| Résultat du combat | Les deux réunis : les six cartes à gauche, expérience, argent et objets à droite |
| Scène, film, dialogue | Haut |
| Écran titre, choix du journal, Yo-kai Pad et toutes ses pages, carte des trains | Les deux, **côte à côte** |
| Question pendant l'exploration, un dialogue ou un combat (Télémir, boutique, oui / non) | Haut, avec la **fenêtre de la question seule**, centrée au-dessus du texte |
| Message à fermer (loupe) | Haut, où il est écrit. Rond, Croix ou un doigt n'importe où le ferme |
| Objets en combat, et tout écran inconnu | Haut, avec l'écran du bas dans un **panneau** à gauche (`PANEL`), à la même échelle que le cadran |
| Pause (START), dans la rue et en combat | Haut, avec ses réponses au milieu de l'écran |

**Ce qui vient de l'écran du haut** : le radar, le jour ou la nuit, le bandeau « Objectif » (il apparaît quand on s'arrête), les noms, la vie
et l'âme des trois Yo-kai de devant, le titre et le total des résultats. *Yo-kai Watch 2* les y dessine déjà. Trois retouches : en combat,
les trois barres sont remontées de 22 pixels 3DS (38 avant), le bandeau d'objectif est 20 % plus fin, et le `>>` rouge du jeu est remplacé par celui du HUD.

#### Questions par-dessus la scène

Après « Utiliser Télémir ? » ou « Acheter / Vendre / Retour », l'écran du bas entier revenait. Cause : la scène `QUESTION` (reconnue aux textures
de la fenêtre) avait l'écran du **bas** pour écran d'office dans `layout.cpp` (`ACTS_ON`), et les signes s'effaçaient dès que quelqu'un
parlait, donc aussi pendant sa question. Il n'y avait pas d'autre chemin : `Director::home()` décide seul.

- `hud::Tracker::asks` reconnaît la fenêtre à ce que le jeu dessine : un voile sur tout l'écran du bas, puis un bandeau d'un bord à l'autre, puis
  les réponses (72 sommets, 164 x 41). Une fenêtre sans bandeau est reconnue aussi. Le portrait de celui qui parle (120 x 78) n'en est pas une.
- Le nouvel arrangement `ASKING` découpe cette fenêtre dans l'image du bas, l'agrandit 1,95 fois et la centre au-dessus de la boîte de dialogue,
  avec le cadre des autres panneaux et les signes Rond et Croix. Rien d'autre de l'écran du bas n'est montré.
- Tous les boutons, la croix et le stick vont au jeu. Un doigt sur une réponse touche cette réponse ; sur un message sans réponse, il vaut Rond.
- La fenêtre s'ouvre dès sa première image, sans attendre que la scène soit reconnue.
- La carte, plus grande que l'écran quand elle est agrandie, et son cadre ressemblent à un voile et à un bandeau : ils sont écartés par leurs dimensions exactes (trouvé en
  sortant de la loupe, où une fausse fenêtre apparaissait).

**L'écran de sauvegarde** (le journal en haut, « Oui / Non » en bas) revenait lui aussi à l'écran du bas : il n'a ni nom en haut ni boutons en bas, à quoi les menus sont reconnus. La page du
journal suffit maintenant. Il passe côte à côte, et « Oui » sauvegarde (rejoué sur une copie). Trouvé en parlant à l'autre personne de la boutique ; ses autres menus et ceux de la vendeuse sont tous reconnus.
Une question par-dessus deux images plates (scène `DUAL`) s'affiche aussi par-dessus celle du haut.

Contrôlé sur PC avec la vraie boutique (sauvegarde du joueur) : ouverture, croix, Rond, Croix, et un doigt sur la deuxième et la troisième
réponse. Fenêtres inventées à deux, trois et cinq réponses, sans réponse et sans bandeau dans `hud_test`. **Télémir, l'arrêt d'une
quête et le train n'ont pas été rejoués** ; le jeu emploie la même fenêtre dans la vidéo de Télémir.

#### Combat sans l'écran du bas (nuit du 30 au 31 décembre)

Le journal de la console du 30 décembre au soir montrait 17 passages `battle scene, bottom screen`. Rejoué sur PC à partir de la même sauvegarde,
avec un pilote qui se bat tout seul (`BATTLER=<ordres>` : `0` Âmultime, `2` purifier, `3` objets, `P` pause) et un relevé de chaque écran nouveau
(`PARTS=<s>`) :

| Ce que le jeu fait | Ce que le port en faisait | Maintenant |
|---|---|---|
| Après le choix d'un Yo-kai, le mini-jeu arrive **par-dessus** la roue ; il repart de même | « un menu inconnu couvre la roue » : écran du bas entier au bout de 0,3 s | Le cadran, sans interruption |
| Mini-jeu réussi : l'anneau s'élargit et disparaît, le résultat reste jusqu'à **3 secondes** sur la roue | L'anneau était le seul signe du mini-jeu : écran du bas entier | Reconnu au fond du mini-jeu (186 sommets, tout l'écran), présent du début à la fin |
| Fin de combat, gagné ou perdu : la roue reste sans ses quatre ordres | Écran du bas entier au bout de 2,5 s | Le combat seul |
| Liste d'objets | Écran du bas entier | Panneau sur le combat, 1,4 fois sa taille, tout y est tactile |
| START : ombre et bandeau en **un seul** dessin de 24 sommets, première réponse haute de 54 au lieu de 41 | Pas reconnu : écran du bas en combat, **rien du tout** dans la rue | Fenêtre au milieu, trois réponses en combat, deux dans la rue |

Rejoué dans la rue, au doigt : la première réponse reprend la partie ; la seconde ouvre **une autre fenêtre** (« est-ce sûr ? »), encore dessinée autrement (ombre et cadre en 60 sommets, papier en
864), qui restait invisible elle aussi. Toute ombre de cette texture, quel que soit son nombre de sommets, annonce donc une fenêtre maintenant, et ce qui la suit est relevé en entier. Cette fenêtre-là
(`Ask::dialog`) a deux boutons à elle, « Non » allumé d'office : Croix gauche / droite, Rond, Croix, et un doigt y touche exactement ce qu'il montre.
Rejoué au doigt jusqu'à l'écran titre.

`Director::home()` ne rend donc plus jamais l'écran du bas en combat, sauf avec SELECT ou `battle=bottom`. `Sight::busy` dit s'il y a quelque chose à montrer dans le panneau.

Trouvé en laissant des pilotes se battre pendant une heure :
- **Le combat qui ne démarre pas** : en touchant un ennemi, on tient encore le stick quand le combat s'ouvre. Il déplaçait le curseur des ordres, et Rond ne lançait plus « En avant ! ». Un stick
  penché depuis avant ne compte plus, et « En avant ! » est choisi d'office quand il apparaît.
- **Questions après un combat** (surnom d'un nouvel ami, « Oui / Non ») : restées invisibles. Rien d'autre n'est alors dessiné en bas, et cette fenêtre-là n'a **pas d'ombre** : sa bande (18 sommets, 320 x 148) vient
  en premier, sans rien pour l'annoncer. Elle suffit maintenant (rejoué dans le vrai jeu : la question s'affiche, et le doigt y répond). Une fois répondu, le jeu ne dessine plus rien en bas pendant plusieurs secondes : la fenêtre se retire après
  cinq images du haut sans aucune du bas. La texture de ces dessins est demandée aussi sans carte ni roue, et le brouillard que le jeu laisse parfois allumé n'écarte plus rien sur l'écran du bas.
- Le noir de fin de combat, un triangle, passait pour un menu : le panneau d'objets apparaissait 0,1 s.

**La barre de vie d'un boss** est verticale, le long du bord **gauche** de l'écran du haut (environ 15 à 21 en travers, 27 à 107 vers le bas, un visage au-dessus, d'après des images
du jeu sur 3DS) : la colonne d'ordres la couvrait. Les combats ordinaires n'ont aucun dessin de cette forme (36 relevés). Quand elle est là depuis 0,1 s, **tout ce que le HUD pose sur le côté
passe à droite** jusqu'à la fin du combat : ordres, M0, pause, vitesse, cadran des mini-jeux, panneau d'objets, zones tactiles comprises (`Builder::right`, `Player::right`). `orders=left` ou
`orders=right` dans `layouts.txt` fixe un côté. Pause et vitesse, qui étaient en haut à droite, sont de part et d'autre du bouton M0. **Aucun pilote n'est arrivé à un boss** : la
reconnaissance est vérifiée sur un dessin inventé à ces dimensions. Le journal écrit ce qu'il voit (`layout: along the left edge ...`).

#### Purification : le délai avant l'affichage (31 décembre)

**Cause : une attente du port, pas un chargement.** Suivi image par image, du doigt posé sur un Yo-kai jusqu'au mini-jeu à l'écran, dans le vrai jeu sur PC :

| Moment | Durée | D'où elle vient |
|---|---|---|
| Doigt sur le Yo-kai → première image du mini-jeu sur l'écran du bas | 0,5 s | Le jeu : l'animation d'origine de la roue, que l'on voit |
| Première image → fenêtre du mini-jeu sur la Vita | **1 000 ms avant, 30 à 50 ms maintenant** | `Director::see` : la mise en scène du port |

La purification a plusieurs mini-jeux. Celui à l'anneau est dessiné comme l'Âmultime et s'affichait déjà tout de suite. L'autre (huit nappes de brume de 30 sommets, sans anneau ni roue) ne montre
d'abord que « Retour » : la même chose que le début d'une visée. Le port attendait donc une seconde de voir ce que cela deviendrait, et entre-temps le cadran disparaissait.

- **Quand un ordre vient d'être donné** (Âmultime, Purifier, Objet), ce qui suit est à lui : deux images identiques suffisent, connues ou non (`Director::give`). Cible et M0 gardent leur attente, puisque
  là « Retour » vient vraiment en premier.
- Le cadran reste en place entre le choix du Yo-kai et le mini-jeu, avec ce que le jeu y montre déjà.
- **Écartés, d'après le journal de la console** (boss du 31 décembre au matin, une dizaine de purifications) : aucun programme graphique compilé pendant le combat, aucun remplaçant, moins de 45 ms de lecture du dump.
  Aucune surface n'est créée non plus : le panneau est un morceau de l'écran du bas, déjà dessiné. Il n'y avait donc rien à précharger, sauf huit programmes vus pendant ces combats et absents de `programs.bin` : ils y sont.
- Le journal donne maintenant l'attente à chaque changement (`layout: ... signs: panel, after 33 ms, cover 0`).

La barre du boss a été **reconnue sur console** le même matin (16 par 127, en 9, 7) : les ordres sont passés à droite.

Pour purifier sur PC sans attendre qu'un ennemi envoûte quelqu'un : `SPELLS=8 SPELL=976=0,980=00010000,984=a74f31c0,988=1 BATTLER=2` écrit un envoûtement dans la mémoire du banc d'essai. Les combattants y sont
un tableau d'entrées de 1 256 octets (`0x00649050`), leurs envoûtements deux listes de trois, en 976 et 1032. La sauvegarde n'est jamais touchée.

#### Du choix au menu, sans noir

La vidéo du 30 décembre, 0 h 39, montrait après « Acheter » : la scène, du noir, un éclair blanc, puis le menu. Refait sur PC avec la même
sauvegarde, en mesurant chaque image que la console montrerait (`FILM=<de>-<à>` dans `headless.exe`) :

| Moment | Avant | Maintenant |
|---|---|---|
| Fondu au noir et chargement du jeu | 0,54 s de noir | La scène reste affichée |
| Premières images du menu | 0,2 s de son écran du haut seul | Pas montrées |
| Assemblage côte à côte | 0,15 s mal assemblé : 26 % de noir, 33 % de blanc | Montré une fois complet |
| Sortie du menu | 0,5 s de noir, puis l'écran du bas entier pendant 0,4 s | Le menu reste, puis la rue |

Causes :

- **Le noir est dessiné par le jeu** : un triangle de trois sommets sur chaque écran, de plus en plus opaque, puis seul pendant qu'il
  charge. Pendant les 5 s qui suivent une question ou un menu, il n'est plus dessiné par-dessus un décor, et une image où il n'y a que lui n'est pas montrée. Un texte écrit sur du noir garde son noir
  (`Tracker::holds`, `Picture::hold`). Au-delà de 60 images sans rien, c'est un vrai chargement : le noir revient. Les fondus des portes et des scènes
  ne changent pas.
- **L'éclair blanc venait de nous** : le menu était assemblé avec des images d'un menu précédent, parce qu'il était dit « complet » avant d'avoir commencé.
  `layout::Waiting` vérifie que les images sont bien les siennes.
- **L'écran du bas à la sortie** aussi : la scène restait « menu » jusqu'à ce que la suivante soit reconnue. L'écran du haut est montré dès que le menu n'y est plus.

Un menu ouvert par le joueur (Triangle, Start, ou un doigt sur une icône) passe de la même façon : `Director::opens` l'annonce au suivi des dessins pour 2,5 s. Mesuré
pour le Yo-kai Pad : 0,55 s de noir à l'ouverture et 1 s à la fermeture avant, aucune image noire maintenant. La loupe s'ouvre aussi sans noir.

Le chargement du jeu lui-même (environ 0,5 s) reste : c'est une image fixe, pas du noir.

Sur la console il est plus long, à cause de la carte : ouvrir ce menu lit 1,4 à 2,2 Mo par petits morceaux pris dans tout le dump, en 345 à 572 ms
(4 Mo/s, contre 15 pour une grande lecture). `big_file.cpp` garde donc **les 12 derniers mégaoctets lus** en mémoire, par blocs de 64 Ko, hors du tas
du jeu (38 Mo étaient libres en jeu), et 24 morceaux du dump ouverts au lieu de 12. La première ouverture d'un menu lit encore la carte ; les suivantes
non. Le journal dit ce qui a été retrouvé (`KB still there`). Contrôlé sur PC : 18 000 lectures au hasard, trois fils à la fois, aucune
différence, avec et sans la mémoire. **Le gain sur console n'est pas mesuré.**

#### Touches et zones tactiles

Exploration :

| Signe | Place | Touche de la Vita | Au doigt |
|---|---|---|---|
| Yo-kai Pad | à droite, sous le radar | **Triangle** (X) | sur l'icône |
| Radar / montre | dessous | **Croix haut** | sur l'icône |
| Loupe, recherche | dessous | **Carré** (Y) ou **Croix droite** | sur l'icône |
| Vélo | dessous | **Croix bas** | sur l'icône |
| Zoom de la mini-carte, trois tailles | mini-carte, en bas à gauche | **Croix gauche** | sur la mini-carte |
| Tourner la caméra | aux deux bouts du nom du lieu | L et R (ensemble : recentrer) | sur L ou R |
| Noms des lieux, affichés ou non | rond du haut, sur la mini-carte | - | sur le rond |
| Carte entière de la région | rond du bas, sur la mini-carte | Croix (B) pour refermer | sur le rond ; puis glisser sur l'image |
| Écran du bas entier | - | SELECT | - |

Croix gauche et Croix droite ne font rien dans le jeu lui-même en exploration (vérifié).

Loupe :

| Action | Touche de la Vita | Au doigt |
|---|---|---|
| Déplacer la loupe | Stick | glisser n'importe où sur l'image |
| Attraper un insecte, ferrer un poisson | Rond (A) | toucher l'image |
| Retour | Croix (B) | sur Retour, en bas à gauche |

Combat :

| Signe | Place | Touche de la Vita | Au doigt |
|---|---|---|---|
| Âmultime, Cible, Purifier, Objets | colonne à gauche ; à droite contre un boss | **Croix haut / bas ou stick** pour choisir, **Rond** pour valider | sur la pastille |
| **Montre Modèle Zéro (M0)**, marche et arrêt | sous la colonne | **Carré**, à tout moment ; ou la choisir et Rond | sur le rond |
| Lancer le combat (« En avant ! ») | à la place d'Âmultime, avant le combat | Rond | sur la pastille |
| **Vitesse rapide (`>>`)**, marche et arrêt | de l'autre côté du bouton M0, orange quand elle est active | **Triangle** (X) | sur le signe |
| Pause | à gauche du bouton M0 (à droite quand le panneau est à droite) | START | sur le signe |
| Tourner la roue | de part et d'autre de la réserve, en bas au milieu | L et R | sur L ou R |
| Un Yo-kai, devant ou en réserve | médaillons | - | comme sur la roue |
| Choisir un Yo-kai pour un ordre, mini-jeux | cadran à gauche | comme sur la 3DS ; Croix (B) pour revenir | sur le cadran, à la même place que sur la 3DS |
| Viser un ennemi (Target, Poke) | image entière | Stick, puis Rond ; Croix (B) pour revenir | glisser sur l'image pour déplacer la visée ; toucher pour poser l'épingle ou pour « poker » |
| La roue entière | - | SELECT | - |

**Les ordres** sont, dans le jeu, aux quatre coins de l'écran du bas. La colonne a donc son propre curseur (`Player::pick`) : Croix et stick le déplacent, sans
que le jeu les reçoive, et Rond touche la pastille choisie là où le jeu l'attend (`hud::touched`). Seul « En avant ! » n'accepte pas de toucher : Rond y est le vrai bouton du jeu. Le curseur du jeu n'est pas affiché. L'ordre choisi avance, grossit,
prend un fond clair et le signe Rond.

**Le bouton Modèle Zéro** est le bouton central de la roue du jeu, le « bouton Zéro » du manuel de Nintendo. Il fait passer la montre d'un modèle à
l'autre : Âmultime devient l'Âmultime M, qui vide trois jauges d'âme, et Cible devient Poke. Les deux pastilles changent donc de nom avec lui.
Le jeu ne lui donne aucune touche, seulement une place où toucher ; Carré ne sert à rien d'autre en combat. Un appui vaut un toucher de 0,12 s :
assez long pour être vu, sans jamais faire tourner la roue. L et R passent en même temps, et un doigt déjà posé passe d'abord. Le bouton n'apparaît que si la roue le montre.
Poke n'a pas de bouton d'épingle : son écran du bas se reconnaît à ce qu'il ne contient que le cadre, Retour et parfois le cadran de la montre (`Sight::poking`).

**Les mini-jeux** se jouent dans un rond, toujours au même endroit de l'écran du bas (centre 160,120, rayon 112). Ce rond est posé à gauche, 1,4 fois plus grand, et un doigt y
touche exactement le point du jeu, même s'il en déborde. La consigne et Retour sont repris à part. Le choix d'un Yo-kai sur la roue passe par le même cadran. Reconnus à
leur contour (`Sight::charging`, `Sight::choosing`) ; tout écran qui n'est ni l'un ni l'autre, comme la liste d'objets, s'ouvre dans un panneau posé sur le combat.

Résultats : Rond (A), ou un doigt sur OK. Le stick droit ne fait rien.

#### Menus côte à côte

Refonte du 29 décembre au soir, d'après quatre captures du portage PC (écran titre, choix du journal, Yo-kai Pad, Médailles). Un seul fond continu sur toute la largeur, celui de l'écran du haut (du rouge au bleu,
ou la couleur choisie par le joueur pour son Yo-kai Pad), avec les étoiles qui glissent lentement. Tout ce qui est écrit ou dessiné vient du jeu ; seules les places changent.

| Zone | Contenu | Place sur la Vita |
|---|---|---|
| Bandeau du haut | nom du menu à gauche, argent ou compteurs à droite | 0 à 46, sur toute la largeur |
| Colonne de gauche | écran du haut : équipe, fiche et modèle 3D, aperçu de l'objet, carte | 480 x 288 (x 1,2), à partir de 90 |
| Colonne de droite | écran du bas : icônes, onglets, listes, curseur | 464 x 348 (x 1,45), à partir de 488,86 |
| Ligne d'aide | bandeau bleu et son texte, centrés | 421 à 490, sur toute la largeur |
| Barre d'actions | jusqu'à quatre gros boutons collés au bord, avec la touche de la Vita à la place de la lettre de la 3DS | 486 à 544 |

Cas particuliers :
- **Écran titre** : décor et lanternes sur tout l'écran, logo à gauche (x 1,57), boutons empilés à droite (x 1,82), mention légale en bas au milieu.
- **Choix du journal** (et page Journal du Yo-kai Pad) : la page du livre remplit la moitié gauche sur toute la hauteur. Elle est étirée, mais pas ce qui y est écrit : chaque ligne est reprise à part et posée sur
  la réglure correspondante. À droite, le fond violet du journal, les trois emplacements espacés, l'aide et les boutons.
- **Une fenêtre par-dessus** (question, « utiliser sur qui ? ») : elle s'ouvre dans la colonne de droite, à l'échelle de celle-ci ; le reste passe dans l'ombre. Si elle a ses propres boutons, ils prennent la barre d'actions, et la fiche
  de gauche reste claire.

Touches, les mêmes partout :

| Bouton de la barre | Touche de la 3DS | Touche de la Vita | Place | Au doigt |
|---|---|---|---|---|
| Quitter, Retour | B | **Croix** | coin gauche | sur le bouton |
| Déplacer, et autres actions | Y | **Carré** | à gauche du milieu | sur le bouton |
| Infos, page 1/2, et autres actions | X | **Triangle** | à droite du milieu | sur le bouton |
| Choisir | A | **Rond** | coin droit | sur le bouton |
| Page ou catégorie, tri | L, R | **L, R** | bouts de la ligne d'onglets, à droite | sur L ou R |
| Curseur | croix, stick | **Croix directionnelle, stick** | colonne de droite | sur l'élément, ou glisser pour faire défiler |
| Écran du haut entier, puis retour | - | **SELECT** | - | - |

La colonne de gauche ne réagit pas au doigt : c'est l'écran du haut de la 3DS, qui n'est pas tactile. Une liste que l'on fait glisser suit le doigt même s'il sort de la colonne.

Comment c'est fait :
- `Tracker::look` reconnaît un menu à sa structure, pas à ses textures, car elles changent avec la couleur du Yo-kai Pad : un fond sur chaque écran, un bandeau de 24 pixels en haut de celui du bas, des boutons de 76 x 32 à
  partir de la ligne 208. Toute page qui a cette structure est donc mise côte à côte, même celles qui n'ont pas été visitées. `Sight::menu` dit laquelle des deux sortes c'est (`TITLE`, `SHEET`).
- **Le fond est dessiné à part.** À l'ouverture d'un menu, une image de l'écran du haut et trois du bas ne servent qu'à garder le fond, les étoiles et les bandeaux (`Observer::done` → `Picture::kept`) ; ensuite, chaque image contient tout le reste,
  « sur rien », avec sa transparence. L'ouverture attend donc quatre images (0,13 s) ; ensuite, une image n'est perdue que quand un bandeau change (un nom, l'argent, ou son arrivée en glissant : `Flat::look`) ou quand la page change de fond.
  Sur l'écran titre, dont les lanternes bougent, une image du haut sur deux est le décor ; les boutons gardent la vitesse normale.
- Le jeu laisse le brouillard de la rue activé dans les menus de certains lieux (vu à la gare). Il n'y change rien, mais ces dessins étaient mis de côté comme des morceaux de décor 3D : ils sont maintenant annoncés avec `Flat::fog`,
  et ne comptent que pour reconnaître un menu.
- Une liste continue sous les bandeaux et sous les boutons, qui ne sont plus au-dessus d'elle : ces lignes sont effacées au moment où le jeu dessine le bandeau ou le premier bouton.
- `compose::flat_program` : un programme plus léger pour les grandes surfaces sans arrondi. Un menu tient en 13 à 24 morceaux et 3 à 8 dessins, sans demande de mémoire.

Vu dans le vrai jeu sur PC : l'écran titre et le journal menés au doigt du début à la fin, le Yo-kai Pad (ses trois feuilles), une quinzaine de ses pages, la roue des médailles avec sa fiche et son modèle 3D, l'inventaire et ses fenêtres,
la carte des trains à la gare avec sa question. **Pas vu : une boutique.** Aucun pilote n'en a atteint une ; si elle a la même structure, elle passera côte à côte, sinon elle s'ouvrira comme avant, sur l'écran du bas entier.
**Sur console** (journal du 29 décembre, 21 h) : 29,8 à 30 images par seconde dans un menu ouvert, puce occupée 48 % du temps ; 27 à 29 quand on passe d'une page à l'autre.

#### Inventaire de l'écran du bas

Relevé dans le jeu, dessin par dessin (`headless.exe ... <s>:quads`), et comparé au manuel de Nintendo.

| Écran du bas de la 3DS | Dans le HUD |
|---|---|
| **Exploration** : plan, joueur, objectif, boutiques, personnages, Yo-kai | mini-carte |
| Nom du lieu ; rotation de la caméra | bandeau de la mini-carte, entre L et R |
| Yo-kai Pad, loupe, radar, vélo | quatre icônes à droite |
| Noms des lieux ; carte de la région | deux ronds sur la mini-carte |
| Réglette de zoom de la carte | le zoom du HUD, à trois tailles ; la réglette elle-même est sur l'écran du bas entier (SELECT) |
| Connexion Internet | seulement sur l'écran du bas entier : le réseau n'est pas porté |
| **Combat** : les six Yo-kai et leur jauge d'âme | trois devant leur nom, trois en bas au milieu |
| Unité (lien entre deux Yo-kai de même tribu, devant) | halo de la couleur du lien autour des Yo-kai unis |
| Âmultime, Cible, Purifier, Objets ; « En avant ! » | colonne à gauche |
| Bouton Zéro (montre Modèle Zéro) | rond sous la colonne |
| Ordre choisi (main, liseré) | le curseur de la colonne |
| Flèches de la roue | L et R |
| Choix d'un Yo-kai, mini-jeux, consigne, Retour | cadran à gauche |
| Target et Poke : Retour, retirer l'épingle | deux boutons en bas, sous les jauges |
| Objets, messages | un panneau sur le combat, du côté des ordres |
| Pause | une fenêtre au milieu de l'écran, dans la rue aussi |
| **Loupe** : Retour | en bas à gauche |
| **Résultats** : expérience, argent, objets | panneau de droite |

#### Style commun

Une seule règle pour tous les signes (`hud.cpp`, en tête de la mise en place) : un trait blanc de 2,5 pixels bordé d'un trait sombre de 1,5, lisible sur
fond clair comme sur fond sombre ; le même verre sombre sous ce qui n'a pas de fond ; les touches de la console à une seule taille (24 pixels, 22 dans les bandeaux) ;
une marge de 14 pixels. Les textes sont ceux du jeu, donc dans sa police. Rien ne passe sur un texte du jeu : sous une ligne en haut de l'écran, pause et vitesse descendent ;
au-dessus d'un message de combat, la réserve remonte. Seule exception : pendant un mini-jeu, le cadran reste en place et peut couvrir le début d'une ligne, car il ne doit pas
bouger sous le doigt.

**Ce qui manque par rapport au modèle demandé, parce que ce jeu ne l'a pas** : « Révolutions » et « Télémir de poche » n'existent pas sur
l'écran du bas de *Yo-kai Watch 2*, et il n'y a pas de jauge verticale en combat. La roue ne donne pas la vie des Yo-kai en réserve : seule
leur âme est montrée.

**Ce que le jeu ne montre pas ne s'affiche pas** : au début du jeu, une seule bulle. Une bulle ou un ordre indisponible garde sa teinte
sombre. En combat, la liste d'objets s'ouvre toujours sur l'écran du bas entier : elle en occupe toute la largeur.

#### Comment c'est fait

- `gxm/observer.h` : le rendu annonce chaque dessin plat (sa boîte, son angle) et accepte un petit changement : le sauter, le décaler,
  effacer une zone, ou le dessiner « sur rien » en gardant sa transparence. Il ne sait rien du jeu.
- `hud.{h,cpp}` : `Tracker` reconnaît les éléments, `arrange` donne la place de chacun et ce qu'un doigt y fait. Sur la 3DS, chaque icône
  est un dessin séparé ; le cadre de la carte est effacé sous elles, puis elles sont reprises avec leur vraie transparence. Une bulle est
  un dôme coupé par le bord de l'écran : le cercle est complété avec sa dernière ligne.
- Résultats : une image sur deux ne contient que les cartes, l'autre que le fond. Les cartes peuvent ainsi être réduites sans leur décor. Les niveaux « 99 » y sont
  dessinés avec un test de profondeur ; ils échappaient au tri et restaient aussi en grand sur le fond (vu sur la console le 29 décembre à 17 h 33, corrigé : `Observer::wants_deep`). Le trou
  sombre du décor, prévu pour « GAGNÉ ! », est recouvert par le fond voisin.
- `Plan::high` : un dessin peut aussi être aplati, comme le bandeau d'objectif.
- La jauge de découverte de la loupe est reconnue autour du verre, et reprise en grand à la place du radar. Elle apparaît et disparaît en 0,2 s. Le jeu, lui, retire son radar.
- `gxm/compose.*` : tous les morceaux d'une même image partent en un seul dessin, avec coins, liseré et force de chacun. **3 à 4 dessins
  par image** pour tout le HUD, sans allocation. `gxm/marks.*` trace les signes des touches une fois, au démarrage.
- `layout.{h,cpp}` choisit l'écran et trie boutons, stick et doigt. Un doigt garde ce sur quoi il s'est posé jusqu'à ce qu'il se lève.

Dans `ux0:data/ykw2/config.txt` : `hud=off` pour revenir aux écrans entiers, `battle=bottom` pour garder la roue en combat,
`detail=2` pour calculer l'image du haut en 800 x 480 (coût non mesuré).

**Confirmé sur console** : exploration (13 h 27), puis combat complet, bouton Zéro, Unité et résultats (vidéo de 17 h 33, 26 à 29 images par seconde). La disposition décrite ici, avec les ordres
à gauche, y a été jouée le soir même (journal de 18 h 48) : 28 à 30 images par seconde dans la rue et la loupe, 24 à 29 en combat avec un creux à 17 à 21 en y entrant et une fois en plein combat, aucune erreur.

**Vérifié sur PC** :

- `run_hud_test.bat` : aucune demande de mémoire par image, places, tailles, zones tactiles séparées et dans l'écran, centre intact, sur de fausses images de couleurs unies
  (`hud_*.png`). Il vérifie aussi que ce qui est reconnu ne dépend jamais de ce qui est affiché : un premier réglage faisait osciller
  l'écran cinq fois par seconde en combat.
- `run_layout_test.bat` : choix de l'écran et tri des entrées, avec et sans HUD.
- Dans le vrai jeu, avec la sauvegarde de la console (`headless.exe ... <s>:compose`, qui monte l'image de la Vita et la mesure) : carte,
  menu et loupe ouverts au doigt sur leurs bulles, une seule bulle au début du jeu, trois zooms, trois combats
  avec la nouvelle disposition (« En avant ! », choix du Yo-kai, mini-jeu tourné au doigt dans le cadran, victoire, résultats ; mode Zéro, mini-jeu de l'Âmultime M, vitesse rapide), Poke et Target en haut, OK au doigt. Les cercles sont calés sur les vraies icônes, mesurées ligne par ligne, et les noms des ordres tombent au milieu
  des leurs (mesuré en français).

**Coût** : 18 morceaux en exploration et 33 en combat, toujours en 3 à 4 dessins. 438 sommets lus par image en exploration, 2 200 en combat, soit moins de 1 ms de processeur estimé par image sur la Vita
(33 disponibles). Sur console, la rue reste à 30 images par seconde.

### Flou d'écran au début des combats

Le jeu copie l'image du haut dans le coin d'une texture de 512 x 512 (`TextureCopy`, par lignes de tuiles), la réduit trois fois de
moitié (`DisplayTransfer`, réglage `0x2000020`), puis la redessine en demandant un niveau de plus en plus petit. Une centaine
d'images par combat, et tout passait par le processeur : relecture, copie, trois réductions, nouvelle texture.

- `texture_copy` et `copy_picture` (`renderer.cpp`) font les quatre copies sur la puce. Comparé au calcul du processeur pendant deux
  combats : copie identique, réductions à 1 près sur 255 (arrondi).
- `smaller_copy` choisit le niveau demandé : **le flou s'affiche**, ce que le rendu logiciel de Clockwork ne fait pas (il ignore les
  niveaux réduits). Rien d'autre dans le jeu ne passe par là, d'après les parcours.
- Aucun de ces deux chemins ne sert avec l'image du haut en 800 x 480 : le processeur s'en charge, plus lentement.

### Sauvegarde

Les fichiers d'une vraie 3DS servent tels quels, **sans conversion** : `head.yw`, `game1.yw`, `game2.yw`, `game3.yw` dans
`ux0:data/ykw2/games/<title id>/save/` (`00040000001b2900` pour Psychic Specters Europe).

`save_secure_value_4096.bin`, à côté du dossier `save`, est la valeur anti-retour en arrière de la 3DS. Elle appartient à une partie :
la retirer en changeant de sauvegarde, le jeu en écrit une autre. Sur PC, la partie se charge avec ou sans l'ancienne.

Pour échanger deux parties : jeu fermé, mettre de côté `save` et ce fichier, puis placer ceux de l'autre.

### Artefacts

Recherche faite sur PC, en attribuant chaque pixel différent entre les deux rendus au dessin qui le produit, dans trois sauvegardes :

- **Aucune tache d'écart**, seulement des bords d'un pixel, surtout ceux des feuillages (0,1 à 0,8 % de l'écran). Sans effet visible.
- Aucune texture changée à l'insu du rendu dans les journaux de la console, et presque aucun mipmap fourni par le jeu.
- Dans les scènes parcourues, le jeu ne demandait rien que le rendu ne sache faire : ni ombre, ni texture procédurale ou cube, ni
  W-buffer. La même liste disait « ni stencil » : **c'était faux**, la loupe s'en sert et aucun de ces parcours ne l'avait ouverte.
- **Corrigé : éclats clairs au bord des silhouettes.** Les normales voyagent en quaternions, et `q` et `-q` désignent la même. La 3DS
  aligne les signes dans chaque triangle ; ni Clockwork ni ce rendu ne le faisaient, et la normale du milieu se tournait vers la
  caméra. Jusqu'à 3 % des triangles éclairés sont concernés, presque tous de face arrière ou au contour des personnages. Le
  programme de sommets calcule maintenant la normale lui-même : même résultat, et moins de calcul par pixel.
- **Prévention** : les réserves de sceGxm sont doublées, un dessin dont les réglages ne peuvent pas être posés n'est plus fait avec
  ceux d'un autre, et tout refus est compté dans le journal (`gpu: N draws REFUSED by sceGxm`).

Les artefacts vus par le joueur n'ont pas pu être observés directement : rien d'anormal sur ses vidéos. Pour la suite, une vidéo de
l'endroit et le journal (qui donne la position) permettraient de les rejouer sur PC.

### Lenteur de la loupe Yo-kai

**Symptôme** (console, 29 décembre) : tout ralentit dès que la loupe est ouverte, curseur compris, au stick comme au doigt.

**Mesure** (journal de 14 h 35) : le fil de dessin attend la puce 440 ms par seconde, contre 13 dans la rue. Le journal annonçait 34 à
38 « vraies » images par seconde ; il en comptait deux par pas du jeu. Le jeu ne faisait en fait que **17 à 19 pas par seconde**, pour 30 visés.

**Cause.** Dans la loupe, le jeu dessine l'écran du haut **une fois pour chaque œil**, relief éteint ou non : le décor vu dans le verre
(72 x 120), sa copie, puis toute la scène en 480 x 400. L'image de l'œil droit part dans une mémoire que l'écran ne montre jamais. Dans la rue et en
combat, il n'en dessine qu'une. La moitié du travail de la puce était donc perdue. Ni le HUD (absent de cette vue), ni une relecture de
pixels (0 dans le journal), ni une allocation n'étaient en cause.

Le curseur, lui, avance d'une distance fixe par pas du jeu, 7 pixels au plus. À 17 pas par seconde, il allait presque deux fois moins vite.

**Corrections.**

- **L'image de l'œil droit n'est plus dessinée** (`Eyes`, `for_right_eye`, `renderer.cpp`). Elle est reconnue à son adresse, jamais donnée à
  l'écran (`top_shows`, `gsp.cpp`), et sautée à partir de la deuxième fois. Si le jeu montre un jour cette adresse, ou s'arrête d'en
  dessiner deux, rien n'est plus sauté dès l'image suivante. `KEEP_RIGHT_EYE=1` la garde, pour comparer.
- **L'écran de la Vita n'est plus recomposé pour rien** : l'image était annoncée 60 fois par seconde, et recomposée autant, alors que le jeu en
  fait 30. Une image déjà montrée est ignorée (`show_gpu_picture`).
- **Composition plus légère** : l'image du haut, un demi-million de pixels, passe par un programme sans coins, liseré ni mélange (`plain_program`).
  Les signes gardent le leur. Vaut partout, pas seulement dans la loupe.
- **Stick et doigt harmonisés** (`LensHand`, `layout.cpp`). Le jeu ne réagit pas sous 43 (sur 156) puis ajoute un pixel par tranche de
  15,4 : le stick répond maintenant dès qu'il bouge, avec une course plus fine près du centre, et la vitesse monte et descend en 0,06 et 0,03 s. **Le doigt marche
  directement sur l'image** : il fallait jusqu'ici afficher l'écran du bas. La loupe avance exactement d'autant que lui, sans sauter à l'endroit
  touché ; un doigt posé ne la fait pas trembler. Un simple toucher reste un toucher pour le jeu (attraper un insecte).

**Sur PC** : 55 dessins par pas au lieu de 110 ; 21,7 pas par seconde au lieu de 15,1 à charge égale. Avec les réglages de la console (`GPU_ASIDE`, `GPU_SLOW=45`),
aucune image grise sur 1 198. Glissement de 216 pixels au doigt : 88 pixels du jeu, pour 90 demandés. **Sur console** (journal du 29 décembre, 17 h 28) : 28,6 à 30 pas par seconde
dans la loupe, 16 à 31 ms d'attente par seconde. La puce y est occupée 855 à 968 ms par seconde, presque autant qu'en combat (929 à 998) : il ne reste guère de marge.

**Mesure ajoutée au journal** : `gpu: busy <n> ms a second: top screen ..., small pictures ..., the console's screen ...`. La puce note la fin de
chaque scène, et un fil regarde toutes les 2 ms à laquelle elle en est.

### Blocage dans la loupe Yo-kai, avant un combat

**Symptôme** (console, 29 décembre au matin) : le radar signale un Yo-kai, la loupe s'ouvre, le combat devrait suivre, et tout se fige.

**Cause.** Ni plantage, ni boucle infinie, ni blocage entre threads. Deux choses se combinaient :

1. **Le jeu attendait qu'un message soit fermé.** Quand quelque chose est caché à cet endroit, un message s'ouvre sur l'**écran du bas**
   et la loupe ne bouge pas tant qu'il n'est pas fermé, par A ou au doigt. Le jeu attend sans limite de temps.
2. **L'appui se perdait, car le jeu tournait à 3,4 images par seconde.** Il lit les boutons une fois par image, donc toutes les 300 ms :
   un appui bref tombait entre deux lectures.

La lenteur vient du **stencil**, un masque qui limite le dessin au verre de la loupe. C'est la seule vue rencontrée qui s'en sert, et le
rendu par la puce ne savait pas le faire : trois dessins par image repassaient au processeur. Chaque fois, l'image et sa profondeur
quittaient la puce puis y revenaient, et cette vue est en 480 x 400, le double de la normale.

| Par image, dans la loupe | Console, avant |
|---|---|
| Dessins par la puce / par le processeur | 20 / 3 |
| Aller-retour entre la puce et la mémoire du jeu | 6 envois, 4 relectures : 100 ms |
| Sommets, par le processeur | 100 ms |
| **Total des listes de commandes** | **300 ms**, pour 33 disponibles à 30 images par seconde |

Le journal de la console s'arrête après 75 secondes dans cet état, toujours le même (`layout: battle scene`, 23 dessins par image).

**Reproduit sur PC**, au même endroit, avec la sauvegarde de la console et la même scène ralentie de 270 ms par image
(`LENS_SLOW=270 PRESS=100 LOSE_PRESSES=1 headless.exe ... search sweep`) : 3,3 images par seconde, et 14 appuis de 0,1 s sur A restés
sans effet pendant 30 secondes. À pleine vitesse, le premier appui ferme le message.

**Corrections.**

- La puce fait le test de stencil : `StencilTest` (`backend.h`), `set_stencil` (`backend_gxm.cpp`), `prepare` (`renderer.cpp`). La
  profondeur était déjà gardée avec ses 8 bits de stencil. Un dessin qui n'écrit que la profondeur ou le stencil reste aussi sur la puce.
- `presses.h` (**absent de la version du 29 décembre à 11 h 22**, effacé par erreur du code de la Vita avec l'affichage, puis remis) : sous 11 images par seconde, un appui bref (bouton ou doigt) est gardé jusqu'à ce que le jeu ait fait deux images, 0,7 s
  au plus. Une autre scène lente ne pourra donc plus sembler figée de cette façon. À vitesse normale, rien ne change.

**Garde-fou.** Au premier lancement de chaque version, 25 paires de dessins au stencil, tirées au hasard, sont comparées au rendu
logiciel. Si la puce de la console ne donne pas le même résultat, le journal le dit (`but stencils wrong`) et ces dessins reviennent
au processeur.

**Confirmé sur console** le 29 décembre à 11 h 30 : loupe, Yo-kai attrapé, combat, retour dans la rue. Vérifié avant sur PC :

- Stencil au hasard, y compris après un effacement à une valeur donnée : 100 paires sur 100. Avec une erreur volontaire, le contrôle tombe
  à 5 et 20 sur 25 : il la voit bien.
- Dans la loupe, puce et processeur comparés pendant 90 secondes : 0,26 à 0,40 % de pixels différents, tous au bord des formes ou presque
  (0,004 % en taches au pire). Aucun dessin rendu au processeur, plus de 30 images par seconde.
- Parcours complet par un pilote automatique, qui lit la place de la loupe et du Yo-kai dans les matrices du jeu : loupe, message, Yo-kai
  attrapé (4 fois sur 4 à vitesse normale), dialogue, transition, **combat lancé** et suivi 50 secondes.
- `vita/tests/run_presses_test.bat` : 87 appuis brefs perdus sur 129 à 3,3 images par seconde, 0 avec `presses.h`.

### Blocage à l'arrivée des résultats d'un combat

**Symptôme** (console, 31 décembre, 12 h 37) : l'écran de résultats s'affiche et plus rien ne bouge. Le journal continue : `the game has drawn nothing for 10 s or more`, `gpu: busy 1000 ms a second: ... the console's screen 1000`.

**Quand.** Les SELECT notés juste avant n'y sont pour rien. Il manque 5 s d'images dans la mesure de 92 à 122 s, et la puce y a passé 5 s de trop sur l'écran de la console : elle s'est arrêtée à 117 s, avec la première image des résultats.

**Cause.** Les résultats sont composés de morceaux, dont les six cartes, prises dans la dernière image « à part » de l'écran du haut (`pending_cards`). Avant que le jeu ait dessiné les siennes, c'était encore celle du dernier menu
ouvert, ici l'écran titre, 90 s plus tôt. Entre-temps la résolution avait changé : cette image avait été détruite. La puce lisait donc une adresse quelconque. Le défaut existait depuis l'écran de résultats ; il fallait que la mémoire
ait resservi pour qu'il se voie.

**Reproduit sur PC** : `DETAIL_DANCE=4 FORGETS=1 headless.exe ...` change la taille des images toutes les 4 s, comme avant la correction. Le journal dit `pictures: 28.63 s, the cards DESTROYED while they may be shown`. Sans `FORGETS`,
plus une seule fois.

**Un second piège au même endroit** : après SELECT, l'écran du bas des résultats gardait A pour lui, et seul le doigt sur OK continuait. A continue maintenant des deux côtés.

**Corrections.** Le rendu demande avant de détruire une image si quelqu'un peut encore la montrer (`still_shown`, `needed` dans `renderer.cpp`), et attend 12 listes de plus après. Et les résultats commencent sans cartes, pas avec celles
d'un menu (`not_its_own`, `frontend_vita.cpp`). **Confirmé sur console** (31 décembre, 14 h 25), dans les mêmes conditions : menu du titre, changements de
résolution, combat, résultats affichés 5 s, retour dans la rue. Ce qui suit un ordre y est apparu en 34 ms.

### Blasters : « Déconnecté » au lancement

**Symptôme** (console, 1er janvier) : l'application Blasters s'ouvre, on choisit la carte et le Yo-kai, et au lancement le jeu affiche « Déconnecté » et revient dans la rue.

**Ce n'est pas un refus du réseau.** Même seul, Blasters crée une partie sans fil, et le service `nwm::UDS` de Clockwork la simulait déjà : hôte, joueur 1, trois places libres. Le journal de la console le montre
(`uds: hosting as ...`, `status read: 6, reason 1, node 1 ... (1 of 4)`), puis c'est le jeu lui-même qui détruit son réseau. Aucune commande n'a échoué. Le signe du défaut : il manque `uds: UpdateNetworkAttribute` après la création.

**Cause : la réponse arrivait trop tôt.** La bibliothèque réseau du jeu (Pia) crée son réseau dans un thread à part, et regarde ce thread une fois par image (EUR `00206340`, appelée par l'état « création », `00263b64`, vers `00263de0`) :

- encore au travail : elle l'attend (`00206644`), puis la partie est prête, joueur 1 ;
- déjà fini : elle ne fait **rien**, à cette image et à toutes les suivantes. La partie reste « en création », joueur 0, sans erreur.

Une vraie radio met du temps, et le premier cas est le seul qui arrive sur 3DS. Ici, la nouvelle partait 20 ms après l'appel : à 30 images par seconde, soit 33 ms par image, le thread avait souvent fini avant d'être regardé. Sur PC, environ une fois sur deux.

**Qui dit « Déconnecté ».** Dans les menus, une partie « en création » n'est pas une erreur : ils lancent la mission. C'est le chargement de la mission qui regarde (`005a4874`) et l'abandonne, par deux fonctions du gestionnaire de partie (pointeur en `0081518c`) :

| Fonction (EUR) | Rend vrai quand |
|---|---|
| `003d6bf4` | l'état vaut 8 ou 9 (on quitte), **ou** il y a un code d'erreur (`+236`) : **c'est elle qui annonçait « Déconnecté »** |
| `003d4e0c` | l'état vaut 0 (pas de partie) |
| `003d51fc` | l'état vaut 6 ou 7 (en jeu), pour les menus |

L'état se lit par `00623980` : 2 création, 3 dans le salon, 6 en jeu, 8 on quitte. Au lancement, une partie encore à 2 ne peut pas passer à 6 : elle va à 8, dont l'entrée (`0027f56c`) pose l'erreur `80000005`.

**Correction** (`tell_when_awaited`, `runtime/src/hle/uds.cpp`). La nouvelle part quand quelqu'un attend le thread qui a créé le réseau, donc juste après que le jeu l'a vu au travail, quelle que soit la vitesse de la console ;
au moins 20 ms après l'appel, comme avant, et au plus une seconde après, pour un jeu qui n'attendrait pas. Rejoindre une partie suit le même chemin et avait le même piège (`0027f018`).

**Pas de contournement, donc pas de drapeau « solo ».** Rien n'est sauté ni falsifié : toutes les commandes de `nwm::UDS` restent en place, et le jeu suit son propre chemin, salon compris. Limiter la correction au jeu seul aurait laissé
le même défaut au multijoueur, où l'hôte crée sa partie de la même façon. Ce qui fait le solo est à un seul endroit : sur Vita, `net::air_start()` rend faux (`vita/src/net_stub.cpp`), donc personne n'est à portée.

**Pour brancher l'ad hoc de la Vita**, tout tient dans les quatre fonctions de `runtime/src/net/air.h`, à écrire à la place de celles de `vita/src/net_stub.cpp` :

| Point d'entrée | À faire avec `sceNetAdhoc*` |
|---|---|
| `air_start()` | Ouvrir l'ad hoc (`sceNetAdhocctlInit`, un groupe commun) et une socket PDP ; rendre vrai. Appelée par `Initialize` de `nwm::UDS`, quand un menu sans fil s'ouvre |
| `air_send(données, taille)` | Envoyer la trame à toutes les consoles du groupe (`sceNetAdhocPdpSend`, adresse de diffusion). 1 519 octets au plus ; voir d'abord ce qu'un paquet PDP accepte, et couper en deux au besoin |
| `air_recv(trame)` | La trame suivante, sans attendre ; faux s'il n'y en a pas. Appelée toutes les 2 ms, verrou du noyau tenu : recevoir dans un thread à part, comme `net/air.cpp` |
| `air_wanted()` | Faux : rien à ouvrir au démarrage du jeu |

`uds.cpp` fait déjà le reste par-dessus : annonce des parties (`BEACON`), entrée (`JOIN`, `JOINED`, `NODES`), départ (`LEAVE`), données (`DATA`), présence (`HERE`). Il n'y a rien à changer dans le code du jeu. L'adresse MAC que le jeu
voit n'est pas celle de la Vita : elle est tirée au hasard à chaque lancement (`kernel.cpp`, `SHARED_PAGE + 0x60`), et c'est elle que portent les trames.

**Vérifié sur PC**, avec le même `net_stub.cpp` que la console :

- **Reproduit** : avec une annonce immédiate, la mission se charge, l'état passe de 2 à 8 avec l'erreur `80000005`, et le jeu revient dans la rue. Les écrans se suivent dans le même ordre que dans le journal de la console.
- **Corrigé** : 15 créations de partie sur 15 réussies (environ une sur deux avant), jeu ralenti compris (`slow=3`), sans une erreur de session.
- **Jusqu'au bout** : 8 missions terminées, dont deux de suite sans quitter le salon ; chaque fois les résultats, puis le salon, encore ouvert. Quitter détruit le réseau et rend la rue ; y revenir recrée une partie qui marche.
- L'échange de médailles, qui crée sa partie par le même chemin, s'ouvre et se quitte. Deux sauvegardes chargées, décor comme avant ; un combat gagné jusqu'à ses résultats.
- **Une mission gagnée** aussi, en posant dans la mémoire du banc d'essai la marque du joueur qui s'est échappé (`ESCAPE=8`) : mêmes écrans que sur la console ce soir-là, machine comprise, puis le salon et la rue.

**Sur console** (deux journaux du 1er janvier au soir) : `uds: UpdateNetworkAttribute` suit bien `uds: hosting as`. La seconde mission a duré près de quatre minutes, à 29,6 images par seconde ou plus, puis le salon, encore ouvert ; le quitter a
détruit le réseau et rendu la rue. Entre la mission et le salon, 34 secondes d'écrans de victoire : voir « Blasters : l'écran de victoire ».

**Pour le refaire.** `BLASTERS=42 SCRIPT=1 headless.exe ...` ouvre Blasters, choisit une carte et un Yo-kai, joue et repart dans la rue ; `MISSIONS=2` en joue deux, `IDLE=1` ne bouge pas, `RULE=1` choisit aussi une règle. `SCRIPT=1`
note ce que les scripts de menu demandent (instruction 2110, EUR `001ba138`) et la réponse. Les scripts eux-mêmes (`seq/menu/TrueOrgeMatchingMenu_003.xq`) gardent leurs noms d'origine.

### Blasters : la barre de vie et les touches

**La carte cachait la barre de vie** (console, 1er janvier). Une mission se joue avec la carte sur l'écran du bas, comme la rue : le port y posait donc les signes de l'exploration. Mais l'écran du haut a alors, en plus, la vie du joueur dans
son coin inférieur gauche (4 à 114 en travers, 186 à 214 vers le bas, en pixels 3DS), là où va la petite carte.

- `Tracker::signs` reconnaît cette barre (12 sommets, 12,190 à 114,214 : `Sight::life`), et la carte se place juste au-dessus (`Player::raised`). Elle y reste deux secondes si la barre disparaît un instant, puis redescend.
- Triangle n'annonce plus l'ouverture du Yo-kai Pad pendant une mission (`Director::opens`) : c'est une attaque, et un fondu du jeu pouvait être retenu à cause d'elle.

**Les touches étaient celles de la 3DS.** Les trois boutons du coin droit sont des dessins de l'écran du haut, avec la lettre dans la même image que le bouton :

| Bouton (3DS) | Lettre | Touche de la Vita |
|---|---|---|
| L'objet que l'on tient, 322,188 | Y | **Carré** |
| Première attaque, 358,188 | A | **Rond** |
| Seconde attaque, 340,160 | X | **Triangle** |

Un signe du port est dessiné par-dessus la lettre, **dans l'image du jeu** et au même moment (`Plan::sign`, `put_sign` dans `renderer.cpp`) : ce qui vient après passe donc devant, fondus compris, et il reste avec SELECT ou `hud=off`.
Il est assombri quand la lettre l'est (24 sommets au lieu de 30 : rien à utiliser, ou pas encore). Son programme graphique est celui de la plupart des dessins plats du jeu, déjà dans `programs.bin` : rien à compiler.

Vérifié sur PC dans une vraie mission, en mesurant l'image que la console montrerait : carte de 264 à 414, rien sur la barre, trois signes droits et ronds qui couvrent toute la lettre ; `hud_test` et `layout_test`.
**Pas vu** : le bouton d'objet avec un objet, et « Terror Time » (la poursuite par les Oni), qui a peut-être un bouton du même genre.

### Blasters : l'écran de victoire

Une mission gagnée finit par trois choses sur l'écran du bas : le compte des boules Oni avec une **jauge qui se remplit**, parfois un message, puis la machine des Oni à tourner du doigt. Deux défauts, vus dans le journal de la console :

- **La machine arrivait 2,5 s trop tard.** Avec de la 3D en haut et de quoi toucher en bas, le port la prenait pour un combat et attendait ses ordres. Or un vrai combat a toujours ses ordres **avant** d'être reconnu (105 combats
  rejoués, aucune exception). Sans eux, ce qu'il y a à toucher s'affiche maintenant en 0,15 s (`Director::wheeled_`). Cela vaut pour tout écran de ce genre, pas seulement celui-là.
- **La jauge ne se voyait pas.** Le compte est écrit sur un bandeau, comme une question : le port n'en montrait que le bandeau, au centre, et pas la jauge en dessous. Et selon le modèle du Yo-kai (plus ou moins de 15 dessins en 3D), l'écran passait
  pour un combat et rien ne s'affichait pendant deux secondes. Un grand élément **à côté** du bandeau (`Ask::beside`) dit maintenant que ce n'est pas une simple question : tout l'écran du bas reste dans le panneau, du compte à la machine
  (`Director::whole_`), messages compris. Une question avec des réponses garde sa fenêtre au centre.

**Sur console** (journal du 1er janvier au soir, mission gagnée par le joueur) : le panneau s'ouvre pendant le compte et reste 25 secondes sans interruption, du compte à la machine, puis le salon. La machine n'attend plus.
Le journal ne dit pas ce que montre l'image.

Pour le rejouer : `BLASTERS=42 SCRIPT=1 ESCAPE=8 headless.exe ...`. Une mission est finie (`00424f18`) quand chaque joueur a une de trois marques, à 1070 de son entrée (la première est à 7284 de la mission, 3440 octets chacune) : la première pour une défaite, la deuxième pour une évasion ;
la troisième mène au salon sans rien montrer.
L'animation de sortie lance aussi un fondu, que la suite attend : le banc d'essai le lance à sa place.

### Programmes compilés en arrière-plan

Un nouvel objet demandait jusqu'à 1,3 s d'arrêt pour compiler son programme de sommets. Un fil à part s'en charge, et le processeur
calcule ces sommets en attendant (`gxm::prepare`, `backend::shape_ready`). Contrôlé sur PC avec `LATE_SHAPES=1300`, qui simule ce
retard : mêmes écarts entre les rendus avec et sans.

**Les programmes de couleurs étaient encore compilés sur place : c'était la première cause des blocages et des écrans noirs.** Le journal de
la console du 30 décembre, 0 h 37, en compte 101 pendant la partie, de 0,1 à 0,7 s d'arrêt chacun, souvent plusieurs de suite à l'entrée d'un
lieu ou d'un menu. Pourquoi autant :

- Les programmes étaient d'abord écrits avec `tex2D<half4>`, que le compilateur de la console refuse. Il passait alors à une autre
  écriture, dont aucun programme n'était préparé.
- La liste envoyée la veille (`shaders/todo`, 149 sources) avait la première écriture : 137 échecs à chaque lancement, soit 80 % d'un
  cœur pendant les 80 premières secondes, pour rien.

Ce qui change :

- **Une seule écriture**, celle que la console accepte (`half` avec `tex2D` simple). Les programmes déjà gardés sur la carte restent bons.
- **Jamais de compilation pendant une image.** Un programme qui manque est lu ou compilé par un fil à part ; l'objet est dessiné en attendant par
  un remplaçant simple (sa première texture et la couleur des sommets, `plain_one` dans `renderer.cpp`), qui ne reste que quelques images.
- **La liste est à côté du dump** (`ux0:data/ykw2/rom/programs.bin`, dans le VPK jusqu'au 31 décembre ; faite par `vita/tools/pack_programs.py` depuis les dossiers
  `sources=` de `headless.exe`) : 152 programmes, dont 60 étaient déjà sur la carte. Les 92 autres se compilent une seule fois, à part, au premier
  lancement (la barre jaune des menus les compte). `shaders/todo` n'est plus lu et peut être effacé.
- **Plus aucune lecture de la carte pendant une image** : tous les programmes gardés sont lus en mémoire au démarrage (608 fichiers, 0,7 Mo).

Contrôlé sur PC en simulant 0,7 s par programme (`LATE_SHAPES=700`) : remplaçants au début, puis plus aucun, et les mêmes écarts avec
le rendu de référence que la version d'avant (0,28 à 0,47 % dans la rue). **À mesurer sur console.**

**Les textures font de la place entre deux images, plus au milieu.** À la fin du même journal il restait 0,5 Mo sur les 76 de la puce : les textures des lieux
passés s'accumulent. Chaque nouvelle texture devait alors en effacer une au milieu d'une image (ce qui coupe le dessin en deux), et attendre que la puce ait tout fini, pour une
texture vue plusieurs rues plus tôt. Maintenant, sous 3 Mo libres, les plus vieilles s'en vont d'un coup entre deux listes de commandes jusqu'à 8 Mo (`keep_room`), et
l'attente n'a plus lieu quand la puce a noté qu'elle en a fini (`gxm::scene_done`). La taille des images peut aussi remonter quand il n'y a plus que de vieilles textures à enlever.
Contrôlé sur PC avec une mémoire réduite (`POOL=30` à `44`) : mêmes écarts avec le rendu de référence, et la place revient.

**Trace des images en retard.** Toutes les 5 s, le journal donne les images arrivées plus de 50 ms après la précédente, avec ce qui a pris
ce temps : listes de commandes, programmes, textures, attente de la puce, lecture du dump (`late:` dans `perf_vita.cpp`).

### Fichiers du jeu, hors du VPK

**La ROM n'a jamais été dans le VPK**, mais trois choses y venaient du jeu : son code, traduit et compilé (10 des 11,6 Mo), la liste de ses programmes graphiques et, sur la version du
joueur, une illustration de LEVEL-5 en icône. Ouvert le 31 décembre :

| | Avant | Maintenant |
|---|---|---|
| Le VPK | 11 629 756 octets | **1,25 Mo** |
| Dedans | `eboot.bin` avec tout le code du jeu, `programs.bin`, images | `eboot.bin` (le moteur seul), `param.sfo`, quatre images dessinées par `livearea.ps1`, `template.xml` |
| Dans `ux0:data/ykw2/rom/` | - | `yw2_eur.3ds` (ou `.000`, `.001`...), **`yw2_eur.suprx`** (10 Mo), `programs.bin` (facultatif) |

Comme sur PC, où Clockwork charge le code d'un jeu depuis une bibliothèque : `vita/module/module.c` et le C généré donnent un module de la Vita qui n'importe rien et n'appelle le moteur
que par quatre fonctions (`game_module.h`). `sceKernelLoadStartModule` le charge au démarrage, avant tout le reste ; il reçoit ces fonctions et rend sa table. Sa propre copie de `recomp_page`
est tenue à jour par `mem::share_pages`, pour que le code du jeu lise la mémoire comme avant. Les appels par adresse sont résolus dans le module, sans passer par le moteur.

- **Chemins** (`home.cpp`) : `ux0:data/ykw2/rom/`, puis `ux0:data/ykw2/`. Le dossier d'avant, `ux0:data/clockwork`, est encore lu : rien n'y est déplacé, et les sauvegardes qui s'y trouvent
  servent sur place. `config.txt` et `log.txt` sont toujours dans `ux0:data/ykw2`.
- **S'il manque quelque chose**, un écran dit quoi, où le mettre, et pourquoi le fichier trouvé ne va pas : dump chiffré ou incomplet, autre version du jeu, code fait pour une autre version de l'application (`GAME_MODULE_VERSION`).
- **Il faut toujours un PC pour faire `yw2_eur.suprx`** : la Vita n'a pas de compilateur C. L'application, elle, se compile sans dump (`-ApplicationOnly`).
- Vérifié sur PC : `vita/tests/run_home_test.bat` (dossiers, anciens et nouveaux, fichiers manquants, écrans en images) ; le vrai jeu avec son code dans une bibliothèque séparée, faite des mêmes sources
  (`run_module.bat`, puis `GAME_FILE=game.dll`) ; le fichier de la Vita relu comme le fait son noyau (250 282 adresses à corriger, toutes dans le module) ;
  le VPK comparé au code du jeu, traduit et d'origine, par morceaux de 32 octets : aucun des 376 000 essayés ne s'y trouve ; `build_game.ps1` en entier, depuis un clone neuf, sur un programme d'essai sans rien du jeu (`make_demo.py`). **Confirmé sur console** (journal du 31 décembre, 12 h 35) : module chargé en 1,1 s, version reconnue, rue à 29,3 images par seconde.

### L'installateur Windows

Installer demandait VitaSDK, Rust, les Build Tools de Visual Studio, CMake, Ninja, Python et cinq commandes. `vita/installer` fait tout en une fenêtre : la copie du jeu, comment joindre la Vita, « Installer ». Un seul
`.exe` de 2,3 Mo, sans rien du jeu dedans.

- **En anglais**, avec un lien « Français » en haut à droite, qui garde la copie choisie et l'adresse.
- **Écrit en C# 5** pour le compilateur et les bibliothèques qui sont dans tout Windows 10 et 11 (`build.ps1`). Il contient l'application, `ctrx` et `recomp` (sans dépendance à Visual C++) et les quatre sources du module.
- **Le compilateur** : la seule partie utile de VitaSDK, 61 Mo pris chez ses auteurs, à une version fixée et contrôlée par son SHA-256 avant de servir. `Xz.cs` l'ouvre : le `tar` de Windows 10 ne sait pas.
  105 Mo sur 500 sont gardés.
- **Mêmes options que CMake** (`Work.cs`), un compilateur par cœur moins un, en priorité basse, selon la mémoire libre. Arrêté, ou tué, il reprend ce qui est déjà compilé, et ses compilateurs s'arrêtent avec lui (`Leash`). Rien n'est refait si rien n'a changé.
- **L'envoi se fait en même temps** (`Send.cs`) : par le FTP de VitaShell, en morceaux de 64 Mo avec relecture d'un extrait, ou par câble sur la carte, en morceaux de 1 Go. Ce qui est déjà sur la carte n'est pas renvoyé, ancien
  dossier compris. Il dit s'il manque `libshacccg.suprx`.
- Un nom d'utilisateur accentué gênerait le compilateur : le travail se fait alors dans `C:\Users\Public`.
- **Vérifié sur PC** : `Installer.exe test ...` (sans fenêtre) avec un faux VitaShell (`tests/fake_vitashell.py`) qui casse trois transferts, une deuxième fois, sur une carte, Vita éteinte, copies chiffrée, d'un autre jeu, ou qui ne
  vont pas ensemble ; la vraie copie européenne en entier, dans un environnement vide : 28 minutes avec six compilateurs, pendant d'autres essais sur le PC. Le code obtenu a les mêmes 250 284 adresses à corriger que celui de CMake, à 104 octets près
  sur 17,5 Mo (l'ordre des fonctions). Tué en pleine compilation, il garde ce qui était fini et reprend.
- **Vérifié avec la vraie Vita** (31 décembre, 13 h 14) : la copie déjà sur la carte est reconnue, l'application et le code sont envoyés et relus, en 17 secondes. Le code fait par cet outil a été joué (13 h 27) : chargé en 1,1 s, mêmes
  32 553 fonctions, exploration et menus sans erreur. **Pas encore vus** : l'envoi d'une copie entière à une vraie Vita, le câble, un autre PC.

### Une application pour toutes les versions

Le VPK ne contenait plus rien du jeu, mais restait réglé pour Spectres Psychiques Europe. Il sert maintenant pour les 12 versions de Yo-kai Watch 2 que Clockwork connaît (trois jeux, quatre régions).

- **Reconnaître** : `home::find("yw2")` lit l'identifiant de programme dans chaque copie de `rom/`, quel que soit le nom du fichier, et cherche le code qui va avec (`games.h`). Avec plusieurs copies, celle qui a son
  code, puis celle que nomme `copy=` dans `config.txt`, puis la première.
- **Charger le bon code** : Esprits farceurs et Fantômes bouffis partagent un nom de code, mais diffèrent de quelques instructions. Un fichier fait à partir d'un seul planterait avec l'autre. Il
  porte donc les identifiants des copies dont il vient (`GameModule::programs`), et l'application refuse les autres avec une explication (`home::wrong_code`). `build_game.ps1 -Dump <l'un> -Also <l'autre>` fait un
  fichier pour les deux. Le contrat n'a pas changé : les `.suprx` du 31 décembre au matin servent toujours, et les nouveaux marchent avec l'application du matin.
- **Ses langues** : chaque langue a son archive à la racine du jeu (`yw2_lg_fr.fa`, `yw2_lg_engb.fa`...). `languages::in_game` les lit dans la copie (une vingtaine de petites lectures) et ne garde que celles qu'une 3DS de cette région peut
  avoir (`cfg.cpp`). Le menu n'a que ces lignes-là ; avec une seule langue, pas de bouton.
- **Vérifié sur PC** : les 12 versions reconnues, chacune avec son code et aucun autre, avec des copies factices (`run_home_test.bat`) ; trois langues comme aux États-Unis, une seule comme au Japon (`run_languages_test.bat`) ; sept langues
  lues dans la vraie copie européenne, et le jeu rejoué avec l'ancien et le nouveau fichier de code. **Aucune autre version que l'européenne n'a jamais tourné ici** : il faut pour cela quelqu'un qui la possède. Ce
  qui pourrait manquer : l'affichage reconnaît les écrans à leurs dessins et à quelques textures, relevés sur Spectres Psychiques Europe.

### Langue du jeu

Le jeu lit la langue une seule fois, au démarrage, dans les réglages de la 3DS (`cfg:u`, bloc `000A0002`). Le port répondait la langue de la Vita, sans choix possible autrement que par
`settings.ini`, et ne connaissait que cinq des sept langues du dump européen : le néerlandais (8) et le russe (10) manquaient dans `cfg.cpp`.

- **Touche : SELECT, sur l'écran titre seulement**, ou un doigt sur le bouton « Langue » en bas à droite. Il ouvre un petit menu : croix ou stick, Rond, Croix, ou le doigt. Rien ne s'ouvre plus tout seul.
- La langue prise est écrite dans `ux0:data/ykw2/config.txt` (`language=fr`, les autres lignes sont gardées), puis l'application se relance (`sceAppMgrLoadExec`), puisque le jeu ne relit jamais sa langue.
  Sur l'écran titre, rien n'est perdu. Sans cette ligne, c'est la langue de la console. `lang.txt`, de la première version, est encore lu.
- `languages.cpp` : la liste, celles de la copie, le menu et son dessin. Le menu est une image faite par le processeur seulement quand elle change, posée par la puce par-dessus la dernière image du jeu (`compose::OWN`).
- Les lettres viennent de DejaVu Sans, en deux tailles (`font.inc`, fait par `tools/font.ps1`) : le port n'avait pas de police.
- Vérifié sur PC : `run_languages_test.bat` (touches, doigt, ce qui va au jeu ou non, `config.txt`, images), et le bouton et le menu sur le vrai écran titre. Les sept langues donnent sept textes différents (`LANGUAGE=<n>`).
  **Confirmé sur console** (31 décembre, 12 h 35) : langue changée sur le titre, redémarrage, partie en français.

### Démarrage et mémoire des programmes

Le jeu mettait 21 à 26 s à afficher quelque chose. Deux causes :

- **Les programmes gardés sur la carte étaient presque tous refusés** : le compilateur de Sony arrondit ses fichiers à 4 octets, pas la
  taille écrite dedans, et la relecture exigeait l'égalité. Sur les 225 fichiers de la carte du joueur, 50 étaient acceptés ; les
  225 le sont maintenant. Tout était donc recompilé à chaque partie, en jeu aussi.
- L'autocontrôle de la puce se refaisait à chaque lancement. Il n'a plus lieu qu'une fois par version installée
  (`gpu_check.txt` ; l'effacer le relance).

Au premier lancement d'une version, il reste ce contrôle et les programmes nouveaux. Pour ceux-ci, `headless.exe ...
sources=<dossier>` écrit sur PC la liste de ceux que le jeu demande ; copiés dans `ux0:data/clockwork/shaders/todo`, ils sont
compilés pendant l'écran-titre. (Remplacé depuis par une liste dans le VPK, voir plus haut.) Vérifié : les programmes que la nuit n'a pas changés portent les mêmes noms
sur PC et sur la carte (7 sur 7). La liste envoyée en compte 46. **Durée du démarrage sur console : pas encore mesurée.**

### Rejouer un problème de la console sur PC

`vita\tests\run_headless.bat <dossier> <C généré> yw2_eur` compile le jeu pour PC, en 32 bits, avec la mémoire
et le dessin logiciel de la Vita, sans fenêtre. Puis `headless.exe <dump> <dossier de données> <secondes>
[slow=<n>] [<seconde>:<boutons>]`. `slow` ralentit le seul code du jeu, pour retrouver les délais d'un
processeur lent. Quand le jeu ne dessine plus, l'outil liste ce que ses threads attendent. Sur console, le
même relevé va dans `ux0:data/ykw2/threads.txt` après 10 à 15 s sans image.

À vitesse normale, le jeu passe ses logos, crée sa sauvegarde et anime l'écran suivant, avec du son.

Pour la loupe : `roam=<s> goal=<x>,<z>... search sweep` marche jusqu'à un endroit relevé dans le journal de la console (`camera at`), y
cherche avec A, puis mène la loupe sur ce qui est caché et répond aux messages. `compare=stencil` compare alors les deux rendus.

### Mire de la puce graphique

`cmake -S vita/tests/gpu -B build-gpu -G Ninja`, puis `ninja -C build-gpu` : une application à part
(`CLKW00003`), sans aucun contenu du jeu. Elle dessine huit panneaux, les relit et les compare aux valeurs attendues :
dégradé, couleurs, texture, transparence, profondeur, texture dans l'ordre de la puce, ETC1, dessin dans une texture.
Elle mesure ensuite le temps d'un écran 400x240 transparent et d'un maillage de 9 000 triangles. Résultats :
`ux0:data/clockwork/gpu_test.txt`.

Premier essai sur console : 7 panneaux justes sur 8, 60 images par seconde.

| Mesure | Puce graphique | Processeur, 3 cœurs |
|---|---|---|
| Écran 400x240 texturé et transparent | 0,165 ms | 150 à 300 ms |
| Maillage de 8 978 triangles et 4 624 sommets | 0,28 ms | non mesuré |
| Compiler un programme (une seule fois) | 85 ms environ | - |

Ce que la mire a appris pour la suite :

- `sceGxmVshInitialize` est accepté, donc les textures ETC1 sont lues directement par la puce.
- Textures « swizzled » : ordre de Morton avec **y en premier** (la 3DS met x en premier, par tuiles de 8x8).
- ETC1 : deux mots de 32 bits petit-boutistes, **couleurs d'abord** (la 3DS met les indices d'abord). Le septième
  panneau était faux pour cette raison ; l'ordre retenu redonne par le calcul les 16 valeurs lues. Mire corrigée,
  pas encore relancée.

### Envoyer le dump par Wi-Fi

`python vita\tools\send_dump.py <IP> <dump.3ds> yw2_eur.3ds`, avec le FTP de VitaShell ouvert. VitaShell
efface tout fichier dont l'envoi est coupé, d'où les morceaux de 64 Mio : relancer la commande reprend au
morceau perdu. Mesuré : environ 1 Mo/s ; plusieurs envois simultanés ralentissent.

### Plantages rencontrés sur console

| Symptôme | Cause | Correction |
|---|---|---|
| C2-12828-1 au lancement ; journal : `Enable multithreading to use std::thread` | libstdc++ ne référence les fonctions pthread que faiblement : l'éditeur de liens ne les extrait pas de `libpthread.a` et ne signale rien | `--whole-archive pthread`, plus `check_weak.cmake`, qui fait échouer la compilation si une fonction manque |
| Plantage au démarrage du jeu, dans `memmove` appelé par `fprintf` ; journal tronqué | La newlib de VitaSDK n'a aucun verrou dans stdio (`__sfp_lock_acquire` est vide) : deux threads écrivaient ensemble dans `stderr` | Journal écrit ligne par ligne sous verrou, `fopen` et `fclose` aussi (`stdio_vita.cpp`). `malloc` et les descripteurs, eux, sont protégés |
| Image figée vers 20 s, cœurs au repos, pas de plantage | Un thread du jeu qui charge longtemps sans appel système n'est jamais interrompu. Les VBlanks remplissent la file GSP (52 places), et les interruptions de fin de dessin (P3D) et de copie (PPF) sont perdues : le jeu les attend sans fin | Un VBlank n'est plus ajouté au-delà de 16 signaux en attente. Reproduit puis corrigé sur PC avec `headless.cpp` et `slow=10` |
| (trouvé au passage) `sceUserMainThreadStackSize` supprimé par `--gc-sections` | Seul le chargeur de la Vita lit ce symbole | `--undefined=sceUserMainThreadStackSize`, vérifié par le même contrôle |

### Vitesse

Corrigé d'après la lecture du code :

- **Un seul cœur dessinait.** `std::thread::hardware_concurrency()` passe par `sysconf`, qui ne connaît pas
  le nombre de processeurs sur Vita, et renvoie 0. Remplacé à l'édition de liens (`--wrap`) par une
  version qui donne 3 threads au dessin. Ces threads ont une priorité un cran plus basse, pour ne pas
  retarder les horloges de l'image et du son.
- **Tous les threads avaient la priorité la plus basse** (191, celle d'un `std::thread` sur Vita). Désormais : son
  64, mesures 96, horloges et affichage 128, jeu 159, aides au dessin 160.
- **Les deux écrans étaient reconvertis à chaque VBlank**, verrou du noyau tenu. `gsp.cpp` ne le fait
  plus, sur Vita, qu'après un travail du GPU ou un changement d'image, ou deux fois par seconde.

Mesures :

| Quoi | Où | Résultat |
|---|---|---|
| Dessiner un rectangle plein écran | Vita, 3 cœurs | 150 à 300 ms en haut, 70 ms en bas ; 2 images par seconde sur les logos |
| Calcul du jeu hors dessin, scène 3D du début | PC, code non optimisé | 1,5 ms par image (thread principal) + 0,7 ms (son) |
| Même charge (chargement initial) | les deux | 11,5 s sur Vita, 1,85 s sur PC : facteur 6 environ |
| **Calcul du jeu hors dessin, estimé** | Vita | **environ 14 ms par image**, pour 33 ms disponibles à 30 images par seconde |
| Sommets calculés par le processeur | Vita | 4 à 8 µs chacun en 2D, 18 µs en 3D |
| Contenu d'une image, menus et scène 3D du début | PC | 30 dessins, 8 500 triangles, 5 réglages de couleurs et 3 programmes de sommets en tout |
| Mélange du son et horloges | Vita | un tiers d'un cœur |

L'estimation repose sur un seul facteur de conversion et sur le début du jeu. Ville et combats ne sont pas mesurés.
`headless.exe` les relève avec `profile=<s>` (puis `profile.py`) et `draws=<s>`.

Reste à faire : interrompre un thread du jeu qui calcule longtemps, comme le fait la 3DS. Sans cela, image et
son s'arrêtent pendant les chargements.

Le journal contient toutes les 5 secondes une ligne `perf at` (images affichées, mémoire, occupation de chaque
thread), une ligne `game:` (images du jeu, sommets, dessin logiciel) et une ligne `gpu:` (travail de la puce).

Le C généré, `yw2_eur.suprx`, `programs.bin` et le dossier `extracted` dérivent du jeu : ne pas les ajouter au dépôt ni les
distribuer. Le VPK, lui, n'en contient rien.

## 6. Suite, dans l'ordre

1. ~~Auto-test sur console~~ : fait, 6 sur 6.
2. ~~Premier démarrage du jeu~~ : fait, une image s'affiche.
3. ~~Mesurer la part du processeur hors rendu~~ : environ 14 ms par image estimés, le rendu GPU a donc un sens.
4. ~~Rendu GXM, base~~ : fait. Demande `libshacccg.suprx`, à fournir par le joueur depuis sa console et jamais
   distribué avec le port.
5. ~~Rendu GXM, 2D~~ : fait, écran-titre à 60 images par seconde. Point de décision franchi.
6. ~~Rendu GXM, 3D~~ : fait, sommets compris.
7. ~~Brouillard par la puce~~ : fait, confirmé sur console.
8. ~~Textures relues~~ : fait, confirmé sur console.
9. ~~Décor manquant~~ : fait, confirmé sur console.
9 bis. ~~Éclats au bord des silhouettes~~, ~~démarrage~~ : faits.
10. ~~Vitesse dans la rue~~ : mesurée, 16 à 30 images par seconde.
11. ~~Loupe Yo-kai~~, ~~combats~~ : confirmés sur console.
12. HUD autour de l'image : fait, vu sur console. Sa nouvelle disposition reste à y essayer.
13. ~~Lenteur de la loupe~~ : corrigée, confirmé sur console.
14. Ce qui fige encore l'image pendant les chargements.

### Alternative : l'émulateur Azahar pour Vita

Le processeur de la Vita comprend directement le code de la 3DS. Le portage de Grarak en profite, avec
un rendu GPU déjà écrit. Pour ce processeur, c'est structurellement plus rapide que de passer par du C.
Aucun retour sur Yo-kai Watch 2 n'a été trouvé. Son code est sous GPL : en reprendre une partie ici
imposerait la GPL à l'ensemble.
