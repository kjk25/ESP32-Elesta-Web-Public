'use strict';

const WEB_VERSION='0.1.169';

const set=(id,v)=>{const e=document.getElementById(id);if(e&&e.textContent!==String(v))e.textContent=v};

const wait=ms=>new Promise(resolve=>setTimeout(resolve,ms));

let activeTechRead=null;

let ws=null;

let wsLive=false;

let fallbackTimer=null;

let wsReconnectTimer=null;

let clockRead=false;
const staleParamRegisters=new Set();

function paramReg(row){
  return row?.[1]?'0x'+String(row[1]).slice(2).toUpperCase():'';
}

function markParamRegisterStale(reg){
  if(reg)staleParamRegisters.add('0x'+String(reg).replace(/^0x/i,'').toUpperCase());
}

function markParamRowsStale(rows){
  rows.forEach(row=>markParamRegisterStale(paramReg(row)));
}

const tech1Params=[

['100','0x0064','Par 100 Energie'],['102','0x0066','Par 102 W.Erzeugertyp'],['110','0x006E','Par 110 Anlagetyp Hydraulik'],['111','0x006F','Par 111 Ext. Mischerkreise am D-Bus'],['112','0x0070','Par 112 Mischer-Antrieb'],['113','0x0071','Par 113 Mischerlaufzeit'],['116','0x0074','Par 116 Warmwasser-Hydraulik'],['117','0x0075','Par 117 Ausruestung Warmwasser-Speicher'],['118','0x0076','Par 118 Warmwasser Elektroeinsatz'],['120','0x0078','Par 120 Eingang Ext.1/Analogeingang (Klemme 35)'],['121','0x0079','Par 121 Eingang Ext.2/Analogeingang (Klemme 34)'],['122','0x007A','Par 122 Eingang Ext.3/Analogeingang Bag (Klemme 33)'],['123','0x007B','Par 123 Eingang Ext.5/Analogeingang Bwpv2 (Bres) (Klemme 31)'],['124','0x007C','Par 124 Aussentemperaturfuehler Eingang Ba (Klemme 26)'],['125','0x007D','Par 125 Primaerfuehler Eingang Br (Klemme 27)'],['126','0x007E','Par 126 Optoeingang Bh2 (Klemme 4)'],['127','0x007F','Par 127 Analogeingang Bv (Klemme 29)'],['128','0x0080','Par 128 Analogeingang Brue (Klemme 30)'],['129','0x0081','Par 129 Freier Uhrenkanal Ausgabe'],['130','0x0082','Par 130 Anzeige 1 bei Grundanzeige'],['131','0x0083','Par 131 Anzeige 2 bei Grundanzeige'],['132','0x0084','Par 132 Statusanzeige bei Grundanzeige'],['133','0x0085','Par 133 Uhrzeit-Quelle'],['135','0x0087','Par 135 Automatische Sommerzeit-Umschaltung'],['136','0x0088','Par 136 Automatische Winterzeit-Umschaltung'],['137','0x0089','Par 137 Baudrate Schnittstelle Service/PC'],['138','0x008A','Par 138 Regleradresse'],['139','0x008B','Par 139 Ferneinstellung der Betriebsart'],['140','0x008C','Par 140 Schaltdifferenz W.Erzeuger Regelung'],['143','0x008F','Par 143 Minimale W.Erzeugerlaufzeit'],['150','0x0096','Par 150 W.Erzeugerminimalbegr. intern'],['151','0x0097','Par 151 W.Erzeugermaximalbegr. absolut'],['152','0x0098','Par 152 W.Erzeugermaximalbegr. Heizbetrieb'],['153','0x0099','Par 153 Vorlaufminimalbegrenzung'],['154','0x009A','Par 154 Vorlaufmaximalbegrenzung'],['160','0x00A0','Par 160 Fixpunkt Mischer- und Heizkreis'],['161','0x00A1','Par 161 Witterungstemperatur im Auslegepunkt'],['162','0x00A2','Par 162 Vorlauftemperatur im Auslegepunkt'],['164','0x00A4','Par 164 Adaptierter Fixpunkt'],['165','0x00A5','Par 165 Adapt. Vorlauftemp. im Auslegepunkt'],['167','0x00A7','Par 167 Heizkennlinienadaption'],['168','0x00A8','Par 168 Ueberhoehung W.Erzeuger/Vorlauftemp.'],['169','0x00A9','Par 169 Zuweisung Aussentemperaturfuehler'],['170','0x00AA','Par 170 Gebaeudetraegheit'],['171','0x00AB','Par 171 Uebergabetemp. bei Schnellaufheizung'],['172','0x00AC','Par 172 Optimierung der Schaltzeiten'],['175','0x00AF','Par 175 Optimierung Warmwasserladung'],['176','0x00B0','Par 176 Optimierung der WP-Ausschaltungen'],['177','0x00B1','Par 177 Optim. WW-Ladung mit WP und elektr.'],['180','0x00B4','Par 180 Tagesheizgrenze'],['181','0x00B5','Par 181 Sommer Heizgrenzenautomatik'],['182','0x00B6','Par 182 Raumfuehler der Fernbedienung'],['183','0x00B7','Par 183 Raumeinfluss des Raumfuehlers'],['185','0x00B9','Par 185 Sommerkick Pumpe/Mischer'],['186','0x00BA','Par 186 Nachlaufzeit der Zonenpumpen'],['187','0x00BB','Par 187 Anlagefrostschutztemperatur'],['188','0x00BC','Par 188 Nachlaufzeit der dir. Zonenpumpe'],['190','0x00BE','Par 190 Maximalwarmwassersollwertbegrenzung'],['191','0x00BF','Par 191 Schaltdifferenz Warmwasser'],['192','0x00C0','Par 192 Legionellenfunktion bei WW'],['193','0x00C1','Par 193 W.Erzeugerueberhoehung bei WW Fuehler'],['196','0x00C4','Par 196 Warmwasservorrang bei WW-Ladung'],['197','0x00C5','Par 197 Nachlaufzeit WW-Ladepumpe'],['198','0x00C6','Par 198 Umschaltung Warmwasser elektrisch'],['199','0x00C7','Par 199 WW-Zwangsladung']];

const tech2Params=[

['10F','0x0325','Par 10F Pufferspeichertyp'],['10J','0x0327','Par 10J Solarkollektorhydraulik'],['10P','0x032C','Par 10P WP-Zusatzfunktion'],['10r','0x0331','Par 10r WP-Anfahrentlastung'],['11c','0x0334','Par 11c Handbetrieb'],['11J','0x0335','Par 11J Direkte Heizpumpe Ausgang'],['12A*','0x0338','Par 12A Bivalentschaltpunkt-Ausgabe'],['12b*','0x0339','Par 12b Error-Ausgabe'],['12h','0x033A','Par 12h Analogeingang Bk (Klemme 28)'],['12J','0x033B','Par 12J Optoeingang Bh1 (Klemme 3)'],['13A','0x033E','Par 13A Ferneinstellung Zonenbetriebsart'],['14h','0x034E','Par 14h Wiedereinschaltverz. Stufe 1'],['14L','0x0350','Par 14L Waermeerzeugernachlauf WW'],['14r','0x0353','Par 14r Festwertregelung'],['15b*','0x0352','Par 15b Abstand W.Erzeuger/Speichertemp.'],['15h','0x0358','Par 15h Verzoegerung Hochdruckstoerung'],['15J','0x0359','Par 15J Verzoegerung Niederdruckstoerung'],['15L','0x035A','Par 15L Verzoegerung WP-Stoerung 3'],['15n','0x035B','Par 15n Verzoegerung WP-Stoerung 4'],['15P*','0x039D','Par 15P Mode WP-Stoerung 3'],['15r*','0x039E','Par 15r Mode WP-Stoerung 4'],['16c','0x035E','Par 16c Raumsollwert normal nach Aussentemp.'],['18A','0x0370','Par 18A Primaerpumpenvorlauf'],['18b','0x0371','Par 18b Primaerpumpennachlauf'],['18c','0x0372','Par 18c Funktion freier Schaltuhr'],['18d','0x0373','Par 18d WP-Test'],['19J','0x0381','Par 19J Funktion Bivalenzsch. WW-elektr.'],['1E4','0x01BC','Par 1E4 WP Max. Vorlauftemp. 1'],['1E6','0x01BE','Par 1E6 Frostschutztemperatur WP'],['1E7','0x01BF','Par 1E7 Max. WW-Sollwert bei WP'],['1EA','0x021C','Par 1EA Pufferspeicher-Ladepumpe Ausgang'],['1Ed','0x021F','Par 1Ed Primaerpumpe/Ventilator Ausgang'],['1F0','0x01C2','Par 1F0 Stufe 3 Hydraulik'],['1F1','0x01C3','Par 1F1 Stufe 3 Ausgang'],['1F2','0x01C4','Par 1F2 Funktion Bivalenzschaltpunkt'],['1F4','0x01C6','Par 1F4 Schaltdifferenz'],['1F5','0x01C7','Par 1F5 Stufe 3 min. Einschaltverz.'],['1F7','0x01C9','Par 1F7 Stufe 3b Ausgang'],['1J0*','0x01F1','Par 1J0 Kuehlen'],['1L0*','0x01CD','Par 1L0 Luefter Sequenz'],['1n8*','0x01F2','Par 1n8 Mode WP-Frostschutz'],['1n9*','0x01F3','Par 1n9 Schaltdifferenz WP-Frostschutz'],['1nc*','0x01F4','Par 1nc Sollwertschiebung nach Delta-Temp.'],['1P0*','0x0212','Par 1P0 Schwimmbad-Kreis']];

tech2Params.push(
  ['13b*','0x033F','Par 13b Energieerzeugerkreisbetriebsart (Ferneinstellung)'],
  ['13c*','0x0340','Par 13c Warmwasserkreisbetriebsart (Ferneinstellung)']
);

const setpointParams=[
  ['Vorlauf','0x00D1','Sollwert Vorlauftemperatur (aktiv, vom Regler berechnet)'],
  ['Puffer','0x0119','Sollwert Puffertemperatur (aktiv, vom Regler berechnet)'],
  ['WW','0x00CF','Sollwert Warmwassertemperatur (aktiv, vom Regler bestimmt)'],
  ['WP','0x0288','Sollwertbegrenzung WP-Vorlauftemperatur (RDO-Anzeige 29*)'],
  ['W.Erzeuger','0x014B','Sollwert W.Erzeuger-/WP-Rücklauftemperatur (Zuordnung noch vorläufig)'],
  ['Raum','0x003C','Frost-Sollwert Raumtemperatur'],
  ['Raum','0x003D','Reduziert-Sollwert Raumtemperatur'],
  ['Raum','0x003E','Normal-Sollwert Raumtemperatur'],
  ['WW','0x0046','Frost-Sollwert Warmwassertemperatur'],
  ['WW','0x0047','Reduziert-Sollwert Warmwassertemperatur'],
  ['WW','0x0048','Normal-Sollwert Warmwassertemperatur'],
  ['WW','0x0049','Legionellen-Sollwert Warmwassertemperatur']
];
const systemParams=[
  ['+90','0x005A','Par +90 Applikation, Passwort'],
  ['+91','0x005B','Par +91 Fehlerspeicher loeschen'],
  ['+92','0x005C','Par +92 Start/Stop-Aufheizprogramm'],
  ['+96','0x0060','Par +96 Lese-Passwort zur Schnittstelle'],
  ['+97','0x0061','Par +97 Schreib-Passwort zur Schnittstelle'],
  ['+98','0x00CB','Par +98 RDO-Typ'],
  ['+99','0x0063','Par +99 Kalibrierung zu 0..5V-Eingang']
];

const relayIoRows=[
  ['+50','0x0050','Relais W.Erzeuger Stufe 1 (K14)','bool'],
  ['+51','0x0051','Relais Q6 (K6)','bool'],
  ['+52','0x0052','Relais Q7 (K7)','bool'],
  ['+53','0x0053','Relais KK/HK-Pumpe (K8)','bool'],
  ['+54','0x0054','Relais Warmwasserpumpe (K15)','bool'],
  ['+58','0x0058','PWM Ausgang 1 (K24)','percent'],
  ['+59','0x0059','PWM Ausgang 2 (K23)','percent'],
  ['+5A',null,'Relais Q44 (K44)','fixed-off','Foto/Log: 0 AUS'],
  ['+5B',null,'Relais Q42 (K42)','fixed-off','Foto/Log: 0 AUS'],
  ['+5C',null,'Relais Q41 (K41)','fixed-off','Foto/Log: 0 AUS']
];

const zoneIoRows=[
  ['+65','0x011A','Relais Zonenpumpe (K9)','bool'],
  ['+66','0x011B','Relais Mischer auf (K10)','bool'],
  ['+67','0x0120','Relais Mischer zu (K11)','bool']
];

const digitalIoRows=[
  ['1','0x0158','Ext. 1 (K35)','bool'],
  ['2','0x0159','Ext. 2 (K34)','bool'],
  ['6','0x02BC','Bh1 (K3)','bool'],
  ['7','0x02BD','Bh2 (K4)','bool'],
  ['8.1','0x025F','Ext. 8.1 (K28)','bool'],
  ['8.2','0x0260','Ext. 8.2 (K28)','bool'],
  ['8.3','0x0261','Ext. 8.3 (K28)','bool'],
  ['8.4','0x0262','Ext. 8.4 (K28)','bool']
];

markParamRowsStale(tech1Params);
markParamRowsStale(tech2Params);
markParamRowsStale(systemParams);
markParamRowsStale(setpointParams);

const confidentialParamRegisters=new Set(['0x005A','0x0060','0x0061']);
const readOnlyParamRegisters=new Set(['0x00A4','0x00A5','0x0269','0x026A','0x005F','0x00CB','0x00D1','0x0119','0x00CF','0x0288','0x014B']);
const protectedParamRegisters=new Set(['0x005A','0x005B','0x005C','0x0060','0x0061']);

const paramFormatOverrides={
  '0x0269':value=>({value:String(Math.round(Number(value))),detail:'Anzahl der Parameter-Änderungen'}),
  '0x026A':value=>{
    const n=Number(value);
    if(!Number.isFinite(n))return{value:'--',detail:''};
    const day=Math.floor(n);
    const month=Math.round((n-day)*100);
    if(day>=1&&day<=31&&month>=1&&month<=12){
      return{value:`${String(day).padStart(2,'0')}.${String(month).padStart(2,'0')}.`,detail:'Tag und Monat der letzten Parameter-Aenderung'};
    }
    return{value:String(Number.isInteger(n)?n:n.toFixed(2)),detail:'Datum nicht eindeutig dekodierbar'};
  },
  '0x00CB':value=>{
    const n=Number(value);
    if(!Number.isFinite(n))return{value:'--',detail:''};
    const type=Math.round(n);
    const known={354:'RDO354',374:'RDO374',384:'RDO384'};
    if(known[type])return{value:String(type),detail:known[type]};
    if(type===0)return{value:'0',detail:'Kein RDO-Typ im gelesenen Wert; erwartet 354, 374 oder 384'};
    return{value:String(type),detail:'Unbekannter RDO-Typ; erwartet 354, 374 oder 384'};
  }
};

