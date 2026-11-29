const fs=require('fs'),assert=require('assert'),vm=require('vm'),path=require('path');
const flow=JSON.parse(fs.readFileSync(path.resolve(__dirname,'../Software/NodeRed/Archiv/EcoFlow_Dashboard2_V1_0_3_Import.json')));
const controller=flow.find(n=>n.name==='EcoFlow · Dashboard-Controller V1.3');
let clock=1800000000000,mem={};
class FakeDate extends Date { constructor(...args){super(...(args.length?args:[clock]));} static now(){return clock;} }
const run=vm.runInNewContext('(function(msg,context,node){'+controller.func+'})',{Date:FakeDate,Buffer});
const ctx={get:k=>mem[k],set:(k,v)=>{mem[k]=v;}};const node={status:()=>{}};
const call=m=>run(m,ctx,node),view=r=>r[0].payload;
const act=(extra={},retained=false)=>({topic:'ecoflow/respond',retain:retained,payload:{type:'ACT',status:'online',device:'ecoflow',label:'EcoFlow DELTA 2 Max',version:'1.4.3',val:{ble_connected:true,ble_phase:'Verbunden',user_stopped:false,pd_valid:true,ac_valid:true,pd_age_s:0,ac_age_s:0,soc:0,input_w:0,output_w:0,ac_input_w:0,ac_output_w:0,charge_limit_w:400,original_charge_w:400,pending_charge_w:null,chip_c:48.5,wifi_rssi:-50,packets:20,packet_errors:0,update_active:false,...extra}}});
const command=c=>call({topic:'ecoflow/ui/command',payload:c});
const info=(value,type='INFO',sensor='ble_message')=>call({topic:'ecoflow/respond',payload:{type,device:'ecoflow',label:'EcoFlow DELTA 2 Max',sensor,val:value}});
let r=call({ecoflowInit:true});assert(!r[1]);assert(r[3]&&!r[3].reset);assert.equal(view(r).esp,'unknown');
r=call(act({},true));assert(!r[1]&&!r[3]);assert(!view(r).ready);assert.equal(view(r).dataText,'GESPEICHERTER CACHE');
r=command('LADE800');assert(!r[1]);
r=call(act());assert(view(r).ready);assert.equal(view(r).soc,'0 %');assert.equal(view(r).acInput,'0 W');assert(r[3]);assert(!r[1]);
r=command('LADE800');assert.equal(r[1].payload,'LADE800');assert.equal(r[1].topic,'ecoflow/action');assert.equal(r[1].retain,false);assert(view(r).commandWaiting);assert(!view(r).ready);
r=command('LADE900');assert(!r[1]);
r=call(act({charge_limit_w:800}));assert(view(r).commandWaiting); // ein neuer Snapshot allein ist keine Befehlsbestaetigung
r=info('ANGENOMMEN: LADE800');assert(view(r).commandWaiting);assert(!r[1]&&!r[3]);
r=info('BESTAETIGT: DELTA meldet Lade-Sollwert 800 W');assert(!view(r).commandWaiting);assert.equal(view(r).commandTone,'green');assert(view(r).ready);
r=command('LADE250');assert.equal(r[1].payload,'LADE250');assert(view(r).commandWaiting);
r=call({topic:'ecoflow/respond',payload:JSON.stringify({type:'ERROR',device:'ecoflow',sensor:'command',val:'Ladebefehl ungueltig. LADE200 bis LADE1200 in 100-W-Schritten.'})});
assert(!view(r).commandWaiting);assert.equal(view(r).commandTone,'red');
r=command('LADE150');assert.equal(r[1].payload,'LADE150');assert(view(r).commandWaiting);
r=info('BESTAETIGT: DELTA meldet Lade-Sollwert 200 W');assert(view(r).commandWaiting);
r=info('BESTAETIGT: DELTA meldet Lade-Sollwert 150 W');assert(!view(r).commandWaiting);
assert.equal(view(r).commandTone,'green');
for(const invalid of ['LADE0','LADE49','LADE50','LADE100','LADE149','LADE175','LADE1300','LADE050']) {r=command(invalid);assert(!r[1]);}
clock+=16000;r=call({ecoflowTick:true});assert(!view(r).ready);assert.equal(view(r).acInput,'—');assert(!r[1]&&!r[3]);
r=command('LADE800');assert(!r[1]);
r=call(act({ble_connected:false,user_stopped:true,ble_phase:'Manuell beendet'}));assert.equal(view(r).esp,'online');assert(view(r).buttons.start);assert(!view(r).buttons.charge);assert(!view(r).buttons.end);
r=command('START');assert.equal(r[1].payload,'START');
r=call({ecoflowTimeout:true});assert.equal(view(r).esp,'offline');const offlineTime=view(r).offlineSince;
clock+=1000;r=call(act({},true));assert.equal(view(r).esp,'offline');assert(!view(r).ready);assert.equal(view(r).offlineSince,offlineTime);
r=info('1.4.3','INFO','version');assert.equal(view(r).esp,'offline');assert(!r[3]);
r=call({ecoflowInit:true});assert.equal(view(r).esp,'offline');assert(!r[3].reset);assert(!r[1]);
r=call(act());assert.equal(view(r).esp,'online');assert(view(r).ready);
r=command('RESET');assert(!r[1]);assert(view(r).resetArmed);
clock+=8100;r=command('RESET');assert(!r[1]);assert(view(r).resetArmed);
r=command('RESET');assert.equal(r[1].payload,'RESET');assert(!view(r).resetArmed);
// TEST-NET-1 gemaess RFC 5737.
const exampleIp='192.0.2.42';
const expectedUpdateUrl=`http://${exampleIp}/update`;
r=info(exampleIp,'INFO','chipIP');assert.equal(view(r).updateUrl,expectedUpdateUrl);
r=info('javascript:alert(1)','INFO','chipIP');assert.equal(view(r).updateUrl,expectedUpdateUrl);
r=call(act({pending_charge_w:900}));assert(!view(r).ready);r=command('ZURUECK');assert(!r[1]);
r=call(act({update_active:true}));assert(!view(r).buttons.diagnostic);r=command('STATUS');assert(!r[1]);
r=call(act());r=command('ZURUECK');assert.equal(r[1].payload,'ZURUECK');
r=call({ecoflowBroker:true,status:{fill:'red'}});assert.equal(view(r).esp,'offline');assert.equal(view(r).commandTone,'slate');assert(!view(r).commandWaiting);assert(r[3].reset);
r=call({ecoflowBroker:true,status:{fill:'green'}});assert.equal(view(r).esp,'offline');assert(!r[1]);assert(r[3]);
r=call({ecoflowBroker:true,status:{fill:'green'}});assert(!r[3]);
r=call(act());clock+=1;call(act({},true));r=call({ecoflowTick:true});assert(view(r).ready); // live Daten nicht durch nachtraeglichen Cache entwerten
r=command('LADE1200');assert(r[1]);clock+=23000;r=call({ecoflowTick:true});assert(!view(r).commandWaiting);assert.equal(view(r).commandTone,'red');
// Rohdaten wie vom MQTT-IN: Syntax- und UTF-8-Fehler weder Alive noch Bestaetigung.
r=call({ecoflowTimeout:true});
const invalidPayloads=[Buffer.from('{broken'),Buffer.from('online'),Buffer.alloc(0),
  Buffer.from('{"type":"ACT","device":"ecoflow","val":'),
  Buffer.concat([Buffer.from('{"type":"INFO","device":"ecoflow","val":"'),Buffer.from([0xc3,0x28]),Buffer.from('"}')])];
