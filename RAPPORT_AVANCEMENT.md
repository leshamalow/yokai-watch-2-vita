# Rapport d'avancement - Port Yo-kai Watch 2 (nuit du 28-29 déc)

## En bref

- **Ta sauvegarde du jeu fini est sur la Vita**, sans conversion, avec deux copies de secours.
- **L'affichage sur un seul écran est fait** : le jeu en grand, l'écran du bas placé selon la situation, tactile compris.
- **Le jeu devrait être nettement plus rapide.** Dessin à côté du jeu au lieu de l'arrêter, code du jeu allégé, son moins coûteux.
- **Un défaut d'image corrigé** : des points trop brillants au bord des personnages.
- **Rien de cette nuit n'a tourné sur ta Vita.** Je ne peux pas lancer un jeu à distance : tout est vérifié sur PC seulement.
  La dernière version confirmée sur ta console est celle de 23 h 19 ; elle est aussi sur la carte, en secours.

**Une erreur de ma part à corriger** : les « images par seconde » que je t'annonçais comptaient les deux écrans. La vraie vitesse
était la moitié. Dans la rue, hier soir, le jeu tournait entre 10 et 17 images par seconde, pour un maximum de 30.

## À faire ce matin

1. Dans VitaShell, installe `ux0:/yw2_eur.vpk` par-dessus l'ancienne version. Tes données restent en place.
2. Ferme VitaShell, lance le jeu. **Le premier démarrage est plus long** : la console prépare une fois pour toutes les programmes
   graphiques, et continue pendant les premières minutes. De petits à-coups sont normaux au début.
3. Choisis une partie. La sauvegarde en contient trois.
4. Regarde dans l'ordre : la rue près de la maison, la mini-carte touchée du doigt, le menu, puis **un combat** (la troisième partie
   commence dans un lieu où des Yo-kai attaquent).
5. Quitte le jeu, rouvre le FTP de VitaShell et dis-le-moi : je lirai le journal et j'aurai enfin les vraies mesures.

| Si... | Alors |
|---|---|
| Le jeu se bloque ou l'image est abîmée | Relance-le en **gardant R enfoncé** : le dessin repasse dans l'ancien mode, plus lent |
| Ça ne suffit pas, ou il ne démarre pas | Installe `ux0:/yw2_eur-secours1.vpk` : même chose, sans le dernier allègement du code |
| Toujours pas | Installe `ux0:/yw2_eur-secours2.vpk`, la version d'hier 23 h 19 qui marchait chez toi (ancien affichage) |
| Un fichier manque sur la carte | Les mêmes sont sur le PC, dans `C:\Users\malo\clockwork-build` |
| La disposition ne te plaît pas | Stick droit, voir plus bas ; effacer `ux0:data/clockwork/layouts.txt` remet tout d'origine |

## Sauvegarde

- En place dans `ux0:data/clockwork/games/00040000001b2900/save/` : `head.yw`, `game1.yw`, `game2.yw`, `game3.yw`, relus identiques
  aux tiens. Aucune conversion nécessaire.
- Les trois parties se chargent sur PC sans plantage. Sur la Vita : pas encore essayé.
- Tes originaux n'ont pas été touchés. Copies sur le PC : `Documents\clockwork-sauvegardes\` (le jeu fini, et ta partie du 28 décembre).
- **Ta partie du 28 décembre** est gardée à côté, dans `partie-du-28-decembre`. Pour la reprendre, jeu fermé : mets de côté le dossier
  `save` et `save_secure_value_4096.bin` s'il existe, puis remets ceux de ce dossier à leur place.

## Un seul écran

| Situation | Écran du bas |
|---|---|
| Exploration | Mini-carte en haut à droite. La toucher l'agrandit, toucher à côté la réduit |
| Scène, film | Caché |
| Yo-kai Pad | Les deux écrans côte à côte |
| Autre menu sans rien en haut | En grand |
| Combat, résultat, question « oui / non » | Commandes en bas à droite |

**Stick droit** : bas = écran du bas en grand, haut = le cacher, gauche ou droite = autre disposition pour cette situation, retenue
ensuite. **SELECT + stick droit vers le haut** : image du haut deux fois plus fine, sans doute plus lente ; vers le bas pour revenir.

Le projet YKW3-PC-Releases ne publie que des programmes, sans code ni image. Je ne les ai pas téléchargés : je me suis inspiré de ses
notes de version.

## Vitesse

Hier soir, une image de la rue demandait environ 48 ms de calcul. Il en faut moins de 33 pour atteindre 30 images par seconde.

