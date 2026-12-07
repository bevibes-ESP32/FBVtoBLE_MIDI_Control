# FBVtoBLE_MIDI_Control

Freenove ESP32-S3 BLE MIDI console for testing ToneXController commands. The board advertises the standard BLE MIDI service under the name `FBVtoMIDI`, so it can be paired with ToneXController or a BLE MIDI host on Windows/macOS.

The BLE MIDI peripheral is configured for up to four simultaneous connections and resumes advertising after each connection while capacity remains. Connected clients share the MIDI stream: incoming messages from any client are received by FBVtoBLE, and outgoing messages are notified to subscribed clients.

## Serial console

Open the PlatformIO monitor on the CH343 COM port at 115200 baud. Commands are processed only when Enter is pressed.

```text
CC 12 15
PC 17
gain 10
treble 8.5
delay off
comp toggle
mod pre
BPM 90
preset 12
preset slot 2
bank +
bank -
help params
```

`PC` values are zero-based; `preset` values are one-based and send Program Change. `preset slot 2` selects slot 2 in the currently selected bank through CC 105. `bank +`/`bank -` change banks. Short effect aliases accept `on`/`off`/`toggle` (for example `delay off` or `comp toggle`); `mod pre` and `mod post` select modulation position. Other parameter aliases use ToneXController units and are range-checked. `[Tx]` and `[Rx]` are colored by direction; effect messages also use distinct ANSI colors (delay orange, gate yellow, compressor violet, EQ green, modulation cyan, reverb blue). ANSI colors are intended for the PlatformIO serial monitor.

# Todo List — FBV to BLE MIDI Control

## 1. Déjà en place (BLE & Console MIDI)
- [x] **Connexion BLE MIDI active avec TonexOneController**
  - Déjà fonctionnel
- [x] **Émission et réception de messages MIDI via la console**
  - Déjà fonctionnel
- [ ] **Piloter la LED WS2812 sur GPIO 48 avec plafonnement de luminosité de base à 30%**
  - Initialisation RMT / driver WS2812 et limitation de luminosité nominale à 30%
- [ ] **Afficher l'état BLE sur la WS2812 (GPIO 48) : bleu clignotant en scan/connexion, bleu fixe à 30% une fois connecté**
  - Transition automatique selon l'état du lien BLE
- [ ] **Décoder le SysEx RGB du preset TONEX One pour colorer la WS2812 (GPIO 48) à 30%**
  - Remplace le bleu fixe dès réception d'une couleur RGB valide du preset actif
- [ ] **Déclencher un flash à 100% sur la WS2812 (GPIO 48) à chaque émission ou réception MIDI**
  - Retour instantané sur la couleur nominale à 30% (bleu ou RGB preset) après le flash

## 2. Couche Physique & Protocole RS-485 (FBV MkI)
- [ ] **Initialiser l'UART et le driver RS-485 (direction TX/RX / DE-RE)**
  - Configurer baudrate, parité/stop bits et pins ESP32-S3
- [ ] **Implémenter la boucle de polling / lecture trames FBV Shortboard MkI**
  - Décodage des footswitches (dont FX Loop, A/B/C/D...), pédale d'expression et pédale Wah
- [ ] **Filtrer le rebond / bruit des capteurs analogiques (Expression & Wah)**
  - Hystérésis / deadband pour éviter le jitter CC BLE
- [ ] **Envoyer les commandes d'affichage / LEDs vers le FBV MkI**
  - Piloter la LED FX Loop (éteinte, fixe, clignotante) et les LEDs/afficheur des autres contrôles

## 3. Gestion MIDI & Routage Multi-Cibles
- [ ] **Implémenter la machine à 3 modes sur le switch FX Loop (appui court = toggle Mode 1 ↔ Mode 2, appui long = Mode 3)**
  - Démarrage en Mode 1 (FX Loop éteinte) ; gestion anti-rebond et seuil temporel d'appui long
- [ ] **Gérer pour chaque switch et dans chaque mode : appui simple, appui long et appui + pédale d'expression**
  - Détection d'état combiné switch + valeur/mouvement de la pédale d'expression sans conflit avec l'appui long
- [ ] **Mode 1 (démarrage, LED FX Loop éteinte, Canal MIDI 1) : piloter TonexOneController**
  - Routage des gestes switches (simple, long, + expression) et pédales vers le canal MIDI 1
- [ ] **Mode 2 (LED FX Loop fixe, Canal MIDI 2) : piloter le looper (SooperLooper)**
  - Routage des gestes switches (simple, long, + expression) et pédales vers le canal MIDI 2
- [ ] **Mode 3 (LED FX Loop clignotante, Canal MIDI 10) : piloter le drummer**
  - Routage des gestes switches (simple, long, + expression) et pédales vers le canal MIDI 10
- [ ] **Ajouter des courbes de réponse et plages min/max sur les pédales**
  - Ex. : volume master sur Expression, filtre/mix/paramètre sur Wah selon le mode actif

## 4. Connectivité BLE MIDI (RPi4 & Multi-liens)
- [ ] **Établir et gérer la connexion BLE MIDI avec le Raspberry Pi 4**
  - Coexistence ou gestion multi-cibles avec le lien TonexOneController
- [ ] **Gérer la reconnexion automatique et l'état de liaison BLE**
  - Re-scan / reconnexion transparente si le RPi4 ou le JC3248W535 redémarre
- [ ] **Limiter le débit des messages CC continus en BLE (throttling)**
  - Éviter de saturer la file BLE lors des mouvements rapides de pédale

## 5. Modes de Jeu, Synchro & État (Feedback)
- [ ] **Synchroniser l'état des LEDs du FBV avec les cibles**
  - Refléter le preset actif du TONEX ou l'état Record/Overdub/Play de SooperLooper
- [ ] **Diffuser le Tap Tempo / MIDI Clock vers tous les périphériques (canaux 1, 2 et 10)**
  - Synchronisation globale du tempo pour le TONEX, le looper et le drummer

## 6. Fiabilité, Config & Maintenance
- [ ] **Sauvegarder la configuration en mémoire non volatile (NVS / LittleFS)**
  - Conserver mappings, courbes, canaux MIDI et paramètres de modes après coupure
- [ ] **Ajouter logs série, watchdog et gestion d'erreurs RS-485 / BLE**
  - Détection de perte de trame FBV ou coupure de lien sans blocage de la boucle

