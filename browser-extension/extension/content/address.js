'use strict';

// KEEGO : remplissage des champs d'identite et d'adresse.
// Les valeurs viennent d'attributs de l'entree KEEGO nommes "addr.<jeton>" (par exemple "addr.given-name",
// "addr.postal-code"), transmis par le protocole comme champs "KPH: addr.<jeton>".
// Aucun envoi vers un autre serveur : les valeurs sont deja dans la page de l'entree choisie par l'utilisateur.

const KEEGO_ADDR_PREFIX = 'KPH: addr.';

// Jeton autocomplete (WHATWG) -> motifs de secours sur name / id / placeholder / aria-label
const KEEGO_ADDR_PATTERNS = {
    'name': /(^|[^a-z])(full[-_ ]?name|nom[-_ ]?complet)([^a-z]|$)/i,
    'given-name': /(first[-_ ]?name|given[-_ ]?name|prenom|prénom|fname)/i,
    'additional-name': /(middle[-_ ]?name|second[-_ ]?prenom|deuxieme)/i,
    'family-name': /(last[-_ ]?name|family[-_ ]?name|surname|nom[-_ ]?de[-_ ]?famille|lname|^nom$)/i,
    'email': /(e-?mail|courriel|mail)/i,
    'tel': /(phone|mobile|telephone|téléphone|tel$|^tel|portable)/i,
    'organization': /(company|organi[sz]ation|societe|société|entreprise)/i,
    'street-address': /(street[-_ ]?address|^address$|^adresse$|adresse[-_ ]?postale)/i,
    'address-line1': /(address[-_ ]?(line)?[-_ ]?1|adresse[-_ ]?1|street)/i,
    'address-line2': /(address[-_ ]?(line)?[-_ ]?2|adresse[-_ ]?2|apartment|appartement|complement|complément)/i,
    'postal-code': /(zip|postal|post[-_ ]?code|code[-_ ]?postal|cp$)/i,
    'address-level2': /(^city$|town|ville|locality|commune)/i,
    'address-level1': /(^state$|province|region|région|departement|département)/i,
    'country': /(^country$|^pays$)/i,
    'country-name': /(country[-_ ]?name|nom[-_ ]?du[-_ ]?pays)/i,
    'bday': /(birth|naissance|bday|dob)/i
};

const kpxcAddress = {};

// Renvoie { jeton: valeur } a partir des champs de l'entree
kpxcAddress.valuesFrom = function(stringFields) {
    const values = {};
    for (const sf of stringFields || []) {
        for (const [key, val] of Object.entries(sf)) {
            if (key.startsWith(KEEGO_ADDR_PREFIX) && val) {
                values[key.substring(KEEGO_ADDR_PREFIX.length).trim().toLowerCase()] = val;
            }
        }
    }
    return values;
};

// Vrai si la cle est un champ d'adresse KEEGO (a exclure du remplissage par position des champs personnalises)
kpxcAddress.isAddressKey = function(key) {
    return key.startsWith(KEEGO_ADDR_PREFIX);
};

// Jeton autocomplete explicite d'un champ (dernier mot), sinon chaine vide
kpxcAddress.tokenOf = function(field) {
    const ac = (field.getAttribute('autocomplete') || '').toLowerCase().trim().split(/\s+/).pop();
    return ac && ac !== 'on' && ac !== 'off' ? ac : '';
};

// Cherche le jeton d'adresse d'un champ : autocomplete d'abord, puis motifs sur ses attributs
kpxcAddress.classify = function(field, available) {
    const token = kpxcAddress.tokenOf(field);
    if (token && available[token] !== undefined) {
        return token;
    }
    if (token) {
        return ''; // le site declare autre chose : on ne devine pas
    }

    const hint = [ field.getAttribute('name'), field.id, field.getAttribute('placeholder'), field.getAttribute('aria-label') ]
        .filter(Boolean).join(' ');
    if (!hint) {
        return '';
    }
    // Ordre : motifs precis avant motifs larges
    for (const t of Object.keys(KEEGO_ADDR_PATTERNS)) {
        if (available[t] !== undefined && KEEGO_ADDR_PATTERNS[t].test(hint)) {
            return t;
        }
    }
    return '';
};

// Remplit les champs visibles et vides de la page. Renvoie le nombre de champs remplis.
kpxcAddress.fill = async function(stringFields) {
    const values = kpxcAddress.valuesFrom(stringFields);
    if (Object.keys(values).length === 0) {
        return 0;
    }

    // 'name' (nom complet) peut etre reconstitue
    if (values['name'] === undefined && values['given-name'] !== undefined && values['family-name'] !== undefined) {
        values['name'] = `${values['given-name']} ${values['family-name']}`;
    }
    // 'street-address' peut etre reconstitue
    if (values['street-address'] === undefined && values['address-line1'] !== undefined) {
        values['street-address'] = [ values['address-line1'], values['address-line2'] ].filter(Boolean).join(', ');
    }

    let filled = 0;
    const used = new Set();
    const fields = document.querySelectorAll('input, select, textarea');
    for (const field of fields) {
        const type = (field.getAttribute('type') || 'text').toLowerCase();
        if (['password', 'hidden', 'submit', 'button', 'reset', 'checkbox', 'radio', 'file', 'image'].includes(type)) {
            continue;
        }
        if (field.disabled || field.readOnly || !kpxcFields.isVisible(field)) {
            continue; // jamais dans un champ cache (piege a donnees) ni desactive
        }
        if (field.value && !field.matches('select')) {
            continue; // ne pas ecraser une saisie existante
        }

        const token = kpxcAddress.classify(field, values);
        if (!token || used.has(token)) {
            continue;
        }

        await kpxcFill.setValue(field, values[token]);
        used.add(token);
        ++filled;
    }

    return filled;
};
