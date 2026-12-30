# Rapport d'avancement - Port Yo-kai Watch 2 (Nuit 2)

Nuit du 29 au 30 décembre 2026.

## En bref

- **L'écran du bas ne revient plus sur les questions.** Les réponses s'affichent dans une fenêtre centrée au-dessus du dialogue, par-dessus la scène.
- **Plus de noir entre un choix et son menu.** La scène reste affichée, puis le menu arrive complet. Même chose à la sortie, et pour le Yo-kai Pad.
- **La cause des gros blocages est trouvée et corrigée** : la console compilait des programmes graphiques en pleine partie, 101 fois pendant ta session de minuit.
- **La console ne tourne plus à fond dans les menus** : les fréquences suivent la charge, et remontent aussitôt qu'il le faut.
- **Rien de tout cela n'a encore tourné sur ta Vita.** Je ne peux pas y lancer le jeu à distance. Tout est vérifié sur PC, avec ta sauvegarde de la boutique, et avec les mesures de ton
  journal de minuit.

## À faire ce matin

1. Dans VitaShell, installe `ux0:/yw2_eur.vpk` par-dessus l'ancienne version. Tes sauvegardes restent en place.
2. Ferme VitaShell et lance le jeu. **Au premier lancement seulement**, la console prépare 97 programmes en arrière-plan (la barre jaune en bas des menus). Pendant ce temps,
   un objet peut avoir des couleurs trop simples un court instant.
3. Teste dans l'ordre ci-dessous, puis rouvre le FTP de VitaShell et dis-le-moi : le journal me donnera les vraies mesures.

| À tester | Ce que tu dois voir |
|---|---|
| Parler à la vendeuse : Acheter / Vendre / Retour | Une fenêtre centrée au-dessus du texte, avec trois boutons. Croix directionnelle, Rond, Croix et le doigt marchent |
| Télémir : Oui / Non | La même fenêtre avec deux boutons. **Je n'ai pas pu la rejouer sur PC : commence par elle** |
| Choisir « Acheter » | La boutique reste à l'écran, puis le menu arrive d'un coup, sans noir ni éclair blanc |
| Quitter le menu | Le menu reste, puis la rue. Jamais l'écran du bas entier |
| Triangle : le Yo-kai Pad, et ses pages | Pareil, sans noir |
| Sauvegarder | Le journal à gauche, « Oui / Non » à droite. Avant, l'écran du bas revenait ici aussi |
| Ouvrir deux fois le même menu | La deuxième fois devrait être plus rapide |
| La rue, la loupe, un combat, le bouton Modèle Zéro | Comme avant, en plus régulier. La loupe et les combats n'ont pas encore été mesurés en 960 x 544 |
| Le son dans les menus | Propre. C'est ce qui souffrirait en premier si la fréquence était trop basse |

| Si... | Alors |
|---|---|
| Le son grésille ou une saccade revient dans les menus | Crée `ux0:data/clockwork/layouts.txt` avec la ligne `clocks=full` : tout reste au maximum, comme avant |
| Le jeu ne démarre pas ou l'image est abîmée | Installe `ux0:/yw2_eur-00h35.vpk`, la version que tu avais cette nuit |
| Une question ne montre pas ses réponses | **SELECT** montre toujours l'écran du bas. Envoie-moi une photo : c'est une fenêtre que je ne connais pas |

## Ce qui a été corrigé, et pourquoi ça arrivait

### 1. Le retour de l'écran du bas

