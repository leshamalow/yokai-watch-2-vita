# Rapport d'avancement - Port Yo-kai Watch 2 (Nuit 3)

Nuit du 30 au 31 décembre 2026.

## En bref

- **Le combat ne quitte plus l'écran.** Âmultime, purification, objets et pause s'affichent par-dessus la scène. Le retour de l'écran du bas en fin de charge est corrigé.
- **La barre de vie des boss n'est plus couverte** : contre un boss, tout le panneau passe à droite.
- **Le menu Pause s'affiche enfin**, au milieu de l'écran. Dans la rue, il était ouvert mais invisible.
- **Nouvelle icône et nouveaux visuels** faits avec ton image.
- **Choix de la langue au premier lancement**, sept langues.
- **Le dépôt GitHub est prêt mais pas créé** : GitHub CLI n'est pas installé sur ton PC. Quatre commandes suffisent, plus bas.
- **Le VPK n'est pas dans la Release, exprès** : il contient le code du jeu. L'explication est plus bas.
  **Dépassé depuis le 31 décembre au matin** : le VPK ne contient plus rien du jeu et peut être joint. La commande du point 4 est à jour.
- **Rien de cette nuit n'a encore tourné sur ta Vita.** Vérifié sur PC, avec une copie de ta sauvegarde d'hier.

## À faire ce matin

1. Dans VitaShell, installe `ux0:/yw2_eur.vpk` par-dessus l'ancienne version. Tes sauvegardes restent en place.
2. Lance le jeu et **choisis ta langue** (haut / bas puis Rond, ou le doigt).
3. Teste dans l'ordre ci-dessous, puis rouvre le FTP et dis-le-moi : je lirai le journal.

| À tester | Ce que tu dois voir |
|---|---|
| **START dans la rue** | Une fenêtre au milieu, deux réponses. La seconde demande confirmation, puis ramène au titre |
| **Un boss** | Le panneau passe à droite, la barre de vie à gauche est dégagée |
| **Purifier** | Le cadran sur le côté, du choix jusqu'au résultat |
| Âmultime | Le cadran reste jusqu'à la fin de la charge, sans éclair de l'écran du bas |
| Objets en combat | La liste dans un panneau, le combat derrière |
| START en combat | Trois réponses au milieu |
| L'icône et la page du jeu dans le menu de la Vita | Tes visuels. Si l'ancienne icône reste, redémarre la console |

| Si... | Alors |
|---|---|
| Le jeu ne démarre pas, ou pire qu'avant | Installe `ux0:/yw2_eur-nuit2.vpk`, la version que tu avais hier |
| Le panneau reste à gauche contre un boss | Mets `orders=right` dans `ux0:data/clockwork/layouts.txt` |
| Un écran a l'air vide ou bloqué | **SELECT** montre toujours l'écran du bas. Envoie-moi une photo |

## 1. Combat et pause

J'ai lu sur ta console le journal de ta partie d'hier soir : 17 retours de l'écran du bas en combat. Je les ai refaits sur PC avec un pilote qui se bat tout seul.

| Ce que tu voyais | Pourquoi | Maintenant |
|---|---|---|
| L'écran du bas revient en fin de charge de l'Âmultime | Le jeu affiche le résultat pendant 3 secondes par-dessus la roue. Je ne reconnaissais plus le mini-jeu | Le cadran reste jusqu'au bout. **Vu dans le vrai jeu**, plusieurs Âmultimes complets |
| Purifier bascule sur l'écran du bas | Le mini-jeu arrive par-dessus la roue, et je le prenais pour un menu inconnu | Même cadran que l'Âmultime. **Pas revu dans le vrai jeu** : aucun allié n'a été envoûté pendant les combats du pilote, et Purifier reste alors grisé. Si son mini-jeu était dessiné autrement, il s'ouvrirait dans le panneau, jamais en plein écran |
| L'écran du bas entier pour les objets | C'était prévu ainsi | Un panneau posé sur le combat, tout y est tactile |
| L'écran du bas quand un combat est perdu ou gagné | La roue sans ses ordres passait pour un écran inconnu | Le combat seul |
| Pause en combat, pause dans la rue | Le jeu dessine cette fenêtre autrement que les autres questions | Au milieu : trois réponses en combat, deux dans la rue. Croix directionnelle, Rond, Croix et doigt. **Rejoué dans le vrai jeu**, au doigt |
| « Retour à l'écran titre » ne semblait rien faire | Le jeu demande une confirmation dans une autre fenêtre, invisible elle aussi | La confirmation s'affiche. « Non » est choisi d'office, comme sur la 3DS. **Rejoué au doigt jusqu'à l'écran titre** |