| Changement | Effet, mesuré sur PC |
|---|---|
| Le dessin se fait sur un autre cœur pendant que le jeu continue | 12,7 à 16,5 images par seconde quand le dessin est lent |
| Code du jeu traduit plus finement | 35 % plus petit pour les fonctions les plus appelées, 31 % en tout |
| Formes qui ne changent pas gardées dans la puce | 96 à 100 % des dessins de la rue |
| Flou au début des combats calculé par la puce | Environ 100 images par combat qui repassaient entièrement par le processeur |
| Son mélangé plus vite | Un quart de temps en moins, résultat identique au bit près |

J'en attends un gain net, peut-être proche de 30 dans la rue. **C'est une estimation** : seul ton essai le dira.

## Artefacts graphiques

- **Corrigé** : l'éclairage prenait parfois le chemin long entre deux points d'une surface, d'où des points brillants au bord des
  silhouettes.
- **Ajouté** : le flou d'écran au début des combats, que le jeu demande et qui n'apparaissait pas.
- **Netteté** : l'agrandissement garde des pixels nets au lieu de tout flouter.
- Comparée au rendu de référence sur PC, l'image diffère sur moins de 1 % des pixels, presque tous isolés, dans la rue, un donjon et
  des combats.
- Je n'ai pas pu voir ceux que tu as remarqués : tes vidéos ne les montrent pas assez. **Une photo de chacun m'aiderait.**

## Ce qui est vérifié, et où

| Quoi | Sur PC | Sur ta Vita |
|---|---|---|
| Décors complets autour de la maison | Oui | **Oui, hier à 23 h 19** |
| Sauvegarde du jeu fini, trois parties | Oui | Non |
| Un seul écran, tactile, menus | Oui | Non |
| Combats : reconnus, sans plantage | Oui, 33 passages en combat | Non |
| Dessin sur un autre cœur, code allégé | Oui, 4 parcours de 25 minutes, puis 4 de 15 avec la version finale, sans plantage ni blocage | Non |
| Vitesse | Indices seulement | Non |

Un défaut trouvé grâce aux combats : leurs commandes seraient apparues en tout petit, à la place de la mini-carte. C'est corrigé.

## Ce qui reste

1. Mesurer la vraie vitesse sur la console, dans la rue puis en combat.
2. Tes artefacts, dès que j'en ai une photo.
3. Les chargements figent encore l'image.
4. Le multijoueur n'est pas porté.

## Commits et fichiers

Branche `vita-port`, sur ton PC seulement : rien n'a été envoyé en ligne. Chaque étape compile, et le dépôt se
construit aussi de zéro. Ce rapport est dans le dernier commit.

| Commit | Heure | Contenu |
|---|---|---|
| `25cacdf` | 23 h 27 | Le portage Vita tel qu'il était hier soir |
| `9d1a4cf` | 23 h 27 | Décors manquants : le jeu continue pendant les lectures |
| `c327abe` | 23 h 39 | Affichage sur un seul écran |
| `8ff6ceb` | 00 h 01 | Éclairage au bord des silhouettes |
| `d07b4fe` | 00 h 07 | Programmes graphiques gardés et préparés d'avance |
| `e56fb1e` | 00 h 15 | Netteté, et option d'image deux fois plus fine |
| `2908a9a` | 01 h 04 | Code du jeu : accès à la mémoire plus courts |
| `cb59b2c` | 01 h 04 | Son mélangé plus vite |
| `0292235` | 01 h 04 | Formes gardées dans la puce, fonctions rangées, cœurs |
| `53d1804` | 01 h 31 | Dessin à côté du jeu ; notes sur la sauvegarde |
| `706423d` | 02 h 04 | Commandes de combat et questions en grand |
| `360e1cf` | 02 h 28 | Code du jeu : drapeaux suivis dans tout le programme |
| `473ca34` | 03 h 19 | Première version de ce rapport |
| `5f114bc` | 04 h 02 | Flou du début des combats calculé par la puce |

Fichiers modifiés dans le code d'origine :

- `runtime/include/recomp.h`, `runtime/src/dump.*`, `runtime/src/log.*`
- `runtime/src/kernel/kernel.*`, `kernel/svc.cpp`, `hle/fs.cpp`, `hle/gsp.cpp`
- `runtime/src/audio/dsp_hle.cpp`, `video/pica.*`, `video/raster.cpp`, `video/transfer.cpp`, `video/internal.h`
- `tools/recomp/src/emit.rs`

Tout le reste est dans le dossier `vita/`. Les détails techniques sont dans `PORT_NOTES.md`.

Ce rapport devait être un Google Doc : mon accès permet seulement de modifier un document qui existe déjà, pas d'en créer un.
