# 4. How it works

[Version française plus bas](#4-fonctionnement)

```
PS5 / GT7 <--USB-C--> RP2350 board <--port A--> Simagic base (wheel, pedals)
                                   <--port B--> Hori OCTA (authentication)
```

| Function | File in `firmware/src/` | Origin |
| --- | --- | --- |
| G PRO USB identity (`046D:C269`) | `gpro_desc.c`, `gpro_usb.c` | added |
| Force feedback, TrueForce, rev lights | `gpro.c` | added |
| Authentication relay | `auth.c` | M4xi, modified |
| Device recognition | `devices.c` | M4xi, modified |
| Axes and buttons | `input_map.c` | M4xi, modified |
| Force commands to the base | `ffb.c` | M4xi |

## Authentication

The PS5 sends the wheel a challenge after PS is pressed, then about every 57 seconds. The bridge passes it to the controller and returns the signature. It neither computes nor stores any key.

## Force feedback

GT7 sends about 1,000 packets per second, with a 16-bit force and TrueForce samples at 4 kHz. The base accepts at most one force per millisecond, so the bridge averages the samples between two packets and adds the result to the force. The fastest vibrations are lost.

GT7 reads the steering from the force feedback status reports, not from the controller report. These replies follow the capture of a real G PRO published by ghj1214kr. Two fields remain approximate: the wheel speed, and bytes 6 to 8, whose meaning is unknown.

The force stops if the console is silent for 250 ms, if it disconnects, or if the base disappears. A firmware hang triggers a restart.

## Rev lights

GT7 sends only five levels, not the engine speed. Each level selects a pattern already stored in the wheel; the colours are set in SimPro Manager.

> **Careful if you modify this code.** The bridge uses sub-command 04 of report `0x91`. Sub-commands 00 to 03 of the same report **overwrite the configuration stored in the wheel**: never send them.

## Wheel recognition

Byte 28 of the base's input report 1 is `0x46` with the GT Neo and `0x4B` with the 330 mm wheel. These values were measured on a single base.

---

# 4. Fonctionnement

```
PS5 / GT7 <--USB-C--> carte RP2350 <--port A--> base Simagic (volant, pédales)
                                   <--port B--> Hori OCTA (authentification)
```

| Fonction | Fichier dans `firmware/src/` | Origine |
| --- | --- | --- |
| Identité USB du G PRO (`046D:C269`) | `gpro_desc.c`, `gpro_usb.c` | ajout |
| Retour de force, TrueForce, LED du compte-tours | `gpro.c` | ajout |
| Relais d'authentification | `auth.c` | M4xi, modifié |
| Reconnaissance des appareils | `devices.c` | M4xi, modifié |
| Axes et touches | `input_map.c` | M4xi, modifié |
| Commandes de force vers la base | `ffb.c` | M4xi |

## Authentification

La PS5 envoie un défi au volant après un appui sur PS, puis environ toutes les 57 secondes. Le pont le transmet à la manette et renvoie sa signature. Il ne calcule ni ne stocke aucune clé.

## Retour de force

GT7 envoie environ 1 000 paquets par seconde, avec une force sur 16 bits et des échantillons TrueForce à 4 kHz. La base reçoit au plus une force par milliseconde. Le pont fait donc la moyenne des échantillons entre deux envois et l'ajoute à la force. Les vibrations les plus rapides sont perdues.

GT7 lit la direction dans les rapports d'état du retour de force, et non dans le rapport de manette. Ces réponses suivent la capture d'un vrai G PRO publiée par ghj1214kr. Deux champs restent approximés : la vitesse du volant et les octets 6 à 8, dont le sens est inconnu.

La force s'arrête si la console se tait pendant 250 ms, si elle se déconnecte ou si la base disparaît. Un blocage du firmware provoque un redémarrage.

## LED du compte-tours

GT7 n'envoie que cinq niveaux, pas le régime moteur. Chaque niveau choisit un motif déjà enregistré dans le volant ; les couleurs se règlent dans SimPro Manager.

> **Attention si vous modifiez ce code.** Le pont utilise la sous-commande 04 du rapport `0x91`. Les sous-commandes 00 à 03 du même rapport **écrasent la configuration enregistrée dans le volant** : ne les envoyez jamais.

## Reconnaissance du volant

L'octet 28 du rapport d'entrée 1 de la base vaut `0x46` avec le GT Neo et `0x4B` avec le volant 330 mm. Valeurs mesurées sur une seule base.
