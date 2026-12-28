'use strict';

// File validation and planning are separate from writing to the controller.
function elestaDeviceType(source) {
  const candidates=[source.params?.['0x00CB'],source.service98,source.deviceIdentity?.type,
    source.readingsBeforeRefresh?.params?.['0x00CB']].filter(value=>value!==null&&value!==undefined)
    .map(Number).filter(value=>[354,374,384].includes(value));
  if(new Set(candidates).size>1)throw Error('Widersprüchliche Gerätetypangaben.');
  return candidates[0] ?? null;
}
function elestaRestorePlan(backup, current, manualSourceType=null) {
  const data = backup?.kind === 'elesta-backup' && backup.version === 1 ? backup.data :
    backup?.exportSchemaVersion === 2 ? backup : null;
  if (!data || data.exportSchemaVersion !== 2 || !Array.isArray(data.settableValues))
    throw Error('Keine unterstützte Backup- oder Exportdatei.');
  const hasSettings=data.settableValues.some(entry=>entry?.seen===true&&typeof entry.value==='number'&&Number.isFinite(entry.value));
  const hasSchedules=data.schedules?.channels?.some(channel=>channel.days?.some(day=>day.seen===true));
  if(!hasSettings&&!hasSchedules)throw Error('Diese Datei enthält keine gelesenen Reglerwerte oder Schaltzeiten. Im Normalmodus ein neues Backup erstellen; die alte Datei kann keine Reglerkonfiguration wiederherstellen.');
  const targetType=elestaDeviceType(current);
  if(targetType===null)throw Error('Gerätetyp des Zielreglers nicht gelesen (Route 0x00, Register 0x00CB). Firmware aktualisieren und erneut prüfen.');
  const detectedSourceType=elestaDeviceType(data);
  const sourceType=detectedSourceType ?? manualSourceType;
  if(![354,374,384].includes(sourceType)){
    const error=Error('Im Backup fehlt der Gerätetyp. Typ der gesicherten Steuerung auswählen und erneut prüfen.');
    error.code='backup_type_missing';throw error;
  }
  if (sourceType !== targetType) throw Error(`Gerätetyp passt nicht: RDO${sourceType} → RDO${targetType}.`);
  if (!Number.isFinite(data.applikation) || !Number.isFinite(current.applikation) || data.applikation !== current.applikation)
    throw Error('Applikation des Backups passt nicht zum Zielregler.');
  const known = new Map([...setpointParams,...tech1Params,...tech2Params,...systemParams]
    .filter(row => paramEditMeta(row).writable).map(row => [row[1].toUpperCase(),row]));
  const jobs = [], skipped = [], seen = new Set();
  const equal = (a,b) => typeof a === 'number' && typeof b === 'number' && Math.abs(a-b) < 0.005;
  for (const entry of data.settableValues) {
    if (!entry || typeof entry.reg !== 'string') throw Error('Ungültiger Parametereintrag.');
    const key = entry.reg.toUpperCase(), row = known.get(key);
    if (seen.has(key)) throw Error(`Doppeltes Register ${entry.reg}.`);
    seen.add(key);
    if (!row || entry.seen !== true || entry.value === null) { skipped.push(entry.reg); continue; }
    const value = entry.value, reg = row[1];
    const previous = current.params?.[reg] ?? null;
    if (typeof value !== 'number' || !Number.isFinite(value)) throw Error(`Ungültiger Wert für ${reg}.`);
    if(reg==='0x0087'||reg==='0x0088') {
      const week=Math.floor(value/100),month=value%100;
      if(value!==0&&(!Number.isInteger(value)||week<1||week>5||month<1||month>12))throw Error(`Ungültiger Umschaltcode für ${reg}: ${value}.`);
    }else if (paramEnums[reg] && !Object.hasOwn(paramEnums[reg],String(value)) && !equal(previous,value))
      throw Error(`Unbekannte Auswahl für ${reg}: ${value}. Zielwert: ${previous ?? 'nicht gelesen'}. Bedeutung vor dem Ändern klären.`);
    if ((reg >= '0x003C' && reg <= '0x003E' && (value < 0 || value > 40)) ||
        (reg >= '0x0046' && reg <= '0x0049' && (value < 0 || value > 80))) throw Error(`Temperatur außerhalb des Bereichs: ${reg}.`);
    // Baud rate requires the dedicated controller + ESP transition, performed last.
    if (reg === '0x0089') continue;
    if (!equal(previous,value)) jobs.push({kind:'parameter',reg,label:row[2],previous,value});
  }
  const channels = data.schedules?.channels || [];
  if (!Array.isArray(channels)) throw Error('Ungültige Schaltzeiten.');
  const channelKeys = new Set();
  for (const channel of channels) {
    if (!channel || !['ww','zone1'].includes(channel.name) || channelKeys.has(channel.name) || !Array.isArray(channel.days))
      throw Error('Ungültiger oder doppelter Schaltuhrkanal.');
    channelKeys.add(channel.name);
    const dayKeys = new Set();
    for (const day of channel.days) {
      if (!day || !Number.isInteger(day.day) || day.day < 0 || day.day > 6 || dayKeys.has(day.day)) throw Error('Ungültiger oder doppelter Wochentag.');
      dayKeys.add(day.day);
      if (!day.seen || day.refreshSucceeded === false) { skipped.push(`${channel.name}/${day.day}`); continue; }
      const points = day.points;
      if (!Array.isArray(points) || points.length !== 6 || points.some(p => !Number.isInteger(p) || p < 0 || p > 255)) throw Error('Ungültige Schaltpunkte.');
      let previous = -1, ended = false;
      for (let i = 0; i < 6; i += 2) {
        if (points[i] === 255 && points[i+1] === 255) { ended = true; continue; }
        const start = points[i], finish = points[i+1] & 127;
        if (ended || start > 95 || points[i+1] === 255 || !(points[i+1] & 128) || finish > 96 || start >= finish || start < previous)
          throw Error(`Ungültige Zeitfenster: ${channel.name}, Tag ${day.day+1}.`);
        previous = finish;
      }
      const old = current.schedules?.channels?.find(c => c.name === channel.name)?.days?.find(d => d.day === day.day);
      if (!old?.seen || JSON.stringify(old.points) !== JSON.stringify(points)) jobs.push({kind:'schedule',channel:channel.name,day:day.day,
        label:`${channel.name === 'ww'?'WW':'Zone 1'} · ${['Montag','Dienstag','Mittwoch','Donnerstag','Freitag','Samstag','Sonntag'][day.day]}`,
        previous:old?.points || null,value:points.slice()});
    }
  }
  const format = data.communication?.serialFormat;
  if (format !== undefined) {
    if (typeof format !== 'string' || !/^(600|1200|2400|4800|9600|19200) 8N1$/.test(format)) throw Error('Ungültige Baudrate im Backup.');
    if (format !== current.communication?.serialFormat) jobs.push({kind:'baud',label:'Baudrate',previous:current.communication?.serialFormat,value:format});
  }
  const credentials = backup.kind === 'elesta-backup' ? backup.credentials : null;
  if (credentials) {
    const limits = {wifiSsid:63,wifiPassword:63,mqttBroker:63,mqttUsername:63,mqttPassword:127};
    for (const [key,max] of Object.entries(limits)) {
      if (typeof credentials[key] !== 'string' || new TextEncoder().encode(credentials[key]).length > max || credentials[key].includes('\0'))
        throw Error(`Ungültige Verbindungseinstellung ${key}.`);
    }
    if (!Number.isInteger(credentials.mqttPort) || credentials.mqttPort < 1 || credentials.mqttPort > 65535 || typeof credentials.sniffer !== 'boolean')
      throw Error('Ungültige MQTT-/Sniffer-Einstellungen.');
    if (Object.keys({...limits,mqttPort:1,sniffer:1}).some(key => credentials[key] !== current.credentials?.[key])) {
      jobs.push({kind:'network',label:'WLAN / MQTT / Sniffer-Modus (Zugangsdaten verborgen)',previous:'aktuelle Verbindung',value:'Verbindung aus Backup',
        credentials:{...credentials},reboot:['wifiSsid','wifiPassword','sniffer'].some(key => credentials[key] !== current.credentials?.[key])});
    }
  }
  return {jobs,skipped,sourceType,application:data.applikation,data};
}

