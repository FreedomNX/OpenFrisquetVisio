import {readFileSync} from 'node:fs';
import vm from 'node:vm';
import {test} from 'node:test';
import assert from 'node:assert/strict';

const html=readFileSync(new URL('../web/settings.html',import.meta.url),'utf8');
const helper=html.slice(html.indexOf('    function updateWeatherSettings()'),html.indexOf('    const displayFieldIds='));
function fixture(){
  const fields={},requests=[];
  const field=id=>fields[id]??={value:'',checked:false,hidden:false,disabled:false,options:[],
    replaceChildren(){this.options=[];this.value='';},appendChild(o){this.options.push(o);},
    get selectedOptions(){return this.options.filter(o=>o.value===this.value);}};
  const context=vm.createContext({$:s=>field(s.slice(1)),configEdited:false,URLSearchParams,TextEncoder,
    AbortController,setTimeout,clearTimeout,document:{createElement:()=>({})},
    fetch:(url,options)=>new Promise((resolve,reject)=>requests.push({url,options,resolve,reject}))});
  vm.runInContext(helper,context);
  return {context,field,requests};
}

test('Open-Meteo is exclusive to the virtual probe and configuration restores coordinates including zero',()=>{
  const {context:c,field:f}=fixture();
  c.loadWeatherSettings({useOpenMeteo:true,weatherLatitude:'0',weatherLongitude:'-1.25',weatherLocation:'Maison'});
  for(const mode of ['0','1','2','3']){
    f('useSondeMode').value=mode;c.updateWeatherSettings();
    assert.equal(f('weatherSettings').hidden,mode!=='2');
    assert.equal(f('weatherLatitude').disabled,mode!=='2');
    const sent=new URLSearchParams();c.appendWeatherSettings(sent);
    assert.equal(sent.get('useOpenMeteo'),String(mode==='2'));
    if(mode==='2'){assert.equal(sent.get('weatherLatitude'),'0.000000');assert.equal(sent.get('weatherLongitude'),'-1.250000');}
    else assert.equal(sent.has('weatherLocation'),false);
  }
  c.loadWeatherSettings({});assert.equal(f('useOpenMeteo').checked,false);
});
test('empty, non-finite, partial and out-of-range coordinates cannot be saved',()=>{
  const {context:c,field:f}=fixture();f('useSondeMode').value='2';f('useOpenMeteo').checked=true;
  for(const [lat,lon] of [['','2'],['nan','2'],['48','181'],['91','2'],['48abc','2'],['48','Infinity']]){
    f('weatherLatitude').value=lat;f('weatherLongitude').value=lon;
    assert.throws(()=>c.appendWeatherSettings(new URLSearchParams()),/coordonnées valides/);
  }
});
test('address search is explicit, URL encoded, and a result must be selected before coordinates change',async()=>{
  const {context:c,field:f,requests}=fixture();
  f('weatherLocation').value='10 rue & ville';
  const pending=c.searchWeatherAddress();assert.equal(requests.length,1);
  assert.match(requests[0].url,/q=10%20rue%20%26%20ville/);
  assert.equal(requests[0].options.credentials,'omit');
  requests[0].resolve({ok:true,json:async()=>({features:[
    {geometry:{type:'Point',coordinates:[2.3,48.8]},properties:{housenumber:'10',street:'rue',city:'Ville'}},
    {geometry:{type:'Point',coordinates:[-1,0]},properties:{city:'Autre'}},
    {geometry:{type:'Point',coordinates:[400,91]},properties:{}},
  ]})});await pending;
  assert.equal(f('weatherResults').options.length,3); // Placeholder and two valid addresses.
  assert.equal(f('weatherLatitude').value,'');
  f('weatherResults').value='1';c.selectWeatherAddress();
  assert.equal(f('weatherLatitude').value,'0.000000');assert.equal(f('weatherLongitude').value,'-1.000000');
  assert.equal(f('weatherLocation').value,'Autre');
});
test('late search responses are ignored and failures allow manual coordinates',async()=>{
  const {context:c,field:f,requests}=fixture();f('weatherLocation').value='Ville';
  const first=c.searchWeatherAddress();const second=c.searchWeatherAddress();
  assert.equal(requests[0].options.signal.aborted,true);
  requests[1].resolve({ok:true,json:async()=>({features:[]})});await second;
  requests[0].resolve({ok:true,json:async()=>({features:[{geometry:{type:'Point',coordinates:[2,48]}}]})});await first;
  assert.equal(f('weatherResultsField').hidden,true);
  assert.match(f('weatherSearchStatus').textContent,/Aucune adresse/);
  const failure=c.searchWeatherAddress();requests[2].reject(new Error('offline'));await failure;
  assert.match(f('weatherSearchStatus').textContent,/indisponible/);
  assert.equal(f('weatherLatitude').value,'');
});

test('dashboard identifies weather and does not replace stale weather with a cached boiler temperature',()=>{
  const html=readFileSync(new URL('../web/index.html',import.meta.url),'utf8');
  const script=html.match(/<script>([\s\S]*?)<\/script>/)[1];
  const fields=new Map();
  const context=vm.createContext({document:{querySelectorAll:()=>[],querySelector:s=>{
    if(!fields.has(s))fields.set(s,{classList:{remove(){}}});return fields.get(s);
  }}});
  vm.runInContext(script.slice(0,script.indexOf('    async function loadDashboard')),context);
  for(const temperature of [0,-5.5,null]){
    context.render({boiler:{outdoorTemperature:12},outdoorProbe:{enabled:true,openMeteo:true,temperature}});
    assert.equal(fields.get('#outdoorSource').textContent,'Open-Meteo');
    assert.equal(fields.get('#outdoorTemp').textContent,temperature==null?'—':temperature.toFixed(1)+' °C');
  }
  context.render({boiler:{outdoorTemperature:12},outdoorProbe:{enabled:false}});
  assert.equal(fields.get('#outdoorTemp').textContent,'12.0 °C');
});