- Une règle disait : « question = écran du bas ». Elle datait d'avant les menus côte à côte. Et les panneaux du HUD s'effaçaient dès que quelqu'un parlait, donc aussi quand il posait une question.
- Cette règle est corrigée pour toutes les questions : exploration, dialogue, loupe et combat.
- La fenêtre est reconnue à sa forme (un voile, un bandeau, des boutons), pas à la boutique elle-même. Elle marche donc pour les autres questions du même genre.
- Les messages sans réponse (la loupe) restent sur l'écran du haut. Rond, Croix ou un doigt les ferme.
- **L'écran de sauvegarde** avait le même défaut pour une autre raison : il n'a ni titre ni boutons, et je reconnaissais les menus à ça. Il passe maintenant côte à côte.
- **Pas rejoués : Télémir, Télémir de poche et l'arrêt d'une quête.** Je ne les ai pas atteints sur PC.
- L'écran du bas revenait aussi à la **sortie** des menus pendant 0,4 s. Corrigé.

### 2. Les écrans noirs et les blocages

J'ai refait ton « Acheter » sur PC et mesuré chaque image :

| Moment | Avant | Maintenant |
|---|---|---|
| Fondu et chargement | 0,54 s de noir | La scène reste affichée |
| Début du menu | 0,2 s d'un seul écran, puis 0,15 s mal assemblé (l'éclair blanc) | Rien avant que le menu soit complet |
| Sortie du menu | 0,5 s de noir, puis l'écran du bas | Le menu, puis la rue |

- **Le noir vient du jeu**, qui se couvre d'un voile pendant qu'il charge. **L'éclair blanc venait de moi** : le menu était assemblé avec des morceaux du menu précédent.
- Le chargement lui-même reste, environ une demi-seconde. Le menu n'est donc pas instantané : tu vois une image fixe au lieu du noir. Un vrai long chargement (plus de 2 s) redevient noir.
- **Les gros blocages** : le compilateur de la Vita refusait la façon dont mes programmes étaient écrits, donc tout ce que j'avais préparé à l'avance ne servait à rien. Il en compilait 101 pendant que tu
  jouais, de 0,1 à 0,7 s chacun. La rue tombait alors à 22-25 images par seconde, au lieu de 28 à 30.
- Ils sont maintenant écrits comme il faut, listés dans le VPK, et préparés à part. **Aucune image n'attend plus un programme.**
- La mémoire de la puce était pleine en fin de partie (0,5 Mo libre sur 76). La place se fait maintenant entre deux images.
- Les 12 derniers mégaoctets lus sur la carte restent en mémoire, pour ne pas relire le même menu.
- Le journal note désormais chaque image en retard de plus de 50 ms, avec ce qui a pris le temps.

### 3. La batterie

| Ce qui est affiché | Processeur (max. 444 MHz) | Puce graphique (max. 222) | Bus (max. 222) |
|---|---|---|---|
| Menu, écran-titre, film | 222 à 266 | 111 à 166 | 166 |
| Dialogue, question | 266 à 333 | 166 à 222 | 166 à 222 |
| Exploration, loupe, combat | 444, ou 333 si le lieu est léger | 222, ou 166 | 222 |
| Chargement, changement de scène, image en retard | 444 tout de suite | 222 | 222 |

- La netteté ne change pas : la taille des images se règle comme si la puce était toujours au maximum.
- **Attentes actives** : aucune boucle ne tournait à vide. Mais la bibliothèque réveillait sans arrêt une douzaine de fils en attente ; ils dorment maintenant vraiment.
- **Carte mémoire** : le journal s'écrit toutes les 8 s au lieu de deux à trois fois par seconde.
- La vitesse était déjà calée sur l'écran et sur les 30 images par seconde du jeu ; rien à changer.
- **Je ne peux pas te dire combien tu gagnes** : il faut le mesurer sur la console. Le journal note maintenant la charge en mAh toutes les 30 s.

## Contrôles faits

