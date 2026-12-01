import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import assert from 'node:assert/strict';
import vm from 'node:vm';

const page = name => readFileSync(new URL('../web/' + name, import.meta.url), 'utf8');
const script = html => html.match(/<script>([\s\S]*?)<\/script>/)[1];

// Éléments portant un attribut data-*, avec leur texte direct, comme querySelectorAll les rendrait.
function marques(html, attribut) {
  return [...html.matchAll(new RegExp(`<(\\w+)([^>]*\\sdata-${attribut}="([^"]*)"[^>]*)>([^<]*)`, 'g'))]
    .map(([, , attributs, valeur, texte]) => ({
      dataset: { [attribut]: valeur }, hidden: /\shidden(\s|$)/.test(attributs), textContent: texte,
    }));
}

// Texte visible d'une page sur PAC : sans script, style, blocs réservés à la chaudière, ni libellés remplacés.
function texteVisibleSurPac(html) {
  return html.replace(/<(script|style)[^>]*>[\s\S]*?<\/\1>/g, '')
    .replace(/<(section|details|div)[^>]*data-machine="chaudiere"[^>]*>[\s\S]*?<\/\1>/g, '')
    .replace(/(data-pac="[^"]*"[^>]*>)[^<]*/g, '$1')
    .replace(/<[^>]*>/g, ' ');
}

const GAZ = /chaudi[eè]re|gaz|fumées|corps de chauffe|brûleur|puissance/i;

function dashboard() {
  const html = page('index.html');
  const elements = new Map();
  const groupes = { '[data-pac]': marques(html, 'pac'), '[data-machine]': marques(html, 'machine') };
  const context = vm.createContext({
    document: {
      querySelectorAll: selector => groupes[selector] ?? [],
      querySelector(selector) {
        if (!elements.has(selector)) elements.set(selector, { classList: { remove() {} } });
        return elements.get(selector);
      },
    },
  });
  const code = script(html);
  vm.runInContext(code.slice(0, code.indexOf('    async function loadDashboard')), context);
  return { html, render: data => context.render(data), el: selector => elements.get(selector), groupes };
}

const mesures = {
  pacCompresseur: true, pacCirculateur: false, pacEcsEnCours: false, pacModeEcs: 'Eco',
  pacDebitCondenseur: 1180, pacTemperatureTampon: 34.5, pacConsigneTampon: 35.0, pacTemperatureBallonEcs: null,
  pacConsigneDepart: 36.2, pacFrequenceCompresseur: 48, pacCourant: 6, pacChaleurChauffageJour: 12,
  pacChaleurEcsJour: 3, pacElectriciteChauffageJour: 4, pacElectriciteEcsJour: 1,
  pacTemperatureExterieureMoyenne: 6.4, pacDepartMiniZ1: 25, pacDepartMaxiZ1: 45, pacDemandeChauffeZ1: true,
  pacConsigneEauZ1: 34.0, pacValeurAjouteePlusTard: 7,
};
const boiler = { enabled: true, state: 'Chauffage', anomaly: false, hotWaterMode: 'Eco',
  outdoorTemperature: 4.5, hotWaterTemperature: 48.2, pressure: 1.52 };

test('sur PAC, le tableau de bord affiche les valeurs de la pompe à chaleur et le COP du jour', () => {
  const d = dashboard();
  d.render({ heatPump: true, heatPumpValues: mesures, boiler, outdoorProbe: { enabled: false }, zones: [] });
  const texte = selector => d.el(selector).textContent;
  assert.equal(texte('#pacCompresseur'), 'Compresseur en marche');
  assert.equal(d.el('#pacCompresseur').className, 'status ok');
  assert.equal(texte('#pacCirculateur'), 'Circulateur à l’arrêt');
  assert.equal(d.el('#pacCirculateur').className, 'status ');
  assert.equal(texte('#pacEcsEnCours'), 'Pas de production ECS');
  assert.equal(texte('#pacDemandeChauffeZ1'), 'Demande de chauffe Z1');
  assert.equal(texte('#pacOutdoorTemp'), '4.5 °C');
  assert.equal(texte('#pacOutdoorSource'), 'PAC');
  assert.equal(texte('#pacTemperatureExterieureMoyenne'), '6.4 °C');
  assert.equal(texte('#pacTemperatureTampon'), '34.5 °C');
  assert.equal(texte('#pacConsigneTampon'), 'Consigne : 35.0 °C');
  // Sans sonde de ballon dans le bloc PAC, la température ECS de la chaudière (= ballon) prend le relais.
  assert.equal(texte('#pacTemperatureBallonEcs'), '48.2 °C');
  assert.equal(texte('#pacModeEcs'), 'Mode ECS appliqué : Eco');
  assert.equal(texte('#pacConsigneDepart'), '36.2 °C');
  assert.equal(texte('#pacConsigneEauZ1'), '34.0 °C');
  assert.equal(texte('#pacDepartsZ1'), '25 °C / 45 °C');
  assert.equal(texte('#pacPression'), '1.52 bar');
  assert.equal(texte('#pacFrequenceCompresseur'), '48 Hz');
  assert.equal(texte('#pacCourant'), '6 A');
  assert.equal(texte('#pacDebitCondenseur'), '1180 L/h');
  assert.equal(texte('#pacChaleurJour'), '12 kWh / 3 kWh');
  assert.equal(texte('#pacElectriciteJour'), '4 kWh / 1 kWh');
  assert.equal(texte('#pacCopJour'), '3.0');
  assert.equal(texte('#pacCopNote'), 'Chaleur ÷ électricité : 15 ÷ 5 kWh');
  assert.equal(texte('#boilerState'), 'Chauffage');
  // Les tuiles gaz ne sont jamais remplies sur PAC.
  for (const id of ['#heatingBodyTemp', '#flueTemp', '#heatingPower', '#hotWaterPower', '#gasConsumption',
    '#gasPeriod', '#monthlyConsumptionRows', '#previousYearConsumptionRows']) {
    assert.equal(d.el(id)?.textContent, undefined, id);
  }
});

test('sur PAC, le COP attend de l’électricité comptée et les valeurs absentes restent inconnues', () => {
  const d = dashboard();
  d.render({ heatPump: true, heatPumpValues: { ...mesures, pacElectriciteChauffageJour: 0, pacElectriciteEcsJour: 0 },
    boiler, outdoorProbe: { enabled: true, temperature: 3.1 } });
  assert.equal(d.el('#pacCopJour').textContent, '—');
  assert.equal(d.el('#pacCopNote').textContent, 'Aucune électricité comptée aujourd’hui');
  assert.equal(d.el('#pacOutdoorTemp').textContent, '3.1 °C');
  assert.equal(d.el('#pacOutdoorSource').textContent, 'Sonde extérieure');
  d.render({ heatPump: true, boiler: {} });
  for (const id of ['#pacTemperatureTampon', '#pacChaleurJour', '#pacElectriciteJour', '#pacCopJour', '#pacDepartsZ1',
    '#pacFrequenceCompresseur', '#pacTemperatureBallonEcs']) {
    assert.equal(d.el(id).textContent, '—', id);
  }
  assert.equal(d.el('#pacCopNote').textContent, 'Chaleur ÷ électricité');
  assert.equal(d.el('#pacCompresseur').textContent, 'Compresseur · en attente');
  assert.equal(d.el('#pacModeEcs').textContent, 'Mode ECS appliqué : —');
});

test('les libellés et blocs suivent la machine, et la chaudière retrouve sa page d’origine', () => {
  const d = dashboard();
  const origine = d.groupes['[data-pac]'].map(element => element.textContent);
  assert.deepEqual(origine, ['Températures, modes et état de la chaudière sont actualisés automatiquement.',
    '🔥', 'État de la chaudière', 'Mémoire chaudière']);
  const visibles = () => d.groupes['[data-machine]'].filter(element => !element.hidden).map(element => element.dataset.machine);
  assert.deepEqual(visibles(), ['chaudiere', 'chaudiere', 'chaudiere']);
  d.render({ heatPump: true, heatPumpValues: mesures, boiler });
  assert.deepEqual(d.groupes['[data-pac]'].map(element => element.textContent),
    ['Températures, modes et état de la pompe à chaleur sont actualisés automatiquement.', '🌀', 'État de la PAC', 'Mémoire PAC']);
  assert.deepEqual(visibles(), ['pac', 'pac', 'pac']);
  d.render({ heatPump: false, boiler: { ...boiler, heatingBodyTemperature: 55.1, flueTemperature: 61.0 } });
  assert.deepEqual(d.groupes['[data-pac]'].map(element => element.textContent), origine);
  assert.deepEqual(visibles(), ['chaudiere', 'chaudiere', 'chaudiere']);
  assert.equal(d.el('#heatingBodyTemp').textContent, '55.1 °C');
  assert.equal(d.el('#flueTemp').textContent, '61.0 °C');
  assert.equal(d.el('#outdoorSource').textContent, 'Chaudière');
  // Une réponse sans heatPump (firmware antérieur) reste une chaudière.
  d.render({ boiler });
  assert.deepEqual(visibles(), ['chaudiere', 'chaudiere', 'chaudiere']);
});

test('sur PAC, aucune page visible ne parle de chaudière ni de gaz', () => {
  const index = page('index.html');
  // Tout ce qui est gaz est réservé à la chaudière : tuiles, consommations quotidienne et mensuelle.
  const tuilesChaudiere = index.match(/<section class="metrics" data-machine="chaudiere">[\s\S]*?<\/section>/)[0];
  for (const id of ['heatingBodyTemp', 'flueTemp', 'heatingPower', 'hotWaterPower', 'gasConsumption']) {
    assert.match(tuilesChaudiere, new RegExp(`id="${id}"`), id);
  }
  assert.match(index, /<details class="panel consumption" id="dailyConsumption" data-machine="chaudiere">/);
  assert.match(index, /<details class="panel consumption" data-machine="chaudiere">\s*<summary>📊 Consommation mensuelle/);
  const code = script(index);
  assert.doesNotMatch(code.slice(code.indexOf('function renderHeatPump'), code.indexOf('    function render(data)')), GAZ);
  for (const name of ['index.html', 'settings.html', 'memory.html', 'programming.html', 'logs.html', 'radio-logs.html']) {
    assert.doesNotMatch(texteVisibleSurPac(page(name)), GAZ, name);
  }
});

test('les réglages et la mémoire passent leurs libellés en PAC selon l’API', async () => {
  const settings = page('settings.html');
  const libelles = marques(settings, 'pac');
  const champs = {};
  const champ = id => champs[id] ??= { value: '', checked: false, disabled: false, style: {}, hidden: true, type: 'text' };
  const reglages = vm.createContext({
    document: { querySelector: selector => champ(selector.slice(1)), querySelectorAll: s => s === '[data-pac]' ? libelles : [] },
    fetch: async () => ({ ok: true, json: async () => ({ heatPump: true }) }),
  });
  const code = script(settings);
  vm.runInContext(code.slice(0, code.indexOf('    async function action(')), reglages);
  await reglages.loadConfig();
  assert.deepEqual(libelles.map(element => element.textContent), ['🌀 PAC', 'Configuration PAC',
    'Donne accès aux trames radio et à la mémoire de la PAC après enregistrement.', 'Mémoire PAC']);
  reglages.fetch = async () => ({ ok: true, json: async () => ({ heatPump: false }) });
  await reglages.loadConfig();
  assert.deepEqual(libelles.map(element => element.textContent), ['🔥 Chaudière', 'Configuration chaudière',
    'Donne accès aux trames radio et à la mémoire chaudière après enregistrement.', 'Mémoire chaudière']);

  const memory = page('memory.html');
  const titres = marques(memory, 'pac');
  const requetes = [];
  let reponse;
  const memoire = vm.createContext({
    document: {
      querySelector: () => ({ addEventListener() {}, value: '' }),
      querySelectorAll: s => s === '[data-pac]' ? titres : [],
    },
    fetch: url => { requetes.push(url); return new Promise(resolve => { reponse = resolve; }); },
  });
  vm.runInContext(script(memory), memoire);
  assert.deepEqual(requetes, ['/api/status']);
  reponse({ json: async () => ({ heatPump: true }) });
  await new Promise(resolve => setImmediate(resolve));
  assert.deepEqual(titres.map(element => element.textContent), ['OpenFrisquetVisio – Mémoire PAC',
    'OpenFrisquetVisio – Mémoire PAC', 'Utilise l\'association Connect pour interroger la mémoire de la PAC.']);
});
