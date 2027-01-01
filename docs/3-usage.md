# 3. Usage

[Version française plus bas](#3-utilisation)

## Once, on the PC

In SimPro Manager, with the base connected to the PC:

- set the base's rotation to **900°**;
- calibrate the pedals;
- for the first test, lower the base's force.

## Every session

The order matters.

1. Set the Hori OCTA controller to **PS4** mode.
2. Connect the base and the controller to the bridge. Switch the base on, wheel straight.
3. Connect the bridge to the PS5, then turn the console on.
4. Press the **PS button on the wheel** (see the button table). The PS5 only starts authentication after this press.
5. Start Gran Turismo 7. The wheel is recognised as a Logitech G PRO.

Do not unplug the controller afterwards: it signs a new request about every minute. Without it, the PS5 cuts the wheel off after about 8 minutes.

## In Gran Turismo 7

- Keep **vibration enabled for controller 1**. Without it, GT7 does not send TrueForce vibrations.
- Start with low force feedback, then increase it.
- Drive the first lap slowly, holding the wheel firmly. It must **return towards centre**. If it pushes away, switch the base off and change `CFG_GPRO_FFB_INVERT`.

**Emergency stop: the base's power switch.** Do not rely on unplugging USB.

## Buttons

The bridge recognises the attached wheel and selects its buttons. The numbers are those of the buttons reported by the base.

| PS5 button | GT Neo | 330 mm wheel |
| --- | --- | --- |
| PS | 6 | 1 |
| Cross | 10 | 4 |
| Circle | 9 | 3 |
| Triangle | 7 | 8 |
| Square | 4 | 7 |
| R1 (right paddle) | 13 | 13 |
| L1 (left paddle) | 14 | 14 |
| L2 | 17 | 6 |
| R2 | 23 | 2 |
| L3 | 38 | 17 |
| R3 | 37 | 23 |
| Options | 26 | 26 |
| Share | 18 | 18 |
| D-pad up, right, down, left | 29, 30, 28, 25 | 29, 30, 28, 25 |
| Dial + and − | 12 and 11 | 11 and 12 |
| Plus and Minus | 33 and 34 | 38 and 37 |

### Mapping the buttons of your wheel

`rim_probe.py` shows the number of each button. You need the [tools installed](2-flashing-and-building.md#building). Connect the base to the PC, close SimPro Manager, then run:

```bat
cd C:\PSMagic
firmware\.venv\Scripts\python host-tools\rim_probe.py
```

Its messages are in French. It compares two wheels: it asks you to attach the first, then the second, then the first again, and records the buttons of the second. For each function, press the matching control once, or press Enter to skip. It then prints a block to paste into `adapter_config.h`, and the byte that tells the two wheels apart (`CFG_RIM_ID_...`). It only reads, and writes nothing to the base.

An unknown wheel keeps the current buttons, which are those of the GT Neo at start-up.

## Board LED

| LED | Meaning |
| --- | --- |
| Fast blinking | the PS5 has not recognised the bridge yet |
| Double flash | bridge recognised, but no valid authentication controller |
| Slow blinking | authentication pending or in progress: press PS |
| Solid | authentication succeeded |

## Troubleshooting

| Problem | What to try |
| --- | --- |
| Constant fast blinking | Is it a USB-C data cable? Try another PS5 port. |
| Double flash | Is the OCTA in PS4 mode? Check the port B wiring, especially swapped D+ and D−. Then replug the bridge. |
| Endless slow blinking | Press the PS button **on the wheel**. Otherwise, unplug the bridge, reconnect the controller, then the bridge. |
| Disconnection at about 8 minutes | Authentication is failing: leave the controller alone after start-up, and read the log. |
| No steering, but menus respond | Restart GT7 with the wheel straight. Check that you flashed the `gpro` version. |
| Steering too sensitive or not enough | The rotation in SimPro Manager must match `CFG_BASE_ROTATION_DEGREES`. |
| No vibrations | Is vibration for controller 1 disabled in GT7? |
| Wrong pedal | Change the `CFG_BASE_..._AXIS` settings. Weak brake: calibrate again in SimPro Manager. |
| Wrong buttons | Unknown wheel: record its buttons with `rim_probe.py`. |

### Reading the log

The bridge keeps a log of its last start-ups. To read it, you need the [tools installed](2-flashing-and-building.md#building).

1. Unplug the bridge from the PS5.
2. Hold **BOOT** and plug it into the PC.
3. Run:

```bat
cd C:\PSMagic
firmware\.venv\Scripts\python host-tools\pull_log.py
```

On Windows, if the board is not found, install the WinUSB driver for "RP2 Boot (Interface 1)" once with [Zadig](https://zadig.akeo.ie).

Retrieve the log **before** replugging the bridge several times: only the last 4 start-ups are kept. If you open an issue, paste the displayed text rather than the `.bin` file.

---

# 3. Utilisation

## Une fois pour toutes, sur le PC

Dans SimPro Manager, avec la base branchée au PC :

- réglez la rotation de la base sur **900°** ;
- calibrez les pédales ;
- pour le premier essai, baissez la force de la base.

## À chaque session

L'ordre compte.

1. Mettez la manette Hori OCTA en mode **PS4**.
2. Branchez la base et la manette sur le pont. Allumez la base, volant droit.
3. Branchez le pont sur la PS5, puis allumez-la.
4. Appuyez sur le bouton **PS du volant** (voir le tableau des touches). La PS5 ne lance l'authentification qu'après cet appui.
5. Lancez Gran Turismo 7. Le volant est reconnu comme un Logitech G PRO.

Ne débranchez plus la manette ensuite : elle signe une nouvelle demande environ toutes les minutes. Sans elle, la PS5 coupe le volant au bout d'environ 8 minutes.

## Dans Gran Turismo 7

- Laissez la **vibration de la manette 1 activée**. Sans elle, GT7 n'envoie pas les vibrations TrueForce.
- Commencez avec un retour de force bas, puis montez.
- Premier tour lentement, volant bien tenu. Le volant doit **revenir vers le centre**. S'il s'en éloigne, coupez la base et changez `CFG_GPRO_FFB_INVERT`.

**Arrêt d'urgence : l'interrupteur de la base.** Ne comptez pas sur le débranchement de l'USB.

## Touches

Le pont reconnaît le volant monté et choisit les touches. Les numéros sont ceux des boutons envoyés par la base.

| Touche PS5 | GT Neo | Volant 330 mm |
| --- | --- | --- |
| PS | 6 | 1 |
| Croix | 10 | 4 |
| Rond | 9 | 3 |
| Triangle | 7 | 8 |
| Carré | 4 | 7 |
| R1 (palette droite) | 13 | 13 |
| L1 (palette gauche) | 14 | 14 |
| L2 | 17 | 6 |
| R2 | 23 | 2 |
| L3 | 38 | 17 |
| R3 | 37 | 23 |
| Options | 26 | 26 |
| Share | 18 | 18 |
| Croix directionnelle haut, droite, bas, gauche | 29, 30, 28, 25 | 29, 30, 28, 25 |
| Molette + et − | 12 et 11 | 11 et 12 |
| Plus et Moins | 33 et 34 | 38 et 37 |

### Adapter les touches à votre volant

`rim_probe.py` affiche le numéro de chaque bouton. Il faut avoir [installé les outils](2-flashing-and-building.md#compiler). Branchez la base au PC, fermez SimPro Manager, puis :

```bat
cd C:\PSMagic
firmware\.venv\Scripts\python host-tools\rim_probe.py
```

Le script est écrit pour comparer deux volants : il demande de monter le premier, puis le second, puis le premier. Les touches sont relevées sur le second. Il affiche ensuite un bloc à coller dans `adapter_config.h`, et l'octet qui distingue les deux volants (`CFG_RIM_ID_...`). Il lit seulement et n'écrit rien dans la base.

Un volant inconnu garde les touches en cours, celles du GT Neo au démarrage.

## LED de la carte

| LED | Signification |
| --- | --- |
| Clignotement rapide | la PS5 n'a pas encore reconnu le pont |
| Double éclat | pont reconnu, mais pas de manette d'authentification valable |
| Clignotement lent | authentification en attente ou en cours : appuyez sur PS |
| Fixe | authentification réussie |

## Dépannage

| Problème | À essayer |
| --- | --- |
| Clignotement rapide permanent | Câble USB-C de données ? Essayez un autre port de la PS5. |
| Double éclat | OCTA en mode PS4 ? Câblage du port B, surtout D+ et D− inversés. Rebranchez ensuite le pont. |
| Clignotement lent sans fin | Appuyez sur le bouton PS **du volant**. Sinon, débranchez le pont, rebranchez la manette, puis le pont. |
| Coupure vers 8 minutes | L'authentification échoue : ne touchez plus à la manette après le démarrage, et lisez le journal. |
| Pas de direction, mais les menus répondent | Redémarrez GT7, volant droit. Vérifiez que vous avez flashé la version `gpro`. |
| Direction trop ou pas assez sensible | La rotation de SimPro Manager doit valoir `CFG_BASE_ROTATION_DEGREES`. |
| Pas de vibrations | Vibration de la manette 1 désactivée dans GT7 ? |
| Mauvaise pédale | Changez les réglages `CFG_BASE_..._AXIS`. Frein faible : refaites la calibration dans SimPro Manager. |
| Mauvaises touches | Volant inconnu : relevez ses boutons avec `rim_probe.py`. |

### Lire le journal

Le pont garde un journal de ses derniers démarrages. Pour le lire, il faut avoir [installé les outils](2-flashing-and-building.md#compiler).

1. Débranchez le pont de la PS5.
2. Maintenez **BOOT** et branchez-le au PC.
3. Lancez :

```bat
cd C:\PSMagic
firmware\.venv\Scripts\python host-tools\pull_log.py
```

Sous Windows, si la carte n'est pas trouvée, installez une fois le pilote WinUSB pour « RP2 Boot (Interface 1) » avec [Zadig](https://zadig.akeo.ie).

Récupérez le journal **avant** de débrancher et rebrancher plusieurs fois : seuls les 4 derniers démarrages sont gardés. Si vous ouvrez une demande d'aide, collez le texte affiché plutôt que le fichier `.bin`.