**Trois défauts que tu n'avais pas signalés**, trouvés en laissant les pilotes jouer plus d'une heure :
- **Un combat qui ne démarrait pas** : quand on touche un ennemi en marchant, le stick est encore penché à l'ouverture du combat. Le curseur glissait sur « Cible », et Rond ne lançait plus « En avant ! ». Corrigé.
- **Des questions invisibles après un combat** (donner un surnom à un nouvel ami) : corrigé, **revu dans le vrai jeu**.
- Un éclair du panneau d'objets en fin de combat : corrigé.

**Le panneau d'actions.** Il était déjà à gauche, et la barre des boss est elle aussi à gauche, en vertical : c'est pour cela qu'il la couvrait. J'ai donc choisi :
- à gauche en combat normal, comme tu l'as demandé ;
- **à droite dès que la barre d'un boss apparaît**, avec le cadran des mini-jeux, les objets et toutes les zones tactiles ;
- Pause et vitesse x2, qui étaient en haut à droite, sont maintenant autour du bouton M0.

Pour garder toujours le même côté : `orders=left` ou `orders=right` dans `ux0:data/clockwork/layouts.txt`.
**Je n'ai pas pu atteindre un boss sur PC.** La barre est reconnue à sa forme et à sa place, mesurées sur des images du jeu 3DS. Si le panneau reste à gauche contre un boss, mets
`orders=right` et envoie-moi le journal : il note ce qu'il voit à cet endroit.

## 2. Icône et visuels

- `icon0` (128 x 128), `pic0` (960 x 544), `bg0` (840 x 500) et `startup` (280 x 158), en PNG 8 bits indexé, tirés de l'image de ton message (le chemin n'était pas rempli).
- Ils sont dans le VPK, relus dedans. Les fichiers sont dans `clockwork-build\visuels`.
- **Ils ne sont pas dans le dépôt** : cette image appartient à LEVEL-5, et tu demandais qu'aucun élément protégé n'y soit. Le dépôt garde les visuels que j'avais dessinés ;
  `CMakeLists.txt` prend les tiens avec `-DCLOCKWORK_ART=<dossier>`.

## 3. Langue

- Au premier lancement, un écran demande la langue : anglais, français, allemand, espagnol, italien, néerlandais, russe. Celle de la Vita est déjà choisie.
- **Pour changer : garder SELECT enfoncé pendant le lancement.** Ta partie n'est pas touchée.
- Le choix est dans `ux0:data/clockwork/lang.txt` (`fr`, `en`..., ou `auto`, ou `ask`). C'est expliqué dans le README.
- Vérifié sur PC : les sept langues donnent des textes différents dans le jeu. L'écran de choix est vérifié à part, pas encore vu sur console.

## 4. GitHub

Le dépôt à publier est dans **`C:\Users\malo\yokai-watch-2-vita`**, branche `main`, avec tout l'historique.

Contrôle légal, sur les 254 fichiers et tout l'historique : aucune ROM, aucun morceau du jeu, aucune sauvegarde, aucune adresse e-mail à toi. `.gitignore` bloque tous ces types de fichiers.
Les commits sont signés « malo ». Les automatismes GitHub de la version PC, qui publiaient à chaque envoi, sont coupés.

**À exécuter, une commande à la fois** (la deuxième ouvre ton navigateur pour te connecter ; rouvre PowerShell après la première) :

```powershell
winget install --id GitHub.cli
```
```powershell
gh auth login
```
```powershell
cd C:\Users\malo\yokai-watch-2-vita; gh repo create yokai-watch-2-vita --private --source . --remote origin --push
```
```powershell
gh release create beta-1 --draft --prerelease --title "Bêta 1" --notes-file vita\RELEASE_NOTES.md --target main "$HOME\clockwork-build\yw2_eur.vpk"
```

Le dépôt sera **privé** et la Release en brouillon. Rien n'est public tant que tu ne le changes pas toi-même.

