# 2. Flashing and building

[Version française plus bas](#2-flashage-et-compilation)

The supplied firmware is suitable if you have the [tested hardware](../README.md#tested-hardware). You only need to build it to change a setting, such as the force or the buttons.

## Flashing

1. Download [`ps5-adapter-gpro-0.2.5.uf2`](../uf2/ps5-adapter-gpro-0.2.5.uf2) ("Download raw file" button).
2. Unplug the board from the PS5 and everything else.
3. Hold the board's **BOOT** button and plug it into the PC over USB-C.
4. Release BOOT. A drive named `RP2350` appears.
5. Copy the `.uf2` file onto it. The drive disappears and the board restarts: you are done.

A wrong file does not damage the board: BOOT mode always remains available, so just try again.

> This firmware sends up to 60 % of the base's force. For a first test, lower the force in SimPro Manager, or build with `CFG_GPRO_STRENGTH_PERCENT` set to 30.

Next: [Usage](3-usage.md).

## Building

### 1. Install the basic tools

**Windows**, in PowerShell:

```powershell
winget install Git.Git
winget install Python.Python.3.13
winget install BrechtSanders.WinLibs.POSIX.UCRT
```

Then close and reopen the terminal.

**Linux (Debian, Ubuntu)**:

```sh
sudo apt install build-essential git curl python3-venv libusb-1.0-0-dev pkg-config
```

**macOS**: `xcode-select --install`, then `brew install libusb pkgconf`.

### 2. Get the repository

On Windows, put it in a folder **without spaces or accented characters**, otherwise the ARM compiler fails.

```bat
git clone https://github.com/zaytar68/PSMagic.git C:\PSMagic
cd C:\PSMagic
```

To put it elsewhere, point `PS5_ADAPTER_TOOLS` (tools) and `PS5_ADAPTER_BUILD` (build output) to folders without spaces or accents, such as `C:\ps5-tools` and `C:\ps5-build`.

### 3. Install the compiler and libraries

```bat
py firmware\scripts\setup.py
```

On Linux and macOS: `python3 firmware/scripts/setup.py`. Do this once, with an internet connection. Everything is installed inside `firmware/`, at the exact versions listed in `firmware/deps.lock`.

### 4. Adjust the settings

They are in `firmware/config/adapter_config.h`.

| Setting | Value | Purpose |
| --- | --- | --- |
| `CFG_GPRO_STRENGTH_PERCENT` | 60 | maximum force sent to the base, in % of what it can deliver |
| `CFG_GPRO_TF_GAIN_PERCENT` | 150 | TrueForce vibration level, 0 to turn it off |
| `CFG_GPRO_TF_LIMIT_PERCENT` | 20 | maximum share of the vibrations |
| `CFG_GPRO_FFB_INVERT` | 0 | set to 1 if the wheel pushes away from centre instead of returning to it |
| `CFG_BASE_ROTATION_DEGREES` | 900 | must match the rotation set in SimPro Manager |
| `CFG_GPRO_REV_LEDS` | 1 | rev lights, 0 to send nothing to the wheel |
| `CFG_LED_BRIGHTNESS_PERCENT` | 3 | brightness of the board's LED |
| `CFG_BASE_THROTTLE_AXIS`, `_BRAKE_`, `_CLUTCH_` | Y, Z, Rx | axis of each pedal plugged into the base |
| `CFG_BUTTON_MAP`, `CFG_BUTTON_MAP_330` | | buttons of the GT Neo and of the 330 mm wheel |

### 5. Build

```bat
py firmware\scripts\build.py
```

The tests run first, then the build. The file to flash is `firmware\dist\ps5-adapter-gpro-0.2.5.uf2`.

The other files in that folder (`console`, `console-noffb` and `bench`) present the older G29 wheel, without TrueForce. They are no longer maintained here.

---

# 2. Flashage et compilation

Le firmware fourni convient si vous avez le même matériel que celui du [tableau](../README.md#matériel-testé). Compilez seulement pour changer un réglage, comme la force ou les touches.

## Flasher

1. Téléchargez [`ps5-adapter-gpro-0.2.5.uf2`](../uf2/ps5-adapter-gpro-0.2.5.uf2) (bouton « Download raw file »).
2. Débranchez la carte de la PS5 et de tout le reste.
3. Maintenez le bouton **BOOT** de la carte et branchez-la au PC en USB-C.
4. Relâchez BOOT. Un lecteur nommé `RP2350` apparaît.
5. Copiez-y le fichier `.uf2`. Le lecteur disparaît et la carte redémarre : c'est terminé.

Un mauvais fichier n'abîme pas la carte : le mode BOOT reste accessible, il suffit de recommencer.

> Ce firmware envoie jusqu'à 60 % de la force de la base. Pour un premier essai, baissez la force dans SimPro Manager, ou compilez avec `CFG_GPRO_STRENGTH_PERCENT` à 30.

Suite : [Utilisation](3-usage.md#3-utilisation).

## Compiler

### 1. Installer les programmes de base

**Windows**, dans PowerShell :

```powershell
winget install Git.Git
winget install Python.Python.3.13
winget install BrechtSanders.WinLibs.POSIX.UCRT
```

Fermez puis rouvrez le terminal ensuite.

**Linux (Debian, Ubuntu)** :

```sh
sudo apt install build-essential git curl python3-venv libusb-1.0-0-dev pkg-config
```

**macOS** : `xcode-select --install`, puis `brew install libusb pkgconf`.

### 2. Récupérer le dépôt

Sous Windows, placez-le dans un dossier **sans espace ni accent**. Le compilateur ARM échoue sinon.

```bat
git clone https://github.com/zaytar68/PSMagic.git C:\PSMagic
cd C:\PSMagic
```

Pour le mettre ailleurs, définissez `PS5_ADAPTER_TOOLS` (outils) et `PS5_ADAPTER_BUILD` (compilation) vers des dossiers sans espace ni accent, comme `C:\ps5-tools` et `C:\ps5-build`.

### 3. Installer le compilateur et les bibliothèques

```bat
py firmware\scripts\setup.py
```

Sous Linux et macOS : `python3 firmware/scripts/setup.py`. À faire une seule fois, avec une connexion internet. Tout s'installe dans `firmware/`, aux versions exactes de `firmware/deps.lock`.

### 4. Régler

Les réglages sont dans `firmware/config/adapter_config.h`.

| Réglage | Valeur | Rôle |
| --- | --- | --- |
| `CFG_GPRO_STRENGTH_PERCENT` | 60 | force maximale envoyée à la base, en % de ce qu'elle peut fournir |
| `CFG_GPRO_TF_GAIN_PERCENT` | 150 | niveau des vibrations TrueForce, 0 pour les couper |
| `CFG_GPRO_TF_LIMIT_PERCENT` | 20 | part maximale des vibrations |
| `CFG_GPRO_FFB_INVERT` | 0 | passer à 1 si le volant s'éloigne du centre au lieu d'y revenir |
| `CFG_BASE_ROTATION_DEGREES` | 900 | doit être égal à la rotation réglée dans SimPro Manager |
| `CFG_GPRO_REV_LEDS` | 1 | LED du compte-tours, 0 pour ne rien envoyer au volant |
| `CFG_LED_BRIGHTNESS_PERCENT` | 3 | luminosité de la LED de la carte |
| `CFG_BASE_THROTTLE_AXIS`, `_BRAKE_`, `_CLUTCH_` | Y, Z, Rx | axe de chaque pédale branchée sur la base |
| `CFG_BUTTON_MAP`, `CFG_BUTTON_MAP_330` | | touches du GT Neo et du volant 330 mm |

### 5. Compiler

```bat
py firmware\scripts\build.py
```

Les tests se lancent d'abord, puis la compilation. Le fichier à flasher est `firmware\dist\ps5-adapter-gpro-0.2.5.uf2`.

Les autres fichiers du dossier (`console`, `console-noffb` et `bench`) présentent l'ancien volant G29, sans TrueForce. Ils ne sont plus suivis ici.
