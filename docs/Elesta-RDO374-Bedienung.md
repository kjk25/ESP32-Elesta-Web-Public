# Elesta RDO374 – Bedienoberfläche

Die folgenden Aufnahmen zeigen die Weboberfläche des ESP32 am Elesta-Regler einer Wärmepumpe. Auf den Bildern stehen ESP32-Firmware 0.1.171 und GUI 0.1.169. Die angezeigten Werte sind Momentaufnahmen.

## Übersicht

Die Übersicht zeigt Betriebsart, Daten-Wartezeit, Anzahl der Antworten, WLAN-Verbindung und Regleruhr. Außen-, Vorlauf-, Warmwasser- und Puffertemperatur werden mit den verfügbaren Sollwerten dargestellt. Im Beispiel ist die Betriebsart am Schalter als „Unbekannt“ gekennzeichnet.

![Übersicht](images/elesta-rdo374/01-uebersicht.png)

## Temperaturen

Die Temperaturansicht zeigt die Istwerte und aktiven Sollwerte. Beim Warmwasser nennt die Oberfläche die Quelle Route 0x15, Register 0x00CF. Der Puffer-Sollwert stammt laut Anzeige aus dem aktiven RDO-Sollwert. Nicht verfügbare Werte erscheinen als Striche.

![Temperaturen](images/elesta-rdo374/02-temperaturen.png)

### Solltemperaturen

Vorlauf, Puffer und aktiver Warmwasser-Sollwert sind in dieser Ansicht nur zur Anzeige vorgesehen. Die darunter aufgeführten Raum- und Warmwasser-Sollwerte für Frost, Reduziert und Normal sowie der Legionellen-Sollwert lassen sich bearbeiten. Änderungen werden über „Speichern“ an den Regler übergeben. Im Bild fehlen Antworten für fünf Sollwerte.

![Solltemperaturen](images/elesta-rdo374/03-solltemperaturen.png)

## Zähler

Die Ansicht zeigt Betriebsstunden und Starts der Erzeugerstufen sowie den Zähler und das Datum der letzten Parameteränderung. Die Werte im Bild sind Beispiele des angeschlossenen Reglers.

![Zähler](images/elesta-rdo374/04-zaehler.png)

## Relais und IO

„Relais / IO lesen“ fragt die Ein- und Ausgänge ab. Beim Grundgerät werden unter anderem Pumpenrelais, Relais Q6 und Q7 sowie PWM-Ausgänge mit ihrem Zustand angezeigt. Ein Strich kennzeichnet einen nicht vorliegenden Wert.

![Relais und Analogausgänge](images/elesta-rdo374/05-relais.png)

Die aufgeklappten Bereiche zeigen die Zonenpumpe, die Mischerausgänge und die Digitaleingänge. Die Registeradressen stehen jeweils neben der Bezeichnung.

![Zone 1 und Digitaleingänge](images/elesta-rdo374/06-zone-eingaenge.png)

## Schaltuhr für Zone 1

Pro Wochentag sind bis zu drei Zeitfenster für den Normalbetrieb in 15-Minuten-Schritten sichtbar. Außerhalb gilt der Absenkbetrieb gemäß Betriebsart. „Zeiten lesen“ lädt die Zeiten vom Regler, „Geänderte Tage speichern“ überträgt bearbeitete Tage. Im Bild ist für jeden Tag 07:00 bis 22:30 Uhr eingetragen.

![Schaltuhr Zone 1](images/elesta-rdo374/07-schaltuhr.png)


## Warmwasser-Schaltuhr

Für jeden Wochentag lassen sich bis zu drei Zeitfenster in 15-Minuten-Schritten einstellen. Innerhalb der Zeitfenster gilt der Normal-Sollwert, außerhalb der reduzierte Sollwert. Parameter 175 und die Betriebsart können die Freigabe beeinflussen. Im Beispiel sind 05:00–07:00 und 17:00–21:00 eingetragen. „Zeiten lesen“ lädt die Reglerzeiten, „Geänderte Tage speichern“ überträgt die bearbeiteten Tage.

![Warmwasser-Schaltuhr](images/elesta-rdo374/08-ww-schaltuhr.png)

## Systemregister und Fehlerspeicher

Die Systemansicht zeigt die Register 90 bis 99 der aufgeführten Systemgruppe und den Fehlerspeicher. Passwortwerte bleiben verborgen. Im Beispiel wird RDO374 erkannt und der Fehlerspeicher zeigt leere Einträge. Die Schaltfläche zum Löschen des Fehlerspeichers verändert den Reglerzustand und sollte bewusst verwendet werden.

![Systemregister und Fehlerspeicher](images/elesta-rdo374/09-systemregister.png)

## Service-Datenpunkte

Die Serviceansicht zeigt Route, Register, Bezeichnung, Wert, Status und Rohdaten. Einzelne Datenpunkte lassen sich lesen oder filtern. Beim Lesen aller Servicewerte kann der Vorgang gestoppt werden. Ein Status ungleich null bedeutet laut Anzeige nicht automatisch einen Fehler. Die Zuordnung des Rücklauf-Sollwerts ist als vorläufig gekennzeichnet.

![Service-Datenpunkte](images/elesta-rdo374/10-service.png)

## Techniker 1

Die Ansicht enthält Parameter 100–199 mit Register, aktuellem Wert und Auswahl beziehungsweise Beschreibung. Das Bild zeigt unter anderem Energieart, Erzeugertyp, Hydraulik, Mischerlaufzeit und Warmwasser-Hydraulik. „Aktiv lesen“ liest die aktiven Werte. Änderungen an Anlagenparametern können den Betrieb der Heizung beeinflussen.

![Techniker 1](images/elesta-rdo374/11-techniker-1.png)


## Kommunikation

Der Verbindungsstatus zeigt den Live-Zustand, Registerantworten, Daten-Wartezeit und Laufzeit. Im Beispiel wird RDO-com mit 19200 Baud und 8N1 angezeigt. Die Oberfläche nennt Header-XOR und CRC-16/XMODEM für die Frames. Die Baudrate kann ausgewählt und gespeichert werden. Der UART-Sniffer ist über denselben Bereich erreichbar.

![Kommunikation](images/elesta-rdo374/12-kommunikation.png)

### Dynamische Werte mitschneiden

Für einen Mitschnitt wird die Laufzeit in Sekunden eingestellt. „Start“ und „Stop“ steuern die Aufzeichnung, „Auswerten“ öffnet die Auswertung. Über „CSV“ lassen sich die Daten exportieren. Im Bild ist die Aufzeichnung gestoppt und enthält noch keine Änderungen.

![Dynamische Werte](images/elesta-rdo374/13-dynamische-werte.png)

## WLAN

Die WLAN-Ansicht zeigt Verbindung, Signalstärke, RSSI, Netzwerkadressen und den Status des Fallback-Access-Points. „WLAN einrichten“ öffnet die Einrichtung. Netzwerkkennungen und Adressen wurden für diese Dokumentation verdeckt.

![WLAN](images/elesta-rdo374/14-wlan.png)

## MQTT

Die MQTT-Ansicht zeigt den Verbindungsstatus und die Eingabefelder für Broker, Port und Benutzer. Ein gespeichertes Passwort bleibt beim leeren Passwortfeld erhalten. „Speichern und verbinden“ übernimmt die Einstellungen und stellt die Verbindung her. Broker und Benutzer wurden für diese Dokumentation verdeckt.

![MQTT](images/elesta-rdo374/15-mqtt.png)
