import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import assert from 'node:assert/strict';
import vm from 'node:vm';

const page = name => readFileSync(new URL('../web/' + name, import.meta.url), 'utf8');
const script = html => html.match(/<script>([\s\S]*?)<\/script>/)[1];

// Éléments portant un attribut data-*, avec leur texte direct, comme querySelectorAll les rendrait.
function marques(html, attribut, noeuds = new Map()) {
  return [...html.matchAll(new RegExp(`<(\\w+)([^>]*\\sdata-${attribut}="([^"]*)"[^>]*)>([^<]*)`, 'g'))]
    .map(match => {
      const [, , attributs, valeur, texte] = match;
      if (!noeuds.has(match.index)) {
        noeuds.set(match.index, { dataset: {}, hidden: /\shidden(\s|$)/.test(attributs), textContent: texte });
      }
      const element = noeuds.get(match.index);
      element.dataset[attribut] = valeur;
      return element;
    });
}

// Texte visible d'une page sur PAC : sans script, style, blocs réservés à la chaudière, ni libellés remplacés.
function texteVisibleSurPac(html) {
  return html.replace(/<(script|style)[^>]*>[\s\S]*?<\/\1>/g, '')
    .replace(/<(section|details|div)[^>]*data-machine="chaudiere"[^>]*>[\s\S]*?<\/\1>/g, '')
    .replace(/(data-pac="[^"]*"[^>]*>)[^<]*/g, '$1')
    .replace(/<[^>]*>/g, ' ');
}

// « Puissance thermique » est une valeur de la PAC ; les puissances instantanées gaz restent interdites.
const GAZ = /chaudi[eè]re|gaz|fumées|corps de chauffe|brûleur|puissance (instantanée|chauffage|ecs)/i;

function dashboard() {
  const html = page('index.html');
  const elements = new Map();
  const noeuds = new Map();
  const groupes = Object.fromEntries(['pac', 'machine', 'pac-extended'].map(attribut =>
    [`[data-${attribut}]`, marques(html, attribut, noeuds)]));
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
  pacDebitCondenseur: 1180, pacTemperatureTampon: 34.5, pacConsigneTampon: 35.0,
  pacConsigneDepart: 36.2, pacFrequenceCompresseur: 48, pacCourant: 6, pacChaleurChauffageJour: 12,
  pacChaleurEcsJour: 3, pacElectriciteChauffageJour: 4, pacElectriciteEcsJour: 1,
  pacTemperatureExterieureMoyenne: 6.4, pacDepartMiniZ1: 25, pacDepartMaxiZ1: 45, pacDemandeChauffeZ1: true,
  pacTemperatureRetour: 30.9, pacPuissanceThermique: 3967,
  pacValeurAjouteePlusTard: 7,
};
const boiler = { enabled: true, state: 'Chauffage', anomaly: false, hotWaterMode: 'Eco',
  outdoorTemperature: 4.5, hotWaterTemperature: 48.2, pressure: 1.52 };
const zone = (id, depart, consigne) => ({ id, enabled: true, source: 'Connect', mode: 'Confort', boost: false,
  ambientTemperature: 19.5, setpointTemperature: 20.0, flowTemperature: depart, flowSetpointTemperature: consigne });
// Cartes de zone rendues, dans l'ordre.
const cartes = d => d.el('#zones').innerHTML.split('<article class="zone">').slice(1);
// Valeur affichée sous un libellé d'une carte de zone, ou undefined si le libellé est absent.
const valeurZone = (carte, libelle) => carte.match(new RegExp(`<span>${libelle}</span><strong>([^<]*)</strong>`))?.[1];

test('sur PAC, le tableau de bord affiche les valeurs de la pompe à chaleur et la puissance thermique', () => {
  const d = dashboard();
  d.render({ heatPump: true, heatPumpValues: mesures, boiler, outdoorProbe: { enabled: false },
    zones: [zone(1, 31.0, 32.0)] });
  const texte = selector => d.el(selector).textContent;
  assert.equal(texte('#pacCompresseur'), 'Compresseur en marche');
  assert.equal(d.el('#pacCompresseur').className, 'status ok');
  assert.equal(texte('#pacCirculateur'), 'Circulateur à l’arrêt');
  assert.equal(d.el('#pacCirculateur').className, 'status ');
  assert.equal(texte('#pacEcsEnCours'), 'Pas de production ECS');
  assert.equal(texte('#pacOutdoorTemp'), '4.5 °C');
  assert.equal(texte('#pacOutdoorSource'), 'PAC');
  assert.equal(texte('#pacTemperatureExterieureMoyenne'), '6.4 °C');
  // Le tampon et sa consigne sont communs à la PAC, distincts du départ de la zone 1.
  assert.equal(texte('#pacTemperatureTampon'), '34.5 °C');
  assert.equal(texte('#pacConsigneTampon'), 'Consigne : 35.0 °C');
  // Sur PAC, la température ECS commune est celle du ballon.
  assert.equal(texte('#pacTemperatureBallonEcs'), '48.2 °C');
  assert.equal(texte('#pacModeEcs'), 'Mode ECS appliqué : Eco');
  assert.equal(texte('#pacConsigneDepart'), '36.2 °C');
  // Ce qui est propre à la zone 1 est dans sa carte, plus dans la section commune.
  for (const id of ['#pacConsigneEauZ1', '#pacDepartsZ1', '#pacDemandeChauffeZ1']) assert.equal(d.el(id), undefined, id);
  const [z1] = cartes(d);
  assert.equal(valeurZone(z1, 'Départ'), '31.0 °C');
  assert.equal(valeurZone(z1, 'Consigne départ'), '32.0 °C');
  assert.equal(valeurZone(z1, 'Demande de chauffe'), 'Oui');
  assert.equal(valeurZone(z1, 'Départ mini / maxi'), '25 °C / 45 °C');
  // Pression d'eau du bloc Information, comme sur chaudière.
  assert.equal(texte('#pacPression'), '1.52 bar');
  assert.equal(texte('#pacFrequenceCompresseur'), '48 Hz');
  assert.equal(texte('#pacCourant'), '6 A');
  assert.equal(texte('#pacDebitCondenseur'), '1180 L/h');
  assert.equal(texte('#pacChaleurJour'), '12 kWh / 3 kWh');
  assert.equal(texte('#pacElectriciteJour'), '4 kWh / 1 kWh');
  assert.equal(texte('#pacPuissanceThermique'), '3967 W');
  assert.equal(texte('#pacTemperatureRetour'), 'Retour PAC : 30.9 °C');
  // Pas de COP calculé depuis les compteurs de la PAC (électricité sous-estimée).
  assert.equal(d.el('#pacCopJour'), undefined);
  assert.equal(texte('#boilerState'), 'Chauffage');
  // Les tuiles gaz ne sont jamais remplies sur PAC.
  for (const id of ['#heatingBodyTemp', '#flueTemp', '#heatingPower', '#hotWaterPower', '#gasConsumption',
    '#gasPeriod', '#monthlyConsumptionRows', '#previousYearConsumptionRows']) {
    assert.equal(d.el(id)?.textContent, undefined, id);
  }
});

test('sur PAC 30.xx, les sections étendues disparaissent et les mesures de zone restent visibles', () => {
  const d = dashboard();
  const etendus = d.groupes['[data-pac-extended]'];
  assert.equal(etendus.length, 6);
  d.render({ heatPump: true, heatPumpExtendedMetrics: false,
    heatPumpValues: { pacTemperatureTampon: 24.3, pacDemandeChauffeZ1: true }, boiler,
    zones: [zone(1, 31.0, 32.0)] });
  assert.ok(etendus.every(element => element.hidden));
  assert.equal(d.groupes['[data-machine]'].filter(element => !element.hidden).length, 1);
  assert.equal(d.el('#pacTemperatureTampon').textContent, '24.3 °C');
  assert.equal(d.el('#pacTemperatureBallonEcs').textContent, '48.2 °C');
  assert.equal(d.el('#pacOutdoorTemp').textContent, '4.5 °C');
  assert.equal(d.el('#pacPression').textContent, '1.52 bar');
  const [z1] = cartes(d);
  assert.equal(valeurZone(z1, 'Départ'), '31.0 °C');
  assert.equal(valeurZone(z1, 'Consigne départ'), '32.0 °C');
  assert.equal(valeurZone(z1, 'Demande de chauffe'), 'Oui');
  assert.equal(valeurZone(z1, 'Départ mini / maxi'), undefined);
  d.render({ heatPump: true, heatPumpExtendedMetrics: true, heatPumpValues: mesures, boiler });
  assert.ok(etendus.every(element => !element.hidden));
});

test('sur PAC, les valeurs absentes restent inconnues', () => {
  const d = dashboard();
  d.render({ heatPump: true, heatPumpValues: { ...mesures, pacElectriciteChauffageJour: 0, pacElectriciteEcsJour: 0 },
    boiler, outdoorProbe: { enabled: true, temperature: 3.1 } });
  assert.equal(d.el('#pacElectriciteJour').textContent, '0 kWh / 0 kWh');
  assert.equal(d.el('#pacOutdoorTemp').textContent, '3.1 °C');
  assert.equal(d.el('#pacOutdoorSource').textContent, 'Sonde extérieure');
  d.render({ heatPump: true, boiler: {} });
  for (const id of ['#pacTemperatureTampon', '#pacChaleurJour', '#pacElectriciteJour', '#pacPuissanceThermique',
    '#pacFrequenceCompresseur', '#pacTemperatureBallonEcs']) {
    assert.equal(d.el(id).textContent, '—', id);
  }
  assert.equal(d.el('#pacTemperatureRetour').textContent, 'Retour PAC : —');
  assert.equal(d.el('#pacCompresseur').textContent, 'Compresseur · en attente');
  assert.equal(d.el('#pacModeEcs').textContent, 'Mode ECS appliqué : —');
  assert.equal(d.el('#pacConsigneTampon').textContent, 'Consigne : —');
});

test('sur PAC, chaque zone activée garde son départ ; la zone 1 reçoit en plus ce que la PAC fournit', () => {
  for (const nombre of [1, 2, 3]) {
    const d = dashboard();
    const zones = [zone(1, 31.0, 32.0), zone(2, 27.5, 28.0), zone(3, 24.0, 25.5)]
      .map(z => ({ ...z, enabled: z.id <= nombre }));
    d.render({ heatPump: true, heatPumpValues: mesures, boiler, zones });
    const rendues = cartes(d);
    assert.equal(rendues.length, nombre);
    rendues.forEach((carte, i) => {
      assert.match(carte, new RegExp(`<h3>Zone ${i + 1}</h3>`));
      assert.equal(valeurZone(carte, 'Départ'), zones[i].flowTemperature.toFixed(1) + ' °C');
      assert.equal(valeurZone(carte, 'Consigne départ'), zones[i].flowSetpointTemperature.toFixed(1) + ' °C');
      // Pas de mémoire connue pour les zones 2 et 3 : rien d'inventé.
      assert.equal(valeurZone(carte, 'Demande de chauffe'), i ? undefined : 'Oui', `zone ${i + 1}`);
      assert.equal(valeurZone(carte, 'Départ mini / maxi'), i ? undefined : '25 °C / 45 °C', `zone ${i + 1}`);
    });
    // Le tampon reste celui de la PAC quel que soit le nombre de zones.
    assert.equal(d.el('#pacTemperatureTampon').textContent, '34.5 °C');
  }
  // Zone 1 désactivée : les valeurs de la PAC pour la zone 1 ne vont pas sur une autre carte.
  const d = dashboard();
  d.render({ heatPump: true, heatPumpValues: { ...mesures, pacDemandeChauffeZ1: false }, boiler,
    zones: [{ ...zone(1, 31.0, 32.0), enabled: false }, zone(2, 27.5, 28.0)] });
  const [z2] = cartes(d);
  assert.equal(cartes(d).length, 1);
  assert.equal(valeurZone(z2, 'Demande de chauffe'), undefined);
  // Pas de demande de chauffe sur la zone 1 : « Non ».
  d.render({ heatPump: true, heatPumpValues: { ...mesures, pacDemandeChauffeZ1: false }, boiler, zones: [zone(1, 31.0, 32.0)] });
  assert.equal(valeurZone(cartes(d)[0], 'Demande de chauffe'), 'Non');
});

test('sur PAC, des valeurs absentes ou nulles n’affichent ni undefined ni NaN', () => {
  const d = dashboard();
  const vides = [
    { heatPump: true, boiler: {}, zones: [{ id: 1, enabled: true }, { id: 2, enabled: true }, { id: 3, enabled: true }] },
    { heatPump: true, heatPumpValues: {}, boiler: {}, zones: [] },
    { heatPump: true },
    { heatPump: true, heatPumpValues: Object.fromEntries(Object.keys(mesures).map(cle => [cle, null])),
      boiler: Object.fromEntries(Object.keys(boiler).map(cle => [cle, null])),
      zones: [1, 2, 3].map(id => ({ ...Object.fromEntries(Object.keys(zone(id)).map(cle => [cle, null])), id, enabled: true })) },
    { heatPump: true, heatPumpValues: { pacDepartMiniZ1: 20 }, boiler, zones: [zone(1, null, null)] },
  ];
  for (const donnees of vides) {
    d.render(donnees);
    const textes = [...['#zones', '#pacTemperatureTampon', '#pacConsigneTampon',
      '#pacConsigneDepart', '#pacTemperatureBallonEcs', '#pacModeEcs', '#pacPuissanceThermique', '#pacTemperatureRetour']
      .map(id => d.el(id).innerHTML ?? d.el(id).textContent)];
    for (const texte of textes) assert.doesNotMatch(texte, /undefined|NaN|null/, JSON.stringify(donnees));
  }
  // Une seule borne connue : l'autre reste inconnue.
  assert.equal(valeurZone(cartes(d)[0], 'Départ mini / maxi'), '20 °C / —');
  assert.equal(valeurZone(cartes(d)[0], 'Départ'), '—');
});

test('la section commune de la PAC ne parle d’aucune zone, et la chaudière garde ses cartes de zone', () => {
  const d = dashboard();
  // Du haut de page jusqu'aux cartes de zone : état, températures, fonctionnement et énergies.
  const haut = d.html.slice(d.html.indexOf('<section class="hero">'), d.html.indexOf('<h2>🛋️ Zones de chauffage'));
  assert.match(haut, /id="pacTemperatureTampon"/);
  assert.doesNotMatch(haut.replace(/<[^>]*>/g, ' '), /\bZ[123]\b|zone/i);
  const code = script(d.html);
  assert.doesNotMatch(code.slice(code.indexOf('function renderHeatPump'), code.indexOf('    function render(data)')), /Z1|zone/i);
  // Chaudière : les cartes de zone sont celles d'origine, sans valeur de PAC même si le champ traîne.
  d.render({ heatPump: false, heatPumpValues: mesures, boiler, zones: [zone(1, 55.0, 60.0), zone(2, 45.0, 50.0)] });
  const rendues = cartes(d);
  assert.equal(rendues.length, 2);
  for (const carte of rendues) {
    assert.deepEqual([...carte.matchAll(/<span>([^<]*)<\/span><strong>/g)].map(([, libelle]) => libelle),
      ['Ambiance', 'Consigne', 'Départ', 'Consigne départ']);
  }
  assert.equal(valeurZone(rendues[0], 'Départ'), '55.0 °C');
  assert.equal(valeurZone(rendues[1], 'Consigne départ'), '50.0 °C');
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
    fetch: async () => ({ ok: true, json: async () => ({ heatPump: true, pacPollInterval: 240 }) }),
  });
  const code = script(settings);
  vm.runInContext(code.slice(0, code.indexOf('    async function action(')), reglages);
  await reglages.loadConfig();
  assert.deepEqual(libelles.map(element => element.textContent), ['🌀 PAC', 'Configuration PAC',
    'Donne accès aux trames radio et à la mémoire de la PAC après enregistrement.', 'Mémoire PAC']);
  // L'intervalle de lecture de la PAC n'est affiché, et envoyé, que sur PAC.
  assert.equal(champ('pacPollField').hidden, false);
  assert.equal(champ('pacPollInterval').disabled, false);
  assert.equal(champ('pacPollInterval').value, 240);
  reglages.fetch = async () => ({ ok: true, json: async () => ({ heatPump: false, pacPollInterval: 150 }) });
  await reglages.loadConfig();
  assert.deepEqual(libelles.map(element => element.textContent), ['🔥 Chaudière', 'Configuration chaudière',
    'Donne accès aux trames radio et à la mémoire chaudière après enregistrement.', 'Mémoire chaudière']);
  assert.equal(champ('pacPollField').hidden, true);
  assert.equal(champ('pacPollInterval').disabled, true);
  assert.match(settings, /<input id="pacPollInterval" type="number" min="60" max="600" value="150" disabled>/);
  assert.match(settings, /La PAC ne met à jour ses mesures qu’environ toutes les 5 minutes ; en Connect passif, c’est la box qui interroge la PAC\./);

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
