# Doing it all by hand

*[Français plus bas](#tout-faire-à-la-main)*

The [README](../README.md#install) offers a Windows tool that does all of this. This page is for those who prefer commands, or who want to change the port.

**You need**: a PS Vita with HENkaku or Ensō, VitaShell and Sony's shader compiler (`libshacccg.suprx`, which the ShaRKBR33D homebrew installs from your own
console); 4 GB free on the card; your cartridge, copied with GodMode9 and **decrypted** (`.3ds`); a Windows PC with
[VitaSDK](https://vitasdk.org), [Rust](https://rustup.rs) (which asks for Visual Studio's Build Tools), CMake 3.24 or later and Ninja.

On the console, everything of yours goes in one folder:

```
ux0:data/ykw2/
    rom/
        yw2_eur.3ds      your cartridge's copy, whole or in parts (.000, .001...); any name will do
        yw2_eur.suprx    the code of that version, made on your PC from that copy
        programs.bin     optional: graphics programs to prepare in advance
    config.txt           your settings, the language among them
    games/               your saves
    log.txt              the log of the last session
```

1. **Install the application** (`yokai-watch-2-vita.vpk`, 1.2 MB) with VitaShell. It is the same for every version of the game. To make it yourself, without a dump, in two minutes:

   ```powershell
   powershell -ExecutionPolicy Bypass -File vita\build_game.ps1 -ApplicationOnly -VitaSdk "C:\vitasdk"
   ```
2. **Make the game's code** (20 to 30 minutes, once). The Vita has no compiler: this is done on a PC.

   ```powershell
   powershell -ExecutionPolicy Bypass -File vita\build_game.ps1 -Dump "D:\dumps\yw2.3ds" -VitaSdk "C:\vitasdk"
   ```

   The script recognises the version, reads the dump without changing it, and sends nothing. It writes `ykw2\rom\yw2_eur.suprx` (or another name, depending on the version) in
   `clockwork-build`, in your home folder, and makes the application again too.
3. **Copy both files** to `ux0:data/ykw2/rom/`. Over Wi-Fi, with VitaShell's FTP open; the dump is sent in parts, and resumes if it is cut off:

   ```powershell
   python vita\tools\send_dump.py <the Vita's IP> "D:\dumps\yw2.3ds" yw2_eur.3ds
   ```
   ```powershell
   python vita\tools\send_dump.py <the Vita's IP> "$HOME\clockwork-build\ykw2\rom\yw2_eur.suprx" yw2_eur.suprx
   ```
4. **Start the game.** It recognises your version and loads its code. If a file is missing, or the dump is encrypted, the screen says which and where it goes.

| Version | Code file |
|---|---|
| Psychic Specters: Europe, USA, Japan, Korea | `yw2_eur`, `yw2`, `yw2_jpn`, `yw2_kor` |
| Bony Spirits and Fleshy Souls: Europe, USA, Japan, Korea | `yw2bf_eur`, `yw2bf`, `yw2bf_jpn`, `yw2bf_kor` |

Bony Spirits and Fleshy Souls of one region have nearly the same code. If you have both, give them together for a single file:
`-Dump "bony.3ds" -Also "fleshy.3ds"`. With several copies on the card, the game takes the first one that has its code, or the one named by the `copy=` line of `config.txt`.

**If you already had a version** that kept everything in `ux0:data/clockwork`: the dump and the saves are found there, don't move anything. All that is missing is
`yw2_eur.suprx`, in `ux0:data/ykw2/rom/`.

## The Windows tool itself

`powershell -ExecutionPolicy Bypass -File vita\installer\build.ps1 -Vpk <the .vpk from -ApplicationOnly>` makes it, with the C# compiler that is in every Windows. `vita/tests/fake_vitashell.py` stands in for a Vita to try it.

---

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
