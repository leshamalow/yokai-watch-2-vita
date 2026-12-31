# Tout faire à la main

Le [README](../README.md#installer) propose un outil Windows qui fait tout ceci. Cette page est pour ceux qui préfèrent les commandes, ou qui veulent modifier le portage.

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

## L'outil Windows lui-même

`powershell -ExecutionPolicy Bypass -File vita\installer\build.ps1 -Vpk <le .vpk de -ApplicationOnly>` le fabrique, avec le compilateur C# présent dans tout Windows. `vita/tests/fake_vitashell.py` tient lieu de Vita pour l'essayer.