const valueByRegister={

  '0x000A':data=>fmt(data.aussen)+' °C',

  '0x000E':data=>fmt(data.vorlaufIst)+' °C',

  '0x00D1':data=>fmt(data.vorlaufSoll)+' °C',

  '0x0003':data=>fmt(data.wwIst)+' °C',

  '0x0004':data=>fmt(data.wwSoll)+' °C',
  '0x00CF':data=>fmt(data.wwSoll)+' °C',

  '0x0018':data=>fmt(data.pufferIst)+' °C',

  '0x0019':data=>fmt(data.pufferSoll)+' °C',
  '0x0119':data=>fmt(data.pufferSoll)+' °C',

  '0x002D':data=>`${Math.round(Number(data.leistung)||0)}%`,

  '0x001E':data=>Math.round(Number(data.bh1Stunden)||0)+' h',

  '0x001F':data=>Math.round(Number(data.bh2Stunden)||0)+' h',

  '0x0021':data=>Math.round(Number(data.stufe3Stunden)||0)+' h',

  '0x0025':data=>Math.round(Number(data.wwElektrischStunden)||0)+' h',

  '0x0028':data=>Math.round(Number(data.bh1Einschaltungen)||0),

  '0x0029':data=>Math.round(Number(data.bh2Einschaltungen)||0),

  '0x002B':data=>Math.round(Number(data.stufe3Einschaltungen)||0),

  '0x002F':data=>Math.round(Number(data.wwElektrischEinschaltungen)||0),

  '0x00DB':data=>Math.round(Number(data.applikation)||0),

  '0x00F0':data=>Math.round(Number(data.fehler90)||0),

  '0x00F1':data=>Math.round(Number(data.fehler91)||0),

  '0x00F2':data=>Math.round(Number(data.fehler92)||0),

  '0x00F3':data=>Math.round(Number(data.fehler93)||0),

  '0x00F4':data=>Math.round(Number(data.fehler94)||0),

  '0x00F5':data=>Math.round(Number(data.fehler95)||0)

};

const paramEnums={
  '0x0064':{
    "0":"Ohne Waermeerzeuger",
    "50":"Sole/Wasser-Waermepumpe mit Ueberwachung",
    "51":"Wasser/Wasser-Waermepumpe mit Ueberwachung",
    "52":"Luft/Wasser-Waermepumpe mit Ueberwachung",
    "53":"Luft/Wasser-Kombi-Waermepumpe mit Ueberwachung",
    "54":"Waermepumpe mit Direktverdampfer",
    "60":"Luft/Luft-Waermepumpe kombiniert mit Wasser/Wasser-Waermepumpe",
    "62":"Luft/Luft-Waermepumpe kombiniert mit Luft/Wasser-Waermepumpe"
  },
  '0x0066':{
    "1":"W.Erzeuger 1-stufig"
  },
  '0x006E':{
    "1":"Nur Mischerkreis"
  },
  '0x006F':{
    "0":"Kein Modul RZM510"
  },
  '0x0070':{
    "3":"3-Punkt-Antrieb"
  },
  '0x0074':{
    "6":"Wasserweiche vor Pufferspeicher"
  },
  '0x0075':{
    "1":"Fuehler"
  },
  '0x0076':{
    "4":"WE-Pumpe (K8)"
  },
  '0x0078':{
    "55":"Ext. Sollwert 'Legionellen' WW"
  },
  '0x0079':{
    "14":"Ext. WW-Zwangsladung"
  },
  '0x007A':{
    "25":"Pufferspeicher-/WP-Ruecklauffuehler"
  },
  '0x007B':{
    "0":"Keine Funktion"
  },
  '0x007C':{
    "1":"Aussenfuehler 1"
  },
  '0x007D':{
    "33":"WP Primaerfuehler"
  },
  '0x007E':{
    "0":"Betriebsstundenzaehler"
  },
  '0x007F':{
    "23":"Vorlauffuehler Mischer 1"
  },
  '0x0080':{
    "31":"WP Vorlauffuehler 1"
  },
  '0x0081':{
    "0":"Keine Anwendung"
  },
  '0x0082':{
    "0":"Anzeige 1 AUS",
    "1":"Warmwassertemperatur Ist",
    "2":"Warmwassertemperatur 2 Ist",
    "10":"Aussentemperatur",
    "12":"Raumtemperatur",
    "14":"Vorlauftemperatur Mischer 1 Ist",
    "20":"Ruecklaufbegrenzertemperatur",
    "21":"Energieerzeugertemperatur",
    "24":"Pufferspeichertemperatur 1 / WP-Ruecklauftemperatur",
    "25":"Pufferspeichertemperatur 2",
    "28":"Kollektortemperatur 1",
    "29":"WP-Vorlauftemperatur 1",
    "30":"Betriebsstunden Energieerzeuger Stufe 1",
    "31":"Betriebsstunden Energieerzeuger Stufe 2",
    "33":"Betriebsstunden Energieerzeuger Stufe 3",
    "34":"Betriebsstunden Solarkollektorpumpe",
    "35":"Leistung Kollektor",
    "36":"Energie Kollektor summiert",
    "37":"Betriebsstunden WW-elektrisch",
    "40":"Einschaltungen Energieerzeuger Stufe 1",
    "41":"Einschaltungen Energieerzeuger Stufe 2",
    "43":"Einschaltungen Energieerzeuger Stufe 3",
    "45":"Energieerzeugerleistung",
    "47":"Einschaltungen WW-elektrisch",
    "51":"Sollwert Warmwassertemperatur",
    "52":"Sollwert Warmwassertemperatur 2",
    "60":"Gebaeudebezogene Aussentemperatur",
    "62":"Sollwert Raumtemperatur",
    "64":"Vorlauftemperatur Mischer 1 Sollwert",
    "70":"Ruecklaufbegrenzungstemperatur Sollwert",
    "71":"Energieerzeugertemperatur Sollwert",
    "74":"Pufferspeichertemperatur 1 / WP-Ruecklauftemperatur Sollwert",
    "75":"Pufferspeichertemperatur 2 Sollwert",
    "78":"Kollektor-Differenztemperatur",
    "79":"Max. WP-Vorlauftemperatur 1 Sollwert",
    "81":"Jahr",
    "83":"Betriebszustandsanzeige Waermepumpe",
    "85":"Ausgangssignal PWM1",
    "120":"WP-Vorlauftemperatur 2",
    "121":"WP-Primaertemperatur 1",
    "122":"WP-Verdampfertemperatur",
    "123":"Aktuelles Delta T Abtauung",
    "124":"WP-Primaertemperatur 2",
    "125":"WP-Sauggastemperatur",
    "126":"WP-Verdampfertemperatur 2",
    "170":"Max. WP-Vorlauftemperatur 2 Sollwert",
    "172":"Referenz Delta T Abtauung"
  },
  '0x0083':{
    "14":"Vorlauftemperatur Mischer Ist"
  },
  '0x0084':{
    "1":"Nur in Cursor Pos. Service oder Hand"
  },
  '0x0085':{
    "0":"Interne Uhr"
  },
  '0x0087':{
    "05.03":"Letztes Wochenende, Maerz"
  },
  '0x0088':{
    "05.10":"Letztes Wochenende, Oktober"
  },
  '0x0089':{
    "9600":"9600 Baud"
  },
  '0x008B':{
    "1":"Ferneinstellung der Betriebsart"
  },
  '0x00A7':{
    "0":"AUS (manuell und automatisch)"
  },
  '0x00A9':{
    "1":"Aussenfuehler 1"
  },
  '0x00AA':{
    "2":"Normale Bauweise"
  },
  '0x00AB':{
    "0":"Spar (Fussbodenheizung)"
  },
  '0x00AC':{
    "0":"AUS, Schaltzeit nach Heizkreisuhr"
  },
  '0x00AF':{
    "0":"Ladebeginn nach WW-Schaltuhr"
  },
  '0x00B0':{
    "1":"Absenken erst wenn WP AUS"
  },
  '0x00B1':{
    "0":"AUS"
  },
  '0x00B4':{
    "1":"EIN"
  },
  '0x00B6':{
    "0":"Inaktiv"
  },
  '0x00B9':{
    "1":"Sommerkick EIN"
  },
  '0x00C0':{
    "6":"Bei erster Ladung am Samstag"
  },
  '0x00C4':{
    "2":"Voller Vorrang, Heizbetrieb unterbr."
  },
  '0x00C6':{
    "104":"WW-elektr. bei Legionellenfunktion"
  },
  '0x00C7':{
    "0":"Keine Zwangsladung"
  },
  '0x01C2':{
    "7":"Im Heizbet. oder bei WW (unbedingt)"
  },
  '0x01C3':{
    "1":"Ext. Relais an PWM1 (K24)"
  },
  '0x01C4':{
    "0":"Ohne Bivalenzschaltpunkt"
  },
  '0x01C9':{
    "0":"Keine Anwendung"
  },
  '0x01F1':{
    "0":"Kein Kuehlen"
  },
  '0x01F2':{
    "0":"Abschaltung WP"
  },
  '0x01F4':{
    "0":"AUS"
  },
  '0x0212':{
    "0":"Keine Funktion"
  },
  '0x021C':{
    "12":"Stufe 2 EIN (K6)"
  },
  '0x021F':{
    "13":"Stufe 2 AUS (K7)"
  },
  '0x0325':{
    "1":"1 Fuehler im Pufferspeicher"
  },
  '0x0327':{
    "0":"Kein Solarbetrieb"
  },
  '0x032C':{
    "0":"AUS"
  },
  '0x0331':{
    "0":"AUS"
  },
  '0x0334':{
    "0":"WP AUS, Pumpen EIN, el. Energie EIN"
  },
  '0x0335':{
    "0":"Keine Anwendung"
  },
  '0x0338':{
    "0":"Keine Anwendung"
  },
  '0x0339':{
    "0":"Keine Anwendung"
  },
  '0x033A':{
    "120":"WP-Stoerung, Stufe 1"
  },
  '0x033B':{
    "110":"EVU-Sperre, Stufen 1, 2, 3 u WW-el."
  },
  '0x033E':{
    "1":"Hand",
    "2":"Standby",
    "3":"Nur WW-Ladung",
    "4":"Auto normal/Frost",
    "5":"Auto normal/reduziert",
    "6":"Dauernd normal",
    "7":"Dauernd reduziert"
  },
  '0x0353':{
    "0":"AUS"
  },
  '0x0372':{
    "0":"Schaltuhr nur auf Ausgang konfiguriert"
  },
  '0x0373':{
    "0":"AUS"
  },
  '0x0381':{
    "0":"Ohne Bivalenzschaltpunkt"
  },
  '0x039D':{
    "3":"WP verriegelt bei 3. Stoerung"
  },
  '0x039E':{
    "0":"Aktiv nur bei Verdichterbetrieb"
  }
};

const outputClampEnum={
  "0":"Keine Funktion",
  "1":"Klemme 24; externes Relais an PWM1",
  "2":"Klemme 23; externes Relais an PWM2",
  "3":"Klemme 15; Warmwasser-Pumpe",
  "4":"Klemme 8; Zonen-Pumpe",
  "5":"Klemme 9; Mischerkreis-Pumpe 1",
  "6":"Klemme 10; Mischer 1 AUF",
  "7":"Klemme 11; Mischer 1 ZU",
  "8":"Klemme 44; Relais Ausgang Q44",
  "9":"Klemme 42; Relais Ausgang Q42",
  "10":"Klemme 41; Relais Ausgang Q41",
  "11":"Klemme 14; Energieerzeuger Stufe 1",
  "12":"Klemme 6; Relais Ausgang Q6",
  "13":"Klemme 7; Relais Ausgang Q7"
};

const externalInputEnum={
  "0":"Keine Funktion",
  "1":"Ext. Standby systemweit",
  "2":"Ext. Sommer systemweit",
  "3":"Ext. Warmwasserladung elektrisch",
  "4":"Ext. Festbrennstoffbetrieb",
  "5":"Ext. Minimalsollwert Energieerzeuger",
  "6":"Ext. Minimalsollwert Vorlauf HK1",
  "7":"Ext. Raumsollwert normal wirkt dauernd auf HK1",
  "8":"Ext. Raumsollwert reduziert wirkt dauernd auf HK1",
  "9":"Ext. Energieerzeuger gesperrt",
  "11":"Ext. Energieerzeugerstoerung",
  "12":"Ext. Minimalsollwert Pufferspeicher",
  "13":"Ext. Bivalenzschaltpunkt Stufe 2",
  "14":"Ext. WW-Zwangsladung",
  "15":"Ext. Standby HK1",
  "16":"Ext. Sommer HK1",
  "17":"Zaehler 1",
  "19":"Ext. Bivalenzschaltpunkt Stufe 3",
  "21":"Vorlauffuehler 2",
  "22":"Warmwasserfuehler 2",
  "23":"Vorlauffuehler Mischer 1",
  "24":"Ruecklaufbegrenzungsfuehler",
  "25":"Pufferspeicherfuehler 1 / WP-Ruecklauffuehler",
  "26":"Pufferspeicherfuehler 2",
  "28":"Solarkollektorfuehler 1",
  "31":"Waermepumpe-Vorlauffuehler 1",
  "32":"Waermepumpe-Vorlauffuehler 2",
  "33":"Waermepumpe-Primaerfuehler 1",
  "34":"Sauggasdruckfuehler",
  "35":"Verdampfertemperaturfuehler",
  "36":"Waermepumpe-Primaerfuehler 2",
  "37":"Sauggastemperaturfuehler",
  "38":"Verdampfertemperaturfuehler 2",
  "39":"Kondensatorfuehler",
  "40":"Ext. Standby HK2",
  "41":"Ext. Sommer HK2",
  "42":"Ext. Minimalsollwert Vorlauf HK2",
  "43":"Ext. Raumsollwert normal wirkt dauernd auf HK2",
  "44":"Ext. Raumsollwert reduziert wirkt dauernd auf HK2",
  "45":"Ext. Bivalenzschaltpunkt WW-elektrisch",
  "46":"Ext. Bivalenzschaltpunkt 2 Stufe 3",
  "47":"Ext. Bivalenzschaltpunkt Sommerbetrieb",
  "48":"Ext. Party Lueftung Stufe 3",
  "50":"Ext. Kuehlungssperre Zone 1",
  "51":"Ext. Kuehlungssperre systemweit",
  "52":"Ext. WW-Standby",
  "53":"Ext. WW-Sollwert reduziert",
  "54":"Ext. WW-Sollwert normal",
  "55":"Ext. WW-Sollwert Legionellen",
  "56":"Absaugpressostat",
  "57":"Absaugpressostat 2",
  "58":"Ext. Kuehlungssperre Zone 2",
  "61":"Ext. Schwimmbadfreigabe",
  "62":"Ext. Minimalsollwert WP beim Kuehlen",
  "103":"Ext. Freigabe Raumsollwerterhoehung",
  "107":"EVU-Sperre Stufe 1 AUS",
  "108":"EVU-Sperre Stufe 2 AUS",
  "109":"EVU-Sperre Stufen 1 und 2 AUS",
  "110":"EVU-Sperre Stufen 1, 2, 3 und WW-elektrisch AUS",
  "111":"Abtaufunktion Pressostat wirkt auf Stufe 1",
  "112":"Abtaufunktion Pressostat wirkt auf Stufe 2",
  "113":"Abtaufunktion Pressostat wirkt auf Stufe 1 und 2",
  "115":"EVU-Sperre Stufe 3",
  "116":"EVU-Sperre Warmwasser-elektrisch",
  "117":"EVU-Sperre Luefter",
  "118":"EVU-Sperre Stufe 1 und Luefter",
  "131":"Abtaufunktion Differenzdruckschalter wirkt auf Stufe 1",
  "132":"Abtaufunktion Differenzdruckschalter wirkt auf Stufe 2",
  "133":"Abtaufunktion Differenzdruckschalter wirkt auf Stufe 1 und 2",
  "151":"WP-Stoerung 1, Stufe 1 (Hochdruck)",
  "152":"WP-Stoerung 2, Stufe 1 (Niederdruck)",
  "153":"WP-Stoerung 3, Stufe 1 (Sicherheitskette)",
  "154":"WP-Stoerung 4, Stufe 1 (Energiequelle)",
  "161":"WP-Stoerung 1, Stufe 2 (Hochdruck)",
  "162":"WP-Stoerung 2, Stufe 2 (Niederdruck)",
  "163":"WP-Stoerung 3, Stufe 2 (Sicherheitskette)",
  "164":"WP-Stoerung 4, Stufe 2 (Energiequelle)",
  "171":"WP-Stoerung 1, Stufe 1 und 2 (Hochdruck)",
  "172":"WP-Stoerung 2, Stufe 1 und 2 (Niederdruck)",
  "173":"WP-Stoerung 3, Stufe 1 und 2 (Sicherheitskette)",
  "174":"WP-Stoerung 4, Stufe 1 und 2 (Energiequelle)"
};

