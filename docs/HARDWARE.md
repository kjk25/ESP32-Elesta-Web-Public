# Hardware und Anschluss

## Aufbau

ESP32-Elesta-Web verbindet einen **ESP32-S3-N16R8** ueber seine UART mit dem
**frontseitigen Serviceanschluss (RDO-com) des Elesta RDO374**, also
vorne am Regler. Im dokumentierten Aufbau
wurde **kein zusaetzlicher Pegelwandler verwendet**.
Weboberflaeche und MQTT nutzen das WLAN des ESP32.

| Bauteil | Anforderung |
|---|---|
| ESP32-Board | ESP32-S3-N16R8; 16 MB Quad-SPI-Flash, 8 MB Octal-SPI-PSRAM |
| Regler | Elesta RDO374; frontseitiger Serviceanschluss vorne am Regler |
| Verbindung | TX, RX und gemeinsame Signalmasse / GND |
| USB | Datenkabel und stabile Versorgung entsprechend dem Entwicklungsboard |

## Belegung des frontseitigen PC-Serviceanschlusses

Der Anschluss ist vorne am Elesta-Regler als **PC-Service** gekennzeichnet
(Serviceschnittstelle, Position 3 in der Bedienuebersicht).
Die folgende, nicht vom Hersteller bestaetigte Belegung beschreibt den dokumentierten Aufbau beim **Blick von vorne auf den
Regler, von unten nach oben**. RX und TX beziehen sich auf den ESP32.

| Position von unten | Signal aus ESP-Sicht | Verbindung | Richtung im Normalbetrieb |
|---|---|---|---|
| 1 - ganz unten | GND | ESP32 GND | Gemeinsame Signalmasse |
| 2 | RX - Empfang ESP | ESP32 GPIO 16 / RX | Regler sendet zum ESP32 |
| 3 | Leer | Nicht anschliessen | - |
| 4 | TX - Senden ESP | ESP32 GPIO 17 / TX | ESP32 sendet zum Regler |
| 5 - ganz oben | Leer | Nicht anschliessen | - |

```text
Frontansicht am Regler

oben     [ frei       ]  Position 5
         [ TX ESP     ]  Position 4 --> GPIO 17 (ESP sendet)
         [ frei       ]  Position 3
         [ RX ESP     ]  Position 2 --> GPIO 16 (ESP empfaengt)
unten    [ GND        ]  Position 1 --> GND
```

Die Positionszahlen sind eine Orientierungshilfe, keine bestaetigte
Hersteller-Pinnummerierung. Die als leer angegebenen Kontakte bleiben frei.
Die elektrischen Pegel sind noch nicht dokumentiert. Vor dem Anschluss Pegel und galvanische Sicherheit anhand der Herstellerunterlagen pruefen. Bei abweichenden Pegeln ist eine geeignete Schnittstelle erforderlich. Die Beschreibung bildet
den angegebenen Aufbau ab; fuer einen direkten GPIO-Anschluss muessen
ESP32-kompatible 3,3-V-Logikpegel vorliegen.

## Normalbetrieb: Lesen und Schreiben

```mermaid
flowchart LR
    TX[ESP32 GPIO 17 / TX] --> ERX[PC-Service / Position 4 von unten]
    ETX[PC-Service / Position 2 von unten] --> RX[ESP32 GPIO 16 / RX]
    EGND[ESP32 GND] --- RGND[PC-Service / Position 1 ganz unten]
```

| Von | Nach | Funktion |
|---|---|---|
| ESP32 GPIO 17 / TX | PC-Service / Position 4 von unten / Regler RX | Anfragen senden |
| PC-Service / Position 2 von unten / Regler TX | ESP32 GPIO 16 / RX | Antworten empfangen |
| ESP32 GND | PC-Service / Position 1 ganz unten / GND | Gemeinsames Bezugspotential |

TX und RX werden jeweils gekreuzt verbunden. Die Versorgung des ESP32 erfolgt
ueber USB; eine Versorgung aus dem Regleranschluss ist hier nicht vorgesehen.

## Snifferbetrieb: PC und Regler mitlesen

Die bestehende PC-Regler-Verbindung bleibt bestehen. Der ESP32 liest beide
Signalrichtungen an den fuer ihn geeigneten Logiksignalen mit:

| Mitgelesene Richtung | ESP32-Eingang |
|---|---|
| Regler TX -> PC RX | GPIO 16 / RX16 |
| PC TX -> Regler RX | GPIO 17 / RX17 |
| Gemeinsame Signalmasse | GND |

Im Sniffermodus konfiguriert die Firmware beide GPIOs als Eingaenge und sendet
keine RDO-com-Anfragen. Den Sniffermodus vor dem parallelen Anschluss an eine
aktive PC-Regler-Verbindung aktivieren, damit GPIO 17 nicht als Sender arbeitet.

## Kommunikation und Inbetriebnahme

- Standard: **9600 Baud, 8N1**, RDO-com; gespeicherte Einstellungen koennen abweichen.
- Regler und ESP32 muessen dieselbe Baudrate verwenden. Parameter 137 steuert
  die Schnittstellen-Baudrate des Reglers.
- GPIO 16/17 sind fest in der Firmware hinterlegt; die USB-Verbindung dient
  getrennt davon zum Flashen und fuer den seriellen Monitor mit 115200 Baud.
- Erstinstallation auf dem S3: Firmware und LittleFS per USB uebertragen.
- Danach die Weboberflaeche ueber das AP-WLAN oder das Heimnetz aufrufen.
  AP-Passwort: `esp_pwd`; Webanmeldung: `esp_user` und `esp_pwd` aus `secrets.yaml`.
- Zuerst im Normalbetrieb den Empfang plausibler Messwerte kontrollieren.
  Im Snifferbetrieb die Eintraege `RX16` und `RX17` auf beiden Richtungen pruefen.

Die Protokollimplementierung befindet sich in include/elesta_protocol.h.
