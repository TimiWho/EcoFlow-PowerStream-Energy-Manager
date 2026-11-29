// Integrationstest mit echtem Node-RED-MQTT-IN; nur lokale Testports, keine Hardware.
// npm install --no-save node-red@4.1.3 aedes@0.51.3 mqtt@5.10.4
// node tests/check_dashboard_mqtt.cjs
const assert = require('assert');
const fs = require('fs'), os = require('os'), path = require('path');
const http = require('http'), net = require('net');
const RED = require('node-red'), mqtt = require('mqtt'), aedes = require('aedes')();
const source = JSON.parse(fs.readFileSync(path.join(__dirname, '../Software/NodeRed/Archiv/EcoFlow_Dashboard2_V1_0_3_Import.json')));
const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'ecoflow-mqtt-'));
const captures = [], server = net.createServer(aedes.handle), app = http.createServer();
const delay = ms => new Promise(resolve => setTimeout(resolve, ms));
let publisher, started = false;
async function until(check) {
    for (let i = 0; i < 150; i++) { if (check()) return; await delay(50); }
    throw new Error('Timeout: ' + check.toString());
}
const rows = tag => captures.filter(x => x.tag === tag);
const last = tag => rows(tag).at(-1)?.msg;
(async () => {
    await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
    const port = server.address().port;
    RED.init(app, { userDir:temp, httpAdminRoot:false, httpNodeRoot:false,
        logging:{ console:{ level:process.env.ECOFLOW_TEST_LOG ? 'debug' : 'off' } }, functionGlobalContext:{} });
    RED.nodes.registerType('ecoflow-test-capture', function(config) {
        RED.nodes.createNode(this, config);
        this.on('input', (msg, send, done) => { captures.push({tag:config.tag.slice(8), msg}); if (done) done(); });
    });
    const ready = new Promise(resolve => RED.events.once('flows:started', resolve));
    await RED.start(); started = true; await ready;
    const broker = {...source.find(n => n.type === 'mqtt-broker'), broker:'127.0.0.1', port:String(port), clientid:'ecoflow-json-test', birthTopic:'', closeTopic:'', willTopic:''};
    const input = {...source.find(n => n.type === 'mqtt in'), z:'test-tab', wires:[['controller']]};
    const controller = {...source.find(n => n.name === 'EcoFlow · Dashboard-Controller V1.3'), id:'controller', z:'test-tab', wires:[['state','debug-filter','ui-router'],['action'],['diagnostic'],['alive']]};
    const old = {...input, id:'old-json-in', datatype:'json', topic:'test/old-json', wires:[[]]};
    const filter = {...source.find(n => n.name === 'Debug · nur MQTT-Empfang, kein UI-Takt'),id:'debug-filter',z:'test-tab',wires:[['debug-mqtt']]};
    const router = {...source.find(n => n.name === 'EcoFlow · UI-Freigaben V1.0'),id:'ui-router',z:'test-tab',wires:Array.from({length:source.find(n => n.name === 'EcoFlow · UI-Freigaben V1.0').outputs},(_,i) => i === 12 ? ['enable-start'] : i === 0 ? ['enable-charge'] : [])};
    const flow = [broker, {id:'test-tab',type:'tab',label:'EcoFlow local MQTT test'}, input, old, controller, filter, router,
        {id:'catch-old',type:'catch',z:'test-tab',scope:['old-json-in'],uncaught:false,wires:[['old-error']]},
        {id:'catch-new',type:'catch',z:'test-tab',scope:[input.id,'controller'],uncaught:false,wires:[['new-error']]},
        ...['state','action','diagnostic','alive','old-error','new-error','debug-mqtt','enable-start','enable-charge'].map(id => ({id,type:'ecoflow-test-capture',z:'test-tab',tag:'capture:'+id,wires:[]}))];
    let subscriptions = 0;
    aedes.on('subscribe', () => subscriptions++);
    await RED.nodes.setFlows(flow);
    await until(() => subscriptions >= 2);
    publisher = mqtt.connect('mqtt://127.0.0.1:' + port, {clientId:'ecoflow-json-publisher',reconnectPeriod:0});
    await new Promise((resolve,reject) => { publisher.once('connect', resolve); publisher.once('error', reject); });
    const publish = (topic,payload) => new Promise((resolve,reject) => publisher.publish(topic,payload,{qos:1,retain:false},e => e ? reject(e) : resolve()));
    const badUtf8 = Buffer.concat([Buffer.from('{"type":"INFO","device":"ecoflow","val":"'), Buffer.from([0xc3,0x28]), Buffer.from('"}')]);
    await publish('test/old-json',badUtf8);
    await until(() => rows('old-error').length === 1);
    assert.match(last('old-error').error.message,/invalid json string/i);
    await publish('ecoflow/respond',badUtf8);
    await until(() => rows('diagnostic').length === 1);
    assert.equal(last('diagnostic').payload.sensor,'mqtt_json');
    assert.match(last('diagnostic').payload.val,/UTF-8 ungueltig/);
    assert.equal(last('state').payload.esp,'unknown');
    assert.equal(rows('alive').length,0); assert.equal(rows('action').length,0);
    const live = {type:'ACT',device:'ecoflow',label:'EcoFlow Grüße',status:'online',version:'1.4.3',val:{ble_connected:true,pd_valid:true,ac_valid:true,pd_age_s:0,ac_age_s:0,soc:0,input_w:0,output_w:0,ac_input_w:0,ac_output_w:0,charge_limit_w:400,original_charge_w:400,pending_charge_w:null,update_active:false}};
    await publish('ecoflow/respond',JSON.stringify(live));
    await until(() => rows('alive').length === 1);
    assert.equal(last('state').payload.esp,'online'); assert(last('state').payload.ready);
    assert.equal(last('state').payload.soc,'0 %'); assert.equal(last('state').payload.acInput,'0 W');
    assert.equal(last('state').payload.label,'EcoFlow Grüße');
    for(const invalid of ['{broken','online','']) await publish('ecoflow/respond',invalid);
    await until(() => rows('diagnostic').filter(x => x.msg.payload.sensor === 'mqtt_json').length === 4);
    assert.equal(rows('alive').length,1); assert.equal(rows('action').length,0);
    assert.equal(rows('new-error').length,0); assert.equal(last('state').payload.esp,'online');
    await publish('ecoflow/respond',JSON.stringify(live));
    await until(() => rows('alive').length === 2);
    assert(last('state').payload.ready);
    const ended = {...live,val:{...live.val,ble_connected:false,user_stopped:true,ble_phase:'',pd_age_s:252,ac_age_s:254}};
    await publish('ecoflow/respond',JSON.stringify(ended));
    await until(() => rows('alive').length === 3);
    await until(() => last('enable-start')?.enabled === true && last('enable-charge')?.enabled === false);
    const beforeDebug = rows('debug-mqtt').length, beforeState = rows('state').length;
    for(let i=0;i<5;i++) RED.nodes.getNode('controller').receive({ecoflowTick:true});
    await until(() => rows('state').length === beforeState+5);
    assert.equal(rows('debug-mqtt').length,beforeDebug,'UI ticks must not flood MQTT debug');
    assert.equal(rows('action').length,0,'Ticks must not send commands');
    RED.nodes.getNode('controller').receive({topic:'ecoflow/ui/command',payload:'START'});
    await until(() => rows('action').length === 1);
    assert.equal(last('action').payload,'START');assert.equal(last('action').retain,false);
    console.log('MQTT-Integration erfolgreich: alter JSON-IN reproduziert Invalid JSON string; Buffer-IN verwirft UTF-8/JSON-Fehler diagnostisch und verarbeitet danach gueltige Daten. Kein Alive aus Fehlerpaketen. START nach manuellem Ende ohne Phasentext freigegeben; Ladebuttons gesperrt; UI-Takt ohne MQTT-Debug und ohne automatische Befehle.');
})().catch(error => { console.error(error); process.exitCode = 1; }).finally(async () => {
    if(publisher) await new Promise(resolve => publisher.end(true, resolve));
    if(started) await RED.stop();
    await new Promise(resolve => aedes.close(resolve));
    await new Promise(resolve => server.close(resolve));
    app.close(); fs.rmSync(temp,{recursive:true,force:true});
});
