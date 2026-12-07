Line 6 FBV Shortboard MkI — Protocole RS-485 (Référence)

Documentation technique communautaire (rétro-ingénierie type open_fbv, FBV3Bridge, fbv2kpa) pour piloter et lire un Line 6 FBV Shortboard MkI depuis un microcontrôleur (ESP32, Arduino, STM32, etc.) via le bus série RS-485.

Note : Line 6 n'a jamais publié de spécification officielle pour le protocole FBV. Certains octets de commande (CMD) ou identifiants (ID) peuvent varier selon la révision matérielle/logicielle du MkI.

1. Couche physique & liaison série

Protocole série : Asynchrone 31 250 bauds, 8N1 (8 bits de données, sans parité, 1 bit d'arrêt).

Bus : RS-485 half-duplex sur connecteur RJ45 (câblage type T568B).

Câblage RJ45 (référence MkI) :

Broche 3 (Vert/Blanc) : Ligne A / D+ (à laisser déconnectée sur certains MkI sensibles au bus différentiel)

Broche 6 (Vert) : Ligne B / D- (données série)

Masse (GND) : Masse commune avec le transceiver RS-485 (ex. MAX3485 / MAX485) et le MCU

Alimentation : 7,5 V – 9 V DC (sur les paires Bleu/Bleu-Blanc et Orange/Orange-Blanc selon le câblage d'alimentation)

Contrôle de direction (DE / RE) : Mettre à HIGH uniquement pendant l'émission de la trame, puis repasser à LOW immédiatement après pour recevoir les trames du pédalier.

2. Format général des trames

Toutes les trames suivent la structure suivante :

[0xF0] [LEN] [CMD] [DATA...] 

0xF0 : Octet de début de trame (header).

LEN : Nombre d'octets suivant LEN (c'est-à-dire [CMD] + [DATA...]).

3. Tableau des adresses et identifiants

ÉlémentDirectionID / Adresse typeNotes d'implémentation3 digits Bank/PresetMCU → FBVCMD = 0x08, Offset = 0x203 octets ASCII (0x20 = espace, chiffres/lettres ASCII)Ligne LCD (16 chars)MCU → FBVCMD = 0x10, Offset = 0x00LEN = 2 + nb_chars (jusqu'à 16 caractères ASCII)Switch AFBV → MCUID = 0x01 (à vérifier)État 0x01 = pressé, 0x00 = relâchéSwitch BFBV → MCUID = 0x02 (à vérifier)État 0x01 = pressé, 0x00 = relâchéSwitch CFBV → MCUID = 0x03 (à vérifier)État 0x01 = pressé, 0x00 = relâchéSwitch DFBV → MCUID = 0x04 (à vérifier)État 0x01 = pressé, 0x00 = relâchéBank Up / DownFBV → MCUID = 0x05 / 0x06 (à vérifier)Selon marquage façade du MkITap Tempo / TunerFBV → MCUID = 0x07 / 0x08 (à vérifier)Selon marquage façade du MkIPédale d'expressionFBV → MCUCMD = 0x02 (ou dédiée), ID = 0x01Valeur 0x00 à 0x7F (0–127)LEDs (A, B, C, D, etc.)MCU → FBVCMD_LED + ID + ÉtatÉtat 0x00 = OFF, 0x01 = ON

4. Trames hexadécimales par action

Affichage des 3 digits (123)

F0 05 08 20 31 32 33 

F0 : Header

05 : 5 octets suivants (08 20 31 32 33)

08 20 : Commande et offset de la zone des 3 digits

31 32 33 : Codes ASCII de '1', '2', '3'

Affichage du texte LCD (HELLO WORLD)

F0 0D 10 00 48 45 4C 4C 4F 20 57 4F 52 4C 44 

F0 : Header

0D : 13 octets suivants (10 00 + 11 caractères ASCII)

10 : Commande texte LCD

00 : Offset début de ligne

48 45 4C 4C 4F 20 57 4F 52 4C 44 : HELLO WORLD en ASCII

Effacer la ligne LCD (16 espaces)

F0 12 10 00 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 

12 : 18 octets suivants (10 00 + 16 octets 0x20)

Allumer / Éteindre une LED (exemple ID 0x01)

Allumer : F0 03 [CMD_LED] 01 01 Éteindre: F0 03 [CMD_LED] 01 00 

(Remplacer [CMD_LED] et l'ID par les valeurs relevées sur votre révision MkI)

Événement Switch pressé / relâché (reçu depuis le FBV)

Switch 0x01 pressé : F0 03 01 01 01 Switch 0x01 relâché : F0 03 01 01 00 

Mouvement de pédale d'expression (reçu depuis le FBV)

Position minimum (0) : F0 03 02 01 00 Position milieu (64 / 0x40) : F0 03 02 01 40 Position maximum (127 / 7F) : F0 03 02 01 7F 

5. Exemple d'envoi LCD en C++ (Arduino / ESP32)

#include <Arduino.h> #include <string.h> void fbvSendDigits(Stream& serial, const char digits[3]) { uint8_t frame[7] = { 0xF0, 0x05, 0x08, 0x20, (uint8_t)digits[0], (uint8_t)digits[1], (uint8_t)digits[2] }; serial.write(frame, sizeof(frame)); } void fbvSendText(Stream& serial, const char* text, uint8_t offset = 0x00) { size_t lenText = strlen(text); if (lenText > 16) lenText = 16; uint8_t payloadLen = (uint8_t)(2 + lenText); uint8_t frame[32]; size_t idx = 0; frame[idx++] = 0xF0; frame[idx++] = payloadLen; frame[idx++] = 0x10; frame[idx++] = offset; for (size_t i = 0; i < lenText; i++) { frame[idx++] = (uint8_t)text[i]; } serial.write(frame, idx); } 

6. Projets open-source de référence

kempline/open_fbv — Scripts Python dont fbv_tester.py (testé sur Shortboard MkI).

JanosGit/FBV3Bridge — Implémentation C++ (trames 0xF0, LCD, LEDs).

rasmartins/fbv2kpa — Câblage RJ45 / RS-485 et gestion du protocole.

