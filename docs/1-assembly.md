# 1. Assembly

[Version française plus bas](#1-montage)

![Wiring diagram](wiring.svg)

## Parts

- **Waveshare RP2350-USB-A board.** The firmware is built for this model; another board requires code changes.
- **Hori Fighting Commander OCTA**, PS5/PS4/PC version. It signs the PS5's authentication requests. A DualSense or DualShock 4 will not work.
- **USB-A female socket** for the controller: a small breakout module, or a USB extension cable cut to keep the female end.
- **USB-C data cable** between the board and the PS5. Some cables only charge.
- **The base's original USB cable** and its power supply.
- Soldering iron, four short wires (under 10 cm if possible) and a multimeter.

## Wiring port B

The board's USB-A socket (port A) takes the base, with no soldering. You only need to add a second socket, port B, for the controller.

Work with the board unplugged, and follow the names printed on it:

| USB wire | Usual colour | Board pin |
| --- | --- | --- |
| D+ | green | **GP0** |
| D− | white | **GP1** |
| GND | black | **GND** |
| VBUS | red | **5V** |

The colours in a cut cable are not guaranteed: check each wire end to end with the multimeter.

The red wire is required, because this port powers the controller.

<img src="adapter.jpg" alt="The finished adapter" width="480">

*The finished adapter. Here, header pins are soldered to the board and the socket is connected with jumper wires. The wire colours in this photo differ from the table: follow the pin names.*

> The firmware identifies devices, not sockets, so the base and the controller can be swapped. If you connect the base to port B, do check 3 below first.

## Checks before connecting the PS5

1. **Board unplugged**, multimeter in continuity mode: no contact between 5V and GND, between GP0 and GP1, or between either of them and 5V or GND.
2. **Board plugged into the PC, nothing else connected**: about 5 V between red and black on port B, with the right polarity.
3. **Board unplugged, base connected to the board and switched on**: measure between 5V and GND on the board. The voltage must be close to 0 V. If you read about 5 V, the base is feeding power into the board: do not connect the PS5.

## A quirk of this board

According to [rp-wheel-bridge](https://github.com/ghj1214kr/rp-wheel-bridge), which uses the same board, a resistor (R13) makes the USB-A socket always look occupied. The board therefore cannot tell when a device is unplugged from it. In practice, **connect the base and the controller before powering the board**, and replug the board after any change.

Next: [Flashing and building](2-flashing-and-building.md).

---

# 1. Montage

Le [schéma de câblage](#1-assembly) est en haut de la page.

## Matériel

- **Carte Waveshare RP2350-USB-A.** Le firmware est compilé pour ce modèle : une autre carte demande de modifier le code.
- **Hori Fighting Commander OCTA**, version PS5/PS4/PC. Elle signe les demandes d'authentification de la PS5. Une DualSense ou une DualShock 4 ne convient pas.
- **Prise USB-A femelle** pour brancher la manette : un petit module à bornes, ou une rallonge USB coupée en gardant le côté femelle.
- **Câble USB-C de données** entre la carte et la PS5. Certains câbles ne font que la charge.
- **Câble USB d'origine de la base**, avec son alimentation.
- Fer à souder, quatre fils courts (moins de 10 cm si possible) et multimètre.

## Câbler le port B

La prise USB-A de la carte (port A) reçoit la base, sans soudure. Il reste à ajouter une deuxième prise, le port B, pour la manette.

Travaillez carte débranchée et suivez les noms imprimés sur la carte :

| Fil USB | Couleur habituelle | Broche de la carte |
| --- | --- | --- |
| D+ | vert | **GP0** |
| D− | blanc | **GP1** |
| GND | noir | **GND** |
| VBUS | rouge | **5V** |

Les couleurs d'un câble coupé ne sont pas garanties : vérifiez chaque fil au multimètre, d'un bout à l'autre.

Le fil rouge est nécessaire, car la manette est alimentée par ce port.

<img src="adapter.jpg" alt="L'adaptateur terminé" width="480">

*L'adaptateur terminé. Ici, des broches sont soudées sur la carte et la prise est reliée par des fils Dupont. Les couleurs des fils de la photo diffèrent du tableau : suivez les noms des broches.*

> Le firmware identifie les appareils, pas les prises : base et manette peuvent être inversées. Si vous branchez la base sur le port B, faites d'abord la vérification n° 3 ci-dessous.

## Vérifier avant de brancher la PS5

1. **Carte débranchée**, au multimètre en mode continuité : aucun contact entre 5V et GND, ni entre GP0 et GP1, ni entre l'un d'eux et 5V ou GND.
2. **Carte branchée au PC, rien d'autre** : environ 5 V entre le rouge et le noir du port B, dans le bon sens.
3. **Carte débranchée, base branchée sur la carte et allumée** : mesurez entre 5V et GND sur la carte. La tension doit être proche de 0 V. Si vous lisez environ 5 V, la base renvoie du courant dans la carte : ne branchez pas la PS5.

## Une particularité de la carte

D'après le projet [rp-wheel-bridge](https://github.com/ghj1214kr/rp-wheel-bridge), qui utilise la même carte, une résistance (R13) fait croire que la prise USB-A est toujours occupée. La carte ne voit donc pas qu'on débranche un appareil de cette prise. En pratique : **branchez la base et la manette avant d'alimenter la carte**, et rebranchez la carte après tout changement.

Suite : [Flashage et compilation](2-flashing-and-building.md#2-flashage-et-compilation).