const sensorInputEnum={
  "0":"Keine Funktion",
  "21":"Vorlauffuehler 2",
  "22":"Warmwasserfuehler 2",
  "23":"Vorlauffuehler Mischer 1",
  "24":"Ruecklaufbegrenzungsfuehler",
  "25":"Pufferspeicherfuehler 1 / WP-Ruecklauffuehler",
  "26":"Pufferspeicherfuehler 2",
  "28":"Kollektorfuehler 1",
  "31":"Waermepumpe-Vorlauffuehler 1",
  "32":"Waermepumpe-Vorlauffuehler 2",
  "33":"Waermepumpe-Primaerfuehler 1",
  "34":"Verdampferdruckfuehler",
  "35":"Verdampfertemperaturfuehler",
  "36":"Waermepumpe-Primaerfuehler 2",
  "37":"Sauggastemperaturfuehler",
  "38":"Verdampfertemperaturfuehler 2",
  "39":"Kondensatorfuehler"
};

const bhInputEnum={
  "0":"Betriebsstundenzaehler",
  "1":"Stoerung des Energieerzeugers",
  "2":"Warmwasser-Thermostat",
  "3":"Warmwasser-elektrisch",
  "103":"Ext. Freigabe Raumsollwerterhoehung",
  "107":"EVU-Sperre Stufe 1 AUS",
  "108":"EVU-Sperre Stufe 2 AUS",
  "109":"EVU-Sperre Stufen 1 und 2 AUS",
  "110":"EVU-Sperre Stufen 1, 2, 3 und WW-elektrisch AUS",
  "111":"Abtaufunktion Pressostat wirkt auf Stufe 1",
  "112":"Abtaufunktion Pressostat wirkt auf Stufe 2",
  "113":"Abtaufunktion Pressostat wirkt auf Stufe 1 und 2",
  "115":"EVU-Sperre Stufe 3",
  "116":"EVU-Sperre Warmwasser-elektrisch",
  "117":"EVU-Sperre Luefter",
  "118":"EVU-Sperre Stufe 1 und Luefter",
  "131":"Abtaufunktion Differenzdruckschalter wirkt auf Stufe 1",
  "132":"Abtaufunktion Differenzdruckschalter wirkt auf Stufe 2",
  "133":"Abtaufunktion Differenzdruckschalter wirkt auf Stufe 1 und 2",
  "151":"WP-Stoerung 1, Stufe 1 (Hochdruck)",
  "152":"WP-Stoerung 2, Stufe 1 (Niederdruck)",
  "153":"WP-Stoerung 3, Stufe 1 (Sicherheitskette)",
  "154":"WP-Stoerung 4, Stufe 1 (Energiequelle)",
  "161":"WP-Stoerung 1, Stufe 2 (Hochdruck)",
  "162":"WP-Stoerung 2, Stufe 2 (Niederdruck)",
  "163":"WP-Stoerung 3, Stufe 2 (Sicherheitskette)",
  "164":"WP-Stoerung 4, Stufe 2 (Energiequelle)",
  "171":"WP-Stoerung 1, Stufe 1 und 2 (Hochdruck)",
  "172":"WP-Stoerung 2, Stufe 1 und 2 (Niederdruck)",
  "173":"WP-Stoerung 3, Stufe 1 und 2 (Sicherheitskette)",
  "174":"WP-Stoerung 4, Stufe 1 und 2 (Energiequelle)"
};

const display1Enum=paramEnums['0x0082'];
const display2Enum={...display1Enum,"82":"Tag, Monat"};

function mergeParamEnum(reg,entries){
  paramEnums[reg]={...(paramEnums[reg]||{}),...entries};
}

[
  '0x0076','0x0081','0x0335','0x0338','0x0339','0x021C','0x021F','0x01C3','0x01C9'
].forEach(reg=>mergeParamEnum(reg,outputClampEnum));
['0x0078','0x0079','0x007A','0x007B'].forEach(reg=>mergeParamEnum(reg,externalInputEnum));
['0x007F','0x0080','0x033A'].forEach(reg=>mergeParamEnum(reg,sensorInputEnum));
['0x007E','0x033B'].forEach(reg=>mergeParamEnum(reg,bhInputEnum));

mergeParamEnum('0x006E',{"0":"Nur 1 direkte Zone","1":"Nur 1 Mischerkreis","2":"Direkte Zone und Mischerkreis in 1 Zone","3":"Direkte Zone und Mischerkreis in 2 Zonen","4":"2 Mischerkreise in 2 Zonen"});
mergeParamEnum('0x0066',{"0":"Ohne Energieerzeuger","1":"Energieerzeuger 1-stufig","2":"Energieerzeuger 2-stufig","4":"2 unabhaengige Waermepumpen","5":"2 unabhaengige Luft-Waermepumpen","6":"Wie 4, Stufe 1 Heizen/Kuehlen, Stufe 2 WW"});
mergeParamEnum('0x0070',{"2":"2-Punkt-Antrieb","3":"3-Punkt-Antrieb"});
mergeParamEnum('0x0074',{"0":"Warmwasserbereitung ausgeschaltet","1":"Ladepumpe","2":"Umlenkventil","3":"Ladepumpe ab Verteiler","5":"Ladepumpe vor Pufferspeicher","6":"Umlenkventil vor Pufferspeicher","7":"Nur elektrisch","8":"WW-Kombispeicher"});
mergeParamEnum('0x0075',{"0":"Thermostat am Eingang","1":"Fuehler am Eingang Bww","2":"2 Fuehler, Schichtspeicherladung"});
mergeParamEnum('0x007C',{"0":"Keine Funktion","1":"Aussenfuehler 1","2":"Aussenfuehler 2","3":"Raumfuehler 1","4":"Raumfuehler 2"});
mergeParamEnum('0x007D',{"0":"Keine Funktion","1":"Aussenfuehler 1","2":"Aussenfuehler 2","3":"Raumfuehler 1","4":"Raumfuehler 2","33":"Waermepumpe-Primaerfuehler","34":"Sauggasdruckfuehler","35":"Verdampfertemperaturfuehler","36":"Waermepumpen-Primaerfuehler 2","37":"Sauggastemperaturfuehler","38":"Verdampfertemperaturfuehler 2","39":"Kondensatorfuehler","101":"I/O-Modul Mehrfachschalter 9.x"});
mergeParamEnum('0x0083',display2Enum);
mergeParamEnum('0x0084',{"0":"Symbolanzeige AUS","1":"Nur EIN in Funktion Service","2":"Dauernd EIN"});
mergeParamEnum('0x0085',{"0":"Interne Uhr des Reglers","1":"Externe Funkuhr am Geraetebus","2":"Uhrzeit vom Gebaeudeleitbus"});
mergeParamEnum('0x0089',{"600":"600 Baud","1200":"1200 Baud","2400":"2400 Baud","4800":"4800 Baud","9600":"9600 Baud","9200":"19200 Baud","19200":"19200 Baud"});
mergeParamEnum('0x008B',{"0":"Keine Ferneinstellung","1":"Ferneinstellung der Betriebsart","2":"Ferneinstellung, Einstellung am Regler gesperrt"});
mergeParamEnum('0x00A7',{"0":"AUS, keine Adaption","1":"EIN, automatisch mit Raumfuehler","2":"EIN, Korrektureingabe"});
mergeParamEnum('0x00A9',{"0":"Kein Aussentemperaturfuehler","1":"Aussentemperaturfuehler 1","2":"Aussentemperaturfuehler 2","3":"Mittelwert Aussentemperaturfuehler 1+2","4":"Aussentemperatur ueber Zusatzmodul","5":"Aussentemperatur ueber Gebaeudeleitbus"});
mergeParamEnum('0x00AA',{"0":"Ohne Traegheit","1":"Leichte Bauweise","2":"Normale Bauweise","3":"Schwere Bauweise"});
mergeParamEnum('0x00AB',{"0":"Spar, Fussboden/Radiatoren","1":"Normal, Radiatoren"});
mergeParamEnum('0x00AC',{"0":"AUS, nach Heizkreisuhr","1":"EIN, Schaltzeiten optimiert"});
mergeParamEnum('0x00AF',{"0":"Ladebeginn nach WW-Schaltuhr","1":"Ladebeginn 1 h vor Heizbeginn","2":"WW-Ladung dauernd freigegeben"});
mergeParamEnum('0x00B0',{"0":"AUS","1":"Absenken erst wenn WP AUS"});
mergeParamEnum('0x00B1',{"0":"AUS","1":"WW-Ladung erst nach Entladung auf reduziert"});
mergeParamEnum('0x00B4',{"0":"AUS","1":"EIN"});
mergeParamEnum('0x00B6',{"0":"Nicht verwendet","1":"Aktiv"});
mergeParamEnum('0x00B9',{"0":"AUS","1":"Sommerkick EIN"});
mergeParamEnum('0x00C0',{"0":"Legionellenschutz gesperrt","1":"Montag","2":"Dienstag","3":"Mittwoch","4":"Donnerstag","5":"Freitag","6":"Samstag","7":"Sonntag","8":"Taeglich"});
mergeParamEnum('0x00C4',{"0":"Kein Vorrang","1":"Teilvorrang","2":"Voller Vorrang"});
mergeParamEnum('0x00C6',{"0":"WW-elektrisch aktiv, WW-Pumpe AUS","1":"WW-elektrisch aktiv, WW-Pumpe EIN","2":"WW-elektrisch nur im Sommerbetrieb","3":"WW-elektrisch oder Sommerbetrieb","10":"Pufferspeichertemperatur zu tief","11":"Puffer zu tief, nur Sommerbetrieb","100":"Wie 0 plus Legionellenschutz","101":"Wie 1 plus Legionellenschutz","102":"Wie 2 plus Legionellenschutz","103":"Wie 3 plus Legionellenschutz","104":"Nur bei Legionellenschutz","110":"Wie 10 plus Legionellenschutz","111":"Wie 11 plus Legionellenschutz","120":"Hand normal, Legionellen, WP-Stoerung reduziert","121":"Wie 120, WP-Stoerung normal","204":"Wie 104, aber Tww > WW-Normal","220":"Wie 120, aber Tww > WW-Normal","221":"Wie 121, aber Tww > WW-Normal","229":"Wie 104, aber Tww > WW-reduziert","230":"Wie 120, aber Tww > WW-reduziert","231":"Wie 121, aber Tww > WW-reduziert"});
mergeParamEnum('0x00C7',{"0":"Keine Zwangsladung","1":"Taeglich bei erster WW-Freigabe"});
mergeParamEnum('0x0325',{"0":"Kein Pufferspeicher","11":"1 Fuehler im Pufferspeicher","12":"Wie 11, immer Durchladen","13":"Wie 11, Durchladen ausser bei WW-Ladung"});
mergeParamEnum('0x0327',{"0":"Kein Solarbetrieb","1":"Pumpe auf Pufferspeicher","2":"Pumpe auf WW-Speicher","3":"Pumpe auf Pufferspeicher, dann WW-Speicher","4":"Pumpe auf WW-Speicher, dann Pufferspeicher","11":"Autonome Differenztemperatur-Regelung"});
mergeParamEnum('0x032C',{"0":"AUS","1":"Frostgefahr"});
mergeParamEnum('0x0331',{"0":"AUS","1":"Parallel mit Ausgang Par.14n/14t","2":"Parallel mit Ausgang Par.1EF/1LA","3":"Sequenz mit Ausgang Par.14n/14t","4":"Sequenz mit Ausgang Par.1EF/1LA","5":"WP Anfahr-/Absaugfunktion"});
mergeParamEnum('0x0334',{"0":"WP AUS, Pumpen EIN, elektrische Energie EIN","1":"WP AUS, Pumpen AUS, elektrische Energie EIN","2":"WP-Inbetriebnahme Heizen","3":"WP-Inbetriebnahme Kuehlen","4":"Wie 0, Kessel als 3. Stufe"});
mergeParamEnum('0x033E',{"1":"Hand","2":"Standby","3":"Nur WW-Ladung","4":"Auto normal/Frost","5":"Auto normal/reduziert","6":"Dauernd normal","7":"Dauernd reduziert"});
mergeParamEnum('0x0353',{"0":"AUS","1":"EIN"});
mergeParamEnum('0x0373',{"0":"AUS","1":"EIN"});
mergeParamEnum('0x0381',{"0":"Ohne Bivalenzschaltpunkt","1":"Bivalenzschaltpunkt Primaertemperatur","2":"Bivalenzschaltpunkt Aussentemperatur"});
mergeParamEnum('0x01C2',{"0":"AUS","1":"Nur im Heizbetrieb","2":"Nur bei WW-Ladung","3":"Heizbetrieb oder WW-Ladung","5":"Nur Heizbetrieb ohne Bedingung","6":"Nur WW-Ladung ohne Bedingung","7":"Heizbetrieb oder WW-Ladung ohne Bedingung"});
mergeParamEnum('0x01C4',{"0":"Ohne Bivalenzschaltpunkt","1":"Bivalent parallel","21":"Bivalent alternativ","31":"Bivalent parallel, dann alternativ"});
mergeParamEnum('0x01F1',{"0":"Kein Kuehlen","1":"Kuehlen freigegeben"});
mergeParamEnum('0x01F2',{"0":"Abschaltung WP"});
mergeParamEnum('0x01F4',{"0":"AUS"});
mergeParamEnum('0x0212',{"0":"Keine Funktion"});

const errorTexts={

  1:'Warmwasserfuehler 1 defekt',

  2:'Warmwasserfuehler 2 defekt (unten)',

  11:'Witterungsfuehler 2 defekt (Ba2)',

  20:'Ruecklaufbegrenzungsfuehler defekt',

  21:'Temperaturfuehler fuer Waermeerzeuger defekt',

  24:'Puffer-Speicherfuehler 1/WP-Ruecklauffuehler defekt',

  25:'Puffer-Speicherfuehler 2 defekt (unten)',

  28:'Kollektorfuehler defekt',

  29:'WP-Vorlauffuehler defekt',

  31:'Energieerzeugerstoerung allgemein',

  32:'Energieerzeugerstoerung 2 oder 1 (Hochdruck)',

  33:'Energieerzeugerstoerung 2 oder 1 (Niederdruck)',

  34:'Energieerzeugerstoerung 2 oder 1 (Sicherheitskette)',

  35:'Energieerzeugerstoerung 2 oder 1 (Soledruck, Stroemung, usw.)',

  36:'Energieerzeugerstoerung 2 oder 1 (Hochdruck)',

  37:'Energieerzeugerstoerung 2 oder 1 (Niederdruck)',

  38:'Energieerzeugerstoerung 2 oder 1 (Sicherheitskette)',

  39:'Energieerzeugerstoerung 2 oder 1 (Soledruck, Stroemung, usw.)',

  40:'Solarkollektor Uebertemperatur',

  41:'Zulaessige Kollektorleistung ueberschritten',

  46:'WP-Sauggasfuehler defekt',

  47:'Abtauung ohne Erfolg',

  48:'WP-Verdampferfuehler defekt',

  49:'WP-Primaertemperaturfuehler defekt'

};