**Pourquoi le VPK n'y était pas cette nuit-là.** Il contenait tout le code de *Yo-kai Watch 2*, traduit, et l'image de LEVEL-5. Le joindre à une bêta que tu veux ouvrir, ce serait distribuer le jeu : le
contraire de ta consigne « aucun élément protégé », et la meilleure façon de faire fermer le dépôt. Clockwork procède de la même manière. À la place, chaque testeur fabrique le sien
avec sa cartouche, en une commande (`vita\build_game.ps1`). Vérifié cette nuit : un VPK complet a été fabriqué à partir du dépôt et de ton dump. J'y ai ajouté trois fichiers facultatifs que les testeurs n'auront pas : tes visuels, la liste des programmes graphiques et l'ordre des fonctions. Sans eux le jeu marche, mais les premières parties peuvent être moins fluides.

## 5. Ce que ta console a mesuré hier soir

La version d'hier (celle de 3 h) a tourné 20 minutes :

- 28 à 30 images par seconde dans la rue, 30 dans les menus et les résultats, 24 à 30 en combat. Les plus gros combats descendent à 640 x 368.
- Les blocages : 126 programmes graphiques compilés à part, aucun n'a arrêté le jeu. Il reste des images à 60-70 ms en combat, et 0,3 à 0,9 s de chargement au démarrage.
- Processeur demandé : 265 MHz en moyenne dans les menus et à l'arrêt, 444 en jeu. Un plugin de ta console affiche 500 MHz quoi que le jeu demande : si c'est voulu, c'est lui qui
  décide de la batterie. La console était branchée, donc la consommation n'est pas mesurable.

## Commits de la nuit

| Commit | Contenu |
|---|---|
| `18fc10f` | Combat sans écran du bas, pause en fenêtre |
| `9afc8d0` | Choix de la langue |
| `c3e4d82` | Visuels du joueur pour le menu de la Vita |
| `1ed7a68` | Fin de charge dans le cadran ; pause et vitesse près du bouton M0 |
| `cb93ef6` | README, `.gitignore`, note de version |
| `708f25d` | La langue choisie reste affichée pendant le chargement |
| `23579de` | Barre de vie des boss dégagée |
| `4ded100` | Outil d'essai et notes |
| `9257049` | README et outil d'essai |
| `2f3fc3f` | Fenêtre de confirmation |
| `385f925` | Notes |
| `21026c8` | Confirmation au doigt |
| `05179de` | Plus d'éclair du panneau en fin de combat |
| `f5d28b8` | Notes |
| `1791c63` | Modèle LiveArea identique sur tous les PC |
| `4259dad` | Rapport, première version |
| `1cc7153` | Écran du bas relevé dans toutes les scènes |
| `b106f7b` | Début de combat stick penché |
| `fca7e87` | Notes |
| `74aa86a` | Questions après un combat |
| `a2ed1a4` | La fenêtre se retire après la réponse |
| `0961db3` | Notes |

Plus la version finale de ce rapport.

## Ce qui n'est pas fait ou pas vérifié

- **Dépôt et Release GitHub : pas créés.** GitHub CLI n'est pas installé, et la connexion demande ton compte. Les commandes sont au point 4.
- **La purification** n'a pas pu être rejouée sur PC. Commence tes essais par elle.
- **Aucun boss** atteint sur PC : le passage à droite est vérifié sur une barre inventée aux bonnes dimensions.
- **L'écran de langue, l'icône et la page LiveArea** n'ont pas encore été vus sur la console.
- **La batterie** n'est pas mesurée : la console était en charge.
- L'histoire n'a pas été jouée jusqu'au bout. Le multijoueur n'est pas porté.

## Fichiers

- **VPK final** : `C:\Users\malo\clockwork-build\yw2_eur.vpk` (11,1 Mo). Le même est sur ta carte, relu et identique : `ux0:/yw2_eur.vpk`.
- **Version d'hier, en secours** : `ux0:/yw2_eur-nuit2.vpk`, et `yw2_eur-nuit2.vpk` dans `clockwork-build`.
- **Dépôt à publier** : `C:\Users\malo\yokai-watch-2-vita`.
- **Visuels** : `C:\Users\malo\clockwork-build\visuels`.
- **Détails techniques** : `PORT_NOTES.md`, sections « Combat sans l'écran du bas » et « Langue du jeu ».
- Avant de rendre le dépôt public : les fichiers `RAPPORT_*.md` y sont, avec des chemins de ton PC. Supprime-les si tu ne veux pas les montrer.
