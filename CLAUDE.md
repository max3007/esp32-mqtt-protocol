# CLAUDE.md — esp32-mqtt-protocol

## Cos'è questo progetto

Firmware per ESP32 che espone sensori e attuatori della scheda via **MQTT con messaggi JSON**.
La scheda pubblica i valori dei sensori (DHT22: temperatura/umidità; MQ-2: gas) e riceve comandi
per pilotare i pin (ON/OFF/TOGGLE/PUSH/FADE), un LED RGB e le soglie di allarme.

- **Stato**: prototipo da evolvere (base seria da mantenere e far crescere).
- **Lingua**: codice e identificatori sono misti italiano/inglese (es. `WifISetup`, `AscoltoMessaggi`,
  `public_val_sensori`). I commenti sono in italiano.

## Stack

- **Linguaggio**: C++ (Arduino framework)
- **Piattaforma**: PlatformIO — `platform = espressif32`, board `esp32doit-devkit-v1`
- **Librerie** (da `platformio.ini`): WiFiManager (tzapu), ArduinoJson 6.x, PubSubClient,
  256dpi/MQTT, Adafruit DHT + Unified Sensor, NTPClient, ESPAsyncWebServer, BluetoothSerial
- **Persistenza on-device**: SPIFFS (file `/alarmSensor.txt` con le soglie di allarme)
- **Trasporto**: MQTT su porta 1883 (`PubSubClient`)
- **Test**: nessuno (la cartella `test/` contiene solo il README di PlatformIO)

## Architettura in 60 secondi

`main.cpp` orchestra tre moduli, ognuno con il proprio `setup*()` e la propria funzione di loop:

1. **wifi_connect** — connessione WiFi via WiFiManager (config portal on-demand su `TRIGGER_PIN 0`)
   + sincronizzazione ora via NTP. Espone `getMacAddress()` e `getWifiInfo()`.
2. **messaggi** — client MQTT. **Il MAC address è il topic**: la scheda si sottoscrive al proprio
   MAC e pubblica le risposte sullo stesso topic. Il `callback()` smista i messaggi JSON in arrivo
   (azioni sui pin, RGB, set allarmi, info connessione). LWT pubblicato su `<MAC>/LWT`.
3. **sensori** — wrapper sopra la classe `ESPSENSOR` (`espsensor.cpp`): legge DHT22 + gas MQ-2,
   gestisce i LED di allarme e serializza i valori in JSON.

Flusso loop: `WiFiLoop()` → `connectMessaggi()` (reconnect MQTT) → `AscoltoMessaggi()`
(`client.loop()`) → `public_val_sensori()` (pubblica solo se i valori sono cambiati).

Confine chiave: `main.cpp` non parla mai direttamente con MQTT o con i sensori — passa sempre
per le funzioni dei moduli (`messaggi.h`, `sensori.h`, `wifi_connect.h`).

## Convenzioni di nomi

- I nomi sono **incoerenti per scelta storica**: convivono `camelCase`, `PascalCase` e `snake_case`
  (`WifISetup`, `pin_action`, `SensorValue`, `public_val_sensori`). Non "uniformare" a tappeto;
  mantieni lo stile del file che stai toccando.
- Un modulo = una coppia `<nome>.h` / `<nome>.cpp` in `src/`.
- I pin sono definiti come `#define` o `const int` in `src/pinSetup.h`.

## Dove vivono le cose

