'use strict';
// Test sans dependance : node tests/keego-address.test.js
const fs = require('fs');
const vm = require('vm');
const assert = require('assert');
const path = require('path');

const filled = {};
function field(attrs, extra = {}) {
    return {
        attrs, value: extra.value || '', disabled: !!extra.disabled, readOnly: !!extra.readOnly, visible: extra.visible !== false,
        id: attrs.id || '', matches: s => s === 'select' && !!extra.select,
        getAttribute(n) { return this.attrs[n] ?? null; }
    };
}
let page = [];
const ctx = {
    document: { querySelectorAll: () => page },
    kpxcFields: { isVisible: f => f.visible },
    kpxcFill: { setValue: async (f, v) => { filled[f.attrs.name || f.id] = v; f.value = v; } },
    console
};
vm.createContext(ctx);
const src = fs.readFileSync(path.join(__dirname, '..', 'extension', 'content', 'address.js'), 'utf8')
    + '\nthis.kpxcAddress = kpxcAddress;';
vm.runInContext(src, ctx);
const A = ctx.kpxcAddress;

const sf = [
    { 'KPH: addr.given-name': 'Alice' }, { 'KPH: addr.family-name': 'Martin' },
    { 'KPH: addr.street-address': '12 rue des Lilas' }, { 'KPH: addr.postal-code': '75001' },
    { 'KPH: addr.address-level2': 'Paris' }, { 'KPH: addr.email': 'a@example.test' },
    { 'KPH: {TOTP}': '123456' }, { 'KPH: Autre': 'x' }
];

(async () => {
    // 1. valeurs extraites, TOTP et autres champs ignores
    const v = A.valuesFrom(sf);
    assert.deepStrictEqual(Object.keys(v).sort(), ['address-level2', 'email', 'family-name', 'given-name', 'postal-code', 'street-address']);
    assert.ok(A.isAddressKey('KPH: addr.x') && !A.isAddressKey('KPH: {TOTP}'));

    // 2. autocomplete explicite, motifs de secours, champs a ignorer
    page = [
        field({ name: 'f1', autocomplete: 'given-name' }),
        field({ name: 'prenom_x', autocomplete: '' }),                       // motif : prenom -> given-name (deja pris) -> ignore
        field({ name: 'lastname' }),                                         // motif -> family-name
        field({ name: 'cp', placeholder: 'Code postal' }),                   // motif -> postal-code
        field({ name: 'ville' }),                                            // motif -> address-level2
        field({ name: 'mail', autocomplete: 'shipping email' }),             // dernier mot du jeton
        field({ name: 'adresse' }),                                          // motif -> street-address
        field({ name: 'cache', autocomplete: 'family-name' }, { visible: false }), // invisible : jamais
        field({ name: 'deja', autocomplete: 'postal-code' }, { value: 'saisi' }),  // deja rempli : intact
        field({ name: 'pwd', type: 'password', autocomplete: 'given-name' }), // sera traite par type ci-dessous
        field({ name: 'autre', autocomplete: 'cc-number' }),                 // jeton etranger : pas de devinette
        field({ name: 'ro', autocomplete: 'country' }, { readOnly: true }),
    ];
    page[9].attrs.type = 'password';
    const n = await A.fill(sf);
    assert.strictEqual(filled['f1'], 'Alice');
    assert.strictEqual(filled['prenom_x'], undefined, 'pas de doublon pour un meme jeton');
    assert.strictEqual(filled['lastname'], 'Martin');
    assert.strictEqual(filled['cp'], '75001');
    assert.strictEqual(filled['ville'], 'Paris');
    assert.strictEqual(filled['mail'], 'a@example.test');
    assert.strictEqual(filled['adresse'], '12 rue des Lilas');
    assert.strictEqual(filled['cache'], undefined, 'champ cache jamais rempli');
    assert.strictEqual(filled['deja'], undefined, 'valeur existante conservee');
    assert.strictEqual(filled['pwd'], undefined, 'jamais dans un mot de passe');
    assert.strictEqual(filled['autre'], undefined);
    assert.strictEqual(filled['ro'], undefined);
    assert.strictEqual(n, 6);

    // 3. rien a remplir sans champs d'adresse
    assert.strictEqual(await A.fill([{ 'KPH: {TOTP}': '1' }]), 0);

    // 4. nom complet reconstitue
    for (const k in filled) delete filled[k];
    page = [ field({ name: 'fullname', autocomplete: 'name' }) ];
    await A.fill(sf);
    assert.strictEqual(filled['fullname'], 'Alice Martin');
    console.log('address.js : tous les tests passent');
})().catch(e => { console.error('ECHEC', e.message); process.exit(1); });
