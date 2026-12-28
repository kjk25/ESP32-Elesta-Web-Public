// Run with Node.js: node tests/backup_restore_test.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');
const source = fs.readFileSync(path.join(__dirname,'../data/backup.js'),'utf8');
new vm.Script(source);
const rows = [['WW','0x0048','Normal'],['137','0x0089','Baudrate'],['100','0x0064','Energie'],['135','0x0087','Sommerzeit'],['136','0x0088','Winterzeit'],['14r','0x0353','Festwertregelung']];
const context = vm.createContext({TextEncoder,setpointParams:rows,tech1Params:[],tech2Params:[],systemParams:[],
  paramEditMeta:row=>({writable:true}),paramEnums:{'0x0064':{'0':'Aus','1':'Ein'},'0x0353':{'0':'Aus','1':'Ein'}}});
vm.runInContext(source.slice(0,source.indexOf('\n(() =>')),context);
const clone = value=>JSON.parse(JSON.stringify(value));
const current={applikation:28,params:{'0x00CB':374,'0x0048':45},communication:{serialFormat:'9600 8N1'},
  schedules:{channels:[{name:'ww',days:[{day:0,seen:true,points:[20,216,255,255,255,255]}]}]}};
const data={exportSchemaVersion:2,applikation:28,params:{'0x00CB':374},settableValues:[{reg:'0x0048',value:48,seen:true}],
  communication:{serialFormat:'9600 8N1'},schedules:{channels:[{name:'ww',days:[{day:0,seen:true,points:[21,156,34,205,82,214]}]}]}};
const backup={kind:'elesta-backup',version:1,data};
const plan = (b=backup,c=current)=>context.elestaRestorePlan(b,c);
assert.equal(plan().jobs.length,2);
assert.equal(plan().jobs[0].kind,'parameter');
assert.equal(plan().jobs[1].kind,'schedule');
const identical=clone(current);identical.params['0x0048']=48;identical.schedules=clone(data.schedules);
assert.equal(plan(backup,identical).jobs.length,0);
let bad=clone(backup);bad.data.params['0x00CB']=384;assert.throws(()=>plan(bad),/Gerätetyp passt/);
bad=clone(backup);bad.data.applikation=27;assert.throws(()=>plan(bad),/Applikation/);
bad=clone(backup);bad.data.settableValues[0].value='48';assert.throws(()=>plan(bad),/Ungültiger Wert/);
bad=clone(backup);bad.data.settableValues[0].value=100;assert.throws(()=>plan(bad),/Temperatur/);
bad=clone(backup);bad.data.settableValues.push(clone(bad.data.settableValues[0]));assert.throws(()=>plan(bad),/Doppeltes Register/);
bad=clone(backup);bad.data.settableValues.push({reg:'0x005A',value:1,seen:true});assert.equal(plan(bad).skipped.length,1);
bad=clone(backup);bad.data.settableValues[0].seen=false;assert.equal(plan(bad).jobs.filter(j=>j.kind==='parameter').length,0);
bad=clone(backup);bad.data.settableValues.push({reg:'0x0064',value:42,seen:true});assert.throws(()=>plan(bad),/Unbekannte Auswahl/);
bad=clone(backup);bad.data.schedules.channels[0].days[0].points=[21,216,20,217,255,255];assert.throws(()=>plan(bad),/Zeitfenster/);
bad=clone(backup);bad.data.schedules.channels[0].days[0].points=[21,255,255,255,255,255];assert.throws(()=>plan(bad),/Zeitfenster/);
bad=clone(backup);bad.data.schedules.channels[0].days.push(clone(bad.data.schedules.channels[0].days[0]));assert.throws(()=>plan(bad),/Wochentag/);
bad=clone(backup);bad.data.schedules.channels[0].days[0].refreshSucceeded=false;assert.equal(plan(bad).jobs.filter(j=>j.kind==='schedule').length,0);
bad=clone(backup);bad.data.communication.serialFormat='115200 8N1';assert.throws(()=>plan(bad),/Baudrate/);
bad=clone(backup);bad.data.communication.serialFormat='19200 8N1';assert.equal(plan(bad).jobs.at(-1).kind,'baud');
const credentials={wifiSsid:'test',wifiPassword:'secret',mqttBroker:'broker',mqttPort:1883,mqttUsername:'user',mqttPassword:'',sniffer:false};
bad=clone(backup);bad.credentials=credentials;assert.equal(plan(bad).jobs.at(-1).kind,'network');
assert.equal(plan(bad).jobs.at(-1).reboot,true);
const sameNetwork=clone(current);sameNetwork.credentials=credentials;assert.equal(plan(bad,sameNetwork).jobs.some(j=>j.kind==='network'),false);
bad.credentials.mqttPort=0;assert.throws(()=>plan(bad),/MQTT/);
assert.throws(()=>plan({kind:'elesta-backup',version:99,data}),/unterstützte/);
assert.equal(plan(data).jobs.length,2); // Schema-2 export is importable too.
bad=clone(backup);bad.data.settableValues.push({reg:'0x0353',value:10,seen:true});
const unchangedRaw=clone(current);unchangedRaw.params['0x0353']=10;
assert.equal(plan(bad,unchangedRaw).jobs.some(job=>job.reg==='0x0353'),false);
assert.throws(()=>plan(bad),/Unbekannte Auswahl/);
bad=clone(backup);bad.data.settableValues.push({reg:'0x0088',value:510,seen:true});assert.equal(plan(bad).jobs.find(j=>j.reg==='0x0088').value,510);
bad.data.settableValues.at(-1).value=503;assert.equal(plan(bad).jobs.find(j=>j.reg==='0x0088').value,503);
bad.data.settableValues.at(-1).value=0;assert.equal(plan(bad).jobs.find(j=>j.reg==='0x0088').value,0);
bad.data.settableValues.at(-1).value=513;assert.throws(()=>plan(bad),/Umschaltcode/);
bad.data.settableValues.at(-1).value=5.1;assert.throws(()=>plan(bad),/Umschaltcode/);
bad=clone(backup);bad.data.params['0x00CB']=0;bad.data.service98=374;assert.equal(plan(bad).sourceType,374);
bad=clone(backup);bad.data.params['0x00CB']=null;delete bad.data.service98;
assert.throws(()=>plan(bad),/Im Backup fehlt/);
assert.equal(context.elestaRestorePlan(bad,current,374).sourceType,374);
assert.throws(()=>context.elestaRestorePlan(bad,current,384),/Gerätetyp passt/);
const missingTarget=clone(current);missingTarget.params['0x00CB']=null;assert.throws(()=>plan(backup,missingTarget),/Zielreglers/);
console.log('PASS: backup validation, device matching, allowed settings, schedule validation, diff and connection ordering');