- `src/main.cpp` — entry point (`setup()` / `loop()`)
- `src/wifi_connect.*` — WiFi (WiFiManager) + NTP + MAC + info connessione
- `src/messaggi.*` — client MQTT, callback comandi, pubblicazione
- `src/sensori.*` — facciata sui sensori (include la classe e crea l'istanza globale `espsensor`)
- `src/espsensor.*` — classe `ESPSENSOR`: lettura DHT22/MQ-2, allarmi, LED, I/O su SPIFFS
- `src/pinSetup.h` — **mappa di tutti i pin** (sensori, LED, RGB, buzzer, crepuscolare)
- `src/alarm.h` — costanti note musicali per il buzzer
- `src/secrets copy.h` — **template** dei segreti; va copiato in `src/secrets.h` (gitignorato)
- `ESP32 Pinout Reference.pdf` — riferimento pinout della scheda

## Mappa pin (da `pinSetup.h`) — da verificare contro il cablaggio reale

| Funzione | Pin | | Funzione | Pin |
|---|---|---|---|---|
| DHT22 (`DHTPIN`) | 21 | | LED gas (`sensorGasLedPin`) | 32 |
| LED umidità | 2 | | Gas analog (`sensorGasAnalogPin`) | 36 |
| LED temp °C | 17 | | Buzzer | 33 |
| LED temp °F | 19 | | RGB R / G / B | 27 / 26 / 25 |
| Trigger config portal | 0 | | Fotoresistenza (`A0`) / relè crepuscolare | A0 / 3 |

⚠️ Sbagliare un pin qui significa pilotare l'hardware sbagliato: prima di modificare `pinSetup.h`
controlla il cablaggio fisico e il PDF di pinout. Pin 0 è anche il bottone del config portal.

## Segreti & broker MQTT

- `src/secrets.h` è **gitignorato**: copia `src/secrets copy.h` → `src/secrets.h` e compila
  `mqtt_server`, `mqtt_username`, `mqtt_password` (nel template sono stringhe vuote).
- La connessione MQTT usa username/password + **Last Will** su `<MAC>/LWT` (payload `OFF-LINE`,
  retain `true`); alla connessione pubblica un LWT vuoto retained per "ripulire".
- Topic di pubblicazione e sottoscrizione coincidono col **MAC address** della scheda: chi invia
  comandi e chi ascolta le risposte usano lo stesso topic.
- [TODO: documentare indirizzo/porta del broker reale e schema completo dei messaggi JSON
  (chiavi accettate: `pin`+`instruction`, `get_pin_state`, `RED/GREEN/BLUE`, `allarme_sensore`,
  `get_connection_info`)].

## Cose che il tuo "io futuro" dimenticherà (la sezione più preziosa)

- **WiFiManager NON va resettato a ogni boot**: la `wm.resetSettings()` in `WifISetup()` è stata
  rimossa (era un residuo di debug che cancellava il WiFi a ogni avvio). Resta — voluta — solo
  quella in `checkButton()`, che azzera le impostazioni quando si tiene premuto `TRIGGER_PIN` 3s.
  Non reintrodurre il reset incondizionato in `WifISetup()`.
- **Casing degli include**: usa sempre `"wifi_connect.h"` (tutto minuscolo, come il file su disco).
  Un casing diverso compila su macOS (filesystem case-insensitive) ma **si rompe su Linux/CI**.
- **`sensori.h` deve restare auto-contenuto**: include `<ArduinoJson.h>` perché dichiara funzioni
  con `DynamicJsonDocument`. `sensori.cpp` non ha (più) include guard — è una translation unit,
  non un header: non aggiungerne uno (in passato un guard `SENSORI_H` condiviso con `sensori.h`
  mascherava l'ordine di inclusione sbagliato).
- Il file SPIFFS `/alarmSensor.txt` viene **scritto a runtime** da `setAlarm` — non esiste una
  cartella `data/`, quindi `pio run -t uploadfs` non serve (e non c'è nulla da caricare).
- `public_val_sensori()` pubblica **solo quando i valori cambiano** (confronto con `prevJson`):
  se non vedi messaggi MQTT, potrebbe essere che i sensori restituiscono lo stesso valore.

## Cosa NON fare in questo repo

- **Non committare `src/secrets.h`** né valori reali di broker/credenziali (è gitignorato: tienilo così).
- Non rimuovere il confronto con `prevJson` in `public_val_sensori` senza valutare il traffico MQTT.
- Non "ripulire" i nomi misti italiano/inglese in massa: cambierebbe API tra i moduli senza valore.
- Non usare `delay()` lunghi nel `loop()`: WiFiManager gira in modalità non-bloccante (`wm.process()`),
  i delay romperebbero la reattività del portal e di MQTT.

## Comandi che uso spesso

```bash
pio run                         # compila (env esp32doit-devkit-v1)
pio run -t upload               # compila e flasha sulla scheda
pio device monitor              # monitor seriale (baud 115200, vedi platformio.ini)
pio run -t clean                # pulisce i build artifact
```

## TODO aperti

- [x] Rimuovere `wm.resetSettings()` da `WifISetup()` (residuo di debug). ✔ fatto
- [x] Uniformare gli include a `wifi_connect.h` (casing). ✔ fatto
- [x] Sistemare header guard condiviso `SENSORI_H` e variabile morta in `init()`. ✔ fatto
- [ ] Documentare broker MQTT reale (host/porta) e lo schema completo dei messaggi JSON.
- [ ] Verificare la mappa pin contro il cablaggio fisico.
- [ ] (Opzionale) Introdurre dei test in `test/`.