function errorText(code){

  if(!code)return'';

  if(errorTexts[code])return errorTexts[code];

  if(code===53)return'RAM Fehler';

  if(code>=50&&code<=59)return`Reglerinterne Stoerung ${code%10}`;

  if(code>=610&&code<=769){

    const zone=Math.floor(code/100);

    const no=code%10;

    return`Geraetebus-Stoerung Heizkreis ${zone}, Nummer ${no}`;

  }

  if(code>=70&&code<=79)return`Gebaeudeleitbus-Stoerung Nummer ${code%10}`;

  if(code>=80&&code<=89)return`Schnittstellen-Fehler Nummer ${code%10}`;

  const zone=Math.floor(code/100);

  const xCode=code%100;

  if(xCode===10&&zone>=1&&zone<=7)return`Witterungsfuehler defekt Heizkreis ${zone}`;

  if(xCode===12&&zone>=1&&zone<=7)return`Raumfuehler defekt Heizkreis ${zone}`;

  if(xCode===14&&zone>=1&&zone<=7)return`Vorlauffuehler defekt Heizkreis ${zone}`;

  return'Unbekannter Fehlercode';

}

const generalStatusMessages=new Map();
const generalStatusErrors=new Map();
const generalStatusTimes=new Map();
const STATUS_HISTORY_KEY='elesta.statusHistory.v1';
let statusHistory=[];
function trimStatusHistory(entries){
  const kept=entries.slice(0,200),lastError=entries.find(entry=>entry.error);
  if(lastError&&!kept.includes(lastError))kept[kept.length-1]=lastError;
  return kept;
}
let statusHistorySaveQueue=Promise.resolve(),statusHistorySyncing=false;
const validHistoryEntry=item=>item&&typeof item.source==='string'&&typeof item.message==='string'&&
  ((typeof item.time==='string'&&Number.isFinite(Date.parse(item.time)))||(item.time===null&&Number.isFinite(item.uptimeMs)));
try{
  const stored=JSON.parse(localStorage.getItem(STATUS_HISTORY_KEY)||'[]');
  if(Array.isArray(stored))statusHistory=stored.filter(validHistoryEntry).slice(0,200);
}catch{}
let sharedControllerStatus={message:'Noch nicht gelesen',fault:false,read:false,time:null};
function renderStatusHistory(){
  const list=document.getElementById('statusHistoryList');if(!list)return;
  const scroll=list.scrollTop,oldHeight=list.scrollHeight;
  list.replaceChildren();
  for(const entry of statusHistory){
    const row=document.createElement('li');row.className=entry.error?'history-error':'history-info';
    const time=document.createElement('time');time.dateTime=entry.time||'';time.textContent=entry.time?new Date(entry.time).toLocaleString('de-DE',{day:'2-digit',month:'2-digit',year:'numeric',hour:'2-digit',minute:'2-digit',second:'2-digit'}):`Seit Start: ${Math.floor(entry.uptimeMs/1000)} s`;
    const source=document.createElement('strong');source.textContent=entry.source;
    const text=document.createElement('span');text.textContent=entry.message;
    row.append(time,source,text);list.append(row);
  }
  if(!statusHistory.length){const row=document.createElement('li');row.textContent='Noch keine Meldungen gespeichert.';list.append(row);}
  if(scroll>0)list.scrollTop=scroll+Math.max(0,list.scrollHeight-oldHeight);
  set('statusHistoryCount',`${statusHistory.length} Meldung${statusHistory.length===1?'':'en'}`);
  paintSharedStatus();
}
function rememberStatus(source,message,error){
  const entry={time:new Date().toISOString(),source,message,error:!!error};
  statusHistory.unshift(entry);
  statusHistory=trimStatusHistory(statusHistory);
  try{localStorage.setItem(STATUS_HISTORY_KEY,JSON.stringify(statusHistory));}catch{}
  renderStatusHistory();
  if(source!=='Regler')saveStatusEntry(entry);
}
function saveStatusEntry(entry){
  statusHistorySaveQueue=statusHistorySaveQueue.then(async()=>{
    const response=await fetch('/api/status-history',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},
      body:new URLSearchParams({source:entry.source,message:entry.message,time:entry.time||'',error:entry.error?'1':'0'})});
    if(!response.ok||!(await response.json()).ok)throw Error('Speichern fehlgeschlagen');
    entry.deviceSaved=true;
    try{localStorage.setItem(STATUS_HISTORY_KEY,JSON.stringify(statusHistory));}catch{}
    set('statusHistoryStorage','Im ESP32 gespeichert. Der Verlauf bleibt nach Stromausfall erhalten.');
  }).catch(()=>{set('statusHistoryStorage','ESP-Speicher nicht erreichbar – neue Meldungen vorerst nur in diesem Browser.');});
}
async function syncStatusHistory(){
  if(statusHistorySyncing)return;statusHistorySyncing=true;
  try{
    await statusHistorySaveQueue;
    const response=await fetch('/api/status-history',{cache:'no-store'});
    if(!response.ok)throw Error('Verlauf nicht erreichbar');
    const entries=(await response.text()).split('\n').flatMap(line=>{try{const entry=JSON.parse(line);return validHistoryEntry(entry)?[{...entry,deviceSaved:true,observedAt:entry.time?undefined:new Date().toISOString()}]:[];}catch{return[];}}).reverse();
    const keys=new Set();
    statusHistory=trimStatusHistory([...statusHistory,...entries].filter(entry=>{
      const key=entry.time?JSON.stringify([entry.time,entry.source,entry.message]):entry.id;
      if(keys.has(key))return false;keys.add(key);return true;
    }).sort((a,b)=>(Date.parse(b.time||b.observedAt)||0)-(Date.parse(a.time||a.observedAt)||0)));
    try{localStorage.setItem(STATUS_HISTORY_KEY,JSON.stringify(statusHistory));}catch{}
    renderStatusHistory();
    set('statusHistoryStorage','Im ESP32 gespeichert. Ohne gültige Uhrzeit wird die Zeit seit dem Start angezeigt.');
    statusHistory.filter(entry=>entry.source!=='Regler'&&!entry.deviceSaved&&entry.time).forEach(saveStatusEntry);
  }catch{set('statusHistoryStorage','ESP-Verlauf nicht erreichbar. Der lokale Verlauf bleibt verfügbar.');}
  finally{statusHistorySyncing=false;}
}
document.getElementById('statusHistoryClear')?.addEventListener('click',async()=>{
  try{
    await statusHistorySaveQueue;
    const response=await fetch('/api/status-history',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'action=clear'});
    if(!response.ok||!(await response.json()).ok)throw Error('Löschen fehlgeschlagen');
    statusHistory=[];try{localStorage.removeItem(STATUS_HISTORY_KEY);}catch{}renderStatusHistory();
  }catch{set('statusHistoryStorage','Verlauf konnte im ESP32 nicht gelöscht werden.');}
});
renderStatusHistory();
syncStatusHistory();
setInterval(syncStatusHistory,15000);
function setGeneralStatus(source,message,error=true){
  const next=message?String(message).replace(/^Fehler:\s*/,''):null;
  const previous=generalStatusMessages.get(source);
  if(next){
    if(previous!==next||generalStatusErrors.get(source)!==error){rememberStatus(source,next,error);generalStatusTimes.set(source,new Date().toISOString());}
    generalStatusMessages.set(source,next);
    generalStatusErrors.set(source,error);
  }else{
    if(previous&&generalStatusErrors.get(source))rememberStatus(source,'Vorherige Fehlermeldung aufgehoben.',false);
    generalStatusMessages.delete(source);
    generalStatusErrors.delete(source);
    generalStatusTimes.delete(source);
  }
  paintSharedStatus();
}
function paintSharedStatus(){
  const bar=document.getElementById('sharedFaultStatus');
  if(!bar)return;
  const latest=statusHistory[0];
  const message=latest?`${latest.source}: ${latest.message}`:sharedControllerStatus.message;
  const timestamp=latest?.time||(!latest?sharedControllerStatus.time:null);
  const time=document.getElementById('sharedFaultTime');
  if(time){time.dateTime=timestamp||'';time.textContent=timestamp?new Date(timestamp).toLocaleTimeString('de-DE',{hour:'2-digit',minute:'2-digit',second:'2-digit'}):latest&&Number.isFinite(latest.uptimeMs)?`+${Math.floor(latest.uptimeMs/1000)} s`:'--:--:--';time.title=timestamp?new Date(timestamp).toLocaleString('de-DE'):'';}
  set('sharedFaultText',message);
  document.getElementById('sharedFaultText').title=message;
  const fault=latest?!!latest.error:sharedControllerStatus.fault;
  bar.classList.toggle('fault',fault);
  bar.classList.toggle('ok',sharedControllerStatus.read&&!fault);
  document.getElementById('sharedFaultText').setAttribute('role',fault?'alert':'status');
}
function renderSharedFaultStatus(data,codes){
  const reported=[...new Set(codes.filter(code=>code!==0))];
  const allRead=codes.every((_,i)=>data.paramSeen?.[`0x00F${i}`]===true);
  const message=reported.length?reported.map(code=>`Er ${code}: ${errorText(code)}`).join(' · '):
    allRead?'Keine Fehlermeldungen':'Fehlermeldungen noch nicht vollständig gelesen';
  const changed=message!==sharedControllerStatus.message||sharedControllerStatus.fault!==(reported.length>0);
  if((reported.length||allRead)&&changed)
    rememberStatus('Regler',message,reported.length>0);
  sharedControllerStatus={message,fault:reported.length>0,read:allRead,time:changed?new Date().toISOString():sharedControllerStatus.time};
  paintSharedStatus();
}

function renderFaultMemory(codes){

  const el=document.getElementById('faultMemory');if(!el)return;

  el.innerHTML='<h3>Fehlerspeicher</h3>'+codes.map((code,index)=>{

    const slot=90+index;

    const text=code?errorText(code):'Leer';

    const value=code?String(code):'0';

    return `<div><span>${slot}: Fehlerspeicher</span><strong>${value}</strong><em>${text}</em></div>`;

  }).join('');

}

const dateCodeRegisters=new Set(['0x0087','0x0088']);
// Controller uses integer WMM codes (510 = last Sunday in October).
for(const reg of dateCodeRegisters){
  const options={'0':'Keine automatische Umschaltung'};
  const months=['Januar','Februar','März','April','Mai','Juni','Juli','August','September','Oktober','November','Dezember'];
  for(let week=1;week<=5;week++)for(let month=1;month<=12;month++)
    options[String(week*100+month)]=`${week===5?'Letzter':`${week}.`} Sonntag im ${months[month-1]}`;
  paramEnums[reg]=options;
}

function paramUnit(label){

  const l=String(label||'').toLowerCase();

  if(/temp|fuehler|vorlauf|frost|sommer|tagesheizgrenze|max soll|min intern|max absolut|max heizbetrieb|fixpunkt|auslegung|raum normal|primaer/.test(l))return' °C';

  if(/schaltdiff|ueberhoehung|sollwertschiebung/.test(l))return' K';

  if(/laufzeit|nachlauf|verzoegerung|verz|min laufzeit|einschaltverz/.test(l))return' min';

  if(/betriebsstunden|stunden/.test(l))return' h';

  if(/leistung|einfluss|adaption/.test(l))return' %';

  if(/baudrate/.test(l))return' Bd';

  return'';

}

function formatDateCode(value){

  const raw=String(value).replace(/\D/g,'');

  if(!raw||raw==='0')return{value:'0',detail:'Keine automatische Umschaltung'};

  const n=Number(raw);

  if(!Number.isFinite(n))return null;

  const week=Math.floor(n/100);

  const month=n%100;

  if(week<1||week>5||month<1||month>12)return null;

  const names=['','Januar','Februar','Maerz','April','Mai','Juni','Juli','August','September','Oktober','November','Dezember'];

  const detail=week===5?`Letzter Sonntag im ${names[month]}`:`${week}. Sonntag im ${names[month]}`;

  return{value:`${week}.${String(month).padStart(2,'0')}`,detail};

}

function formatParamValue(value,label='',reg=''){

  if(value===null||value===undefined||!Number.isFinite(Number(value)))return{value:'--',detail:''};

  if(paramFormatOverrides[reg])return paramFormatOverrides[reg](value);

  if(dateCodeRegisters.has(reg)){

    const dateCode=formatDateCode(value);

    if(dateCode)return dateCode;

  }

  const n=Number(value);

  const text=Number.isInteger(n)?String(n):n.toFixed(1);

  const enumText=paramEnums[reg]?.[String(value)]??paramEnums[reg]?.[String(n)];

  if(enumText)return{value:text,detail:enumText};

  return{value:text+paramUnit(label),detail:''};

}

function paramDisplay(id,row,data){

  const reg='0x'+row[1].slice(2).toUpperCase();

  if(confidentialParamRegisters.has(reg))return{value:data?.paramSeen?.[reg]?'verborgen':'--',detail:'Passwortwert wird nicht ausgegeben'};

  const getter=valueByRegister[reg];

  const hasParam=data?.params&&Object.prototype.hasOwnProperty.call(data.params,reg);

  const wasSeen=data?.paramSeen&&data.paramSeen[reg]===true;

  const display=hasParam?formatParamValue(data.params[reg],row[2],reg):{value:data&&getter?getter(data):'--',detail:''};


  if(display.value==='--'&&wasSeen)return{value:'kein Wert',detail:''};

  return display;

}

function paramReadState(row,data){

  if(!data?.params)return'';

  const reg='0x'+row[1].slice(2).toUpperCase();

  if(data?.paramSeen?.[reg]===true)return'read';

  return Object.prototype.hasOwnProperty.call(data.params,reg)&&data.params[reg]!==null&&data.params[reg]!==undefined?'read':'missing';

}

function paramLabel(row){

  const par=String(row[0]).replace(/\*$/,'');

  const prefix='Par '+par+' ';

  return String(row[2]).startsWith(prefix)?String(row[2]).slice(prefix.length):row[2];

}

function renderParamTable(id,rows,data,staleRegs=null){

  const el=document.getElementById(id);if(!el)return;

  if(!el.dataset.ready){
    const hasParameterEditor=['tech1Table','tech2Table','systemParams','setpointTable'].includes(id);
    const header='<div class="param-head"><span>Par.</span><span>Register</span><span>Bedeutung</span><span>Wert</span><span>Auswahl / Beschreibung</span></div>';
    el.innerHTML=header+rows.map((r,i)=>{
      const editor=hasParameterEditor?(paramEditMeta(r).writable?paramEditorMarkup(r):'Nur Anzeige'):'';
      return `<div class="param-row" data-param-row="${i}"><strong>${r[0]}</strong><code>${r[1]}</code><span>${paramLabel(r)}</span><b data-param-value="${i}">--</b><em data-param-detail="${i}">${editor}</em></div>`;
    }).join('');

    el.dataset.ready='1';

  }

  rows.forEach((r,i)=>{
    const reg=paramReg(r);
    if(staleRegs&&data&&!staleRegs.has(reg))return;

    const rowEl=el.querySelector(`[data-param-row="${i}"]`);

    if(rowEl){

      const state=paramReadState(r,data);

      const valueCell=rowEl.querySelector(`[data-param-value="${i}"]`);

      const detailCell=rowEl.querySelector(`[data-param-detail="${i}"]`);

      [valueCell,detailCell].forEach(cell=>{

        if(!cell)return;

        cell.classList.toggle('read',state==='read');

        cell.classList.toggle('missing',state==='missing');

      });

    }

    setParamValue(el,i,paramDisplay(id,r,data));

  });

}

