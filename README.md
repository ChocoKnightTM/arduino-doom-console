# Console Doom Arduino

Console portable faite maison autour d'un **Arduino UNO** et d'un écran OLED 128x64. Elle fait tourner une version très basique de Doom, avec un joystick, un bouton de tir, un buzzer et un **servo qui sert de jauge** (une aiguille devant une étiquette LOW / NORMAL / HIGH, le « niveau de cortisol »). Le boîtier est imprimé en 3D et la console fonctionne sur batterie.

**English summary:** a handheld game console built around an Arduino UNO and a 128x64 SSD1306 OLED. It runs a stripped-down Doom (adapted from [doom-nano](https://github.com/daveruiz/doom-nano)) and an endless runner (Skydreams), with a joystick, a fire button, a passive buzzer and an SG90 servo used as a gauge. The case is 3D printed and the console runs on a 2S lithium battery pack. This repository holds the wiring, the bill of materials, the 3D files and the code written for this build. The documentation below is in French.

Vidéo de présentation : https://www.youtube.com/watch?v=Y38x-2beB3g

## Contenu du dépôt

| Dossier | Contenu |
| --- | --- |
| `3d/` | Fichiers STL du boîtier (coque avant, capot arrière, brides, élongateur, aiguille de la jauge) |
| `docs/` | Modèle 3D interactif de la console (`modele_3d.html`, à ouvrir dans un navigateur) |
| `code/skydream/` | Jeu Skydreams (course sans fin) réécrit pour Arduino UNO |
| `BOM.md` | Liste du matériel |

Le code du jeu Doom adapté est dans un fork de doom-nano : [ChocoKnightTM/doom-nano-console](https://github.com/ChocoKnightTM/doom-nano-console).

## Matériel

Voir [`BOM.md`](BOM.md). L'essentiel : Arduino UNO, écran OLED SSD1306 I2C, joystick HW-504, bouton poussoir, buzzer passif, servo SG90, 2 batteries lithium avec BMS 2S, chargeur USB-C 2S/3S, régulateur LM2596.

## Câblage

| Composant | Broche Arduino |
| --- | --- |
| Écran OLED SSD1306 (adresse `0x3C`) | SDA vers A4, SCL vers A5, VCC vers 5 V, GND vers GND |
| Joystick HW-504 | VRy vers A0, VRx vers A1, SW vers A2, +5V vers 5 V, GND vers GND |
| Bouton FEU | D5 et GND |
| Buzzer passif | D3 et GND (avec une résistance de 220 ohms si le buzzer est magnétique) |
| Servo SG90 (jauge) | Signal vers D10, rouge vers le 5 V du régulateur, marron vers GND |

Le son utilise le Timer2 sur D3 et le servo le Timer1 sur D10 : ne change pas ces broches dans le code de Doom.

Une simulation Wokwi du montage (joystick, bouton de tir, servo, buzzer, OLED) est disponible : https://wokwi.com/projects/481668198641232897

## Alimentation

Deux batteries lithium en série dans le boîtier, un interrupteur, un BMS 2S, un chargeur USB-C 2S/3S pour la recharge, et un régulateur LM2596 pour fournir le 5 V à l'Arduino et au servo.

## Boîtier imprimé en 3D

Toutes les pièces sont dans `3d/`. Le fichier `plateau_complet_toutes_les_pieces.stl` regroupe les pièces sur un même plateau. Tu peux aussi voir l'ensemble dans `docs/modele_3d.html`.

| Fichier | Rôle |
| --- | --- |
| `1_coque_avant.stl` | Coque avant |
| `2_capot_arriere.stl` | Capot arrière |
| `3_bride_servo.stl` | Bride de maintien du servo |
| `4_bride_ecran.stl` | Bride de maintien de l'écran |
| `6_bride_interrupteur.stl` | Bride de l'interrupteur |
| `7_poussoir_bouton.stl` | Poussoir du bouton de tir |
| `8_aiguille_jauge.stl` | Aiguille de la jauge, fixée sur le servo |
| `bride_bouton_12x12.stl` | Bride pour un bouton poussoir 12x12 mm |
| `elongateur_colle_34mm.stl` | Élongateur de 34 mm à coller sur la coque avant |

L'assemblage utilise un seul type de vis et d'inserts en laiton. L'élongateur a été ajouté parce qu'il y avait trop de câbles pour fermer le boîtier d'origine : il rend la console presque deux fois plus épaisse, et le capot arrière se visse dessus avec de nouveaux inserts.

## Jeux

- **Doom** : version adaptée de [doom-nano](https://github.com/daveruiz/doom-nano), disponible dans le fork [doom-nano-console](https://github.com/ChocoKnightTM/doom-nano-console) (la liste des modifications est au début de son README), avec le joystick HW-504, le servo en jauge de vie (PWM matériel du Timer1, sans bibliothèque), un chien de garde de 4 s et une protection contre le blocage de l'écran I2C.
- **Skydreams** (`code/skydream/`) : course sans fin dans le ciel. Le servo monte avec la vitesse, et le record est gardé en EEPROM. Bibliothèques à installer dans l'IDE Arduino : `Adafruit GFX Library` et `Adafruit SSD1306` (les bibliothèques `Wire`, `Servo` et `EEPROM` sont fournies avec l'IDE).

## Limites et pistes d'amélioration

- Le câblage est fait fil à fil, ce qui prend beaucoup de place. Un PCB dédié permettrait un boîtier beaucoup plus fin.
- La mémoire de l'Arduino UNO est très limitée, d'où une version de Doom allégée.

## Crédits et licences

- **doom-nano** par Dave Ruiz : base du jeu Doom adapté (son dépôt n'indique pas de licence, d'où le fork plutôt qu'une copie ici). Il reprend des sprites de Doom (id Software) simplifiés, une bibliothèque SSD1306 allégée de @miracoli dérivée de celle d'Adafruit, et le tutoriel de raycasting de lodev.org.
- **Skydreams** par Frank Force (KilledByAPixel), JS1024 2026 : le jeu original est en JavaScript, la version Arduino de ce dépôt est une réécriture complète en C++. Voir aussi son dépôt [TinyCode](https://github.com/KilledByAPixel/TinyCode).
- **Adafruit** pour les bibliothèques GFX et SSD1306 (licence BSD).
- Le modèle 3D interactif utilise [three.js](https://threejs.org) (licence MIT).
- Les fichiers originaux de ce dépôt (documentation, modèles 3D, câblage) sont sous licence MIT, voir [`LICENSE`](LICENSE). Les éléments cités ci-dessus restent soumis à leurs propres licences et à leurs droits d'origine.
