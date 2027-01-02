# PSMagic

[Version française plus bas](#psmagic-en-français)

PSMagic is a small do-it-yourself USB adapter that lets you use a **Simagic Alpha Evo Pro** wheelbase with **Gran Turismo 7** on a **PS5**. The console sees a Logitech G PRO wheel, and the bridge translates in both directions.

**Version 1.0** (2 January 2027), with firmware 0.2.5.

<img src="docs/adapter.jpg" alt="The finished adapter: RP2350 board and second USB-A socket" width="420">

*The finished adapter: the RP2350 board, plus a second USB socket for the controller.*

## What works

Tested on a single setup, in January 2027:

- steering, pedals plugged into the base, and buttons;
- force feedback and TrueForce vibrations, capped at 60 % of the base's force;
- a button map for each wheel, selected automatically (GT Neo and 330 mm wheel);
- authentication: 40 signatures out of 40, over 38 minutes of play without a disconnection.

The wheel's rev lights are driven too, but how they look has not been checked on every wheel.

## Tested hardware

| Part | Model |
| --- | --- |
| Board | Waveshare RP2350-USB-A |
| Base | Simagic Alpha Evo Pro, USB ID `3670:0501` (its USB name is "SIMAGIC Alpha EVO Max") |
| Wheels | Simagic GT Neo and a 330 mm wheel |
| Pedals | Simagic P1000, plugged into the base |
| Authentication controller | Hori Fighting Commander OCTA, **in PS4 mode** |
| Game | Gran Turismo 7 on PS5 |

The code also recognises bases `3670:0502` and `0483:0522`, but they have not been tested. No other game has been tested.

## Quick start

1. Wire a second USB socket to the board: [assembly](docs/1-assembly.md).
2. Copy [`uf2/ps5-adapter-gpro-0.2.5.uf2`](uf2/ps5-adapter-gpro-0.2.5.uf2) to the board: [flashing](docs/2-flashing-and-building.md).
3. Connect the base and the controller, then the PS5, and press PS on the wheel: [usage](docs/3-usage.md).

To understand or modify the bridge, read [how it works](docs/4-how-it-works.md).

## Repository contents

| Folder | Contents |
| --- | --- |
| `uf2/` | ready-to-flash firmware |
| `firmware/` | source code and build scripts |
| `host-tools/` | PC tools: log reader, button mapping, authentication tests |
| `tests/` | automated tests, and a dummy Arduino controller for bench testing |
| `docs/` | documentation, in English then French |
| `licenses/` | licences of the projects used |

## Warnings

- A direct-drive base can injure you. Keep its power switch within reach and start with reduced force.
- You build this at your own risk: a wiring mistake can damage the board, the controller or the console.
- The bridge contains no Sony keys. It relays the PS5's requests to a licensed controller that you own. A console or game update may stop it from working.
- PSMagic is an independent project, not affiliated with Sony, Simagic, Logitech, Hori or Polyphony Digital. Trademarks belong to their owners.

## Credits and licences

This project is built on [**M4xiGitHub/ps5-wheel-adapter**](https://github.com/M4xiGitHub/ps5-wheel-adapter), whose code is reused and modified **with its author's permission**. M4xi has not chosen a licence for that code: to reuse it elsewhere, ask them.

It also owes a lot to [jfedor2/wheel-adapter](https://github.com/jfedor2/wheel-adapter) and to [ghj1214kr/rp-wheel-bridge](https://github.com/ghj1214kr/rp-wheel-bridge), whose capture of a real G PRO made force feedback possible.

Our own files are under the MIT licence. [LICENSES.md](LICENSES.md) gives the details, file by file and project by project.

If you want to thank me : https://fr.tipeee.com/psmagic

---

# PSMagic en français

PSMagic est un petit boîtier à fabriquer soi-même pour utiliser une base **Simagic Alpha Evo Pro** avec **Gran Turismo 7** sur **PS5**. La console voit un volant Logitech G PRO ; le pont traduit dans les deux sens.

**Version 1.0** (2 janvier 2027), avec le firmware 0.2.5.

<img src="docs/adapter.jpg" alt="L'adaptateur terminé : carte RP2350 et deuxième prise USB-A" width="420">

*L'adaptateur terminé : la carte RP2350 et une deuxième prise USB pour la manette.*

## Ce qui marche

Testé sur une seule installation, en janvier 2027 :

- direction, pédales branchées sur la base et boutons ;
- retour de force et vibrations TrueForce, limités à 60 % de la force de la base ;
- touches propres à chaque volant, choisies automatiquement (GT Neo et volant 330 mm) ;
- authentification : 40 signatures réussies sur 40, pendant 38 minutes de jeu sans coupure.

Les LED de compte-tours du volant sont pilotées elles aussi, mais leur rendu n'a pas été vérifié sur chaque volant.

## Matériel testé

| Élément | Modèle |
| --- | --- |
| Carte | Waveshare RP2350-USB-A |
| Base | Simagic Alpha Evo Pro, identifiant USB `3670:0501` (elle s’annonce en USB comme « SIMAGIC Alpha EVO Max ») |
| Volants | Simagic GT Neo et volant 330 mm |
| Pédales | Simagic P1000, branchées sur la base |
| Manette d'authentification | Hori Fighting Commander OCTA, **en mode PS4** |
| Jeu | Gran Turismo 7 sur PS5 |

Les bases `3670:0502` et `0483:0522` sont reconnues par le code, mais n'ont pas été essayées. Aucun autre jeu n'a été essayé.

## Documentation

1. [Montage](docs/1-assembly.md#1-montage) : le matériel, les soudures et les vérifications.
2. [Flashage et compilation](docs/2-flashing-and-building.md#2-flashage-et-compilation) : mettre le firmware sur la carte, ou le compiler avec vos réglages.
3. [Utilisation](docs/3-usage.md#3-utilisation) : branchement, réglages de SimPro Manager et de GT7, touches, dépannage.
4. [Fonctionnement](docs/4-how-it-works.md#4-fonctionnement) : ce que fait le pont, pour qui veut le modifier.

## En bref

1. Câblez une deuxième prise USB sur la carte : [montage](docs/1-assembly.md#1-montage).
2. Copiez [`uf2/ps5-adapter-gpro-0.2.5.uf2`](uf2/ps5-adapter-gpro-0.2.5.uf2) sur la carte : [flashage](docs/2-flashing-and-building.md#2-flashage-et-compilation).
3. Branchez la base et la manette, puis la PS5, et appuyez sur PS au volant : [utilisation](docs/3-usage.md#3-utilisation).

## Contenu du dépôt

| Dossier | Contenu |
| --- | --- |
| `uf2/` | firmware prêt à flasher |
| `firmware/` | code source et scripts de compilation |
| `host-tools/` | outils PC : lecture du journal, relevé des touches, tests d'authentification |
| `tests/` | tests automatiques, et un faux contrôleur Arduino pour le banc d'essai |
| `docs/` | documentation, en anglais puis en français |
| `licenses/` | licences des projets utilisés |

## Avertissements

- Une base à entraînement direct peut blesser. Gardez l'interrupteur de la base à portée de main et commencez avec une force réduite.
- Le montage se fait à vos risques : une erreur de câblage peut abîmer la carte, la manette ou la console.
- Le pont ne contient aucune clé de Sony. Il relaie les demandes de la PS5 à une manette sous licence que vous possédez. Une mise à jour de la console ou du jeu peut l'empêcher de fonctionner.
- PSMagic est un projet indépendant, sans lien avec Sony, Simagic, Logitech, Hori ou Polyphony Digital. Les marques appartiennent à leurs propriétaires.

## Crédits et licences

Ce projet est construit sur [**M4xiGitHub/ps5-wheel-adapter**](https://github.com/M4xiGitHub/ps5-wheel-adapter), dont le code est repris et modifié **avec l'accord de son auteur**. M4xi n'a pas choisi de licence pour ce code : pour le réutiliser ailleurs, demandez-lui.

Il doit aussi beaucoup à [jfedor2/wheel-adapter](https://github.com/jfedor2/wheel-adapter) et à [ghj1214kr/rp-wheel-bridge](https://github.com/ghj1214kr/rp-wheel-bridge), dont la capture d'un vrai G PRO a rendu le retour de force possible.

Nos propres fichiers sont sous licence MIT. Le détail, fichier par fichier et projet par projet, est dans [LICENSES.md](LICENSES.md#licences-et-origine-du-code).

Si vous voulez me remercier : https://fr.tipeee.com/psmagic