function paramEditorMarkup(row){
  const meta=paramEditMeta(row);
  if(!meta.writable)return'';
  if(paramEnums[meta.reg]){
    const options=Object.entries(paramEnums[meta.reg]).map(([value,label])=>`<option value="${value}">${label}</option>`).join('');
    return `<select class="param-editor" data-param-reg="${meta.reg}" data-param-label="${meta.label}" aria-label="${meta.label}">${options}</select>`;
  }
  return `<input class="param-editor" data-param-reg="${meta.reg}" data-param-label="${meta.label}" type="number" step="${meta.step}" aria-label="${meta.label}">`;
}

function paramEditMeta(row){
  const reg='0x'+row[1].slice(2).toUpperCase();
  const par=String(row[0]);
  const label=String(row[2]);
  const derived=par.endsWith('*');
  const writable=!derived&&!readOnlyParamRegisters.has(reg)&&!protectedParamRegisters.has(reg);
  return{reg,par,label,writable,step:paramEditStep(label,reg)};
}

function paramEditStep(label,reg){
  if(paramEnums[reg])return'1';
  if(dateCodeRegisters.has(reg))return'0.01';
  const l=String(label||'').toLowerCase();
  if(/temp|fuehler|vorlauf|frost|grenze|laufzeit|nachlauf|verzoegerung|verz|schaltdiff|ueberhoehung|einfluss|adaption/.test(l))return'0.1';
  return'1';
}
function setParamValue(table,index,display){

  const valueCell=table.querySelector(`[data-param-value="${index}"]`);

  const detailCell=table.querySelector(`[data-param-detail="${index}"]`);

  const value=display?.value??'--';

  const detail=display?.detail??'';

  if(valueCell&&valueCell.textContent!==String(value))valueCell.textContent=value;

  if(detailCell&&!detailCell.querySelector('.param-editor')&&detailCell.textContent!==String(detail))detailCell.textContent=detail;

}

function regValue(data,reg){
  if(!reg)return null;
  if(data?.params&&Object.prototype.hasOwnProperty.call(data.params,reg)&&data.params[reg]!==null&&data.params[reg]!==undefined)return data.params[reg];
  const raw=Array.isArray(data?.clockCandidates)?data.clockCandidates.find(item=>item.reg===reg):null;
  if(raw&&raw.value!==null&&raw.value!==undefined)return raw.value;
  return null;
}

function regSeen(data,reg){
  if(!reg)return true;
  if(data?.paramSeen&&data.paramSeen[reg]===true)return true;
  const raw=Array.isArray(data?.clockCandidates)?data.clockCandidates.find(item=>item.reg===reg):null;
  return !!(raw&&raw.value!==null&&raw.value!==undefined);
}

function ioDisplay(row,data){
  if(row[3]==='fixed-off')return{value:'0: AUS',state:'off',detail:row[4]||''};
  const value=regValue(data,row[1]);
  if(value===null||value===undefined||!Number.isFinite(Number(value)))return{value:'--',state:'missing',detail:row[4]||''};
  if(row[3]==='percent')return{value:`${Math.round(Number(value))} %`,state:'read',detail:row[4]||''};
  const on=Math.round(Number(value))!==0;
  return{value:on?'1: EIN':'0: AUS',state:on?'on':'off',detail:row[4]||''};
}

function renderIoTable(id,rows,data){
  const el=document.getElementById(id);if(!el)return;
  if(!el.dataset.ready){
    el.innerHTML=rows.map((row,i)=>`<div class="row io-row" data-io-row="${i}"><span><code>${row[0]}</code> ${row[2]} <em>${row[1]||''}</em></span><strong data-io-value="${i}">--</strong></div>`).join('');
    el.dataset.ready='1';
  }
  rows.forEach((row,i)=>{
    const display=ioDisplay(row,data||{});
    const line=el.querySelector(`[data-io-row="${i}"]`);
    const value=el.querySelector(`[data-io-value="${i}"]`);
    if(line){
      line.classList.toggle('io-on',display.state==='on');
      line.classList.toggle('io-off',display.state==='off');
      line.classList.toggle('io-missing',display.state==='missing'||!regSeen(data,row[1]));
    }
    if(value){
      const text=display.detail?`${display.value} · ${display.detail}`:display.value;
      if(value.textContent!==text)value.textContent=text;
    }
  });
}



renderParamTable('tech1Table',tech1Params);

renderParamTable('tech2Table',tech2Params);

renderParamTable('systemParams',systemParams);
renderParamTable('setpointTable',setpointParams);
renderIoTable('relayIoTable',relayIoRows);
renderIoTable('zoneIoTable',zoneIoRows);
renderIoTable('digitalIoTable',digitalIoRows);

const fmt=v=>v!==null&&v!==undefined&&Number.isFinite(Number(v))?Number(v).toFixed(1):'--.-';

const dur=v=>{v=Math.max(0,Number(v)||0);const h=Math.floor(v/3600),m=Math.floor(v%3600/60),s=Math.floor(v%60);return h?`${h}h ${m}m`:m?`${m}m ${s}s`:`${s}s`};

const svc=v=>v!==null&&v!==undefined&&Number.isFinite(Number(v))?String(Number.isInteger(Number(v))?Math.round(Number(v)):Number(v).toFixed(2)):'--';

function fmtHm(v){

  if(v===null||v===undefined||!Number.isFinite(Number(v)))return'--';

  const n=Number(v);

  const hours=Math.floor(n);

  const minutes=Math.round((n-hours)*100);

  if(hours<0||hours>23||minutes<0||minutes>59)return'--';

  return`${String(hours).padStart(2,'0')}:${String(minutes).padStart(2,'0')}`;

}

function fmtDm(v){

  if(v===null||v===undefined||!Number.isFinite(Number(v)))return'--';

  const n=Number(v);

  const day=Math.floor(n);

  const month=Math.round((n-day)*100);

  if(day<1||day>31||month<1||month>12)return'--';

  return`${String(day).padStart(2,'0')}.${String(month).padStart(2,'0')}`;

}

function fmtDmy(day,month,year){

  const d=Number(day),m=Number(month),y=Number(year);

  if(!Number.isFinite(d)||!Number.isFinite(m)||!Number.isFinite(y))return'--';

  if(d<1||d>31||m<1||m>12||y<1900||y>2200)return'--';

  return`${String(Math.round(d)).padStart(2,'0')}.${String(Math.round(m)).padStart(2,'0')}.${Math.round(y)}`;

}

function fmtHourMinute(hour,minute){

  const h=Number(hour),m=Number(minute);

  if(!Number.isFinite(h)||!Number.isFinite(m))return'--';

  if(h<0||h>23||m<0||m>59)return'--';

  return`${String(Math.round(h)).padStart(2,'0')}:${String(Math.round(m)).padStart(2,'0')}`;

}

function fmtClockCandidate(v){

  if(v===null||v===undefined||!Number.isFinite(Number(v)))return'--';

  const n=Number(v);

  const hours=Math.floor(n);

  const minutes=Math.round((n-hours)*100);

  if(hours<0||hours>23||minutes<0||minutes>59)return'--';

  return`${String(hours).padStart(2,'0')}:${String(minutes).padStart(2,'0')}`;

}

function renderClockCandidates(items){

  const el=document.getElementById('clockCandidates');if(!el)return;
  const box=el.closest('.clock-diagnostics');

  const rows=Array.isArray(items)?items:[];

  if(!rows.length){el.innerHTML='';if(box)box.hidden=true;return}
  if(box)box.hidden=false;

  el.innerHTML='<div class="clock-head"><span>Register</span><span>Wert</span><span>Uhr?</span></div>'+rows.map(item=>{

    const value=item.value===null||item.value===undefined?'--':svc(item.value);

    const hm=(item.reg==='0x000A'||item.reg==='0x000E'||item.reg==='0x0015'||item.reg==='0x0018')?'--':fmtClockCandidate(item.value);

    const ok=hm!=='--';

    return `<div class="${ok?'match':''}"><code>${item.reg}</code><strong>${value}</strong><span>${hm}</span></div>`;

  }).join('');

}

function boolReg(data,reg){
  const value=regValue(data,reg);
  return value!==null&&value!==undefined&&Number.isFinite(Number(value))&&Math.round(Number(value))!==0;
}

function setpointDecisionHint(data){
  const hints=[];
  for(const [input,config,label,parameter] of [['0x0158','0x0078','Ext.1 K35',120],['0x0159','0x0079','Ext.2 K34',121]]){
    if(!boolReg(data,input))continue;
    const value=regValue(data,config);
    const configured=typeof value==='number'&&Number.isFinite(value);
    const description=configured?paramEnums[config]?.[String(value)]||`Funktion ${value}`:'Funktion noch nicht gelesen';
    hints.push(`${label} aktiv (Par. ${parameter}: ${description})`);
  }
  if(typeof data.wwSoll==='number'&&Number.isFinite(data.wwSoll)){
    const matches=[['0x0046','Frost'],['0x0047','Reduziert'],['0x0048','Normal'],['0x0049','Legionellen']]
      .filter(([reg])=>typeof regValue(data,reg)==='number'&&Math.abs(regValue(data,reg)-data.wwSoll)<0.15)
      .map(([,label])=>label);
    hints.push(`Aktiver WW-Sollwert ${fmt(data.wwSoll)} °C${matches.length?` entspricht ${matches.join(' / ')}`:''}`);
  }
  if(hints.some(hint=>hint.includes('aktiv (Par.')))hints.push('Eingangszustand belegt nicht die wirksame Sollwertauswahl');
  return hints.length?hints.join(' / '):'RDO-Regler entscheidet nach Betriebsart, Schaltuhr, Ferien und Eingangen';
}

function render(data){
  ['0x00D1','0x0119','0x00CF','0x0288','0x014B'].forEach(markParamRegisterStale);
  const wwOptimization = regValue(data,'0x00AF');
  const wwNormal = regValue(data,'0x0048');
  set('wwScheduleNormalValue', Number.isFinite(wwNormal) ? `${fmt(wwNormal)} °C` : 'noch nicht gelesen');
  const wwOptimizationLabels = {0:'Ladebeginn nach WW-Schaltuhr',1:'Ladebeginn 1 Stunde vor Heizbeginn',2:'WW-Ladung dauernd freigegeben'};
  set('wwScheduleParam175', Number.isFinite(wwOptimization)
    ? `Parameter 175: ${wwOptimization} – ${wwOptimizationLabels[wwOptimization] || 'Unbekannte Einstellung'}.`
    : 'Parameter 175: noch nicht gelesen.');

  set('aussen',fmt(data.aussen));set('vorlaufIst',fmt(data.vorlaufIst));set('wwIst',fmt(data.wwIst));set('pufferIst',fmt(data.pufferIst));

  set('aussenDetail',fmt(data.aussen));set('vorlaufIstDetail',fmt(data.vorlaufIst));set('wwIstDetail',fmt(data.wwIst));set('pufferIstDetail',fmt(data.pufferIst));

  set('vorlaufDelta',`Soll ${fmt(data.vorlaufSoll)} C`);set('wwDelta',`Soll ${fmt(data.wwSoll)} C`);set('pufferDelta',`Soll ${fmt(data.pufferSoll)} C`);

  set('vorlaufDeltaDetail',`Soll ${fmt(data.vorlaufSoll)} C`);set('wwDeltaDetail',`Soll ${fmt(data.wwSoll)} C`);set('pufferDeltaDetail',`Soll ${fmt(data.pufferSoll)} C`);
  set('wwSollDecision',`${fmt(data.wwSoll)} °C · RDO Route 0x15, Register 0x00CF`);
  set('pufferSollDecision',`${fmt(data.pufferSoll)} C aus aktivem RDO-Sollwert`);
  set('wpLimitDecision',`${fmt(regValue(data,'0x0288'))} C aus RDO-Anzeige 29*`);
  set('setpointDecisionHint',setpointDecisionHint(data));

  set('modus',data.modus||'Unbekannt');
  const zoneMode=regValue(data,'0x003B'),wpState=regValue(data,'0x0296');
  const wpStates={0:'AUS',10:'EIN',17:'EVU-Sperre',30:'Kühlen mit WP',40:'WW mit WP'};
  set('zoneOperatingMode',typeof zoneMode==='number'?`Zone 1: ${zoneMode===1?'Heizen':`Kreis-Mode ${zoneMode} (Zuordnung offen)`}`:'Zone 1: noch nicht gelesen');
  set('wpOperatingState',typeof wpState==='number'?`WP: ${wpStates[wpState]||`Status ${wpState} (Zuordnung offen)`}`:'WP: noch nicht gelesen');

  const errorRegs=[data.fehler90,data.fehler91,data.fehler92,data.fehler93,data.fehler94,data.fehler95].map(v=>Math.round(Number(v)||0));

  renderSharedFaultStatus(data,errorRegs);

  renderFaultMemory(errorRegs);

  const bhHours=`${Math.round(Number(data.bh1Stunden)||0)} / ${Math.round(Number(data.bh2Stunden)||0)} h`;set('bhHoursDetail',bhHours);

  const extraHours=`${Math.round(Number(data.stufe3Stunden)||0)} / ${Math.round(Number(data.wwElektrischStunden)||0)} h`;set('extraHoursDetail',extraHours);

  const bhStarts=`${Math.round(Number(data.bh1Einschaltungen)||0)} / ${Math.round(Number(data.bh2Einschaltungen)||0)}`;set('bhStartsDetail',bhStarts);

  const extraStarts=`${Math.round(Number(data.stufe3Einschaltungen)||0)} / ${Math.round(Number(data.wwElektrischEinschaltungen)||0)}`;set('extraStartsDetail',extraStarts);
  const changeCount = regValue(data,'0x0269');
  const changeDate = regValue(data,'0x026A');
  set('parameterChangeCount',Number.isFinite(changeCount)?paramFormatOverrides['0x0269'](changeCount).value:'noch nicht gelesen');
  set('parameterChangeDate',Number.isFinite(changeDate)?paramFormatOverrides['0x026A'](changeDate).value:'noch nicht gelesen');

  set('applikation',Math.round(Number(data.applikation)||0));set('sourceDetail',data.source||'--');set('readCountHero',data.readCount??'--');set('readCountDetail',data.readCount??'--');
  set('protocolDetail',data.protocol||'--');set('serialFormatDetail',data.serialFormat||'--');set('frameFormatDetail',data.frameFormat||'--');set('commandFormatDetail',data.commandFormat||'--');

  const baudRateSelect=document.getElementById('baudRateSelect');
  const baudRate=(String(data.serialFormat||'9600 8N1').match(/^\s*(\d+)/)||[])[1]||'9600';
  if(baudRateSelect&&document.activeElement!==baudRateSelect)baudRateSelect.value=baudRate;

  const fw=data.fwVersion||'--';set('fwVersion',fw);set('webVersion',WEB_VERSION);

  const age=data.readCount?dur(data.dataAge):'noch keine Daten';set('dataAgeHero',age);set('dataAgeDetail',age);set('uptimeDetail',dur(data.uptime));

  const p=Math.max(0,Math.min(100,Number(data.leistung)||0));set('leistung',`${Math.round(p)}%`);set('leistungText',`${Math.round(p)}%`);

  document.getElementById('leistungBar').style.width=`${p}%`;

  document.getElementById('powerRing').style.background=`conic-gradient(var(--heat) 0deg ${p*3.6}deg,#303944 ${p*3.6}deg)`;

  const liveStatus=document.getElementById('liveStatus');
  const pill=document.getElementById('statusPill');
  const sniffer=data.snifferMode===true;
  if(pill)pill.textContent=sniffer?'Sniffer':data.live?'Live':'Wartet';
  if(liveStatus){
    liveStatus.classList.toggle('sniffer',sniffer);
    liveStatus.classList.toggle('live',!sniffer&&!!data.live);
    liveStatus.classList.toggle('warn',!sniffer&&!data.live);
    liveStatus.classList.remove('reading');
    if(!sniffer){void liveStatus.offsetWidth;liveStatus.classList.add('reading');}
  }

  const wifiStatus=document.getElementById('wifiStatus');const wifiText=document.getElementById('wifiStatusText');const wifiSignal=Math.max(0,Math.min(100,Math.round(Number(data.wifiSignal)||0)));if(wifiText)wifiText.textContent=data.wifiConnected?`WLAN ${wifiSignal}%`:'WLAN offline';if(wifiStatus){wifiStatus.classList.toggle('ok',!!data.wifiConnected);wifiStatus.classList.toggle('warn',!data.wifiConnected)}

  set('wifiDetailStatus',data.wifiConnected?'verbunden':'offline');

  set('wifiDetailSsid',data.wifiSsid||'--');

  set('wifiDetailSignal',data.wifiConnected?`${wifiSignal}%`:'--');

  set('wifiDetailRssi',data.wifiConnected?`${Math.round(Number(data.wifiRssi)||0)} dBm`:'--');

  set('wifiDetailIp',data.wifiIp||'--');

  set('wifiDetailGateway',data.wifiGateway||'--');

  set('wifiDetailMac',data.wifiMac||'--');

  set('wifiDetailAp',data.wifiApActive?`aktiv ${data.wifiApIp||''}`:'aus');

  set('mqttDetailStatus',!data.mqttConfigured?'nicht konfiguriert':data.mqttConnected?'verbunden':'getrennt');

  set('liveDetail',data.live?'live':'wartet');

  const clockHour=data.clockHour===null||data.clockHour===undefined?NaN:Math.round(Number(data.clockHour));
  const clockMinute=data.clockMinute===null||data.clockMinute===undefined?NaN:Math.round(Number(data.clockMinute));
  const clockDay=data.clockDay===null||data.clockDay===undefined?NaN:Math.round(Number(data.clockDay));
  const clockMonth=data.clockMonth===null||data.clockMonth===undefined?NaN:Math.round(Number(data.clockMonth));
  const clockYear=data.clockYear===null||data.clockYear===undefined?NaN:Math.round(Number(data.clockYear));
  const clockValid=Number.isFinite(clockHour)&&clockHour>=0&&clockHour<=23&&Number.isFinite(clockMinute)&&clockMinute>=0&&clockMinute<=59;
  const dateValid=Number.isFinite(clockDay)&&clockDay>=1&&clockDay<=31&&Number.isFinite(clockMonth)&&clockMonth>=1&&clockMonth<=12&&Number.isFinite(clockYear)&&clockYear>=2000&&clockYear<=2099;
  set('controllerClockTime',clockValid?`${String(clockHour).padStart(2,'0')}:${String(clockMinute).padStart(2,'0')}`:'--:--');
  set('controllerClockDate',dateValid?`${String(clockDay).padStart(2,'0')}.${String(clockMonth).padStart(2,'0')}.${clockYear}`:'--.--.----');

  set('applikationTab',Math.round(Number(data.applikation)||0));

  if(staleParamRegisters.size&&!isParamEditorBusy()){
    renderParamTable('tech1Table',tech1Params,data,staleParamRegisters);
    renderParamTable('tech2Table',tech2Params,data,staleParamRegisters);
    renderParamTable('systemParams',systemParams,data,staleParamRegisters);
    renderParamTable('setpointTable',setpointParams,data,staleParamRegisters);
    syncParamEditors(data,staleParamRegisters);
    staleParamRegisters.clear();
  }
  renderIoTable('relayIoTable',relayIoRows,data);
  renderIoTable('zoneIoTable',zoneIoRows,data);
  renderIoTable('digitalIoTable',digitalIoRows,data);

}