for(const payload of invalidPayloads){
 r=call({topic:'ecoflow/respond',payload,retain:true});
 assert.equal(view(r).esp,'offline');assert(!view(r).ready);assert(!r[1]&&!r[3]);
 assert.equal(r[2].payload.type,'ERROR');assert.equal(r[2].payload.sensor,'mqtt_json');
 assert.equal(r[2].payload.bytes,payload.length);assert.equal(r[2].payload.retained,true);
 assert(!('raw' in r[2].payload));
}
assert(view(r).lastEvent.includes('UTF-8 ungueltig'));
const rawLive=act();rawLive.payload=Buffer.from(JSON.stringify(rawLive.payload));
r=call(rawLive);assert(view(r).ready);assert(r[3]);assert.equal(view(r).soc,'0 %');
r=command('LADE800');assert(r[1]);
r=call({topic:'ecoflow/respond',payload:Buffer.from('{"type":"INFO","device":"ecoflow","val":"BESTAETIGT: DELTA meldet Lade-Sollwert 800 W"')});
assert(view(r).commandWaiting);assert(!r[1]&&!r[3]);assert.equal(r[2].payload.sensor,'mqtt_json');
const rawConfirm=info('Noch offen'); // kein Abschluss durch eine beliebige INFO
assert(view(rawConfirm).commandWaiting);
r=call({topic:'ecoflow/respond',payload:Buffer.from(JSON.stringify({type:'INFO',device:'ecoflow',sensor:'ble_message',val:'BESTAETIGT: DELTA meldet Lade-Sollwert 800 W'}))});
assert(!view(r).commandWaiting);assert.equal(view(r).commandTone,'green');
r=call({topic:'ecoflow/respond',payload:Buffer.from(JSON.stringify({type:'INFO',device:'ecoflow',val:'Grüße · Ladegerät'}))});
assert.equal(view(r).lastEvent,'Grüße · Ladegerät');assert(!r[1]&&!r[3]);
const stringLive=act();stringLive.payload=JSON.stringify(stringLive.payload);r=call(stringLive);assert(view(r).ready);
const lastLive=view(r).lastLive;
r=call({topic:'ecoflow/respond',payload:'{broken'});assert(view(r).ready);assert.equal(view(r).lastLive,lastLive);assert(!r[3]);
// Ein fremdes Topic/Geraet beeinflusst keine Schaltfreigabe.
call({topic:'other',payload:{type:'WDOG',device:'ecoflow',status:'offline'}});
call({topic:'ecoflow/respond',payload:'{broken'});
call({topic:'ecoflow/respond',payload:{type:'WDOG',device:'wrong',status:'offline'}});
// START ist ein MQTT-Wiederanlauf: BLE-Phasentext/AC-Alter sperren ihn nicht.
mem={};r=call({ecoflowInit:true});assert(!view(r).buttons.start);
r=call(act({},true));assert(!view(r).buttons.start);r=command('START');assert(!r[1]);
r=call({topic:'ecoflow/respond',payload:{type:'WDOG',device:'ecoflow',status:'online',val:'online'}});
assert(view(r).buttons.start);assert(!view(r).buttons.charge);assert.equal(r[0].ecoflowSource,'mqtt');
r=command('START');assert.equal(r[1].payload,'START');assert.equal(r[1].retain,false);
r=call(act({ble_connected:false,user_stopped:true,ble_phase:'',pd_age_s:252,ac_age_s:254}));
assert(view(r).buttons.start);assert(!view(r).ready);
const router=flow.find(n=>n.name==='EcoFlow · UI-Freigaben V1.0');
const route=new Function('msg',router.func);
assert.equal(route(r[0])[12].enabled,true);assert.equal(route(r[0])[0].enabled,false);
r=command('START');assert.equal(r[1].payload,'START');
clock+=16000;r=call({ecoflowTick:true});assert(view(r).buttons.start);assert(!view(r).ready);
assert.equal(r[0].ecoflowSource,'ui_tick');assert(!r[1]&&!r[3]);
r=command('START');assert.equal(r[1].payload,'START');
r=call(act({update_active:true}));assert(!view(r).buttons.start);r=command('START');assert(!r[1]);
r=call({ecoflowTimeout:true});assert(!view(r).buttons.start);r=command('START');assert(!r[1]);
r=call({ecoflowBroker:true,status:{fill:'red'}});assert(!view(r).buttons.start);
const debug=flow.find(n=>n.name==='ECOFLOW · Werte / BLE / Gueltigkeit');
const filter=flow.find(n=>n.name==='Debug · nur MQTT-Empfang, kein UI-Takt');
assert(!controller.wires[0].includes(debug.id));assert(controller.wires[0].includes(filter.id));
assert.equal(filter.property,'ecoflowSource');assert.equal(filter.rules[0].v,'mqtt');
assert.equal(filter.wires[0][0],debug.id);
const ids=new Set(flow.map(n=>n.id));assert.equal(ids.size,flow.length);
for(const n of flow){for(const wire of n.wires||[])for(const id of wire)assert(ids.has(id),'missing '+id);if(n.func)new Function('msg','context','node',n.func);if(n.type==='ui-button')assert.equal(n.emulateClick,false);}
assert.equal(flow.filter(n=>n.type==='mqtt in').length,1);assert.equal(flow.find(n=>n.type==='mqtt in').datatype,'buffer');assert.equal(flow.filter(n=>n.type==='mqtt out').length,1);assert.equal(flow.filter(n=>n.type==='trigger').length,1);
const trigger=flow.find(n=>n.type==='trigger');assert.equal(trigger.duration,'90');assert(trigger.extend);
const uiCharge=flow.filter(n=>n.type==='ui-button'&&/^LADE/.test(n.payload));assert.equal(uiCharge.length,22);
assert.deepEqual(uiCharge.map(n=>Number(n.payload.slice(4))).sort((a,b)=>a-b),Array.from({length:22},(_,i)=>150+i*50));
assert.equal(flow.filter(n=>n.type==='ui-base').length,0);assert.equal(flow.filter(n=>n.type==='ui-theme').length,0);
assert(!flow.find(n=>n.type==='ui-page').disabled);
for(const n of flow.filter(n=>n.type==='ui-template'&&n.templateScope==='local')){assert(!/mounted\s*\(|watch\s*:|this\.send|setInterval/.test(n.format));assert.equal((n.format.match(/export default/g)||[]).length,1);assert.equal(n.passthru,false);}
console.log('Dashboard-Logik erfolgreich: START ohne BLE-Status, UI-Takt ohne MQTT-Debug, UTF-8/JSON, Offline/Retain, Alter, 0-Werte, Interlocks, echte Bestaetigung, Reset-Doppelklick, Fehler, Wiederverbindung und Flow-Struktur.');
