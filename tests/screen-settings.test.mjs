import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import assert from 'node:assert/strict';
import vm from 'node:vm';

const html = readFileSync(new URL('../web/settings.html', import.meta.url), 'utf8');
const start = html.indexOf('    const displayFieldIds=');
const end = html.indexOf('    async function loadConfig()', start);
// Juste assez de DOM pour la liste des pages : éléments, enfants ordonnés, voisins, insertion.
class Element {
  constructor(tag) { this.tag = tag; this.children = []; this.dataset = {}; this.parent = null; this.attributes = {}; }
  setAttribute(name, value) { this.attributes[name] = value; }
  appendChild(child) { child.parent?.remove(child); child.parent = this; this.children.push(child); return child; }
  append(...children) { children.forEach(child => this.appendChild(child)); }
  remove(child) { this.children.splice(this.children.indexOf(child), 1); child.parent = null; }
  replaceChildren() { [...this.children].forEach(child => this.remove(child)); }
  insertBefore(child, reference) { child.parent?.remove(child); child.parent = this; this.children.splice(this.children.indexOf(reference), 0, child); }
  get previousElementSibling() { const i = this.parent.children.indexOf(this); return i > 0 ? this.parent.children[i - 1] : null; }
  get nextElementSibling() { const i = this.parent.children.indexOf(this); return this.parent.children[i + 1] ?? null; }
  querySelector(tag) { return this.children.find(child => child.tag === tag) ?? null; }
}
function fixture() {
  const fields = {displaySettings: {hidden: true}, displayPagesList: new Element('ol')};
  for (const id of ['displayEnabled', 'displayBrightness', 'displayTimeout', 'displayFlip', 'displayAutoCycle', 'displayCycle']) {
    fields[id] = {disabled: true, type: ['displayBrightness', 'displayTimeout', 'displayCycle'].includes(id) ? 'number' : 'checkbox'};
  }
  const context = vm.createContext({$: selector => fields[selector.slice(1)], document: {createElement: tag => new Element(tag)}});
  vm.runInContext(html.slice(start, end), context);
  return {fields, context};
}
test('screen settings are hidden and never submitted for other boards or older firmware', () => {
  for (const data of [{}, {displaySupported: false}]) {
    const {fields, context} = fixture();
    context.loadDisplaySettings(data);
    assert.equal(fields.displaySettings.hidden, true);
    const sent = new URLSearchParams();
    context.appendDisplaySettings(sent);
    assert.equal(sent.toString(), '');
  }
});
test('Heltec V3 screen settings retain false and zero and are submitted on save', () => {
  const {fields, context} = fixture();
  context.loadDisplaySettings({displaySupported: true, displayEnabled: false, displayBrightness: 96,
    displayTimeout: 0, displayFlip: true, displayAutoCycle: false});
  assert.equal(fields.displaySettings.hidden, false);
  const sent = new URLSearchParams();
  context.appendDisplaySettings(sent);
  assert.equal(sent.get('displayEnabled'), 'false');
  assert.equal(sent.get('displayTimeout'), '0');
  assert.equal(sent.get('displayFlip'), 'true');
  assert.equal(sent.get('displayBrightness'), '96');
  assert.match(html, /loadDisplaySettings\(data\);/);
  assert.match(html, /appendDisplaySettings\(data\);/);
});

test('screen pages are listed checked first in saved order, reordered and saved with hidden pages kept', () => {
  const {fields, context} = fixture();
  const items = [{id: 'accueil', nom: 'Accueil'}, {id: 'zone1', nom: 'Zone 1'}, {id: 'reseau', nom: 'Réseau'},
    {id: 'ecs', nom: 'Eau chaude'}];
  context.loadDisplaySettings({displaySupported: true, displayCycle: 5, displayItems: items,
    displayPages: 'ecs,accueil,ancienne'});
  const list = fields.displayPagesList;
  assert.deepEqual(list.children.map(li => li.dataset.id), ['ecs', 'accueil', 'zone1', 'reseau']);
  assert.deepEqual(list.children.map(li => li.querySelector('input').checked), [true, true, false, false]);
  const reseau = list.children[3];
  reseau.querySelector('input').checked = true;
  reseau.children.find(child => child.textContent === '▲').onclick();       // Réseau au-dessus de Zone 1
  list.children[0].children.find(child => child.textContent === '▼').onclick();  // eau chaude après l'accueil
  const sent = new URLSearchParams();
  context.appendDisplaySettings(sent);
  assert.equal(sent.get('displayPages'), 'accueil,ecs,reseau,ancienne');
  assert.equal(sent.get('displayCycle'), '5');
});
test('older firmware without a page list sends no page list', () => {
  const {context} = fixture();
  context.loadDisplaySettings({displaySupported: true, displayEnabled: true});
  const sent = new URLSearchParams();
  context.appendDisplaySettings(sent);
  assert.equal(sent.get('displayPages'), null);
});

test('screen preview decodes the SSD1306 page-major image', () => {
  const {context} = fixture();
  const data = new Uint8ClampedArray(128 * 64 * 4);
  let put = null;
  const canvas = {getContext: () => ({createImageData: () => ({data}), putImageData: image => { put = image; }})};
  const bytes = new Array(1024).fill('00');
  bytes[0] = '01';          // colonne 0, bande 0, bit 0 : pixel (0, 0)
  bytes[128 + 5] = '80';    // colonne 5, bande 1, bit 7 : pixel (5, 15)
  context.drawScreenImage(canvas, bytes.join(''));
  const lit = [];
  for (let p = 0; p < 128 * 64; p++) if (put.data[p * 4 + 1]) lit.push([p % 128, Math.floor(p / 128)]);
  assert.deepEqual(lit, [[0, 0], [5, 15]]);
});