(() => {
  const create = document.getElementById('backupCreate'), file = document.getElementById('backupFile');
  const preview = document.getElementById('backupPreview'), restore = document.getElementById('backupRestore');
  const stop = document.getElementById('backupStop');
  const rows = document.getElementById('backupRows');
  const reportButton = document.getElementById('backupReport');
  const sourceTypeSelect=document.getElementById('backupSourceType');
  let selected = null, plan = null, busy = false, stopped = false, report = null, recovery = null;
  let lockedControls = [];
  function note(text,error=false) {
    setGeneralStatus('Backup',text,error);
  }
  function lock(value) {
    if(value && !busy) {
      const group=document.getElementById('backupGroup');
      lockedControls=[...document.querySelectorAll('button,input,select')].filter(control=>!group.contains(control))
        .map(control=>({control,disabled:control.disabled}));
      lockedControls.forEach(({control})=>{control.disabled=true;});
    }else if(!value && busy) {
      lockedControls.forEach(({control,disabled})=>{control.disabled=disabled;});lockedControls=[];
    }
    busy=value; create.disabled=value; file.disabled=value; preview.disabled=value || !selected;
    restore.disabled=value || !plan?.jobs.length; restore.hidden=!plan?.jobs.length; stop.disabled=true; stop.hidden=true;
    document.getElementById('backupCredentials').disabled=value;
    document.getElementById('backupSetClock').disabled=value;
    sourceTypeSelect.disabled=value;
  }
  function download(data,name) {
    const url=URL.createObjectURL(new Blob([JSON.stringify(data,null,2)],{type:'application/json'}));
    const link=document.createElement('a'); link.href=url; link.download=name; document.body.append(link); link.click(); link.remove();
    setTimeout(()=>URL.revokeObjectURL(url),1000);
  }
  async function request(url,body) {
    const response=await fetch(url,body === undefined ? {cache:'no-store'} :
      {method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(body),cache:'no-store'});
    const result=await response.json();
    if (!response.ok || result.ok === false) throw Error(`${url}: ${result.error || response.status}`);
    return result;
  }
  function invalidate() { setGeneralStatus('Backup',null);setGeneralStatus('Backup-Prüfung',null);plan=null; recovery=null; restore.disabled=true;restore.hidden=true; rows.replaceChildren(); document.getElementById('backupPreviewWrap').hidden=true; }
  stop.addEventListener('click',()=>{stopped=true;note('Stoppt nach dem aktuellen Schritt. Bereits bestätigte Änderungen bleiben erhalten.');});
  create.addEventListener('click',async()=>{
    if(busy)return; lock(true); stopped=false; invalidate();
    try {
      const data=await buildFullExport(note);
      const backup={kind:'elesta-backup',version:1,createdAt:new Date().toISOString(),data,credentials:null,logs:{},archiveErrors:[]};
      if(document.getElementById('backupCredentials').checked) backup.credentials=await request('/api/backup-credentials');
      for(const [name,url] of [['sniffer','/api/sniffer-log'],['dynamic','/api/dynamic-log-data'],['statusHistory','/api/status-history']]) {
        try { const response=await fetch(url,{cache:'no-store'}); if(!response.ok)throw Error(`HTTP ${response.status}`); backup.logs[name]=await response.text(); }
        catch(error){backup.archiveErrors.push({name,error:error.message});}
      }
      download(backup,`elesta-backup-${backup.createdAt.replace(/[:.]/g,'-')}.json`);
      note(data.exportReadback.complete && !backup.archiveErrors.length?'Backup heruntergeladen.':'Backup heruntergeladen; fehlende Antworten sind in der Datei markiert.');
    }catch(error){note(`Fehler: ${error.message}`,true);}finally{lock(false);}
  });
  file.addEventListener('change',async()=>{
    invalidate(); selected=null;
    sourceTypeSelect.value='';document.getElementById('backupSourceTypeWrap').hidden=true;
    const chosen=file.files[0]; if(!chosen){lock(false);return;}
    try {
      if(chosen.size > 8*1024*1024)throw Error('Datei größer als 8 MB.');
      selected=JSON.parse(await chosen.text()); note('Datei geladen. Rücksicherung prüfen, bevor Änderungen geschrieben werden.');
    }catch(error){note(`Fehler: ${error.message}`,true);}finally{lock(false);}
  });
  document.getElementById('backupSetClock').addEventListener('change',invalidate);
  sourceTypeSelect.addEventListener('change',invalidate);
  preview.addEventListener('click',async()=>{
    if(busy || !selected)return; invalidate();lock(true);
    try {
      const current=await buildFullExport(note);
      current.credentials=selected.credentials?await request('/api/backup-credentials'):null;
      plan=elestaRestorePlan(selected,current,sourceTypeSelect.value?Number(sourceTypeSelect.value):null);
      if(document.getElementById('backupSetClock').checked) {
        const index=plan.jobs.findIndex(job=>job.kind==='baud'||job.kind==='network');
        plan.jobs.splice(index<0?plan.jobs.length:index,0,{kind:'clock',label:'Regleruhr auf aktuelle Browserzeit stellen',
          previous:'Reglerzeit',value:new Date().toLocaleString('de-DE')});
      }
      recovery={kind:'elesta-backup',version:1,createdAt:new Date().toISOString(),data:current,credentials:current.credentials || null,
        purpose:'Zustand vor Rücksicherung'};
      rows.replaceChildren();
      for(const [index,job] of plan.jobs.entries()) {
        const row=document.createElement('tr'); row.dataset.job=index;
        for(const text of [job.kind,job.label,JSON.stringify(job.previous ?? 'unbekannt'),JSON.stringify(job.value),'ausstehend']) {
          const cell=document.createElement('td');cell.textContent=text;row.append(cell);
        }
        rows.append(row);
      }
      document.getElementById('backupPreviewWrap').hidden=false;
      setGeneralStatus('Backup-Prüfung',`RDO${plan.sourceType}, Applikation ${plan.application}: ${plan.jobs.length} Änderungen, ${plan.skipped.length} ungelesene oder nicht schreibbare Einträge übersprungen. Messwerte und Logs bleiben im Dateiarchiv. ${!selected.credentials?'Keine Zugangsdaten enthalten; WLAN und MQTT bleiben erhalten. ':''}${plan.jobs.some(j=>j.kind==='network'&&j.reboot)?'Der ESP startet nach den Verbindungseinstellungen neu.':''}`,false);
      note(plan.jobs.length?'Vorschau geprüft. Beim Wiederherstellen wird zuerst eine Sicherung des aktuellen Zustands heruntergeladen, dann werden die aufgeführten Einstellungen geschrieben.':'Keine Änderungen erforderlich.');
    }catch(error){invalidate();if(error.code==='backup_type_missing')document.getElementById('backupSourceTypeWrap').hidden=false;note(`Fehler: ${error.message}`,true);}finally{lock(false);}
  });
  restore.addEventListener('click',async()=>{
    if(busy || !plan?.jobs.length)return;lock(true);stop.disabled=false;stop.hidden=false;stopped=false;
    report={startedAt:new Date().toISOString(),sourceCreatedAt:selected.createdAt || selected.exportedAt,results:[],stopped:false};
    try {
      const target=await buildFullExport(note);
      target.credentials=selected.credentials?await request('/api/backup-credentials'):null;
      if(elestaDeviceType(target)!==plan.sourceType || target.applikation!==plan.application)
        throw Error('Zielregler stimmt nicht mehr mit der geprüften Vorschau überein.');
      const checked=elestaRestorePlan(selected,target,sourceTypeSelect.value?Number(sourceTypeSelect.value):null);
      if(JSON.stringify(checked.jobs)!==JSON.stringify(plan.jobs.filter(job=>job.kind!=='clock')))
        throw Error('Einstellungen haben sich seit der Vorschau geändert. Rücksicherung erneut prüfen.');
      recovery={kind:'elesta-backup',version:1,createdAt:new Date().toISOString(),data:target,credentials:target.credentials || null,
        purpose:'Zustand unmittelbar vor Rücksicherung'};
      download(recovery,`elesta-vor-ruecksicherung-${Date.now()}.json`);
      for(const [index,job] of plan.jobs.entries()) {
        if(stopped){report.stopped=true;break;}
        note(`Rücksicherung ${index+1}/${plan.jobs.length}: ${job.label} …`);
        const result={kind:job.kind,label:job.label,reg:job.reg,ok:false};
        try {
          if(job.kind==='parameter') {
            const reply=await request('/api/set-param',{reg:job.reg,value:String(job.value)});
            if(reply.missing !== 0)throw Error('Keine Bestätigung durch Zurücklesen.');
            const actual=await request('/api/status');
            if(actual.paramSeen?.[job.reg] !== true || typeof actual.params?.[job.reg] !== 'number' || Math.abs(actual.params[job.reg]-job.value)>=0.005)
              throw Error('Zurückgelesener Wert stimmt nicht mit dem Backup überein.');
          }else if(job.kind==='schedule') {
            const response=await fetch(`/api/${job.channel==='ww'?'ww':'zone1'}-schedule?day=${job.day}`,
              {method:'POST',headers:{'Content-Type':'text/plain'},body:job.value.map(p=>p.toString(16).padStart(2,'0')).join('')});
            const reply=await response.json();
            if(!response.ok || !reply.ok || JSON.stringify(reply.points)!==JSON.stringify(job.value))throw Error('Schaltzeiten nicht bestätigt.');
          }else if(job.kind==='clock') {
            const now=new Date();
            const args=new URLSearchParams({year:now.getFullYear(),month:now.getMonth()+1,day:now.getDate(),hour:now.getHours(),minute:now.getMinutes()});
            await request(`/api/set-clock?${args}`);
            await request('/api/read-clock');
            const actual=await request('/api/status');
            const date=new Date(actual.clockYear,actual.clockMonth-1,actual.clockDay,actual.clockHour,actual.clockMinute);
            if(!Number.isFinite(date.getTime()) || Math.abs(date.getTime()-now.getTime())>90000)throw Error('Regleruhr wurde nicht bestätigt.');
          }else if(job.kind==='baud') {
            await request('/api/communication-config/save',{baudRate:job.value.split(' ')[0]});
            const actual=await request('/api/communication-config');
            if(actual.serialFormat!==job.value)throw Error('ESP-Baudrate nicht bestätigt.');
            // A reply after switching confirms the controller is reachable at the new rate.
            const reply=await request('/api/ww-schedule?day=0');
            if(!reply.ok)throw Error('Keine Reglerantwort nach Baudratenwechsel.');
          }else if(job.kind==='network') {
            const c=job.credentials;
            const reply=await request('/api/restore-network',{...c,sniffer:c.sniffer?'1':'0',reboot:job.reboot?'1':'0'});
            if(!reply.verified)throw Error('Verbindungseinstellungen nicht bestätigt.');
          }
          result.ok=true; rows.rows[index].cells[4].textContent='bestätigt';
        }catch(error){result.error=error.message;rows.rows[index].cells[4].textContent=`Fehler: ${error.message}`;rows.rows[index].classList.add('service-error');throw error;}
        finally{report.results.push(result);}
      }
      note(stopped?'Rücksicherung gestoppt. Bereits bestätigte Änderungen bleiben erhalten.':
        plan.jobs.some(j=>j.kind==='network'&&j.reboot)?'Einstellungen bestätigt. ESP startet neu; ggf. mit dem gesicherten WLAN verbinden.':'Rücksicherung abgeschlossen und durch Zurücklesen bestätigt.');
    }catch(error){report.error=error.message;note(`Rücksicherung abgebrochen: ${error.message} Bereits bestätigte Änderungen bleiben erhalten.`,true);}
    finally{
      report.finishedAt=new Date().toISOString(); reportButton.hidden=false;plan=null;lock(false);
      [setpointParams,tech1Params,tech2Params,systemParams].forEach(markParamRowsStale);
      for(const prefix of ['wwSchedule','zone1Schedule']) {
        document.getElementById(`${prefix}Fields`).disabled=true;
        document.getElementById(`${prefix}Save`).disabled=true;
        document.getElementById(`${prefix}Status`).textContent='Nach Rücksicherung zuerst Zeiten erneut lesen.';
      }
      if(!report.results.some(result=>result.kind==='network'&&result.ok))load().catch(()=>{});
    }
  });
  reportButton.addEventListener('click',()=>download(report,`elesta-restore-${Date.now()}.json`));
})();