async function loadService() {
  const rows = document.getElementById('serviceRows');
  if (rows.dataset.loading === 'true' || rows.dataset.ready === 'true') return;
  const status = document.getElementById('serviceStatus');
  const all = document.getElementById('serviceReadAll');
  const stop = document.getElementById('serviceStop');
  const filter = document.getElementById('serviceFilter');
  rows.dataset.loading = 'true';
  let busy = false, stopped = false;
  function note(text, error = false) {
    status.textContent = error ? `Fehler: ${text}` : text;
    status.classList.toggle('service-error', error);
    status.setAttribute('role', error ? 'alert' : 'status');
  }
  function lock(value) {
    busy = value; all.disabled = value; stop.disabled = !value;
    rows.querySelectorAll('button').forEach(button => { button.disabled = value; });
  }
  try {
    const response = await fetch('/api/service-points', {cache:'no-store'});
    if (!response.ok) throw Error(`Datenpunktliste: HTTP ${response.status}. Firmware prüfen.`);
    const {points} = await response.json();
    rows.replaceChildren();
    const errors = {sniffer_mode:'Im Sniffermodus ist aktives Lesen gesperrt.',read_timeout:'Keine Antwort',uart_write_failed:'Senden fehlgeschlagen'};
    for (const point of points) {
      const row = document.createElement('tr');
      row.dataset.index = point.index;
      row.dataset.search = `${point.route} ${point.reg} ${point.label}`.toLocaleLowerCase();
      [point.route,point.reg,point.label,'noch nicht gelesen','—','—'].forEach(text => {
        const cell = document.createElement('td'); cell.textContent = text; row.append(cell);
      });
      const cell = document.createElement('td'), button = document.createElement('button');
      button.type = 'button'; button.className = 'refresh'; button.textContent = 'Lesen';
      button.setAttribute('aria-label',`${point.label}, Route ${point.route}, ${point.reg} lesen`);
      cell.append(button); row.append(cell); rows.append(row);
      button.addEventListener('click', () => run([point]));
    }
    async function read(point) {
      const row = rows.querySelector(`tr[data-index="${point.index}"]`);
      row.classList.remove('service-error','service-special');
      row.cells[3].textContent = 'liest …'; row.cells[4].textContent = '—'; row.cells[5].textContent = '—';
      try {
        const response = await fetch(`/api/service-point?index=${point.index}`,{cache:'no-store'});
        const result = await response.json();
        if (!response.ok || !result.ok) {
          const error = Error(errors[result.error] || result.error || `HTTP ${response.status}`);
          error.stop = result.error === 'sniffer_mode'; throw error;
        }
        row.cells[3].textContent = result.shortReply ? 'Kurzantwort ohne Messwert' : result.special ? 'Sonderwert 327,67' :
          result.value === null ? 'kein Zahlenwert' : Number(result.value).toLocaleString('de-DE',{maximumSignificantDigits:9});
        row.cells[4].textContent = result.status; row.cells[5].textContent = result.raw;
        row.classList.toggle('service-special', result.special || result.shortReply);
        return true;
      } catch (error) {
        row.classList.add('service-error'); row.cells[3].textContent = `Fehler: ${error.message}`;
        if (error.stop) throw error;
        return false;
      }
    }
    async function run(list) {
      if (busy) return;
      stopped = false; lock(true);
      let completed = 0, failures = 0;
      try {
        for (const point of list) {
          if (stopped) break;
          note(`Lese ${completed + 1}/${list.length}: ${point.label} (${point.route}/${point.reg}) …`);
          if (!await read(point)) failures++;
          completed++;
        }
        note(`${stopped ? 'Gestoppt. ' : ''}${completed - failures} gelesen, ${failures} ohne Antwort, ${list.length - completed} ausstehend.`, failures > 0);
      } catch (error) { note(error.message, true); }
      finally { lock(false); }
    }
    all.onclick = () => run(points);
    stop.onclick = () => { stopped = true; note('Stoppt nach der aktuellen Anfrage …'); };
    filter.oninput = () => {
      const query = filter.value.trim().toLocaleLowerCase();
      [...rows.rows].forEach(row => { row.hidden = !row.dataset.search.includes(query); });
    };
    rows.dataset.ready = 'true'; all.disabled = false;
    note(`${points.length} Service-Datenpunkte bereit. Werte einzeln oder gemeinsam lesen.`);
  } catch (error) {
    note(error.message, true); all.disabled = false; all.onclick = loadService;
  } finally { rows.dataset.loading = 'false'; }
}

const routeMap={'/':'overview','/temperaturen':'temps','/zaehler':'counters','/relais':'io','/kommunikation':'comms','/system':'system','/service':'service'};

function showTab(route){

  document.querySelectorAll('[data-tab-link]').forEach(tab=>tab.classList.toggle('active',tab.dataset.tabLink===route));

  document.querySelectorAll('.tab-panel').forEach(panel=>panel.classList.toggle('active',panel.dataset.panel===route));

  if(route==='overview')readClock()

  if(route==='comms'){loadMqttConfig();refreshDynamicLog().then(scheduleDynamicLogRefresh)}

  if(route==='system')readSystemParameters();
  if(route==='service')loadService();
  if(route==='counters')readChangeCounters();
  if(route==='temps')readSetpoints();
  if(route==='io')readIoValues();

}

function applyRoute(){

  showTab(routeMap[window.location.pathname]||'overview');

}

applyRoute();

document.querySelectorAll('[data-tab-link]').forEach(tab=>tab.addEventListener('click',()=>showTab(tab.dataset.tabLink)));

const exportDataButton=document.getElementById('exportDataButton');
async function buildFullExport(progress) {
  const startedAt = new Date().toISOString();
  const errors = [], refresh = [];
  async function get(url) {
    const response = await fetch(url,{cache:'no-store'});
    if (!response.ok) throw Error(`${url}: HTTP ${response.status}`);
    const result = await response.json();
    if (result.ok === false) throw Error(`${url}: ${result.error || 'Lesen fehlgeschlagen'}`);
    return result;
  }
  const before = await get('/api/status');
  if(before.snifferMode === true)throw Error('Sniffermodus aktiv: Unter Kommunikation → UART Sniffer auf Normalmodus wechseln. Danach Backup oder Rücksicherung erneut prüfen.');
  const pendingEdits = [...document.querySelectorAll('.param-editor')]
    .filter(input => input.dataset.dirty === 'true')
    .map(input => ({reg:input.dataset.paramReg,label:input.dataset.paramLabel,value:input.value,saved:false}));
  const pendingScheduleEdits = ['wwSchedule','zone1Schedule'].flatMap(prefix => {
    const fields = document.getElementById(`${prefix}Fields`);
    if (!fields || fields.disabled) return [];
    return [{channel:prefix === 'wwSchedule'?'ww':'zone1',saved:false,
      selections:[...fields.querySelectorAll('select')].map(input => ({day:Number(input.dataset.day),quarterHour:input.value === ''?null:Number(input.value)}))}];
  });
  // Only read operations: no setting is changed by exporting.
  const groups = [
    ['Sollwerte','/api/read-setpoints'],['Techniker 1','/api/read-tech?tab=tech1'],
    ['Techniker 2','/api/read-tech?tab=tech2'],['System','/api/read-service'],
    ['Relais und Eingänge','/api/read-io'],['Fehler','/api/read-errors'],['Uhrzeit','/api/read-clock']
  ];
  for (const [label,url] of groups) {
    progress(`Export: ${label} lesen …`);
    try {
      const result = await get(url);
      refresh.push({group:label,ok:true,missing:result.missing ?? null});
      if (result.missing) errors.push({group:label,error:`${result.missing} Werte ohne Antwort`});
    } catch (error) { errors.push({group:label,error:error.message}); refresh.push({group:label,ok:false}); }
  }
  for (const [channel,endpoint] of [['ww','/api/ww-schedule'],['zone1','/api/zone1-schedule']]) {
    for (let day = 0; day < 7; day++) {
      progress(`Export: ${channel === 'ww'?'WW':'Zone 1'}, Tag ${day + 1}/7 …`);
      try { await get(`${endpoint}?day=${day}`); }
      catch (error) { errors.push({group:channel,day,error:error.message}); }
    }
  }
  progress('Export: Daten zusammenstellen …');
  const data = await get('/api/status');
  data.exportSchemaVersion = 2;
  data.exportStartedAt = startedAt;
  data.exportedAt = new Date().toISOString();
  data.guiVersion = WEB_VERSION;
  const deviceTypes=[data.params?.['0x00CB'],data.service98,before.params?.['0x00CB'],before.service98]
    .filter(value=>value!==null&&value!==undefined).map(Number).filter(value=>[354,374,384].includes(value));
  data.deviceIdentity={type:new Set(deviceTypes).size===1?deviceTypes[0]:null,application:data.applikation,
    typeRegister:'0x00CB',typeRoute:'0x00'};
  data.readingsBeforeRefresh = {params:before.params,paramSeen:before.paramSeen};
  data.settableValues = [...setpointParams,...tech1Params,...tech2Params,...systemParams]
    .filter(row => paramEditMeta(row).writable)
    .map(row => {
      const meta = paramEditMeta(row), value = data.params?.[meta.reg] ?? null;
      return {parameter:row[0],reg:meta.reg,label:row[2],value,seen:data.paramSeen?.[meta.reg] === true,
        choices:paramEnums[meta.reg] || null};
    });
  data.unsavedEdits = pendingEdits;
  data.statusHistory=statusHistory.map(entry=>({...entry}));
  for (const setting of data.settableValues) {
    if (!setting.seen || setting.value === null) errors.push({group:'settableValues',reg:setting.reg,error:'Kein gelesener Wert verfügbar'});
  }
  data.scheduleEditorSelections = pendingScheduleEdits;
  for (const [key,url] of [['schedules','/api/schedules-snapshot'],['service','/api/service-points'],
      ['communication','/api/communication-config'],['mqtt','/api/mqtt-config']]) {
    try { data[key] = await get(url); }
    catch (error) { data[key] = null; errors.push({group:key,error:error.message}); }
  }
  const timeText = q => `${String(Math.floor(q / 4)).padStart(2,'0')}:${String(q % 4 * 15).padStart(2,'0')}`;
  for (const channel of data.schedules?.channels || []) {
    for (const day of channel.days) {
      day.refreshSucceeded = !errors.some(error => error.group === channel.name && error.day === day.day);
      day.windows = day.seen && day.points ? [0,2,4].filter(i => day.points[i] !== 255).map(i => ({
        start:timeText(day.points[i] & 127),end:timeText(day.points[i + 1] & 127)
      })) : null;
    }
  }
  data.exportReadback = {refresh,errors,complete:errors.length === 0,
    serviceUnreadCount:data.service?.points?.filter(point => !point.seen).length ?? null,
    serviceValuesAreLastRead:true,passwordsExcluded:true};
  return data;
}
if(exportDataButton)exportDataButton.addEventListener('click',async()=>{
  exportDataButton.disabled=true;
  const originalText=exportDataButton.textContent;
  exportDataButton.textContent='Export...';
  try{
    const data=await buildFullExport(text => { exportDataButton.textContent=text; });
    const now=new Date();
    data.exportedAt=now.toISOString();
    data.guiVersion=WEB_VERSION;
    const blob=new Blob([JSON.stringify(data,null,2)],{type:'application/json'});
    const url=URL.createObjectURL(blob);
    const link=document.createElement('a');
    link.href=url;
    link.download=`elesta-rdo374-${now.toISOString().replace(/[:.]/g,'-')}.json`;
    document.body.appendChild(link);
    link.click();
    link.remove();
    window.setTimeout(()=>URL.revokeObjectURL(url),1000);
    exportDataButton.textContent=data.exportReadback.complete?'Exportiert':'Exportiert (fehlende Antworten markiert)';
  }catch(e){
    exportDataButton.textContent='Export fehlgeschlagen';
  }finally{
    await wait(1200);
    exportDataButton.textContent=originalText;
    exportDataButton.disabled=false;
  }
});

