# Licences and origin of the code

[Version française plus bas](#licences-et-origine-du-code)

This repository combines code from several authors. **No single licence covers all of it.** Checked at the source on 1 January 2027.

## M4xi's code

The project is based on [M4xiGitHub/ps5-wheel-adapter](https://github.com/M4xiGitHub/ps5-wheel-adapter), commit `0591ecf`. Its README states that no licence has been chosen. The code is reused, modified and published here **with M4xi's permission**. That permission grants nothing to anyone else: to reuse the code, ask them.

This applies to every file in `firmware/`, `host-tools/` and `tests/` not listed below, and therefore to the firmware in `uf2/`.

## Our files: MIT licence

Text: [licenses/MIT-PSMagic.txt](licenses/MIT-PSMagic.txt).

- `firmware/src/gpro.c`, `gpro.h`, `gpro_desc.c`, `gpro_usb.c`
- `host-tools/rim_probe.py`, `host-tools/ps5_auth_sim.py`
- `tests/test_gpro.c`, `tests/arduino/`
- `docs/`, `README.md`, `LICENSES.md`

Our changes to M4xi's files are also offered under the MIT licence, which does not change the status of the original code.

## Code and data taken from other projects

| Project | Used here | Licence |
| --- | --- | --- |
| [jfedor2/wheel-adapter](https://github.com/jfedor2/wheel-adapter) | input report layout and authentication reply (`wheel_report.c`, `wheel_report.h`), through M4xi | [MIT](licenses/wheel-adapter-MIT.txt) |
| [ghj1214kr/rp-wheel-bridge](https://github.com/ghj1214kr/rp-wheel-bridge) | G PRO USB identity (`gpro_desc.c`, `gpro_usb.c`) | MIT or Apache-2.0, used under [MIT](licenses/rp-wheel-bridge-MIT.txt) |
| [raspberrypi/pico-sdk](https://github.com/raspberrypi/pico-sdk) | `pico_sdk_import.cmake`; linked into the `.uf2` | [BSD-3-Clause](licenses/pico-sdk-BSD-3-Clause.txt) |
| [TinyUSB, jfedor2's version](https://github.com/jfedor2/tinyusb) | excerpt in `firmware/patches/`; linked into the `.uf2` | [MIT](licenses/tinyusb-MIT.txt) |
| [Pico-PIO-USB, jfedor2's version](https://github.com/jfedor2/Pico-PIO-USB) | linked into the `.uf2` | [MIT](licenses/Pico-PIO-USB-MIT.txt) |
| newlib (the compiler's C library) | linked into the `.uf2` | [newlib licences](licenses/newlib.txt) |

These licences require their texts to stay with the code **and with the `.uf2` files**: if you redistribute a firmware, include the `licenses/` folder.

picotool (BSD-3-Clause) and the Arm GNU compiler (GPL, with an exception for compiled programs) are used for building and are not redistributed.

## Projects read, with no code taken

These projects helped us understand the protocols: report numbers, field order, expected values. None of their code is copied, so their licences do not apply to this repository.

| Project | Contribution | Licence |
| --- | --- | --- |
| [G PRO capture by ghj1214kr, discussion with carleo84-png](https://github.com/ghj1214kr/rp-wheel-bridge/issues/1) | values and format of the wheel's replies (`gpro.c`, `test_gpro.c`) | not stated |
| [JacKeTUs/simagic-ff](https://github.com/JacKeTUs/simagic-ff) | format of Simagic force commands | GPL-2.0 |
| [mescon/logitech-trueforce-linux-driver](https://github.com/mescon/logitech-trueforce-linux-driver) | format of TrueForce packets | GPL-2.0 |
| [goodgoodmaybebad/hid-center](https://github.com/goodgoodmaybebad/hid-center) | rev lights | GPL-3.0 or later |
| [proelio57/neo-simhub-bridge](https://github.com/proelio57/neo-simhub-bridge) | rev lights | CC BY-NC-SA 4.0 |
| [Sidyk/SIMAGIC-RF-Connection](https://github.com/Sidyk/SIMAGIC-RF-Connection) | rev lights | none |
| [bilgon32/ps5-wheel-adapter](https://github.com/bilgon32/ps5-wheel-adapter), [Pelsin/RP2040-DualSense-Mayflash-S5](https://github.com/Pelsin/RP2040-DualSense-Mayflash-S5) | read by M4xi, according to their notes | none |

---

# Licences et origine du code

Ce dépôt réunit du code de plusieurs auteurs. **Aucune licence unique ne couvre l'ensemble.** Vérification faite à la source le 1er janvier 2027.

## Code de M4xi

Base du projet : [M4xiGitHub/ps5-wheel-adapter](https://github.com/M4xiGitHub/ps5-wheel-adapter), commit `0591ecf`. Son README indique qu'aucune licence n'est choisie. Le code est repris, modifié et publié ici **avec l'accord de M4xi**. Cet accord ne donne aucun droit à d'autres personnes : pour le réutiliser, demandez-lui.

Cela concerne tous les fichiers de `firmware/`, `host-tools/` et `tests/` qui ne sont pas cités ci-dessous, et donc aussi le firmware de `uf2/`.

## Nos fichiers : licence MIT

Texte : [licenses/MIT-PSMagic.txt](licenses/MIT-PSMagic.txt).

- `firmware/src/gpro.c`, `gpro.h`, `gpro_desc.c`, `gpro_usb.c`
- `host-tools/rim_probe.py`, `host-tools/ps5_auth_sim.py`
- `tests/test_gpro.c`, `tests/arduino/`
- `docs/`, `README.md`, `LICENSES.md`

Nos modifications des fichiers de M4xi sont aussi proposées sous licence MIT, sans changer le statut du code d'origine.

## Code et données repris d'autres projets

| Projet | Repris ici | Licence |
| --- | --- | --- |
| [jfedor2/wheel-adapter](https://github.com/jfedor2/wheel-adapter) | format du rapport d'entrée et réponse d'authentification (`wheel_report.c`, `wheel_report.h`), via M4xi | [MIT](licenses/wheel-adapter-MIT.txt) |
| [ghj1214kr/rp-wheel-bridge](https://github.com/ghj1214kr/rp-wheel-bridge) | identité USB du G PRO (`gpro_desc.c`, `gpro_usb.c`) | MIT ou Apache-2.0, utilisé sous [MIT](licenses/rp-wheel-bridge-MIT.txt) |
| [raspberrypi/pico-sdk](https://github.com/raspberrypi/pico-sdk) | `pico_sdk_import.cmake` ; lié dans le `.uf2` | [BSD-3-Clause](licenses/pico-sdk-BSD-3-Clause.txt) |
| [TinyUSB, version de jfedor2](https://github.com/jfedor2/tinyusb) | extrait dans `firmware/patches/` ; lié dans le `.uf2` | [MIT](licenses/tinyusb-MIT.txt) |
| [Pico-PIO-USB, version de jfedor2](https://github.com/jfedor2/Pico-PIO-USB) | lié dans le `.uf2` | [MIT](licenses/Pico-PIO-USB-MIT.txt) |
| newlib (bibliothèque C du compilateur) | lié dans le `.uf2` | [licences de newlib](licenses/newlib.txt) |

Ces licences demandent de garder leurs textes avec le code **et avec les `.uf2`** : si vous redistribuez un firmware, joignez le dossier `licenses/`.

picotool (BSD-3-Clause) et le compilateur Arm GNU (GPL, avec exception pour les programmes compilés) servent à compiler et ne sont pas redistribués.

## Projets lus, sans code repris

Ces projets ont servi à comprendre les protocoles : numéros de rapports, ordre des champs, valeurs attendues. Aucun code n'en est copié, leurs licences ne s'appliquent donc pas à ce dépôt.

| Projet | Apport | Licence |
| --- | --- | --- |
| [Capture d'un G PRO par ghj1214kr, échanges avec carleo84-png](https://github.com/ghj1214kr/rp-wheel-bridge/issues/1) | valeurs et format des réponses du volant (`gpro.c`, `test_gpro.c`) | non précisée |
| [JacKeTUs/simagic-ff](https://github.com/JacKeTUs/simagic-ff) | format des commandes de force Simagic | GPL-2.0 |
| [mescon/logitech-trueforce-linux-driver](https://github.com/mescon/logitech-trueforce-linux-driver) | format des paquets TrueForce | GPL-2.0 |
| [goodgoodmaybebad/hid-center](https://github.com/goodgoodmaybebad/hid-center) | LED du compte-tours | GPL-3.0 ou ultérieure |
| [proelio57/neo-simhub-bridge](https://github.com/proelio57/neo-simhub-bridge) | LED du compte-tours | CC BY-NC-SA 4.0 |
| [Sidyk/SIMAGIC-RF-Connection](https://github.com/Sidyk/SIMAGIC-RF-Connection) | LED du compte-tours | aucune |
| [bilgon32/ps5-wheel-adapter](https://github.com/bilgon32/ps5-wheel-adapter), [Pelsin/RP2040-DualSense-Mayflash-S5](https://github.com/Pelsin/RP2040-DualSense-Mayflash-S5) | lus par M4xi, selon ses notes | aucune |
