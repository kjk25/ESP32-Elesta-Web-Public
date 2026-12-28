# ESP32 Elesta Web

[![Elesta RDO374 – Übersicht](docs/images/elesta-rdo374/01-uebersicht.png)](docs/Elesta-RDO374-Bedienung.md)

[Bilddokumentation der Bedienoberfläche](docs/Elesta-RDO374-Bedienung.md)

Weboberfläche und MQTT-Anbindung für Elesta-Domotesta-Regler der RDO3x4-Familie, entwickelt am RDO374.

## Funktionen

- Anzeige von Temperaturen, Sollwerten und Zählern
- Abfrage von Relais, Ein- und Ausgängen sowie Servicedatenpunkten
- Anzeige und Bearbeitung unterstützter Sollwerte und Schaltzeiten
- MQTT-Discovery für Home Assistant
- WLAN-, MQTT- und Diagnoseansichten

## Hardware und Anschluss

[Hardware, Anschlussbelegung und Snifferbetrieb](docs/HARDWARE.md)

## Voraussetzungen

PlatformIO mit Arduino-Framework und ein ESP32-S3-N16R8 werden für das Standardziel verwendet. Die Schnittstelle zum Regler muss elektrisch kompatibel sein. Vor dem Anschluss Pegel und Belegung anhand der Herstellerunterlagen prüfen. Reglerparameter und Schreibzugriffe können den Heizbetrieb beeinflussen.

## Einrichtung

1. Repository klonen und PlatformIO öffnen.
2. secrets.example.yaml nach secrets.yaml kopieren.
3. Eigene Zugangsdaten eintragen. Für den Webzugang und den Access Point sind ein Benutzername und ein Passwort mit 8 bis 63 Zeichen erforderlich. WLAN, OTA und MQTT nach Bedarf konfigurieren.
4. Firmware mit `pio run` bauen. Bei der Erstinstallation Firmware und LittleFS per USB auf das passende Board übertragen.
5. Für OTA die Zieladresse im lokalen PlatformIO-Profil oder beim Upload angeben. Keine lokalen Zugangsdaten einchecken.

## Projektstruktur

- `src/` – Firmware
- `include/` – Protokoll und Service-Datenpunkte
- `data/` – Weboberfläche für LittleFS
- `tools/private_config.py` – Einlesen lokaler Einstellungen
- `tests/` – Protokoll- und Sicherungstests

## Hinweise

Registerzuordnungen und verfügbare Funktionen können je nach Regler und Anlagenkonfiguration abweichen. Datenpunkte mit vorläufiger Zuordnung sind in der Oberfläche entsprechend gekennzeichnet. Die Oberfläche sollte nur in einem vertrauenswürdigen Netzwerk betrieben werden.

Persönliche Anlagenprotokolle, Screenshots und Zugangsdaten sind in dieser Veröffentlichung nicht enthalten.