let dynamicLogTimer=null;

function dynamicLogLabel(reg){
  const rows=[...setpointParams,...tech1Params,...tech2Params,...systemParams, ...relayIoRows, ...zoneIoRows, ...digitalIoRows];
  const found=rows.find(row=>row[1]===reg);
  return found?String(found[2]).replace(/^Par\s+/,''):reg;
}

function parseDynamicLogCsv(text){
  return String(text||'').trim().split(/\r?\n/).slice(1).map(line=>{
    const [ms,readCount,reg,value,status]=line.split(',');
    return{ms:Number(ms),readCount:Number(readCount),reg,value:Number(value),status:Number(status)};
  }).filter(row=>row.reg&&Number.isFinite(row.value));
}

function renderDynamicLogAnalysis(text){
  const rows=parseDynamicLogCsv(text);
  const summary=document.getElementById('dynamicLogSummary');
  const preview=document.getElementById('dynamicLogPreview');
  if(preview)preview.value=String(text||'').split(/\r?\n/).slice(-80).join('\n');
  if(!summary)return;
  if(!rows.length){
    summary.innerHTML='<div class="row"><span>Keine Daten</span><strong>--</strong></div>';
    return;
  }
  const byReg=new Map();
  rows.forEach(row=>{
    const item=byReg.get(row.reg)||{reg:row.reg,count:0,min:row.value,max:row.value,last:row.value};
    item.count++;
    item.min=Math.min(item.min,row.value);
    item.max=Math.max(item.max,row.value);
    item.last=row.value;
    byReg.set(row.reg,item);
  });
  const items=[...byReg.values()].sort((a,b)=>b.count-a.count).slice(0,18);
  summary.innerHTML='<div class="row"><span>Register</span><strong>Anz.</strong><strong>Min</strong><strong>Max</strong><em>Letzter Wert / Bedeutung</em></div>'+
    items.map(item=>`<div class="row"><span>${item.reg}</span><strong>${item.count}</strong><strong>${svc(item.min)}</strong><strong>${svc(item.max)}</strong><em>${svc(item.last)} · ${dynamicLogLabel(item.reg)}</em></div>`).join('');
}

async function refreshDynamicLog(){
  const status=document.getElementById('dynamicLogStatus');
  try{
    const [stateRes,dataRes]=await Promise.all([
      fetch('/api/dynamic-log-state',{cache:'no-store'}),
      fetch('/api/dynamic-log-data',{cache:'no-store'})
    ]);
    const state=await stateRes.json();
    const text=await dataRes.text();
    renderDynamicLogAnalysis(text);
    if(status)status.textContent=state.active?`laeuft, Rest ${state.remaining}s, ${state.lines} Aenderungen`:`gestoppt, ${state.lines} Aenderungen`;
    return state.active;
  }catch(e){
    if(status)status.textContent='Mitschnitt nicht erreichbar';
    return false;
  }
}

function scheduleDynamicLogRefresh(active){
  clearInterval(dynamicLogTimer);
  dynamicLogTimer=active?setInterval(refreshDynamicLog,2000):null;
}

const dynamicLogForm=document.getElementById('dynamicLogForm');
if(dynamicLogForm){
  dynamicLogForm.addEventListener('submit',async event=>{
    event.preventDefault();
    const seconds=Math.max(5,Math.min(86400,Number(document.getElementById('dynamicLogSeconds')?.value)||300));
    const status=document.getElementById('dynamicLogStatus');
    if(status)status.textContent='Mitschnitt startet...';
    try{
      const res=await fetch(`/api/dynamic-log-start?seconds=${encodeURIComponent(seconds)}`,{cache:'no-store'});
      if(!res.ok)throw new Error('start failed');
      scheduleDynamicLogRefresh(true);
      await refreshDynamicLog();
    }catch(e){
      if(status)status.textContent='Start fehlgeschlagen';
    }
  });
}

const dynamicLogStop=document.getElementById('dynamicLogStop');
if(dynamicLogStop)dynamicLogStop.addEventListener('click',async()=>{
  const status=document.getElementById('dynamicLogStatus');
  if(status)status.textContent='stoppe...';
  try{await fetch('/api/dynamic-log-stop',{cache:'no-store'})}catch(e){}
  scheduleDynamicLogRefresh(false);
  await refreshDynamicLog();
});

const dynamicLogRefresh=document.getElementById('dynamicLogRefresh');
if(dynamicLogRefresh)dynamicLogRefresh.addEventListener('click',refreshDynamicLog);

async function load(){

  try{const res=await fetch('/api/status',{cache:'no-store'});render(await res.json())}

  catch(e){const liveStatus=document.getElementById('liveStatus');if(liveStatus){liveStatus.classList.remove('live','sniffer','reading');liveStatus.classList.add('warn')}const label=document.getElementById('statusPill');if(label)label.textContent='API offline'}

}

function connectLive(){

  const protocol=window.location.protocol==='https:'?'wss:':'ws:';

  let socket;

  try{socket=new WebSocket(`${protocol}//${window.location.hostname}:81/`)}

  catch(e){scheduleWebSocketReconnect();return}

  ws=socket;

  socket.addEventListener('open',()=>{wsLive=true});

  socket.addEventListener('message',event=>{

    try{render(JSON.parse(event.data))}catch(e){}

  });

  socket.addEventListener('close',()=>{

    if(ws===socket){wsLive=false;scheduleWebSocketReconnect()}

  });

  socket.addEventListener('error',()=>socket.close());

}

function scheduleWebSocketReconnect(){

  if(wsReconnectTimer!==null)return;

  wsReconnectTimer=setTimeout(()=>{wsReconnectTimer=null;connectLive()},3000);

}

async function readSystemParameters(){

  const button=document.getElementById('readSystemParamsButton');
  const status=document.getElementById('readSystemParamsStatus');
  const oldText=button?.textContent||'Systemwerte lesen';
  if(button){button.disabled=true;button.textContent='liest...'}
  if(status)status.textContent='Lese Systemwerte und Fehlerstatus...';

  try{

    const [serviceRes,errorRes]=await Promise.all([
      fetch('/api/read-service',{cache:'no-store'}),
      fetch('/api/read-errors',{cache:'no-store'})
    ]);

    if(serviceRes.ok||errorRes.ok){
      await wait(1100);
      markParamRowsStale(systemParams);
      await load();
      if(status)status.textContent=serviceRes.ok&&errorRes.ok?'Systemwerte und Fehlerstatus gelesen.':'Teilweise gelesen; Firmware-Antwort pruefen.';
    }else if(status){
      status.textContent='Lesen fehlgeschlagen.';
    }

  }catch(e){
    if(status)status.textContent='Lesen fehlgeschlagen oder Firmware offline.';
  }finally{
    if(button){button.textContent=oldText;button.disabled=false}
  }

}

async function readIoValues(){

  const button=document.getElementById('readIoButton');
  const status=document.getElementById('readIoStatus');
  const oldText=button?.textContent||'Relais / IO lesen';
  if(button){button.disabled=true;button.textContent='liest...'}
  if(status)status.textContent='Lese Relais, PWM und Digitaleingaenge...';

  try{
    const res=await fetch('/api/read-io',{cache:'no-store'});
    if(res.ok){
      await wait(1300);
      await load();
      if(status)status.textContent='Relais / IO gelesen.';
    }else if(status){
      status.textContent='Lesen fehlgeschlagen.';
    }
  }catch(e){
    if(status)status.textContent='Lesen fehlgeschlagen oder Firmware offline.';
  }finally{
    if(button){button.textContent=oldText;button.disabled=false}
  }

}

async function readClock(){

  if(clockRead)return;

  clockRead=true;

  try{

    const res=await fetch('/api/read-clock',{cache:'no-store'});

    if(res.ok){await wait(700);await load()}

  }catch(e){}
  finally{clockRead=false}

}

function browserClockParts(){

  const now=new Date();

  return {

    year:now.getFullYear(),

    month:now.getMonth()+1,

    day:now.getDate(),

    hour:now.getHours(),

    minute:now.getMinutes()

  };

}

function updateBrowserClock(){

  const el=document.getElementById('browserClock');if(!el)return;

  const p=browserClockParts();

  el.textContent=`${String(p.day).padStart(2,'0')}.${String(p.month).padStart(2,'0')}.${p.year} ${String(p.hour).padStart(2,'0')}:${String(p.minute).padStart(2,'0')}`;

}

function setClockStatus(text,state=''){
  setGeneralStatus('Regleruhr',text,state==='fault');
}

async function setControllerClock(parts=null,buttonId='setClockButton'){

  const button=document.getElementById(buttonId);if(!button||setControllerClock.busy)return;
  setControllerClock.busy=true;

  const old=button.textContent;

  const p=parts||browserClockParts();

  const qs=new URLSearchParams(Object.fromEntries(Object.entries(p).map(([k,v])=>[k,String(v)])));

  button.disabled=true;

  button.textContent='setzt...';

  setClockStatus('Sende Uhrzeit an Regler...');

  try{
    const current=await fetch('/api/status',{cache:'no-store'});
    if(!current.ok)throw Error('Status nicht erreichbar');
    if((await current.json()).snifferMode)throw Error('Im Sniffermodus nicht möglich. Zuerst Normalmodus aktivieren.');

    const res=await fetch(`/api/set-clock?${qs.toString()}`,{cache:'no-store'});

    if(!res.ok)throw new Error('HTTP '+res.status);

    setClockStatus('Gesendet, lese Reglerzeit neu...', 'ok');

    clockRead=false;

    await wait(900);

    await readClock();

    await wait(700);

    const statusRes=await fetch('/api/status',{cache:'no-store'});

    const data=await statusRes.json();

    render(data);

    const readHour=Math.round(Number(data.clockHour));

    const readMinute=Math.round(Number(data.clockMinute));

    const readYear=Math.round(Number(data.clockYear));

    const readMonth=Math.round(Number(data.clockMonth));

    const readDay=Math.round(Number(data.clockDay));

    if(readHour===p.hour&&readMinute===p.minute&&readYear===p.year&&readMonth===p.month&&readDay===p.day){

      setClockStatus('Reglerzeit bestaetigt.', 'ok');

    }else{

      setClockStatus('Gesendet, aber Regler hat die neue Zeit nicht bestaetigt.', 'fault');

    }

  }catch(e){

    setClockStatus(`Setzen fehlgeschlagen: ${e.message}`, 'fault');

  }finally{

    button.textContent=old;

    button.disabled=false;
    setControllerClock.busy=false;

  }

}

document.getElementById('setClockButton')?.addEventListener('click',()=>setControllerClock());
document.getElementById('manualClockForm')?.addEventListener('submit',event=>{
  event.preventDefault();
  const value=new Date(document.getElementById('manualClockValue').value);
  if(!Number.isFinite(value.getTime())||value.getFullYear()<2020||value.getFullYear()>2099){setClockStatus('Datum und Uhrzeit sind ungültig.','fault');return;}
  setControllerClock({year:value.getFullYear(),month:value.getMonth()+1,day:value.getDate(),hour:value.getHours(),minute:value.getMinutes()},'manualClockButton');
});
document.addEventListener('click',event=>{
  const menu=document.getElementById('clockMenu');if(menu?.open&&!menu.contains(event.target))menu.open=false;
});
document.addEventListener('keydown',event=>{if(event.key==='Escape'){const menu=document.getElementById('clockMenu');if(menu)menu.open=false;}});

function setMqttConfigMessage(text,state=''){

  const el=document.getElementById('mqttConfigMessage');if(!el)return;

  el.textContent=text;

  el.className=state;

}

async function loadMqttConfig(){

  const form=document.getElementById('mqttConfigForm');if(!form)return;

  try{

    const res=await fetch('/api/mqtt-config',{cache:'no-store'});

    if(!res.ok)throw new Error('HTTP '+res.status);

    const config=await res.json();

    form.elements.broker.value=config.broker||'';

    form.elements.port.value=config.port||1883;

    form.elements.username.value=config.username||'';

    form.elements.password.value='';

    const hint=document.getElementById('mqttPasswordHint');

    if(hint)hint.textContent=config.passwordSet?'Passwort ist gespeichert. Leer lassen, um es beizubehalten.':'Kein Passwort gespeichert. Bei leerem Benutzernamen verbindet sich MQTT anonym.';

    setMqttConfigMessage(config.broker?'Einstellungen geladen.':'Kein Broker konfiguriert.');

  }catch(e){

    setMqttConfigMessage('MQTT-Konfiguration nicht erreichbar. Firmware aktualisieren.', 'fault');

  }

}

const mqttConfigForm=document.getElementById('mqttConfigForm');

if(mqttConfigForm)mqttConfigForm.addEventListener('submit',async event=>{

  event.preventDefault();

  const button=document.getElementById('mqttConfigSave');

  button.disabled=true;

  setMqttConfigMessage('Speichere und verbinde neu...');

  try{

    const body=new URLSearchParams(new FormData(mqttConfigForm));

    const res=await fetch('/api/mqtt-config/save',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:body.toString(),cache:'no-store'});

    const result=await res.json();

    if(!res.ok||!result.ok)throw new Error(result.error||'save failed');

    const reconnecting=!!result.reconnecting;

    mqttConfigForm.elements.password.value='';

    await wait(250);

    await loadMqttConfig();

    setMqttConfigMessage(reconnecting?'Gespeichert. MQTT verbindet sich mit den neuen Einstellungen.':'Gespeichert.', 'ok');

  }catch(e){

    setMqttConfigMessage('Speichern fehlgeschlagen. Eingaben und Firmware pruefen.', 'fault');

  }finally{

    button.disabled=false;

  }

});

const baudRateForm=document.getElementById('baudRateForm');
if(baudRateForm)baudRateForm.addEventListener('submit',async event=>{
  event.preventDefault();
  const button=document.getElementById('baudRateSave');
  const message=document.getElementById('baudRateMessage');
  button.disabled=true;
  if(message)message.textContent='Speichere...';
  try{
    const body=new URLSearchParams(new FormData(baudRateForm));
    const res=await fetch('/api/communication-config/save',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:body.toString(),cache:'no-store'});
    const result=await res.json();
    if(!res.ok||!result.ok)throw new Error(result.error||'save failed');
    await load();
    if(message)message.textContent='Baudrate gespeichert.';
  }catch(e){
    if(message)message.textContent='Speichern fehlgeschlagen. Firmware pruefen.';
  }finally{
    button.disabled=false;
  }
});