async function testWorkflow(mismatch,stale=false) {
  class Element {
    constructor(id='') { this.id=id;this.disabled=false;this.hidden=false;this.children=[];this.cells=[];this.dataset={};this.listeners={};this.classList={toggle(){},add(){}}; }
    addEventListener(name,fn){this.listeners[name]=fn;}
    append(child){this.children.push(child);if(child.tag==='td')this.cells.push(child);}
    replaceChildren(){this.children=[];}
    get rows(){return this.children;}
    setAttribute(){}
    contains(element){return element.id.startsWith('backup');}
    click(){}
    remove(){}
    querySelectorAll(){return [];}
  }
  const ids=['backupCreate','backupFile','backupPreview','backupRestore','backupStop','backupStatus','backupSummary','backupRows',
    'backupReport','backupGroup','backupCredentials','backupSetClock','backupSourceType','backupSourceTypeWrap','backupPreviewWrap','wwScheduleFields','wwScheduleSave','wwScheduleStatus',
    'zone1ScheduleFields','zone1ScheduleSave','zone1ScheduleStatus'];
  const elements=new Map(ids.map(id=>[id,new Element(id)]));
  elements.get('backupSourceType').value='';
  const calls=[],downloads=[];
  let generalMessage=null;
  let snapshots=0;
  const target=clone(current);target.params['0x0064']=0;
  const selected=clone(backup);selected.data.schedules={channels:[]};
  selected.data.settableValues.push({reg:'0x0064',seen:true,value:1});
  elements.get('backupFile').files=[{size:1024,text:async()=>JSON.stringify(selected)}];
  const ui=vm.createContext({TextEncoder,Blob,URLSearchParams,Date,console,
    URL:{createObjectURL(blob){downloads.push(blob);return 'blob:test';},revokeObjectURL(){}},setTimeout:fn=>fn(),
    setpointParams:rows,tech1Params:[],tech2Params:[],systemParams:[],paramEditMeta:row=>({writable:true}),paramEnums:{'0x0064':{'0':'Aus','1':'Ein'}},
    setGeneralStatus:(source,message)=>{generalMessage=message;},markParamRowsStale(){},load:async()=>{},buildFullExport:async()=>{
      if(stale && ++snapshots===2)target.params['0x0048']=46;
      return clone(target);
    },
    document:{getElementById:id=>elements.get(id),querySelectorAll:()=>[],body:new Element(),createElement:tag=>{const e=new Element();e.tag=tag;return e;}},
    fetch:async(url,options)=>{
      calls.push({url,method:options?.method || 'GET'});
      if(url==='/api/set-param') {
        const body=options.body;
        if(!mismatch)target.params[body.get('reg')]=Number(body.get('value'));
        return {ok:true,json:async()=>({ok:true,missing:0})};
      }
      if(url==='/api/status')return {ok:true,json:async()=>({...clone(target),paramSeen:{'0x0048':true,'0x0064':true}})};
      return {ok:true,json:async()=>({ok:true})};
    }});
  vm.runInContext(source,ui);
  await elements.get('backupFile').listeners.change();
  await elements.get('backupPreview').listeners.click();
  assert.equal(calls.filter(c=>c.method==='POST').length,0,'Preview must never write');
  assert.equal(elements.get('backupRestore').disabled,false);
  await elements.get('backupRestore').listeners.click();
  const writes=calls.filter(c=>c.method==='POST');
  assert.equal(writes.length,stale?0:mismatch?1:2,'Do not write with stale preview; stop after first mismatch');
  assert.equal(downloads.length,stale?0:1,'Download pre-restore backup before writing');
  assert.match(generalMessage,mismatch||stale?/abgebrochen/:/abgeschlossen/);
  assert.equal(elements.get('backupReport').hidden,false);
}
module.exports=Promise.resolve().then(()=>testWorkflow(false)).then(()=>testWorkflow(true)).then(()=>testWorkflow(false,true)).then(()=>{
  console.log('PASS: preview performs no writes; successful restore verifies values; mismatch stops later writes; recovery backup and report available');
});