- Tests automatiques : questions, menus, transitions, fréquences, journal, lecture du dump (18 000 lectures au hasard, aucune différence).
- La préparation des programmes, qui n'existe que sur la console, a tourné 64 fois sur PC avec un faux compilateur et une fausse carte : aucun blocage, et 0,1 ms d'attente au plus.
- Vitesse de la rue sur PC, même trajet : la même à 1 h 13 et à 3 h (21 images par seconde avec l'outil de test, qui est plus lent que la Vita).
- Dessin : 100 sur 100 au contrôle de la puce ; dans la rue, 0,3 à 0,5 % d'écart avec le rendu de référence, comme avant.
- Parcours sur PC : boutique (acheter, vendre, retour, au doigt et aux boutons), sauvegarde sur une copie, Yo-kai Pad et cinq pages, loupe, deux combats jusqu'aux résultats.
- **Build complet, dans un dossier neuf** : 20 minutes, aucune erreur. Les dernières corrections y ont été ajoutées ensuite, sans erreur non plus.

## Fichiers

- **Dernier VPK, sur la carte** : `ux0:/yw2_eur.vpk` (11 229 368 octets, relu et identique). L'ancien est à côté : `ux0:/yw2_eur-00h35.vpk`.
- **Sur le PC** : `C:\Users\malo\clockwork-build\yw2_eur.vpk`
- **Code** : branche `vita-port`, sur ton PC seulement. Rien n'a été envoyé en ligne.
- **Google Doc** : pas créé. Le connecteur Google Docs sait lire et modifier un document, pas en créer un. Si tu en crées un vide et me donnes son lien, je le remplis.
- L'ancien dossier `ux0:data/clockwork/shaders/todo` ne sert plus ; tu peux l'effacer.

## Commits

| Commit | Heure | Sujet |
|---|---|---|
| `75b3a1e` | 01 h 04 | Questions par-dessus la scène |
| `1d3c0ec` | 01 h 16 | Aucune image n'attend un programme ; trace des retards |
| `cbdc530` | 01 h 34 | Pas de noir entre un choix et son menu, ni à la sortie |
| `d5c9c5c` | 01 h 36 | Les dernières lectures du dump restent en mémoire |
| `8532eee` | 01 h 44 | Fréquences selon la charge, vraies attentes, moins d'écritures |
| `b9f03a1` | 01 h 51 | Yo-kai Pad sans noir ; la carte n'est plus prise pour une question |
| `75cc920` | 01 h 58 | Les textures font de la place entre deux images |
| `a8559d0` | 02 h 05 | SELECT immédiat dans un menu, pages sans éclair |
| `553b006` | 02 h 09 | Compte des programmes ; mesures de la console dans les notes |
| `486d6c2` | 02 h 15 | Un texte sur fond noir garde son noir |
| `c59b51f` | 02 h 23 | L'écran-titre garde son fondu |
| `b06f46f` | 02 h 49 | Toutes les images d'un menu sont montrées |
| `3ddd5bc` | 03 h 01 | L'écran de sauvegarde côte à côte |

**Fichiers modifiés**, dans `vita/` :

- Questions et transitions : `src/hud.cpp`, `src/hud.h`, `src/layout.cpp`, `src/layout.h`, `src/gxm/observer.h`, `src/frontend_vita.cpp`
- Programmes et textures : `src/gxm/compiler.cpp`, `combiner.cpp`, `combiner.h`, `renderer.cpp`, `renderer.h`, `backend_gxm.cpp`, `device.cpp`, `device.h`, `tools/pack_programs.py`, `CMakeLists.txt`
- Batterie : `src/power.cpp` et `src/power.h` (nouveaux), `src/perf_vita.cpp`, `src/perf_vita.h`, `src/stdio_vita.cpp`, `src/main_vita.cpp`, `src/detail.cpp`, `src/detail.h`
- Lecture du dump : `src/big_file.cpp`, `src/big_file.h`
- Tests : `tests/hud_test.cpp`, `layout_test.cpp`, `power_test.cpp` (nouveau), `big_file_test.cpp`, `headless.cpp`, `backend_d3d11.cpp`, `run_layout_test.bat`, `shim/`
- À la racine : `PORT_NOTES.md` (tous les détails techniques) et ce rapport