const readSystemParamsButton=document.getElementById('readSystemParamsButton');
async function readChangeCounters() {
  const status = document.getElementById('readChangeCountersStatus');
  if (readChangeCounters.busy) return;
  readChangeCounters.busy = true;
  status.hidden = true;
  status.textContent = '';
  try {
    const response = await fetch('/api/read-change-counters',{cache:'no-store'});
    const result = await response.json();
    if (!response.ok || !result.ok) throw Error(result.error || 'Lesen fehlgeschlagen');
    await load();
    if (result.missing) {
      status.textContent = `${result.missing} Wert(e) ohne Antwort.`;
      status.hidden = false;
    }
  } catch (error) { status.textContent = `Fehler: ${error.message}`; status.hidden = false; }
  finally { readChangeCounters.busy = false; }
}
async function readSetpoints() {
  const button = document.getElementById('readSetpointsButton');
  const status = document.querySelector('[data-param-status="setpoints"]');
  if (button.disabled) return;
  button.disabled = true;
  status.textContent = 'Lese Sollwerte …';
  try {
    const response = await fetch('/api/read-setpoints', {cache:'no-store'});
    const result = await response.json();
    if (!response.ok || !result.ok) throw Error(result.error || 'Lesen fehlgeschlagen');
    markParamRowsStale(setpointParams);
    await load();
    status.textContent = result.missing ? `${result.missing} Sollwert(e) ohne Antwort.` : 'Sollwerte gelesen.';
  } catch (error) { status.textContent = `Fehler: ${error.message}`; }
  finally { button.disabled = false; }
}
document.getElementById('readSetpointsButton')?.addEventListener('click', readSetpoints);
document.getElementById('wwScheduleNormalLink')?.addEventListener('click', event => {
  event.preventDefault();
  showTab('temps');
  const input = document.querySelector('#setpointTable [data-param-reg="0x0048"]');
  if (!input) return;
  const group = input.closest('details');
  if (group) group.open = true;
  input.scrollIntoView({behavior:'smooth',block:'center'});
  input.focus({preventScroll:true});
});

if(readSystemParamsButton)readSystemParamsButton.addEventListener('click',readSystemParameters);

const readIoButton=document.getElementById('readIoButton');

if(readIoButton)readIoButton.addEventListener('click',readIoValues);

function normalizeParamEditorValue(input,value){
  if(input.tagName==='SELECT')return String(Math.round(Number(value)));
  const n=Number(value);
  if(!Number.isFinite(n))return'';
  const step=String(input.step||'1');
  if(step==='1')return String(Math.round(n));
  if(step==='0.01')return String(Math.round(n*100)/100);
  return String(Math.round(n*10)/10);
}

function syncParamEditors(data,regs=staleParamRegisters){
  if(!regs.size)return updateParameterSaveState();
  document.querySelectorAll('.param-editor').forEach(input=>{
    const reg=input.dataset.paramReg;
    if(!regs.has(reg))return;
    const raw=data?.params?.[reg];
    const read=data?.paramSeen?.[reg]===true&&raw!==null&&raw!==undefined&&Number.isFinite(Number(raw));
    if(!read)return;
    const savedValue=normalizeParamEditorValue(input,raw);
    if(input.tagName==='SELECT'&&![...input.options].some(option=>option.value===savedValue)){
      const option=document.createElement('option');
      option.value=savedValue;
      option.textContent=`Rohwert ${savedValue} (Bedeutung nicht dokumentiert)`;
      input.append(option);
    }
    const active=document.activeElement===input||input.dataset.active==='true';
    if(input.dataset.pending!=='true'&&!active)input.value=savedValue;
    input.dataset.savedValue=savedValue;
    input.dataset.dirty=input.value!==savedValue?'true':'false';
  });
  updateParameterSaveState();
}

function isParamEditorBusy(){
  if(document.activeElement?.classList?.contains('param-editor'))return true;
  return [...document.querySelectorAll('.param-editor')].some(input=>input.dataset.active==='true');
}

function holdParamEditor(input){
  if(!input?.classList?.contains('param-editor'))return;
  input.dataset.active='true';
  clearTimeout(input._paramActiveTimer);
  input._paramActiveTimer=setTimeout(()=>{if(document.activeElement!==input)delete input.dataset.active},1800);
}

document.querySelectorAll('.param-edit-form').forEach(form=>{
  form.addEventListener('pointerdown',event=>{
    if(!event.target?.classList?.contains('param-editor'))return;
    holdParamEditor(event.target);
  });
  form.addEventListener('keydown',event=>{
    if(!event.target?.classList?.contains('param-editor'))return;
    holdParamEditor(event.target);
  });
  form.addEventListener('focusin',event=>{
    if(!event.target?.classList?.contains('param-editor'))return;
    holdParamEditor(event.target);
  });
  form.addEventListener('focusout',event=>{
    if(!event.target?.classList?.contains('param-editor'))return;
    clearTimeout(event.target._paramActiveTimer);
    event.target._paramActiveTimer=setTimeout(()=>delete event.target.dataset.active,1200);
  });
  form.addEventListener('input',event=>{
    if(!event.target?.classList?.contains('param-editor'))return;
    const input=event.target;
    holdParamEditor(input);
    input.dataset.pending='true';
    input.dataset.dirty=input.dataset.savedValue!==undefined&&input.value!==input.dataset.savedValue?'true':'false';
    updateParameterSaveState();
  });
  form.addEventListener('change',event=>{
    if(!event.target?.classList?.contains('param-editor'))return;
    const input=event.target;
    holdParamEditor(input);
    input.dataset.pending='true';
    input.dataset.dirty=input.dataset.savedValue!==undefined&&input.value!==input.dataset.savedValue?'true':'false';
    updateParameterSaveState();
  });
  form.addEventListener('submit',async event=>{
    event.preventDefault();
    const button=form.querySelector('[data-param-save]');
    const status=form.querySelector('[data-param-status]');
    const jobs=[...form.querySelectorAll('.param-editor')]
      .filter(input=>input.dataset.dirty==='true')
      .map(input=>({
        input,
        reg:input.dataset.paramReg,
        label:input.dataset.paramLabel||input.dataset.paramReg,
        value:input.value,
        requested:Number(input.value)
      }));
    if(!jobs.length)return;
    if(button)button.disabled=true;
    if(status)status.textContent=`Sende ${jobs.length} Parameter...`;
    try{
      for(const job of jobs){
        const body=new URLSearchParams({reg:job.reg,value:job.value});
        const res=await fetch('/api/set-param',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:body.toString(),cache:'no-store'});
        const result=await res.json();
        if(!res.ok||!result.ok)throw new Error(result.error||'write failed');
        job.missing=result.missing;
      }
      if(jobs.some(job=>job.missing===0)){
        jobs.forEach(job=>{if(job.missing===0)delete job.input.dataset.pending});
        jobs.forEach(job=>markParamRegisterStale(job.reg));
        await load();
      }
      const failed=jobs.filter(job=>job.missing!==0).length;
      if(status)status.textContent=failed?`${jobs.length-failed} gespeichert, ${failed} ohne Ruecklesen.`:`${jobs.length} Parameter gespeichert und rueckgelesen.`;
    }catch(e){
      if(status)status.textContent='Parameter konnten nicht gesendet werden.';
    }finally{
      updateParameterSaveState();
    }
  });
});

function updateParameterSaveState(){
  document.querySelectorAll('.param-edit-form').forEach(form=>{
    const button=form.querySelector('[data-param-save]');if(!button)return;
    button.disabled=![...form.querySelectorAll('.param-editor')].some(input=>input.dataset.dirty==='true');
  });
}
const clearErrorMemoryButton=document.getElementById('clearErrorMemoryButton');
if(clearErrorMemoryButton){
  clearErrorMemoryButton.addEventListener('click',async()=>{
    if(!window.confirm('Fehlerspeicher mit dem PC-Software-Befehl löschen?'))return;
    clearErrorMemoryButton.disabled=true;
    const status=document.getElementById('clearErrorMemoryStatus');
    if(status)status.textContent='Sende Löschtelegramme...';
    try{
      const res=await fetch('/api/clear-error-memory-pc',{method:'POST',cache:'no-store'});
      const result=await res.json();
      if(!res.ok||!result.ok)throw new Error(result.error||'clear command failed');
      if(status)status.textContent='Telegramme gesendet; Löschung anschließend am Regler prüfen.';
    }catch(e){
      if(status)status.textContent='Löschtelegramme konnten nicht vollständig gesendet werden.';
    }finally{
      clearErrorMemoryButton.disabled=false;
    }
  });
}

document.querySelectorAll('[data-tech-read]').forEach(button=>button.addEventListener('click',async()=>{

  button.disabled=true;

  const old=button.textContent;

  activeTechRead=button.dataset.techRead;

  button.textContent='liest...';

  try{

    const res=await fetch(`/api/read-tech?tab=${button.dataset.techRead}`,{cache:'no-store'});

    if(!res.ok){button.textContent='FW fehlt';await wait(1800);return}

    markParamRowsStale(button.dataset.techRead==='tech2'?tech2Params:tech1Params);
    await load();

    await wait(1000);

    markParamRowsStale(button.dataset.techRead==='tech2'?tech2Params:tech1Params);
    await load();

  }

  catch(e){button.textContent='offline';await wait(1800)}

  finally{activeTechRead=null;button.textContent=old;button.disabled=false}

}));

setInterval(()=>{
  const overview=document.querySelector('[data-panel="overview"]');
  if(overview?.classList.contains('active'))readClock();
},60000);

load();connectLive();fallbackTimer=setInterval(()=>{if(!wsLive)load()},3000);


[
  {prefix:'wwSchedule', endpoint:'/api/ww-schedule', label:'WW'},
  {prefix:'zone1Schedule', endpoint:'/api/zone1-schedule', label:'Zone 1'}
].forEach(({prefix, endpoint, label}) => {
  const names = ['Montag','Dienstag','Mittwoch','Donnerstag','Freitag','Samstag','Sonntag'];
  const days = document.getElementById(`${prefix}Days`);
  const fields = document.getElementById(`${prefix}Fields`);
  const save = document.getElementById(`${prefix}Save`);
  const read = document.getElementById(`${prefix}Read`);
  const status = document.getElementById(`${prefix}Status`);
  let original = [], busy = false;
  function message(text, error = false) {
    status.classList.toggle('ww-error', error);
    status.setAttribute('role', error ? 'alert' : 'status');
    status.textContent = error ? `Fehler: ${text}` : text;
  }
  function clearValidation() {
    days.querySelectorAll('[aria-invalid]').forEach(input => {
      input.removeAttribute('aria-invalid');
      input.removeAttribute('aria-describedby');
    });
    days.querySelectorAll('.ww-day-invalid').forEach(row => row.classList.remove('ww-day-invalid'));
  }
  // Selects include 24:00 for the end of a day, which time inputs cannot represent.
  function choices(end) {
    let html = '<option value="">—</option>';
    for (let q = 0; q <= (end ? 96 : 95); q++) {
      const time = `${String(Math.floor(q / 4)).padStart(2,'0')}:${String(q % 4 * 15).padStart(2,'0')}`;
      html += `<option value="${q}">${time}</option>`;
    }
    return html;
  }
  days.innerHTML = names.map((name, day) => `<div class="ww-day"><strong>${name}</strong>${[0,1,2].map(pair =>
    `<div class="ww-window"><label>Zeitfenster ${pair + 1} von <select data-day="${day}" aria-label="${name}, Zeitfenster ${pair + 1}, Beginn">${choices(false)}</select></label><label>bis <select data-day="${day}" aria-label="${name}, Zeitfenster ${pair + 1}, Ende">${choices(true)}</select></label></div>`).join('')}</div>`).join('');
  const inputs = day => [...days.querySelectorAll(`select[data-day="${day}"]`)];
  const hex = points => points.map(x => x.toString(16).padStart(2,'0')).join('');
  function values(day) {
    const result = [], list = inputs(day);
    let previous = -1, ended = false;
    for (let i = 0; i < 6; i += 2) {
      const a = list[i].value, b = list[i + 1].value;
      if (a === '' && b === '') { result.push(255,255); ended = true; continue; }
      if (a === '' || b === '' || ended || +a >= +b || +a < previous)
        throw Error(`${names[day]}: vollständige Zeitfenster in aufsteigender Reihenfolge eingeben.`);
      result.push(+a, +b | 128); previous = +b;
    }
    return result;
  }
  function render(day, points) {
    inputs(day).forEach((input, i) => { input.value = points[i] === 255 ? '' : String(points[i] & 127); });
  }
  function changed() {
    save.disabled = busy || original.length !== 7 || !names.some((_,day) => {
      try { return hex(values(day)) !== hex(original[day]); } catch { return true; }
    });
  }
  function lock(value) { busy = value; read.disabled = value; fields.disabled = value || original.length !== 7; changed(); }
  const errors = {sniffer_mode:'Im Sniffermodus nicht verfügbar.', read_timeout:'Keine Antwort beim Lesen.',
    ack_timeout:'Keine Speicherbestätigung erhalten. Bitte erneut lesen.', controller_rejected:'Der Regler hat die Änderung abgelehnt.',
    verify_mismatch:'Zurückgelesene Zeiten weichen ab. Bitte erneut lesen.', unsupported_times:'Zeitformat wird nicht unterstützt.'};
  async function request(day, points) {
    const response = await fetch(`${endpoint}?day=${day}`, points ?
      {method:'POST',headers:{'Content-Type':'text/plain'},body:hex(points)} : {cache:'no-store'});
    let result;
    try { result = await response.json(); }
    catch { throw Error(`${names[day]}: HTTP ${response.status}, keine gültige API-Antwort. Firmware und LittleFS-Version prüfen.`); }
    if (!response.ok || !result.ok) throw Error(`${names[day]}: ${errors[result.error] || result.error || 'Übertragung fehlgeschlagen.'}`);
    return result.points;
  }
  days.addEventListener('change', () => {
    clearValidation();
    if (status.classList.contains('ww-error')) message('Änderungen noch nicht gespeichert.');
    changed();
  });
  read.addEventListener('click', async () => {
    clearValidation();
    lock(true); original = [];
    try {
      const loaded = [];
      for (let day = 0; day < 7; day++) {
        message(`${names[day]} wird gelesen …`);
        const points = await request(day);
        loaded.push(points);
        render(day, points);
      }
      original = loaded; original.forEach((points, day) => render(day, points));
      message(`${label}-Zeiten vom Regler gelesen.`);
    } catch (error) { message(error.message, true); }
    finally { lock(false); }
  });
  document.getElementById(`${prefix}Form`).addEventListener('submit', async event => {
    event.preventDefault();
    if (busy || original.length !== 7) return;
    let edited;
    clearValidation();
    try {
      edited = names.map((_,day) => {
        try { return values(day); }
        catch (error) {
          const list = inputs(day);
          list.forEach(input => {
            input.setAttribute('aria-invalid', 'true');
            input.setAttribute('aria-describedby', `${prefix}Status`);
          });
          list[0].closest('.ww-day').classList.add('ww-day-invalid');
          list[0].focus();
          throw error;
        }
      });
    }
    catch (error) { message(error.message, true); return; }
    lock(true);
    let confirmed = 0;
    try {
      for (let day = 0; day < 7; day++) {
        if (hex(edited[day]) === hex(original[day])) continue;
        message(`${names[day]} wird gespeichert und geprüft …`);
        original[day] = await request(day, edited[day]); confirmed++;
      }
      message(`${confirmed} Tag(e) gespeichert und durch Zurücklesen bestätigt.`);
    } catch (error) {
      original = [];
      message(`${confirmed} Tag(e) bestätigt. ${error.message} Zum Weiterbearbeiten erneut lesen.`, true);
    } finally { lock(false); }
  });
});
