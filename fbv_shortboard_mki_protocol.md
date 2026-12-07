# FBV Shortboard MkI — Documentation du protocole RS-485

> Documentation technique communautaire issue de travaux de rétro-ingénierie réalisés dans les projets `open_fbv`, `FBV3Bridge` et `fbv2kpa`. Cette documentation décrit la communication avec un **Line 6 FBV Shortboard MkI** depuis un microcontrôleur tel qu’un ESP32, Arduino ou STM32.

> [!WARNING]
> Line 6 n’a jamais publié de spécification officielle du protocole FBV. Certains octets de commande (`CMD`) ou identifiants (`ID`) peuvent varier selon la révision matérielle ou logicielle du pédalier. Une validation sur votre propre matériel est donc nécessaire.

---

## Sommaire

1. [Couche physique et liaison série](#1-couche-physique-et-liaison-série)
2. [Format général des trames](#2-format-général-des-trames)
3. [Adresses et identifiants](#3-adresses-et-identifiants)
4. [Trames hexadécimales](#4-trames-hexadécimales)
5. [Exemple d’envoi LCD en C++](#5-exemple-denvoi-lcd-en-c)
6. [Projets open source de référence](#6-projets-open-source-de-référence)

---

## 1. Couche physique et liaison série

| Élément | Configuration |
|---|---|
| Protocole série | Asynchrone |
| Débit | **31 250 bauds** |
| Format | `8N1` |
| Bits de données | 8 |
| Parité | Aucune |
| Bits d’arrêt | 1 |
| Bus | RS-485 half-duplex |
| Connecteur | RJ45 |
| Contrôle de direction | Activer le transceiver en émission uniquement |

### Câblage RJ45 — référence MkI

| Broche | Couleur | Fonction |
|---:|---|---|
| 3 | Vert / Blanc | Ligne A — `D+` |
| 6 | Vert | Ligne B — `D-` |
| — | Masse | Masse commune |
| — | Bleu / Bleu-Blanc | Alimentation |
| — | Orange / Orange-Blanc | Alimentation |

### Alimentation

- Tension d’alimentation : **7,5 à 9 V DC**
- Utiliser les paires **Bleu / Bleu-Blanc** et **Orange / Orange-Blanc** selon le câblage de votre matériel.

> [!NOTE]
> Sur certains modèles MkI sensibles aux tensions du bus différentiel, la broche 3 peut devoir être laissée déconnectée.

### Masse

Relier la masse du pédalier à la masse commune du transceiver RS-485 et du microcontrôleur.

### Contrôle du mode émission/réception

```text
Émission  : DE = HIGH
Réception : DE = LOW
```

Lorsque le microcontrôleur transmet une trame :

1. Mettre `DE / RE` à `HIGH`.
2. Envoyer la trame complète.
3. Repasser immédiatement `DE / RE` à `LOW`.
4. Attendre les trames reçues depuis le pédalier.

Exemple de transceiver compatible :

- `MAX3485`
- `MAX485`
- Équivalent RS-485 half-duplex

---

## 2. Format général des trames

Toutes les trames suivent cette structure :

```text
[F0] [LEN] [CMD] [DATA...]
```

| Octet | Description |
|---|---|
| `0xF0` | Octet de début de trame |
| `LEN` | Nombre d’octets suivant l’octet `LEN` |
| `CMD` | Code de commande |
| `DATA...` | Octets de données optionnels |

### Calcul de `LEN`

`LEN` représente uniquement le nombre d’octets suivants :

```text
LEN = 1 octet CMD + nombre d’octets DATA
```

### Exemple

```text
F0 05 08 20 31 32 33
```

| Octet | Valeur | Signification |
|---|---:|---|
| 0 | `F0` | Header |
| 1 | `05` | 5 octets suivent |
| 2 | `08` | Commande |
| 3 | `20` | Offset |
| 4 | `31` | ASCII `1` |
| 5 | `32` | ASCII `2` |
| 6 | `33` | ASCII `3` |

---

## 3. Adresses et identifiants

| Élément | Direction | Identifiant / Adresse | Notes |
|---|---|---|---|
| Trois chiffres — banque/preset | MCU → FBV | `CMD = 0x08`<br>`Offset = 0x20` | 3 octets ASCII |
| Ligne LCD | MCU → FBV | `CMD = 0x10` | 16 caractères ASCII |
| LED | MCU → FBV | `CMD_LED` dépendant de la révision | ID de LED requis |
| Switch | FBV → MCU | `0x01` avec exemple | Appui ou relâchement |
| Pédale d’expression | FBV → MCU | `0x02` | Position comprise entre `0x00` et `0x7F` |

---

## 4. Trames hexadécimales

### Affichage des trois chiffres : `123`

```text
F0 05 08 20 31 32 33
```

| Octets | Description |
|---|---|
| `F0` | Début de trame |
| `05` | Nombre d’octets suivants |
| `08` | Commande d’affichage des chiffres |
| `20` | Offset de la zone d’affichage |
| `31 32 33` | Valeurs ASCII de `1`, `2`, `3` |

---

### Affichage du texte LCD : `HELLO WORLD`

```text
F0 0D 10 00 48 45 4C 4C 4F 20 57 4F 52 4C 44
```

| Octets | Description |
|---|---|
| `F0` | Début de trame |
| `0D` | 13 octets suivent |
| `10` | Commande texte LCD |
| `00` | Offset de début de ligne |
| `48 45 4C 4C 4F 20 57 4F 52 4C 44` | `HELLO WORLD` en ASCII |

---

### Effacement de la ligne LCD

16 espaces permettent d’effacer une ligne complète :

```text
F0 12 10 00 20 20 20 20 20 20 20 20 20 20 20 20 20
```

- `F0` : Header
- `12` : 18 octets suivent
- `10` : Commande texte LCD
- `00` : Offset de début de ligne
- `20 × 16` : Seize espaces ASCII

---

### Contrôle d’une LED

#### Format générique

```text
Allumer : F0 03 [CMD_LED] 01 01
Éteindre: F0 03 [CMD_LED] 01 00
```

| Champ | Description |
|---|---|
| `CMD_LED` | Code de commande propre à votre révision du pédalier |
| `01` | Exemple d’ID de LED |
| `01` | LED allumée |
| `00` | LED éteinte |

> [!IMPORTANT]
> Les valeurs `CMD_LED` et l’ID de LED doivent être déterminés pour la révision matérielle du Shortboard connecté.

---

### Événements provenant du pédalier

#### Switch appuyé

```text
F0 03 01 01 01
```

#### Switch relâché

```text
F0 03 01 01 00
```

| Champ | Signification |
|---|---|
| `01 01 01` | Switch `0x01` appuyé |
| `01 01 00` | Switch `0x01` relâché |

---

### Position de pédale d’expression

#### Position minimale — `0`

```text
F0 03 02 01 00
```

#### Position intermédiaire — `64 / 0x40`

```text
F0 03 02 01 40
```

#### Position maximale — `127 / 0x7F`

```text
F0 03 02 01 7F
```

Plage complète :

```text
0x00 — 0x7F
  0 — 127
```

---

## 5. Exemple d’envoi LCD en C++

```cpp
#include <Arduino.h>
#include <string.h>

void fbvSendDigits(Stream& serial, const char digits[3])
{
    uint8_t frame[7] = {
        0xF0,
        0x05,
        0x08,
        0x20,
        static_cast<uint8_t>(digits[0]),
        static_cast<uint8_t>(digits[1]),
        static_cast<uint8_t>(digits[2])
    };

    serial.write(frame, sizeof(frame));
}
```

### Utilisation

```cpp
fbvSendDigits(Serial, "123");
```

Cette fonction envoie la trame :

```text
F0 05 08 20 31 32 33
```

### Contraintes

- Le tableau doit contenir exactement trois caractères.
- Les caractères doivent être dans la plage ASCII adaptée au pédalier.
- Avant l’envoi, activer la sortie du transceiver RS-485.
- Après l’envoi, repasser immédiatement en réception.

---

## 6. Projets open source de référence

| Projet | Contenu |
|---|---|
| [kempline/open_fbv](https://github.com/kempline/open_fbv) | Scripts Python, notamment `fbv_tester.py`, testé sur un Shortboard MkI |
| [JanosGit/FBV3Bridge](https://github.com/JanosGit/FBV3Bridge) | Implémentation C++ des trames `0xF0`, de l’affichage LCD et des LEDs |
| [rasmartins/fbv2kpa](https://github.com/rasmartins/fbv2kpa) | Câblage RJ45/RS-485 et gestion du protocole |

---

## Notes de sécurité

- Vérifier la tension d’alimentation avant toute connexion.
- Utiliser un transceiver RS-485 adapté.
- Éviter les courts-circuits entre les broches du connecteur RJ45.
- Démarrer les tests avec une vitesse de liaison basse pendant le développement logiciel.
- Vérifier l’inversion des lignes A/B si aucune réponse n’est reçue.
- Ne pas supposer que les commandes sont identiques entre les différentes révisions du matériel.
