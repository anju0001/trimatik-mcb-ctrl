// Web-UI der X4-Board-Firmware. Liest /status.json, /lernen, /verlauf, /meldungen, /codierung, /log; schaltet über /set.
'use strict';
const $ = id => document.getElementById(id);
function h(tag, attr, ...kids) {   // Element bauen; Texte nie als HTML
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(attr || {})) {
    if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
    else if (k === 'style') e.style.cssText = v;
    else if (v === true) e.setAttribute(k, '');
    else if (v !== false && v != null) e.setAttribute(k, v);
  }
  e.append(...kids.flat().filter(x => x != null));
  return e;
}
const TAGE = ['Mo', 'Di', 'Mi', 'Do', 'Fr', 'Sa', 'So'];
const KANAELE = [['Heizkreis', 0x11], ['Mischerkreis', 0x22], ['Warmwasser', 0x44], ['Zirkulation', 0x88]];
const NEIGUNG = ['0,2', '0,4', '0,6', '0,7', '0,8', '0,9', '1,0', '1,1', '1,2', '1,4', '1,6', '1,8', '2,0', '2,2', '2,4', '2,6'];
const PROGRAMM = ['Dauernd Abschalt', 'Normal/Abschalt', 'Normal/Absenk', 'Dauernd Normal', 'Dauernd Absenk', 'Nur Warmwasser'];
const SCHALTER = ['Raumtemperatur normal', 'Raumtemperatur reduziert', 'Warmwasser', 'Programmwahl', 'Neigung', 'Niveau'];
const kelvin = v => v === 0 ? 'Normal (0 K)' : (v > 0 ? '+' : '−') + Math.abs(v) + ' K';

let st = null, lern = null, cod = null, kanalNr = 0, bereich = '24h', verlauf = null, tabelle = false, seite = '';
const hex = s => parseInt(s, 16);
const cpu = a => st && st.cpu[a] !== undefined ? hex(st.cpu[a]) : null;
const mischer = () => cpu('32') !== null && cpu('32') !== 0xFF;
const diagnose = () => st.cpu_sieht.s[3] >= 6;   // S4-Diagnose: 1F 3n sind dann Sollwerte, 1F 25 kein Relaisstatus
const busStill = () => st.bus.cpu_still_ms > 15000;
const espSchalter = () => st.steuerung === 1 || st.steuerung === 3;
const espKanaele = () => st.steuerung === 1 || st.steuerung === 2;
const abweichend = i => { const z = espSchalter() && st.modus === 'ESP aktiv' ? st.esp_soll.zeit : null; return z && z[i] !== undefined ? z[i] : null; };   // Wert nach Wochenplan statt des Einstellwerts
const grad = v => v === null || v === undefined ? '–' : v.toLocaleString('de-DE', { minimumFractionDigits: 1, maximumFractionDigits: 1 }).replace('-', '−') + ' °C';

// Betriebsart der Diagnosestellungen (Diagnoseanleitung 5.1.3 und 5.3.2)
const DIAGNOSE = ['Sollwerte 1', 'Sollwerte 2', 'Fehlermeldung', 'Brenner und Heizkreispumpen aus, Zirkulation ein', 'Brenner ein', 'Heizkreispumpe 20B', 'Heizkreispumpe 20A', 'Speicherladepumpe', 'Mischer auf', 'Mischer zu'];
function schalterText(i, c) {
  if (i === 0) return kelvin(c - 7);
  if (i === 1) return kelvin(c - 9);
  if (i === 2) return c === 0 ? 'aus' : (cod && cod.aktuell && hex(cod.aktuell[3]) & 8 ? 50 : 30) + 2 * c + ' °C';   // Codierung 23
  if (i === 3) return PROGRAMM[c] || `Diagnose ${c - 5} (${DIAGNOSE[c - 6]})`;
  if (i === 4) return NEIGUNG[c];
  const n = 3 * c - 12;
  return n > 0 ? '+' + n : String(n).replace('-', '−');
}

// ---------- Netz ----------
async function hole(url, text, par) {   // mit par: Befehl per POST
  const r = await fetch(url, { ...(par ? { method: 'POST', body: new URLSearchParams(par) } : {}), cache: 'no-store', signal: AbortSignal.timeout(8000) });
  if (!r.ok) throw Object.assign(new Error(await r.text()), { antwort: true });
  return text ? r : r.json();
}
let toastT;
function toast(t) { $('toast').textContent = t; clearTimeout(toastT); toastT = setTimeout(() => $('toast').textContent = '', 4000); }
const fehlerText = e => e.antwort ? e.message : 'Board nicht erreichbar. Nichts geändert oder Antwort verloren: bitte Anzeige prüfen.';
async function setze(par, ok) {
  try {
    zeige(await hole('/set', false, par));
    if (ok) toast(ok);
    return true;
  } catch (e) { toast(fehlerText(e)); if (st) zeige(st, true); return false; }
}

// ---------- Dialog ----------
function dialog(titel, inhalt, okText, pruefen) {   // pruefen: async -> Fehlertext oder ''
  const d = $('dlg');
  $('dlg-titel').textContent = titel; $('dlg-inhalt').replaceChildren(...[].concat(inhalt)); $('dlg-ok').textContent = okText; $('dlg-fehler').textContent = '';
  return new Promise(res => {
    $('dlg-form').onsubmit = async ev => {
      if (!ev.submitter || ev.submitter.value !== 'ok') return;
      ev.preventDefault();
      $('dlg-ok').disabled = true;
      const f = pruefen ? await pruefen() : '';
      $('dlg-ok').disabled = false;
      if (f) $('dlg-fehler').textContent = f; else d.close('ok');
    };
    d.onclose = () => res(d.returnValue === 'ok');
    d.returnValue = '';
    d.showModal();
  });
}
const frage = (titel, text, ok) => dialog(titel, h('p', {}, text), ok);

// ---------- Übersicht ----------
const sollFelder = [];
function baueSoll() {
  SCHALTER.forEach((name, i) => {
    const sel = h('select', { id: 'soll' + i, onchange: async () => {
      const v = +sel.value;
      sel.blur();
      if (i === 3 && v >= 6 && !await diagnoseFreigeben()) return zeigeSoll();
      setzeSchalter({ ['s' + (i + 1)]: v }, name + ': ' + schalterText(i, v));
    } });
    const panel = h('span', { class: 'leise' });
    sollFelder.push({ sel, panel });
    $('soll').append(h('div', { class: 'feld' }, h('label', { for: 'soll' + i }, name + ' (S' + (i + 1) + ')'), sel, panel));
  });
  ['Heizkreispumpe', 'Mischerkreispumpe'].forEach((name, i) => {
    const sel = h('select', { id: 'pumpe' + i, onchange: () => {
      const bit = 2 << i, alt = st.esp_soll.pumpen;
      setze({ pumpen: (sel.value === '1' ? alt | bit : alt & ~bit).toString(16) }, name + ': ' + (sel.value === '1' ? 'Abschalt' : 'Automatik'));
    } }, h('option', { value: 0 }, 'Automatik'), h('option', { value: 1 }, 'Abschalt'));
    const panel = h('span', { class: 'leise' });
    sollFelder.push({ sel, panel, pumpe: i });
    $('soll').append(h('div', { class: 'feld' }, h('label', { for: 'pumpe' + i }, name), sel, panel));
  });
}
// Schalter setzen; S4-Diagnose braucht die Freigabe des Expertenmodus (jede Verstellung verlängert sie um 10 min)
async function setzeSchalter(par, ok) {
  const diag = par.s4 >= 6;
  const r = await setze(diag ? { ...par, token: exp ? exp.token : '' } : par, ok);
  if (r && diag && exp) freigabeUhr();
  return r;
}
async function diagnoseFreigeben() {
  if (!exp) return false;
  return exp.diagnose = exp.diagnose || await frage('Diagnose einschalten?', 'Die Diagnosestellungen schalten Brenner, Pumpen und Mischer direkt ein oder aus. Der normale Heizbetrieb ruht so lange, die Lampen blinken. Bitte dabei die Anlage im Blick behalten. Am Ende des Expertenmodus, spätestens 10 Minuten nach der letzten Verstellung, stellt der ESP das vorherige Programm wieder ein.', 'Einschalten');
}
function zeigeSoll() {
  const esp = espSchalter(), aktiv = st.modus === 'ESP aktiv' && esp;
  $('sollhinweis').textContent = esp ? (aktiv ? 'Der ESP steuert. Änderungen gelten sofort, die Knöpfe am Panel sind ohne Wirkung.'
    : 'Der ESP übernimmt noch. Bis dahin gelten die Knöpfe am Panel.') : 'Es gelten die Knöpfe am Panel. Ändern geht hier erst, wenn der ESP die Schalter steuert (Einstellungen).';
  sollFelder.forEach((f, i) => {
    const p = f.pumpe, feld = f.sel.parentElement;
    if (p === undefined) {
      const wert = esp ? st.esp_soll.s[i] : (st.warmwasser_jetzt.aktiv ? st.panel : st.cpu_sieht).s[i];
      const max = i === 3 && !exp ? Math.max(5, wert) : 15;   // Diagnosestellungen nur im Expertenmodus anbieten
      const codes = [...Array(max + 1).keys()].filter(c => i !== 3 || exp || c <= 5 || c === wert);
      const texte = codes.map(c => schalterText(i, c)).join('|');
      if (document.activeElement !== f.sel) {
        if (f.texte !== texte) { f.sel.replaceChildren(...codes.map(c => h('option', { value: c }, schalterText(i, c)))); f.texte = texte; }
        f.sel.value = wert;
      }
      f.panel.textContent = (abweichend(i) !== null ? `Jetzt gilt ${schalterText(i, abweichend(i))} (Abweichung, Seite „Programme“). ` : '') + (esp && st.panel.gueltig && st.panel.s[i] !== wert ? 'Knopf am Panel: ' + schalterText(i, st.panel.s[i]) : '');
    } else {
      feld.hidden = p === 1 && !mischer();
      const bit = 2 << p, ab = !!((esp ? st.esp_soll : st.cpu_sieht).pumpen & bit);
      if (document.activeElement !== f.sel) f.sel.value = ab ? 1 : 0;
      f.panel.textContent = esp && st.panel.gueltig && !!(st.panel.pumpen & bit) !== ab ? 'Schalter am Panel: ' + (ab ? 'Automatik' : 'Abschalt') : '';
    }
    f.sel.disabled = !esp;
  });
}
function zeigeLage() {
  let art = '', titel, text = '', knopf = null;
  const m = st.modus;
  if (busStill()) { art = 'schlecht'; titel = 'Regelung sendet nichts'; text = 'Ausgeschaltet oder Kabel ab? Die Werte unten sind alt.'; }
  else if (m.startsWith('gesperrt')) { art = 'schlecht'; titel = 'ESP gesperrt, Regelung arbeitet wie original'; text = st.fehler;
    knopf = h('button', { onclick: () => setze({ entsperren: 1 }, 'Entsperrt') }, 'Entsperren'); }
  else if (st.steuerung === 0) { titel = 'ESP liest nur mit'; text = 'Die Regelung arbeitet wie original.'; }
  else if (m === 'ESP aktiv') { titel = 'ESP steuert'; text = ['', 'Einstellwerte und Zeitprogramme', 'Zeitprogramme, Einstellwerte kommen vom Panel', 'Einstellwerte, Zeitprogramme kommen von der Schaltuhr'][st.steuerung]; }
  else if (m.includes('JP1')) { art = 'warn'; titel = 'Regelung arbeitet wie original'; text = 'Die Relais ziehen nicht an. Steckt die Brücke JP1? Neuer Versuch jede Minute.'; }
  else { art = 'warn'; titel = 'ESP übernimmt gleich'; text = 'Bis dahin arbeitet die Regelung wie original.' + (st.fehler ? ' Letzter Fehler: ' + st.fehler : ''); }
  if (st.led.stoerung) { art = 'schlecht'; text = 'Störungsblinken am Panel. ' + text; }
  const schl = art + titel + text;
  if ($('lage').dataset.s !== schl) {
    $('lage').dataset.s = schl;
    $('lage').className = 'karte lage ' + art;
    $('lage').replaceChildren(h('strong', {}, titel), h('span', {}, text), ...(knopf ? [knopf] : []));
  }
}
function temperaturen() {
  const halb = a => { const v = diagnose() || busStill() ? null : cpu(a); return v === null || v === 0xFF ? null : v / 2; };
  let a = diagnose() || busStill() ? null : cpu('31');
  if (a !== null) a = a === 0xFF ? null : (a > 127 ? a - 256 : a) / 4;
  const rolle = r => { const t = st.temperaturen.find(x => x.rolle === r); return t ? t.c : undefined; };
  const l = [['Außen', a], ['Kessel', halb('33')], ['Warmwasser', halb('35')]];
  if (mischer()) l.push(['Vorlauf Mischer', halb('32')]);
  if (rolle('vorlauf') !== undefined) l.push(['Vorlauf', rolle('vorlauf'), true]);
  if (rolle('ruecklauf') !== undefined) l.push(['Rücklauf', rolle('ruecklauf'), true]);   // true = eigener Fühler des Boards, nicht von der Regelung
  return l;
}
function zeigeUebersicht() {
  zeigeLage();
  $('kacheln').replaceChildren(...temperaturen().map(([n, v, ext]) => h('div', { class: 'kachel' }, h('span', { class: 'leise' }, n, ext ? extern() : null), h('b', {}, grad(v)))));
  const r = cpu('25'), rel = [['Brenner', 1], ['Heizkreispumpe', 0x40], ['Speicherladepumpe', 4], ['Zirkulationspumpe', 8]];
  if (mischer()) rel.splice(2, 0, ['Mischerkreispumpe', 0x80], ['Mischer öffnet', 0x20], ['Mischer schließt', 0x10]);
  const offen = r === null || diagnose() || busStill();
  $('relais').replaceChildren(...rel.map(([n, b]) => h('li', {}, n, offen ? h('span', { class: 'aus' }, 'unbekannt') : h('span', { class: r & b ? 'an' : 'aus' }, r & b ? 'an' : 'aus'))));
  zeigeKanaele();
  zeigeSoll();
  zeichnePanel();
}
function hand(bits, an) {   // /set ersetzt ALLE Handvorgaben: die bestehenden mitschicken; an = null gibt den Kanal frei
  let maske = hex(st.cpu_sieht.hand_kanal) & ~bits, wert = hex(st.cpu_sieht.hand_wert) & maske;
  if (an !== null) { maske |= bits; if (an) wert |= bits; }
  return maske ? { kanal_maske: maske.toString(16), kanal: wert.toString(16) } : { frei: 'kanal' };
}
function zeigeWarmwasser() {
  const w = st.warmwasser_jetzt, aktiv = st.modus === 'ESP aktiv', b = $('ww-jetzt'), ziel = schalterText(2, w.code);
  b.textContent = w.aktiv ? 'Aufheizen abbrechen' : 'Warmwasser jetzt aufheizen';
  b.className = w.aktiv ? 'zweit' : '';
  b.disabled = !w.aktiv && (!aktiv || !w.code || diagnose());
  $('ww-text').textContent = w.aktiv ? `Warmwasser wird auf ${ziel} aufgeheizt. Die Heizung pausiert so lange, danach gelten wieder alle Einstellungen. Endet spätestens nach 2 Stunden.`
    : !aktiv ? 'Geht nur, wenn der ESP steuert (Einstellungen).' : diagnose() ? 'Geht nicht während der Diagnose.' : !w.code ? 'Warmwasser (S3) steht auf „aus“.'
      : `Heizt sofort auf ${ziel} (S3), egal was Programmwahl und Zeitprogramm sagen. Die Heizung pausiert so lange.`;
}
$('ww-jetzt').onclick = () => st && (st.warmwasser_jetzt.aktiv ? setze({ warmwasser: 'aus' }, 'Aufheizen abgebrochen') : setze({ warmwasser: 'jetzt' }, 'Warmwasser wird aufgeheizt'));
function zeigeKanaele() {
  zeigeWarmwasser();
  const hw = hex(st.cpu_sieht.hand_wert), k = hex(st.cpu_sieht.kanal), hk = hex(st.cpu_sieht.hand_kanal), esp = st.cpu_sieht.kanal_quelle === 'ESP-Programm';
  const schl = [k, hk, hw, esp, st.warmwasser_jetzt.aktiv, mischer()].join();
  if ($('kanaele').dataset.s === schl) return;   // Knöpfe nicht unter dem Finger austauschen
  const fokus = document.activeElement && document.activeElement.dataset.k;
  $('kanaele').dataset.s = schl;
  $('kanaele').replaceChildren(...KANAELE.map(([name, bits], i) => {
    if (i === 1 && !mischer()) return null;
    const an = !!(k & bits), vonHand = !!(hk & bits);
    const normal = i < 2 ? (an ? 'Normalbetrieb' : 'Absenkbetrieb') : (an ? 'freigegeben' : 'aus');
    const zeile = h('div', { class: 'kanal' }, h('div', {}, h('strong', {}, name), h('div', { class: 'leise' }, normal + (st.warmwasser_jetzt.aktiv && i < 3 ? ', solange das Warmwasser aufheizt' : vonHand ? ', von Hand bis zum nächsten Schaltpunkt' : esp ? ', nach ESP-Programm' : ', nach Schaltuhr'))));
    if (esp) {
      const b = (t, v, p) => h('button', { 'aria-pressed': String(p), 'data-k': i + t, onclick: () => setze(hand(bits, v), name + ': ' + (v === null ? 'nach Programm' : (v ? 'ein' : 'aus') + ' bis zum nächsten Schaltpunkt')) }, t);
      zeile.append(h('div', { class: 'wahl', role: 'group', 'aria-label': name }, b('Programm', null, !vonHand), b('Ein', true, !!(hw & bits)), b('Aus', false, vonHand && !(hw & bits))));
    }
    return zeile;
  }).filter(Boolean));
  if (fokus) { const b = $('kanaele').querySelector(`[data-k="${fokus}"]`); if (b) b.focus(); }
}

// ---------- Programme ----------
const min = t => { const m = /^(\d{1,2})(?::?(\d{2}))?$/.exec(t.trim()); if (!m) return NaN; const v = +m[1] * 60 + +(m[2] || 0); return +(m[2] || 0) > 59 || v > 1440 ? NaN : v; };
const uhr = m => String(Math.floor(m / 60)).padStart(2, '0') + ':' + String(m % 60).padStart(2, '0');
const lies = z => z.split('-').map(min);
const seg = (a, b) => h('i', { style: `left:${a / 14.4}%;width:${(b - a) / 14.4}%` });
const balken = ([an, ab]) => [seg(an, an < ab ? ab : 1440)];   // über Mitternacht: der Rest gehört zum nächsten Tag
const rest = z => z.map(lies).filter(([an, ab]) => an > ab && ab > 0).map(([, ab]) => seg(0, ab));
const jetztMin = () => { const m = /^(\S+) (\d+):(\d+)$/.exec(st ? st.zeit : ''); return m ? { tag: TAGE.indexOf(m[1]), min: +m[2] * 60 + +m[3] } : null; };
// Programme, die an der Original-Schaltuhr nicht einstellbar sind (höchstens 4 Zeiträume je Tag, nicht über Mitternacht)
function uhrGrenze(z) {
  const mehr = z.length > 4, nacht = z.some(x => x[0] >= x[1]);
  return [mehr ? z.length + ' Zeiträume' : '', nacht ? 'über Mitternacht' : ''].filter(Boolean).join(', ');
}
function zeigeUhrGrenze() {
  const zeilen = KANAELE.map(([n], k) => {
    if (k === 1 && !mischer()) return null;
    const t = lern.esp[k].map((d, i) => [TAGE[i], uhrGrenze(d.map(lies))]).filter(x => x[1]);
    if (!t.length) return null;
    const alle = t.length === 7 && t.every(x => x[1] === t[0][1]);
    return h('li', {}, n + ': ' + (alle ? `alle Tage (${t[0][1]})` : t.map(([tag, w]) => `${tag} (${w})`).join(', ')));
  }).filter(Boolean);
  document.querySelectorAll('.uhrgrenze').forEach(el => {
    el.hidden = !zeilen.length;
    if (zeilen.length) el.replaceChildren(h('p', {}, h('b', {}, 'Mehr, als die Schaltuhr kann:')), h('ul', {}, zeilen.map(z => z.cloneNode(true))),
      h('p', {}, (espKanaele() ? 'Der ESP schaltet alle diese Zeiten. ' : 'Diese Zeiten wirken erst, wenn der ESP die Programme steuert. ') + 'Die Schaltuhr im Bedienfeld zeigt höchstens 4 Zeiträume am Tag. Fällt der ESP aus, gilt das Programm, das an der echten Schaltuhr eingestellt ist.'));
  });
}
function zeigeProgramme() {
  if (!lern || !st) return;
  zeigeUhrGrenze();
  if (kanalNr === 1 && !mischer()) kanalNr = 0;
  $('proghinweis').textContent = (espKanaele() ? 'Diese Programme gelten. ' : 'Zurzeit gilt die Schaltuhr; diese Programme wirken erst, wenn der ESP die Programme steuert (Einstellungen). ') +
    (!lern.folgt ? '' : espKanaele() ? 'Eine Änderung hier beendet das Übernehmen von der Schaltuhr. ' : 'Gelernte Tage übernimmt der ESP selbst von der Schaltuhr' + (lern.vollstaendig ? '. ' : `; noch nicht gelernt und damit noch nicht angepasst: ${TAGE.filter((_, d) => !lern.tage[d].bekannt || lern.tage[d].unklar).join(', ')}. `) + 'Eine Änderung hier beendet das. ') +
    'Zum Ändern einen Tag antippen.' + (st.zeit === '--' ? ' Der ESP hat noch keine Uhrzeit, bis dahin gilt die Schaltuhr.' : '');
  $('progkanal').replaceChildren(...KANAELE.map(([n], i) => i === 1 && !mischer() ? null : h('button', { 'aria-pressed': String(i === kanalNr), onclick: () => { kanalNr = i; zeigeProgramme(); } }, n)).filter(Boolean));
  const j = jetztMin();
  $('woche').replaceChildren(...TAGE.map((t, d) => {
    const z = lern.esp[kanalNr][d], heute = j && j.tag === d;
    return h('button', { class: 'tag-zeile' + (heute ? ' heute' : ''), onclick: () => bearbeite(d) }, h('b', {}, t),
      h('span', { class: 'spur' }, rest(lern.esp[kanalNr][(d + 6) % 7]), z.flatMap(x => balken(lies(x))), heute ? h('i', { class: 'jetzt', style: `left:${j.min / 14.4}%` }) : null),
      h('span', { class: 'zeiten' }, z.length ? z.map(x => x.replace('-', '–')).join(', ') : 'ganztags aus'));
  }), h('div', { class: 'stunden', 'aria-hidden': 'true' }, ...[0, 6, 12, 18, 24].map(x => h('span', {}, x + ' Uhr'))));
  const fertig = lern.tage.filter(t => t.bekannt && !t.unklar).length;
  $('lerntext').textContent = lern.vollstaendig ? 'Alle 7 Tage sind gelernt.' : `${fertig} von 7 Tagen gelernt. Der ESP sammelt laufend, was die Schaltuhr schaltet, auch über Neustarts hinweg. Fertig ist ein Tag, wenn er ihn ganz gesehen hat.`;
  $('lerntage').replaceChildren(...lern.tage.map((t, d) => h('span', {}, TAGE[d] + ': ' + (t.unklar ? 'unklar' : t.bekannt ? (t.abweichend ? 'geändert' : 'gelernt') : t.gesehen ? t.gesehen + ' %' : 'offen'))));
  if (!lern.folgt) $('lerntext').textContent += ' Die ESP-Programme sind von Hand geändert und folgen der Schaltuhr nicht.';
  $('lernen-ok').hidden = lern.folgt;
  $('lernen-ok').disabled = espKanaele() && !lern.vollstaendig;
  zeigeSonder();
}

// ---------- Abweichende Einstellwerte (Wochenplan für S1 bis S3) ----------
const liesSonder = t => { const [an, s, c, tage, zeit] = t.split(','), [on, off] = lies(zeit); return { an: an === '1', s: s - 1, c: +c, tage: [...tage].map(x => x - 1), on, off }; };
const schreibSonder = e => [e.an ? 1 : 0, e.s + 1, e.c, [...e.tage].sort().map(x => x + 1).join(''), uhr(e.on) + '-' + uhr(e.off)].join();
const tageText = l => { const t = [...l].sort().join(''); return { '0123456': 'täglich', '01234': 'Mo–Fr', '56': 'Sa, So' }[t] || [...t].map(d => TAGE[d]).join(', '); };
function sonderText(e) { return `${SCHALTER[e.s]} ${schalterText(e.s, e.c)}: ${tageText(e.tage)} ${uhr(e.on)}–${uhr(e.off)}`; }
// Warmwasser wird nur bereitet, solange der Kanal ein ist. '' = passt
function warmwasserLuecke(e) {
  if (e.s !== 2 || !e.c || cod && cod.aktuell && hex(cod.aktuell[2]) & 4) return '';   // Codierung 12: unabhängig vom Programm
  if (!espKanaele()) return 'Das Warmwasser muss in dieser Zeit auch an der Schaltuhr eingeschaltet sein.';
  const ein = m => { const d = Math.floor(m / 1440) % 7, t = m % 1440, p = lern.esp[2];
    return p[d].map(lies).some(([a, b]) => a < b ? t >= a && t < b : t >= a) || p[(d + 6) % 7].map(lies).some(([a, b]) => a > b && t < b); };
  const lang = (e.off - e.on + 1440) % 1440 || 1440;
  return e.tage.some(d => { for (let m = 0; m < lang; m++) if (!ein(d * 1440 + e.on + m)) return true; }) ? 'Achtung: Das Zeitprogramm Warmwasser ist in dieser Zeit nicht durchgehend eingeschaltet. Solange es aus ist, beginnt keine Aufheizung.' : '';
}
const sonder = () => (lern.sonder || []).map(liesSonder);
async function sendeSonder(l) {   // immer die ganze Liste
  try { zeige(await hole('/set', false, { sonder: l.map(schreibSonder).join(';') })); await ladeLernen(); return ''; } catch (e) { return fehlerText(e); }
}
function zeigeSonder() {
  const l = sonder();
  $('sonderhinweis').textContent = 'Für einen Zeitraum gilt ein anderer Wert als eingestellt, zum Beispiel samstags 10 bis 14 Uhr Warmwasser 60 °C. Danach gilt wieder der Einstellwert. ' +
    (espSchalter() ? '' : 'Wirkt erst, wenn der ESP die Einstellwerte steuert (Einstellungen).');
  $('sonder-neu').disabled = l.length >= 8;
  $('sonderliste').replaceChildren(...l.map((e, i) => h('div', { class: 'kanal' },
    h('div', {}, sonderText(e), e.an ? null : h('span', { class: 'leise' }, ' (ausgeschaltet)'), e.an && warmwasserLuecke(e) ? h('div', { class: 'leise' }, warmwasserLuecke(e)) : null),
    h('button', { class: 'zweit', 'aria-label': 'Ändern: ' + sonderText(e), onclick: () => bearbeiteSonder(i) }, 'Ändern …'),
    h('button', { class: 'zweit', 'aria-label': 'Löschen: ' + sonderText(e), onclick: async () => {
      if (await frage('Abweichung löschen?', sonderText(e), 'Löschen')) toast(await sendeSonder(sonder().filter(x => schreibSonder(x) !== schreibSonder(e))) || 'Abweichung gelöscht');
    } }, 'Löschen'))));
}
async function bearbeiteSonder(nr) {
  const alt = nr === undefined ? null : sonder()[nr], e = alt ? { ...alt } : { an: true, s: 2, c: 15, tage: [5], on: 600, off: 840 };
  const wahl = (id, name, werte, wert) => { const s = h('select', { id }, werte.map(([v, t]) => h('option', { value: v }, t))); s.value = wert; return [h('label', { class: 'feld', for: id }, name, s), s]; };
  const codes = i => [...Array(16).keys()].map(c => [c, schalterText(i, c)]);
  const [fs, was] = wahl('so-was', 'Einstellwert', [0, 1, 2].map(i => [i, SCHALTER[i]]), e.s), [fw, wert] = wahl('so-wert', 'Wert in dieser Zeit', codes(e.s), e.c);
  const an = h('input', { type: 'checkbox', id: 'so-an', checked: e.an }), tagwahl = h('div', { class: 'ed-tage', role: 'group', 'aria-label': 'Tage' }), info = h('p', { class: 'leise', id: 'so-info' });
  const zeit = (id, name, v) => h('input', { id, type: 'text', inputmode: 'numeric', value: uhr(v), 'aria-label': name, oninput: () => male() });
  const von = zeit('so-von', 'von', e.on), bis = zeit('so-bis', 'bis', e.off), tage = new Set(e.tage);
  const stand = () => ({ an: an.checked, s: +was.value, c: +wert.value, tage: [...tage], on: min(von.value), off: min(bis.value) });
  function male() {
    const x = stand(), gueltig = !isNaN(x.on) && !isNaN(x.off) && x.on !== x.off;
    info.textContent = [x.s === 2 && x.c && parseInt(schalterText(2, x.c)) >= 60 ? 'Bei 60 °C und mehr kann das Wasser am Hahn verbrühen.' : '', gueltig ? warmwasserLuecke(x) : '', gueltig && x.on > x.off ? 'Endet am nächsten Morgen.' : ''].filter(Boolean).join(' ');
    tagwahl.replaceChildren(...TAGE.map((t, d) => h('button', { type: 'button', class: 'zweit', 'aria-pressed': String(tage.has(d)), onclick: () => { if (!tage.delete(d)) tage.add(d); male(); } }, t)));
  }
  was.onchange = () => { const i = +was.value; wert.replaceChildren(...codes(i).map(([v, t]) => h('option', { value: v }, t))); wert.value = i === 2 ? 15 : st.esp_soll.s[i]; male(); };
  wert.onchange = male;
  male();
  if (await dialog(alt ? 'Abweichung ändern' : 'Neue Abweichung', [h('div', { class: 'formular' }, fs, fw), h('p', { style: 'margin:14px 0 0' }, 'An diesen Tagen:'), tagwahl, h('div', { class: 'zeitraum' }, von, 'bis', bis),
    h('p', { style: 'margin:14px 0 0' }, h('label', { for: 'so-an' }, an, ' Eingeschaltet')), info], 'Speichern', async () => {
    const x = stand();
    if (!x.tage.length) return 'Bitte mindestens einen Tag wählen.';
    if (isNaN(x.on) || isNaN(x.off) || x.on === 1440) return 'Bitte Uhrzeiten als hh:mm eingeben, von 00:00 bis 24:00.';
    if (x.on === x.off) return 'Anfang und Ende müssen verschieden sein.';
    const l = sonder(), i = alt ? l.findIndex(y => schreibSonder(y) === schreibSonder(alt)) : l.length;
    if (i < 0) return 'Die Abweichung wurde inzwischen woanders geändert. Bitte abbrechen und neu öffnen.';
    l[i] = x;
    return sendeSonder(l);
  })) toast('Abweichung gespeichert');
}
$('sonder-neu').onclick = () => bearbeiteSonder();
async function ladeLernen() { try { lern = await hole('/lernen'); zeigeProgramme(); if (st) zeichnePanel(); } catch (e) { offline(e); } }
async function bearbeite(tag) {
  const orig = st.progmodus === 'Original', max = orig ? 4 : 10, kanal = kanalNr;
  let z = lern.esp[kanal][tag].map(lies), tage = new Set([tag]);
  const spur = h('div', { class: 'spur ed-spur' }), liste = h('div'), tagwahl = h('div', { class: 'ed-tage', role: 'group', 'aria-label': 'Tage' });
  const neu = h('button', { type: 'button', class: 'zweit', onclick: () => {
    const ende = z.length ? Math.max(...z.map(x => x[1])) : 300;
    z.push(ende <= 1320 ? [ende + 60, Math.min(ende + 180, 1440)] : [0, 60]); male();
  } }, 'Zeitraum hinzufügen');
  function maleSpur() {
    const segs = z.flatMap(x => x.some(isNaN) ? [] : balken(x));
    spur.querySelectorAll('i').forEach(i => i.remove());
    spur.prepend(...segs);
    spur.querySelectorAll('.griff').forEach(g => { const v = z[g.dataset.i][g.dataset.n]; g.hidden = isNaN(v); g.style.left = v / 14.4 + '%'; });
  }
  function male() {
    spur.replaceChildren(...z.flatMap((x, i) => [0, 1].map(n => h('button', { type: 'button', class: 'griff', 'data-i': i, 'data-n': n, tabindex: -1, 'aria-hidden': 'true', onpointerdown: ev => {
      ev.preventDefault();
      const g = ev.currentTarget;
      g.setPointerCapture(ev.pointerId);
      g.onpointermove = e => {
        const r = spur.getBoundingClientRect(), v = Math.max(0, Math.min(1440, Math.round((e.clientX - r.left) / r.width * 96) * 15));
        if (v === x[1 - n] || (orig && (n ? v < x[0] : v > x[1]))) return;
        x[n] = v; liste.children[i].querySelectorAll('input')[n].value = uhr(v); maleSpur();
      };
      g.onpointerup = g.onpointercancel = () => { g.onpointermove = null; };
    } }))));
    maleSpur();
    liste.replaceChildren(...z.map((x, i) => {
      const feld = n => h('input', { type: 'text', inputmode: 'numeric', value: isNaN(x[n]) ? '' : uhr(x[n]), 'aria-label': (n ? 'Aus' : 'Ein') + ', Zeitraum ' + (i + 1),
        oninput: e => { x[n] = min(e.target.value); maleSpur(); }, onchange: e => { if (!isNaN(x[n])) e.target.value = uhr(x[n]); } });
      return h('div', { class: 'zeitraum' }, feld(0), 'bis', feld(1), h('button', { type: 'button', class: 'zweit', 'aria-label': `Zeitraum ${i + 1} entfernen`, onclick: () => { z.splice(i, 1); male(); } }, 'Entfernen'));
    }));
    if (!z.length) liste.append(h('p', { class: 'leise' }, 'Ganztags aus.'));
    neu.disabled = z.length >= max;
  }
  function maleTage() {
    const gleich = l => l.length === tage.size && l.every(x => tage.has(x));
    const kurz = (t, l) => h('button', { type: 'button', class: 'zweit', 'aria-pressed': String(gleich(l)), onclick: () => { tage = new Set(l); maleTage(); } }, t);
    tagwahl.replaceChildren(...TAGE.map((t, d) => h('button', { type: 'button', class: 'zweit', 'aria-pressed': String(tage.has(d)), onclick: () => {
      if (orig) tage = new Set([d]); else if (tage.has(d)) tage.delete(d); else tage.add(d);
      maleTage();
    } }, t)), kurz('Alle Tage', [0, 1, 2, 3, 4, 5, 6]), ...(orig ? [] : [kurz('Mo–Fr', [0, 1, 2, 3, 4]), kurz('Sa, So', [5, 6])]));
  }
  male(); maleTage();
  const ok = await dialog(`${KANAELE[kanal][0]}: ${TAGE[tag]}`, [spur, liste, neu, h('p', { style: 'margin:14px 0 0' }, 'Speichern für:'), tagwahl,
    h('p', { class: 'leise' }, orig ? 'Originalmodus: höchstens 4 Zeiträume, ein einzelner Tag oder alle Tage.' : 'Bis zu 10 Zeiträume, auch über Mitternacht: 22:00 bis 06:00 endet am nächsten Morgen.')], 'Speichern', async () => {
    if (!tage.size) return 'Bitte mindestens einen Tag wählen.';
    if (z.some(x => x.some(isNaN))) return 'Bitte Uhrzeiten als hh:mm eingeben, von 00:00 bis 24:00.';
    if (z.some(x => x[0] === x[1])) return 'Ein- und Ausschaltzeit müssen verschieden sein.';
    if (orig && z.some(x => x[0] > x[1])) return 'Im Originalmodus muss „aus“ nach „ein“ liegen.';
    z.sort((a, b) => a[0] - b[0]);
    try {
      zeige(await hole('/set', false, { prog: kanal, tage: [...tage].map(d => d + 1).join(''), zeiten: z.map(x => uhr(x[0]) + '-' + uhr(x[1])).join(',') }));
      return '';
    } catch (e) { return fehlerText(e); }
  });
  if (ok) { toast('Programm gespeichert'); ladeLernen(); }
}

// ---------- Verlauf ----------
const EXTERN = ['vorlauf', 'ruecklauf'], extern = () => h('small', { class: 'extern', title: 'Eigener Fühler des Boards, nicht von der Regelung' }, ' extern');
const reihenName = r => [REIHEN[r][0], EXTERN.includes(r) ? extern() : null];
const REIHEN = { kessel: ['Kessel', 1], speicher: ['Warmwasser', 2], vorlauf: ['Vorlauf', 3], ruecklauf: ['Rücklauf', 4], mischer: ['Vorlauf Mischer', 5], aussen: ['Außen', 7], brenner: ['Brenner an', 8] };
async function ladeVerlauf() {
  const b = bereich;
  $('charts').style.opacity = .5;
  try { const v = await hole('/verlauf?bereich=' + b); if (b === bereich) { verlauf = v; verlauf.t = Date.now() - v.alter_s * 1000; maleVerlauf(); } } catch (e) { offline(e); }
  $('charts').style.opacity = 1;
}
const spalte = n => { const i = verlauf.reihen.indexOf(n); return verlauf.werte.map(w => w[i]); };
const zeitpunkt = i => new Date(verlauf.t - (verlauf.werte.length - 1 - i) * verlauf.schritt_s * 1000);
const wann = d => d.toLocaleString('de-DE', { weekday: 'short', hour: '2-digit', minute: '2-digit' });
const einheit = (n, v) => v === null ? '–' : n === 'brenner' ? v + ' %' : grad(v);
function maleVerlauf() {
  $('bereich').replaceChildren(...[['24h', '24 Stunden'], ['7d', '7 Tage']].map(([b, t]) => h('button', { 'aria-pressed': String(b === bereich), onclick: () => { bereich = b; ladeVerlauf(); } }, t)));
  if (!verlauf) return;
  const n = verlauf.werte.length, voll = bereich === '24h' ? 720 : 672;
  $('verlaufhinweis').textContent = n < 2 ? 'Noch keine Aufzeichnung. Die ersten Werte erscheinen nach ' + (bereich === '24h' ? 'etwa 4 Minuten.' : 'etwa 30 Minuten.')
    : n < voll ? 'Aufzeichnung seit ' + wann(zeitpunkt(0)) + ' Uhr.' + (verlauf.archiv ? '' : ' Nach einem Neustart des ESP beginnt sie neu.') : '';
  $('tabelle-an').setAttribute('aria-pressed', String(tabelle));
  $('charts').hidden = tabelle || n < 2; $('vtabelle').hidden = !tabelle || n < 2;
  if (n < 2) return;
  const da = r => spalte(r).some(v => v !== null);
  if (tabelle) {
    const rs = Object.keys(REIHEN).filter(da), je = bereich === '24h' ? 15 : 4;   // halbstündlich bzw. stündlich
    const idx = [...Array(n).keys()].filter(i => (n - 1 - i) % je === 0).reverse();
    $('vtabelle').replaceChildren(h('table', {}, h('tr', {}, h('th', {}, 'Zeit'), rs.map(r => h('th', {}, ...reihenName(r)))),
      idx.map(i => h('tr', {}, h('td', {}, wann(zeitpunkt(i))), rs.map(r => h('td', {}, einheit(r, verlauf.werte[i][verlauf.reihen.indexOf(r)])))))));
    return;
  }
  $('charts').replaceChildren(...[['Heizung und Warmwasser', ['kessel', 'speicher', 'vorlauf', 'ruecklauf', 'mischer'], 260], ['Außentemperatur', ['aussen'], 160], ['Brenner: Anteil der Zeit an', ['brenner'], 130]]
    .map(([t, r, hoehe]) => [t, r.filter(da), hoehe]).filter(x => x[1].length).map(x => diagramm(...x)));
}
// Export als CSV für Excel & Co. (Strichpunkt, Dezimalkomma, Ortszeit) aus dem Archiv des Boards
function crc16(b, o, n) { let c = 0xFFFF; for (let i = 0; i < n; i++) { c ^= b[o + i] << 8; for (let k = 0; k < 8; k++) c = (c & 0x8000 ? c << 1 ^ 0x1021 : c << 1) & 0xFFFF; } return c; }
function archivZeilen(b, seit) {   // [{ t, zeile }]; Aufbau wie packe() in hist.cpp
  const l = [], zwei = x => String(x).padStart(2, '0'), komma = v => v === -2048 ? '' : (v / 10).toFixed(1).replace('.', ',');
  for (let o = 0; o + 16 <= b.length; o += 16) {
    const t = (b[o] | b[o + 1] << 8 | b[o + 2] << 16 | b[o + 3] << 24) >>> 0;
    if (t === 0xFFFFFFFF || t < seit || crc16(b, o, 14) !== (b[o + 14] << 8 | b[o + 15])) continue;
    const v = [0, 1, 2, 3, 4, 5].map(i => { const p = o + 4 + (i >> 1) * 3, x = i & 1 ? (b[p + 1] & 15) << 8 | b[p + 2] : b[p] << 4 | b[p + 1] >> 4; return x & 0x800 ? x - 4096 : x; });
    const d = new Date(t * 1000);
    l.push({ t, zeile: [`${zwei(d.getDate())}.${zwei(d.getMonth() + 1)}.${d.getFullYear()} ${zwei(d.getHours())}:${zwei(d.getMinutes())}`, ...v.map(komma), b[o + 13] === 255 ? '' : b[o + 13]].join(';') });
  }
  return l;
}
async function holeArchiv(seit, melde) {
  const n = (await hole('/verlauf?bereich=24h')).archiv || 0, teile = [];
  for (let bis = n; bis > 0;) {   // vom Neuesten rückwärts, bis der Zeitraum abgedeckt ist
    const ab = Math.max(0, bis - 8);
    let r;
    for (let versuch = 0; !r; versuch++) try {
      const a = await fetch(`/verlauf_roh?ab=${ab}&n=${bis - ab}`, { cache: 'no-store', signal: AbortSignal.timeout(30000) });
      if (!a.ok) throw new Error(await a.text());
      r = new Uint8Array(await a.arrayBuffer());
    } catch (e) { if (versuch >= 4) throw new Error('Verbindung zu schlecht, Export abgebrochen'); await new Promise(x => setTimeout(x, 1000)); }
    const z = archivZeilen(r, seit);
    teile.unshift(z);
    bis = ab;
    melde(Math.round(100 * (n - bis) / n));
    if (!z.length && seit) break;
  }
  return [...new Map(teile.flat().map(z => [z.t, z])).values()];   // Löscht das Board währenddessen einen Sektor, verschieben sich die Nummern
}
async function exportiere() {
  const wahl = h('select', { id: 'ex-zeit' }, [[1, 'Letzte 24 Stunden'], [7, 'Letzte 7 Tage'], [31, 'Letzte 31 Tage'], [0, 'Alles, was gespeichert ist']].map(([v, t]) => h('option', { value: v, selected: v === 7 }, t)));
  let z;
  if (!await dialog('Verlauf exportieren', [h('div', { class: 'feld' }, h('label', { for: 'ex-zeit' }, 'Zeitraum'), wahl), h('p', { class: 'leise' }, 'CSV-Datei mit einer Zeile alle 2 Minuten, zum Beispiel für Excel oder LibreOffice.')], 'Exportieren', async () => {
    const tage = +wahl.value;
    try { z = await holeArchiv(tage ? Date.now() / 1000 - tage * 86400 : 0, p => { $('dlg-ok').textContent = p + ' %'; }); } catch (e) { return fehlerText(e); } finally { $('dlg-ok').textContent = 'Exportieren'; }
    return z.length ? '' : 'In diesem Zeitraum ist nichts gespeichert. Gespeichert wird alle 2 Minuten, sobald der ESP die Uhrzeit kennt.';
  })) return;
  datei(`trimatik_verlauf_${heute()}.csv`, '\ufeff' + ['Zeit', 'Außen °C', 'Kessel °C', 'Warmwasser °C', 'Vorlauf Mischer °C', 'Vorlauf extern °C', 'Rücklauf extern °C', 'Brenner an %'].join(';') + '\r\n' + z.map(x => x.zeile).join('\r\n') + '\r\n', 'text/csv');
  toast(`${z.length} Zeilen exportiert`);
}
$('export').onclick = exportiere;
function schritte(lo, hi) { const s = [1, 2, 5, 10, 20, 50].find(x => (hi - lo) / x <= 5) || 50; const a = []; for (let v = Math.floor(lo / s) * s; v < hi + s; v += s) a.push(v); return a.length > 1 ? a : [a[0], a[0] + s]; }
function diagramm(titel, reihen, H) {
  const NS = 'http://www.w3.org/2000/svg', s = (t, a, txt) => { const e = document.createElementNS(NS, t); for (const k in a) e.setAttribute(k, a[k]); if (txt !== undefined) e.textContent = txt; return e; };
  const karte = h('div', { class: 'karte' }, h('h2', {}, titel));
  if (reihen.length > 1) karte.append(h('div', { class: 'legende' }, reihen.map(r => h('span', {}, h('i', { style: `background:var(--r${REIHEN[r][1]})` }), ...reihenName(r)))));
  const W = Math.max(280, Math.min(1000, document.querySelector('main').clientWidth) - 66), L = 38, R = 8, T = 10, B = 24, n = verlauf.werte.length, voll = bereich === '24h' ? 720 : 672;
  const daten = reihen.map(spalte), alle = daten.flat().filter(v => v !== null);
  const ys = reihen[0] === 'brenner' ? [0, 50, 100] : schritte(Math.min(...alle), Math.max(...alle)), y0 = ys[0], y1 = ys[ys.length - 1];
  const x = i => L + (voll - n + i) / (voll - 1) * (W - L - R), y = v => T + (y1 - v) / (y1 - y0) * (H - T - B);
  const svg = s('svg', { viewBox: `0 0 ${W} ${H}`, height: H, tabindex: 0, role: 'img', 'aria-label': titel + ', mit Pfeiltasten ablesbar, Werte auch als Tabelle' });
  ys.forEach(v => svg.append(s('line', { x1: L, x2: W - R, y1: y(v), y2: y(v), stroke: 'var(--gitter)' }), s('text', { x: L - 6, y: y(v) + 4, 'text-anchor': 'end' }, reihen[0] === 'brenner' ? v + '%' : String(v).replace('-', '−') + '°')));
  const start = new Date(verlauf.t - (voll - 1) * verlauf.schritt_s * 1000), tk = new Date(start); tk.setMinutes(0, 0, 0);
  const h24 = bereich === '24h', jeTag = W < 480 ? 2 : 1, jeStd = W < 480 ? 6 : 3;
  for (let k = 0; tk.getTime() <= verlauf.t; tk.setHours(tk.getHours() + 1)) {
    if (tk < start || (h24 ? tk.getHours() % jeStd : tk.getHours() !== 0 || k++ % jeTag)) continue;
    const px = L + (tk - start) / (verlauf.t - start) * (W - L - R);
    if (px < L + 12 || px > W - R - 14) continue;
    svg.append(s('line', { x1: px, x2: px, y1: H - B, y2: H - B + 4, stroke: 'var(--leise)' }), s('text', { x: px, y: H - 6, 'text-anchor': 'middle' }, h24 ? tk.getHours() + ' Uhr' : tk.toLocaleDateString('de-DE', { weekday: 'short' })));
  }
  daten.forEach((d, k) => {
    const farbe = `var(--r${REIHEN[reihen[k]][1]})`;
    let p = '', flaeche = '', an = false;
    d.forEach((v, i) => {
      if (v === null) { if (an) flaeche += `L${x(i - 1).toFixed(1)} ${y(y0)}Z`; an = false; return; }
      const q = x(i).toFixed(1) + ' ' + y(v).toFixed(1);
      if (!an) { p += `M${q}h0`; flaeche += `M${x(i).toFixed(1)} ${y(y0)}L${q}`; } else { p += 'L' + q; flaeche += 'L' + q; }
      an = true;
    });
    if (an) flaeche += `L${x(n - 1).toFixed(1)} ${y(y0)}Z`;
    if (reihen[0] === 'brenner') svg.append(s('path', { d: flaeche, fill: farbe, opacity: .12 }));
    svg.append(s('path', { d: p, fill: 'none', stroke: farbe, 'stroke-width': 2, 'stroke-linejoin': 'round', 'stroke-linecap': 'round' }));
  });
  const linie = s('line', { y1: T, y2: H - B, stroke: 'var(--leise)', visibility: 'hidden' }), tip = h('div', { class: 'tip', hidden: true }), box = h('div', { class: 'chart' });
  svg.append(linie); box.append(svg, tip); karte.append(box);
  let akt = n - 1;
  const zeig = i => {
    akt = Math.max(0, Math.min(n - 1, i));
    const px = x(akt);
    linie.setAttribute('x1', px); linie.setAttribute('x2', px); linie.setAttribute('visibility', 'visible');
    tip.replaceChildren(h('div', { class: 'leise' }, wann(zeitpunkt(akt))), ...reihen.map((r, k) => h('div', {}, h('i', { style: `background:var(--r${REIHEN[r][1]})` }), h('b', {}, einheit(r, daten[k][akt])), ' ', ...reihenName(r))));
    tip.hidden = false;
    const f = box.clientWidth / W, pos = px * f;
    tip.style.left = (pos > box.clientWidth / 2 ? Math.max(0, pos - tip.offsetWidth - 10) : pos + 10) + 'px';
  };
  const weg = () => { tip.hidden = true; linie.setAttribute('visibility', 'hidden'); };
  const zeiger = e => { const r = svg.getBoundingClientRect(); zeig(Math.round(((e.clientX - r.left) / r.width * W - L) / (W - L - R) * (voll - 1)) - (voll - n)); };
  svg.addEventListener('pointermove', zeiger); svg.addEventListener('pointerdown', zeiger); svg.addEventListener('pointerleave', weg);
  svg.addEventListener('focus', () => zeig(akt)); svg.addEventListener('blur', weg);
  svg.addEventListener('keydown', e => { const d = { ArrowLeft: -1, ArrowRight: 1, PageUp: -30, PageDown: 30 }[e.key]; if (d) { e.preventDefault(); zeig(akt + d); } });
  return karte;
}

// ---------- Meldungen ----------
async function ladeMeldungen(aktion, id) {   // aktion: 'quittieren' oder 'loeschen' (nur quittierte); id 0 = alle
  try {
    const l = await hole('/meldungen', false, aktion && { [aktion]: id });
    $('meldungen').replaceChildren(...(l.length ? l.map(m => h('div', { class: 'meldung' + (m.quittiert ? ' alt' : '') },
      h('div', {}, h('span', { class: m.art === 'Fehler' ? 'art-f' : '' }, m.art), ' · ' + (m.zeit === '--' ? uhrlos(m.ms) : m.zeit + ' Uhr'), h('br'), m.text + (m.anzahl > 1 ? ` (${m.anzahl}-mal)` : '')),
      h('button', { class: 'zweit', onclick: () => ladeMeldungen(m.quittiert ? 'loeschen' : 'quittieren', m.id) }, m.quittiert ? 'Löschen' : 'Quittieren'))) : [h('p', { class: 'leise' }, 'Keine Meldungen.')]));
    $('alle-ok').disabled = !l.some(m => !m.quittiert);
    $('alle-weg').disabled = !l.some(m => m.quittiert);
    if (aktion) ladeStatus();
  } catch (e) { offline(e); }
}
const uhrlos = ms => Math.round(ms / 1000) + ' s nach dem Start';

// ---------- Einstellungen ----------
function optionen(ziel, name, liste, aktuell, waehlen) {
  const el = $(ziel);
  if (el.dataset.s === String(aktuell)) return;
  el.dataset.s = aktuell;
  el.className = 'optionen';
  el.replaceChildren(...liste.map(([w, t, u]) => h('label', {}, h('input', { type: 'radio', name, value: w, checked: w === aktuell, onchange: async () => {
    await waehlen(w, t);
    delete el.dataset.s;   // nach Abbruch oder Fehler wieder den echten Stand zeigen
    zeigeEinstellungen();
  } }), h('span', {}, t, h('small', {}, u)))));
}
function rtcZeilen() {
  const r = st.rtc_info, uhr = t => new Date(t * 1000).toLocaleString('de-DE', { dateStyle: 'medium', timeStyle: 'medium' }), n = 'Batterie-Uhr (RTC)';
  if (st.rtc !== 'ok' && st.rtc !== 'ungueltig') return [[n, 'nicht angeschlossen']];
  const s = Math.abs(r.abweichung_ms / 1000).toLocaleString('de-DE', { minimumFractionDigits: 2, maximumFractionDigits: 2 });
  return [[n, r.zeit ? uhr(r.zeit) : 'gefunden, noch nicht gestellt'],
    ['Abweichung der RTC', !r.gemessen ? 'noch nicht gemessen' : (s === '0,00' ? 'ging genau' : `ging ${s} s ${r.abweichung_ms > 0 ? 'vor' : 'nach'}`) + `, gestellt ${uhr(r.gemessen)}`],
    ['Batterie der RTC', { gehalten: 'hielt beim Einschalten am ' + uhr(r.batterie_zeit), leer: 'leer oder fehlt (beim letzten Einschalten)' }[r.batterie] || 'noch nicht geprüft (erst nach Aus/Ein)']];
}
function zeigeEinstellungen() {
  optionen('level', 'level', [[0, 'Regelung wie original', 'Der ESP liest nur mit. Panel und Schaltuhr gelten.'], [1, 'ESP steuert alles', 'Einstellwerte und Zeitprogramme kommen vom ESP, Panel und Schaltuhr werden ignoriert.'],
    [2, 'ESP steuert nur die Zeitprogramme', 'Die Knöpfe am Panel gelten weiter.'], [3, 'ESP steuert nur die Einstellwerte', 'Die Schaltuhr gilt weiter.']], st.steuerung, async (w, t) => {
    if (w) return frageUebernahme(w, t);
    if (await frageRueckfall(t + '?', ['Der ESP gibt die Steuerung sofort ab. Es gelten wieder Panel und Schaltuhr.'], 'Umstellen')) await setze({ steuerung: w }, t);
  });
  optionen('progmodus', 'progmodus', [['Original', 'Wie die Schaltuhr', 'Höchstens 4 Zeiträume am Tag, ein einzelner Tag oder alle Tage.'], ['Erweitert', 'Erweitert', 'Bis zu 10 Zeiträume, beliebige Tage, auch über Mitternacht.']], st.progmodus,
    async (w, t) => { await setze({ progmodus: w.toLowerCase() }, 'Programmmodus: ' + t); });
  if (!$('fuehler').contains(document.activeElement)) $('fuehler').replaceChildren(...(st.temperaturen.length ? st.temperaturen.map(t => {
    const sel = h('select', { 'aria-label': 'Verwendung von ' + t.rom, onchange: () => {
      const rom = Object.fromEntries(['vorlauf', 'ruecklauf'].map(r => [r, (st.temperaturen.find(x => x.rolle === r) || {}).rom || '']));
      const alt = t.rolle, neu = sel.value, par = {};
      if (neu) { if (alt) par[alt] = rom[neu]; par[neu] = t.rom; } else if (alt) par[alt] = '';   // belegte Rolle: tauschen
      sel.blur();
      setze(par, 'Zuordnung gespeichert');
    } }, [['', 'nicht verwendet'], ['vorlauf', 'Vorlauf'], ['ruecklauf', 'Rücklauf']].map(([v, n]) => h('option', { value: v, selected: v === t.rolle }, n)));
    return h('div', { class: 'kanal' }, h('div', {}, h('strong', {}, grad(t.c)), h('div', { class: 'leise' }, t.rom + (t.fehler ? `, ${t.fehler} Lesefehler` : ''))), sel);
  }) : [h('p', {}, 'Kein Fühler gefunden. Nach dem Anschließen dauert es bis zu einer Minute.')]));
  const b = st.bus, u = st.uptime_s, z = [['Firmware', `${st.system.version}, Build ${st.system.build}` + (st.system.update === 'auf Probe' ? ', noch auf Probe' : '')], ['ESP läuft seit', u < 3600 ? Math.floor(u / 60) + ' min' : u < 172800 ? Math.floor(u / 3600) + ' h' : Math.floor(u / 86400) + ' Tagen'], ['WLAN', String(st.rssi).replace('-', '−') + ' dBm'],
    ['Busfehler', `${b.cpu_fehler} Regelung, ${b.uhr_fehler} Schaltuhr`], ['Antworten an die Regelung', b.antworten + (b.unbeantwortet ? `, ${b.unbeantwortet} unbeantwortet` : '')],
    ['Antworten zu spät', String(b.antwortzeit_us.ueber_600)], ['Relais halten mit', st.halten + ' %'], ...rtcZeilen()];
  $('technik').replaceChildren(...z.flatMap(([k, v]) => [h('dt', {}, k), h('dd', {}, v)]));
}

// ---------- Codierung ----------
// Codierung: [Nummer, Code als Text, Bedeutung, setzen(Bytes, Wert), Anzahl Werte]
const bit = (nr, byte, b, aus, ein) => [nr, w => (w[byte] >> b & 1) ? '01' : '00', w => (w[byte] >> b & 1) ? ein : aus, (w, v) => w.map((x, i) => i === byte ? (x & ~(1 << b)) | v << b : x), 2];
const halb = (nr, byte, oben, text) => { const v = w => oben ? w[byte] >> 4 : w[byte] & 15; return [nr, w => String(v(w)).padStart(2, '0'), w => text(v(w)), (w, n) => w.map((x, i) => i !== byte ? x : oben ? (x & 15) | n << 4 : (x & 0xF0) | n), 16]; };
const CODES = [['Vorlauf höchstens (Mischerkreis)', halb('05', 0, false, v => 35 + 5 * v + ' °C')], ['Kessel höchstens', halb('06', 0, true, v => 35 + 5 * v + ' °C')],
  ['Differenztemperatur', halb('07', 1, false, v => 6 + 2 * v + ' K')], ['Neigung Heizkessel', halb('08', 1, true, v => NEIGUNG[v])],
  ['Speicherladepumpe', bit('10', 2, 0, 'nach Kesseltemperatur', 'sofort')], ['Ohne Beschreibung', bit('11', 2, 1, '', '')],
  ['Warmwasserbereitung', bit('12', 2, 2, 'nach Zeitprogramm', 'unabhängig vom Programm')], ['Nachlauf Speicherladepumpe', bit('13', 2, 3, 'nein', 'ja')], ['Ohne Beschreibung', bit('14', 2, 4, '', '')],
  ['Warmwasser-Vorrang', bit('15', 2, 5, 'nein', 'ja')], ['Pumpenlogik Heizkreis A', bit('16', 2, 6, 'aus', 'ein')], ['Mischerkreis', bit('17', 2, 7, 'automatisch erkannt', 'Fehler melden, wenn er fehlt')],
  ['Fernbedienung WS/RS', bit('20', 3, 0, 'automatisch erkannt', 'Fehler melden, wenn sie fehlt')], ['Ohne Beschreibung', bit('21', 3, 1, '', '')], ['Ohne Beschreibung', bit('22', 3, 2, '', '')],
  ['Warmwasserbereich', bit('23', 3, 3, '32 bis 60 °C', '52 bis 80 °C')], ['Kessel-Anfahrschaltung', bit('24', 3, 4, 'aus', 'ein')], ['Ohne Beschreibung', bit('25', 3, 5, '', '')],
  ['Brenner-Hysterese', bit('26', 3, 6, '4 K', 'umgestellt')], ['Pumpenlogik Heizkreis B', bit('27', 3, 7, 'aus', 'ein')]];
const datum = t => t ? new Date(t * 1000).toLocaleString('de-DE', { dateStyle: 'medium', timeStyle: 'short' }) : 'unbekannter Zeit';
async function ladeCodierung(sichern) {
  try { cod = await hole('/codierung', false, sichern && { sichern: 1 }); if (sichern) toast('Codierung gesichert'); } catch (e) { if (e.antwort) toast(e.message); else offline(e); return; }
  if (!document.activeElement.closest('#codtab')) maleCodierung();
  folgen();
}
const COD_WERK = [0xA8, 0x11, 0x68, 0x80];   // Anlieferungszustand, Diagnoseanleitung S. 4-03
const codZelle = (c, w) => w ? c[1](w) + (c[2](w) ? ' · ' + c[2](w) : '') : '–';
const codAbweichungen = a => a ? CODES.filter(([, c]) => c[1](a) !== c[1](COD_WERK)) : [];
function zeigeWerksvergleich(a) {   // ohne Expertenmodus sichtbar
  const el = $('codwerk'), l = codAbweichungen(a);
  el.hidden = !a;
  if (!a) return;
  el.replaceChildren(...(l.length ? [h('strong', {}, l.length === 1 ? 'Eine Codierung weicht vom Werkszustand laut Anleitung ab:' : `${l.length} Codierungen weichen vom Werkszustand laut Anleitung ab:`),
    h('ul', {}, l.map(([n, c]) => h('li', {}, `${c[0]} ${n}: ${codZelle(c, a)} (ab Werk ${codZelle(c, COD_WERK)})`))),
    h('p', { class: 'leise', style: 'margin:6px 0 0' }, 'Das muss kein Fehler sein: Über die Codierung wird die Regelung an die Anlage angepasst.')]
    : ['Alle Codierungen entsprechen dem Werkszustand laut Anleitung.']));
}
function zeigeRohwerte(a) {
  $('codroh').hidden = !a;
  if (!a) return;
  const name = nr => { const [n, c] = CODES.find(x => x[1][0] === nr); return [n, c]; };
  const ziffer = (nr, wo, byte, oben) => { const [n, c] = name(nr), z = oben ? a[byte] >> 4 : a[byte] & 15; return h('li', {}, `${wo} Ziffer ${z.toString(16).toUpperCase()}${z > 9 ? ' = ' + z : ''}: Codierung ${nr} ${n}, ${c[2](a)}`); };
  const bits = (byte, zehner) => [7, 6, 5, 4, 3, 2, 1, 0].map(b => { const nr = zehner + String(b), [n, c] = name(nr); return h('li', {}, `${a[byte] >> b & 1} = Codierung ${nr} ${n}${c[2](a) ? ': ' + c[2](a) : ''}`); });
  const block = (byte, titel, inhalt) => [h('h3', {}, `Byte ${64 + byte}: ${hex2(a[byte])}` + (a[byte] === COD_WERK[byte] ? ' (wie ab Werk)' : ` (ab Werk ${hex2(COD_WERK[byte])})`)), h('p', { class: 'leise' }, titel), h('ul', {}, inhalt)];
  const bin = byte => a[byte].toString(2).padStart(8, '0').replace(/(....)/, '$1 ');
  $('codrohtext').replaceChildren(
    h('p', {}, 'Die Regelung speichert die Codierungen 05 bis 27 in vier Bytes und sendet sie so beim Einschalten. Die Tabelle oben zeigt dieselben Werte im Klartext. Geschrieben sind die Bytes hexadezimal: Die Ziffern A bis F stehen für 10 bis 15.'),
    ...block(0, 'Jede Ziffer ist ein Zahlenwert: Temperatur = 35 °C + 5 × Wert.', [ziffer('06', 'Erste', 0, true), ziffer('05', 'Zweite', 0, false)]),
    ...block(1, 'Jede Ziffer ist ein Zahlenwert.', [ziffer('08', 'Erste', 1, true), ziffer('07', 'Zweite', 1, false)]),
    ...block(2, `Acht Schalter, binär ${bin(2)}. Von links: 17 bis 10, 1 = Codierung steht auf 01.`, bits(2, '1')),
    ...block(3, `Acht Schalter, binär ${bin(3)}. Von links: 27 bis 20, 1 = Codierung steht auf 01.`, bits(3, '2')),
    h('p', { class: 'leise' }, '„Ohne Beschreibung“: In der Anleitung nicht erklärt, darum hier gesperrt. Die Codierungen 00, 01 und 40 bis 47 sendet die Regelung nicht.'));
}
function maleCodierung() {
  const a = cod.aktuell && cod.aktuell.map(hex), s = cod.sicherung && cod.sicherung.map(hex), werk = COD_WERK;
  const gleich = a && s && a.every((v, i) => v === s[i]);
  $('codtext').textContent = !a ? 'Noch nicht empfangen. Die Regelung sendet ihre Codierung nur beim Einschalten: bitte einmal aus- und wieder einschalten.'
    : `Empfangen am ${datum(cod.stand)}. ` + (!s ? 'Noch keine Sicherung.' : gleich ? `Stimmt mit der Sicherung vom ${datum(cod.gesichert)} überein.` : `Weicht von der Sicherung vom ${datum(cod.gesichert)} ab (markiert).`) + ['', ' Die letzte Änderung ist geschrieben, aber noch nicht bestätigt: bitte die Regelung einmal aus- und einschalten.', ' Die letzte Änderung hat die Regelung bestätigt.', ' Achtung: Die Regelung meldet etwas anderes, als geschrieben wurde.'][cod.pruefung];
  $('cod-sichern').disabled = !a || gleich; $('cod-datei').disabled = !a;
  if (exp && !exp.werte && a) exp.werte = [...a];
  zeigeExperte(a, s);
  zeigeWerksvergleich(a);
  zeigeRohwerte(a);
  const zelle = codZelle;
  $('codtab').replaceChildren(...(a ? [h('tr', {}, ['Code', 'Bedeutung', 'Aktuell', ...(exp ? ['Neu'] : []), 'Sicherung', 'Ab Werk'].map(t => h('th', {}, t))),
    ...CODES.map(([n, c]) => h('tr', { class: exp ? (c[1](a) !== c[1](exp.werte) ? 'anders' : '') : s && c[1](a) !== c[1](s) ? 'anders' : '' }, h('td', {}, c[0]), h('td', {}, n), h('td', {}, zelle(c, a)), exp ? h('td', {}, codFeld(n, c)) : null, h('td', {}, zelle(c, s)), h('td', { class: c[1](a) !== c[1](werk) ? 'abw' : '' }, zelle(c, werk)))),
    h('tr', {}, h('td', {}), h('td', {}, 'Rohwerte Byte 64–67'), h('td', {}, cod.aktuell.join(' ')), exp ? h('td', {}, exp.werte.map(hex2).join(' ')) : null, h('td', {}, cod.sicherung ? cod.sicherung.join(' ') : '–'), h('td', {}, 'A8 11 68 80'))] : []));
  if (st) zeigeSoll();
}
// ---------- Expertenmodus ----------
let exp = null, expT;                     // { token, bis, werte: [4 Bytes] }
const hex2 = v => v.toString(16).toUpperCase().padStart(2, '0');
async function sende(url, par) {
  return hole(url, false, par);
}
function codFeld(name, c) {
  if (name === 'Ohne Beschreibung') return c[1](exp.werte) + ' · gesperrt';
  return h('select', { 'aria-label': `Codierung ${c[0]} neu`, onchange: e => { exp.werte = c[3](exp.werte, +e.target.value); maleCodierung(); $('codtab').querySelector(`[aria-label="Codierung ${c[0]} neu"]`).focus(); } },
    [...Array(c[4]).keys()].map(v => { const w = c[3](exp.werte, v); return h('option', { value: v, selected: c[1](w) === c[1](exp.werte) }, c[1](w) + ' · ' + c[2](w)); }));
}
const laeuft = () => ['oeffnen', 'lesen', 'uhr'].includes(cod.schreiben);
function zeigeExperte(a, s) {
  const el = $('experte'), knopf = (t, f, zweit, aus) => h('button', { class: zweit ? 'zweit' : '', disabled: !!aus, onclick: f }, t);
  if (laeuft()) return el.replaceChildren(h('p', { role: 'status' }, { oeffnen: 'Schreiben: Die Regelung wird vorbereitet …', lesen: `Schreiben: Die Regelung liest die neuen Werte (${cod.gelesen} von 4) …`, uhr: 'Schreiben: Die Schaltuhr bekommt die neuen Werte …' }[cod.schreiben] + ' Das dauert etwa 40 Sekunden. Bitte nichts ausschalten.'));
  const meldung = cod.schreiben === 'fertig' ? h('p', {}, 'Geschrieben. Zur Bestätigung die Regelung einmal aus- und wieder einschalten.') : cod.schreiben === 'fehler' ? h('p', { class: 'fehlertext' }, cod.fehler) : null;
  if (!exp) return el.replaceChildren(...[meldung, h('div', { class: 'knoepfe' }, knopf('Codierung ändern …', anmelden, true, !a), cod.passwort ? knopf('Passwort ändern …', passwortSetzen, true) : null)].filter(Boolean));
  if (!a) return el.replaceChildren(h('div', { class: 'knoepfe' }, knopf('Expertenmodus beenden', abmelden, true)));
  const geaendert = a.some((v, i) => v !== exp.werte[i]);
  el.replaceChildren(...[meldung, h('p', { class: 'hinweis schlecht', style: 'margin:0 0 10px' }, 'Expertenmodus: Falsche Werte können die Anlage stören oder beschädigen. Die Codierung bleibt in der Regelung gespeichert, auch ohne ESP.'),
    h('div', { class: 'knoepfe' }, knopf('Prüfen und schreiben …', schreiben, false, !geaendert), knopf('Sicherung einsetzen', () => { exp.werte = [...s]; maleCodierung(); }, true, !s), knopf('Änderungen verwerfen', () => { exp.werte = [...a]; maleCodierung(); }, true, !geaendert), knopf('Expertenmodus beenden', abmelden, true))].filter(Boolean));
}
const pwFeld = (id, text, auto) => h('div', { class: 'feld', style: 'margin-bottom:10px' }, h('label', { for: id }, text), h('input', { id, type: 'password', autocomplete: auto }));
async function passwortSetzen() {
  const alt = cod.passwort && !cod.neu_ohne_altes;
  return dialog(cod.passwort ? 'Passwort ändern' : 'Passwort festlegen', [h('p', {}, 'Es schützt das Ändern der Codierung und Updates. Mindestens 8 Zeichen. Vergessen? Board kurz stromlos machen, danach lässt es sich 10 Minuten lang neu setzen.'),
    alt ? pwFeld('pw-alt', 'Bisheriges Passwort', 'current-password') : null, pwFeld('pw-neu', 'Neues Passwort', 'new-password'), pwFeld('pw-neu2', 'Neues Passwort wiederholen', 'new-password')].filter(Boolean), 'Speichern', async () => {
    if ($('pw-neu').value !== $('pw-neu2').value) return 'Die beiden neuen Passwörter sind verschieden.';
    try { await sende('/experte', { neu: $('pw-neu').value, alt: alt ? $('pw-alt').value : '' }); cod.passwort = true; toast('Passwort gespeichert'); return ''; } catch (e) { return fehlerText(e); }
  });
}
async function anmelden() {
  if (!cod.passwort && !await passwortSetzen()) return;
  let t;
  if (!await dialog('Expertenmodus', [pwFeld('pw', 'Passwort', 'current-password')], 'Freischalten', async () => {
    try { t = await sende('/experte', { passwort: $('pw').value }); return ''; } catch (e) { return fehlerText(e); }
  })) return;
  exp = { token: t.token, dauer: t.gueltig_s * 1000, werte: cod.aktuell ? cod.aktuell.map(hex) : null };
  freigabeUhr();
  maleCodierung(); zeichnePanel();
}
function freigabeUhr() { clearTimeout(expT); expT = setTimeout(() => { abmelden(); toast('Expertenmodus nach 10 Minuten beendet'); }, exp.dauer); }
function abmelden() { clearTimeout(expT); exp = null; sende('/experte', { ende: 1 }).catch(() => 0); maleCodierung(); if (st) zeichnePanel(); }
async function schreiben() {
  const a = cod.aktuell.map(hex), neu = exp.werte, l = CODES.filter(([, c]) => c[1](a) !== c[1](neu));
  const heiss = (neu[0] >> 4) > 10 || (neu[0] & 15) > 8 || (neu[3] >> 3 & 1) === 1;
  let antwort;
  if (!await dialog('Codierung schreiben?', [h('table', {}, h('tr', {}, ['Code', 'Bisher', 'Neu'].map(t => h('th', {}, t))), l.map(([n, c]) => h('tr', {}, h('td', {}, c[0] + ' ' + n), h('td', {}, c[1](a) + ' · ' + c[2](a)), h('td', {}, c[1](neu) + ' · ' + c[2](neu))))),
    heiss ? h('p', { class: 'fehlertext' }, 'Eine Temperaturgrenze liegt über der Werkseinstellung. Das kann Fußbodenheizung, Rohre oder Kessel beschädigen und zu Verbrühungen führen.') : null,
    h('p', { style: 'margin:12px 0 0' }, 'Die Regelung übernimmt die Werte dauerhaft.')].filter(Boolean), 'Schreiben', async () => {
    try { antwort = await sende('/codieren', { token: exp.token, werte: neu.map(hex2).join('') }); return ''; } catch (e) { return fehlerText(e); }
  })) return;
  abmelden();
  cod = antwort; maleCodierung(); folgen();
}
let folgeT;
function folgen() { clearTimeout(folgeT); if (cod && laeuft()) folgeT = setTimeout(() => ladeCodierung().then(folgen), 1500); }

function datei(name, text, typ) {
  const a = h('a', { href: URL.createObjectURL(new Blob([text], { type: typ })), download: name });
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}
const heute = () => new Date().toLocaleDateString('sv-SE');

// ---------- Buslog ----------
let logZeilen = [], logNr = 0, logPause = false, logLaedt = false;
function maleLog() {
  const f = $('logfilter').value.trim().toLowerCase(), el = $('log'), unten = el.scrollHeight - el.scrollTop - el.clientHeight < 40;
  el.textContent = logZeilen.filter(z => z.toLowerCase().includes(f)).join('\n');
  if (unten) el.scrollTop = el.scrollHeight;
}
async function ladeLog() {
  if (logPause || logLaedt) return;
  logLaedt = true;
  try {
    const r = await hole('/log?seit=' + logNr, true), nr = +r.headers.get('X-Log-Last'), t = await r.text();
    if (nr < logNr) { logZeilen.push('--- ESP neu gestartet ---'); logNr = 0; }
    else { logNr = nr; if (t) { logZeilen.push(...t.trimEnd().split('\n')); logZeilen = logZeilen.slice(-3000); maleLog(); } }
  } catch (e) { offline(e); }
  logLaedt = false;
}

// ---------- Rahmen ----------
const SEITEN = { uebersicht: ['Übersicht', ladeLernen], programme: ['Programme', async () => { if (!cod) await ladeCodierung(); return ladeLernen(); }], verlauf: ['Verlauf', () => { maleVerlauf(); return ladeVerlauf(); }], meldungen: ['Meldungen', () => ladeMeldungen()],
  einstellungen: ['Einstellungen', () => { ladeWlan(); ladeMqtt(); ladeUpdate(); }], codierung: ['Codierung', () => ladeCodierung()], buslog: ['Buslog', ladeLog] };
function zeige(neu, erzwingen) {
  st = neu;
  if (build0 && st.system.build !== build0 && !$('dlg').open) return location.reload();   // andere Firmware: ihre Seite laden
  build0 = build0 || st.system.build;
  $('fwver').textContent = 'v' + st.system.version.split(' ')[0]; document.title = 'Trimatik ' + $('fwver').textContent;
  $('uhrzeit').textContent = st.zeit === '--' ? 'keine Uhrzeit' : st.zeit + ' Uhr';
  const z = $('zahl');
  z.hidden = !st.meldungen_offen; z.textContent = st.meldungen_offen; z.className = 'zahl' + (st.meldung_fehler ? '' : ' mild');
  if (erzwingen) { delete $('kanaele').dataset.s; document.activeElement.blur(); }
  if (seite === 'uebersicht') zeigeUebersicht();
  if (seite === 'einstellungen') zeigeEinstellungen();
  const schl = [st.zeit, st.steuerung, st.progmodus, mischer()].join();   // auch, wenn /lernen vor dem ersten Status da war
  if (seite === 'programme' && lern && $('woche').dataset.s !== schl && !$('p-programme').contains(document.activeElement)) { $('woche').dataset.s = schl; zeigeProgramme(); }
}
function wechsel() {
  const neu = SEITEN[location.hash.slice(1)] ? location.hash.slice(1) : 'uebersicht';
  if (neu !== seite) window.scrollTo(0, 0);
  seite = neu;
  for (const s in SEITEN) { $('p-' + s).hidden = s !== seite; const a = $('n-' + s); if (s === seite) { a.setAttribute('aria-current', 'page'); a.scrollIntoView({ block: 'nearest', inline: 'nearest' }); } else a.removeAttribute('aria-current'); }
  if (st) zeige(st);
  if (SEITEN[seite][1]) SEITEN[seite][1]();
}
let weg = 0;
function offline(e) {
  if (e && e.antwort) { toast(e.message); return; }
  if (!weg) weg = Date.now();
  $('offline').hidden = false;
  $('offline').textContent = 'Board nicht erreichbar seit ' + new Date(weg).toLocaleTimeString('de-DE', { hour: '2-digit', minute: '2-digit' }) + ' Uhr. Die Anzeige ist nicht aktuell. Neuer Versuch läuft.';
}
let laedt = false;
async function ladeStatus() {
  if (laedt) return;
  laedt = true;
  try { const s = await hole('/status.json'); weg = 0; $('offline').hidden = true; zeige(s); } catch (e) { offline(e); }
  laedt = false;
}
for (const s in SEITEN) $('nav').append(h('a', { id: 'n-' + s, href: '#' + s }, SEITEN[s][0], s === 'meldungen' ? h('span', { id: 'zahl', class: 'zahl', hidden: true }) : null));
baueSoll();
$('lernen-ok').onclick = async () => { if (await frage('Wieder der Schaltuhr folgen?', 'Alle gelernten Tage ersetzen die ESP-Programme, auch deine Änderungen. Weitere Tage folgen, sobald sie gelernt sind.', 'Übernehmen') && await setze({ lernen: 'uebernehmen' }, 'Programme übernommen')) ladeLernen(); };
$('lernen-neu').onclick = async () => { if (await frage('Von vorn lernen?', 'Die bisher gelernten Tage gehen verloren. Das Lernen dauert wieder etwa 7 Tage.', 'Verwerfen und neu lernen') && await setze({ lernen: 'zuruecksetzen' }, 'Lernen beginnt neu')) ladeLernen(); };
$('tabelle-an').onclick = () => { tabelle = !tabelle; maleVerlauf(); };
$('alle-ok').onclick = () => ladeMeldungen('quittieren', 0);
$('alle-weg').onclick = () => ladeMeldungen('loeschen', 0);
$('cod-sichern').onclick = async () => { if (!cod.sicherung || await frage('Sicherung ersetzen?', 'Die bisherige Sicherung wird mit der aktuellen Codierung überschrieben.', 'Ersetzen')) ladeCodierung(true); };
// ---------- WLAN ----------
let wl = null, wlS = '';
async function ladeWlan(par) {   // Rückgabe: Fehlertext oder ''
  try { wl = await hole('/wlan', false, par); } catch (e) { return fehlerText(e); }   // offline meldet schon ladeStatus
  maleWlan();
  return '';
}
function maleWlan() {
  const p = wl.probe, k = JSON.stringify([wl.verbunden, wl.ip, wl.netze, p, wl.ap]);
  $('wlantext').textContent = (wl.verbunden !== null ? `Verbunden mit „${wl.verbunden}“, ${wl.ip}, Empfang ${String(wl.rssi).replace('-', '−')} dBm (${wl.rssi >= -67 ? 'gut' : wl.rssi >= -80 ? 'mäßig' : 'schwach'}).` : 'Nicht verbunden.')
    + (p.stand === 'laeuft' ? ` „${p.ssid}“ wird probiert …` : p.stand === 'wartet' ? ' Wird jetzt gespeichert …' : p.stand === 'fehler' ? ` Wechsel zu „${p.ssid}“ gescheitert: ${p.fehler}.` : '');
  if (k === wlS) return;   // nicht unter dem Finger neu aufbauen
  wlS = k;
  const zu = p.stand === 'laeuft';
  $('wlannetze').replaceChildren(...wl.netze.map((n, i) => h('div', { class: 'kanal' }, h('div', {}, h('strong', {}, n), h('div', { class: 'leise' }, [n === wl.verbunden ? 'verbunden' : '', i === 0 && wl.netze.length > 1 ? 'wird zuerst versucht' : ''].filter(Boolean).join(', '))),
    n === wl.verbunden ? null : h('button', { disabled: zu, 'aria-label': `Mit ${n} verbinden`, onclick: () => wechsleWlan(n) }, 'Verbinden'),
    n === wl.verbunden ? null : h('button', { class: 'zweit', disabled: zu, 'aria-label': `${n} löschen`, onclick: async () => { if (await frage('Netz löschen?', `„${n}“ und sein Passwort werden aus dem Board gelöscht.`, 'Löschen')) toast(await ladeWlan({ aktion: 'loeschen', ssid: n }) || 'Netz gelöscht'); } }, 'Löschen'))));
  $('wlan-neu').disabled = zu;
  $('ap-auf').disabled = wl.ap.offen;
  $('aptext').replaceChildren('Findet das Board 3 Minuten lang kein bekanntes Netz, öffnet es das WLAN ', h('strong', {}, wl.ap.name), ' (offen, ohne Passwort). Damit am Handy verbinden und http://192.168.4.1 öffnen. Dort lässt sich nur das WLAN einstellen.', wl.ap.offen ? ' Es ist gerade offen.' : '');
}
const WECHSEL = 'Nach dem Wechsel ist das Board unter dieser Adresse meist nicht mehr erreichbar. Die neue steht im Router unter „trimatik-x4“. Bitte die Seite dort innerhalb von 10 Minuten öffnen, erst dann bleibt es beim neuen Netz. Sonst, oder wenn die Verbindung nicht klappt, kehrt das Board ins bisherige zurück.';
async function wechsleWlan(n) {
  if (await frage(`Mit „${n}“ verbinden?`, WECHSEL, 'Verbinden')) toast(await ladeWlan({ aktion: 'wechseln', ssid: n }) || 'Wechsel läuft');
}
$('wlan-neu').onclick = async () => {
  const sel = h('select', { id: 'wl-liste', onchange: () => { if (sel.value) $('wl-name').value = sel.value; } });
  let offen = true, alt = '';
  const male = () => {
    const s = wl.sucht ? '' : JSON.stringify(wl.gefunden);
    if (s === alt && sel.options.length) return;
    alt = s;
    sel.replaceChildren(h('option', { value: '' }, wl.sucht ? 'Suche läuft …' : (wl.gefunden || []).length ? 'Bitte wählen' : 'Nichts gefunden'), ...(wl.sucht ? [] : wl.gefunden || []).map(x => h('option', { value: x.ssid }, `${x.ssid} (${String(x.rssi).replace('-', '−')} dBm${x.offen ? ', offen' : ''})`)));
  };
  const f = await ladeWlan({ aktion: 'suchen' });
  if (f) return toast(f);
  male();
  (async () => { while (offen) { await new Promise(r => setTimeout(r, 1000)); if (offen && wl.sucht) await ladeWlan(); if (offen) male(); } })();
  const ok = await dialog('Netz hinzufügen', [h('div', { class: 'feld' }, h('label', { for: 'wl-liste' }, 'Gefundene Netze (2,4 GHz)'), sel), h('div', { class: 'feld' }, h('label', { for: 'wl-name' }, 'Netzname'), h('input', { id: 'wl-name', type: 'text', maxlength: 32, autocomplete: 'off', autocapitalize: 'none', spellcheck: 'false' })),
    h('div', { class: 'feld' }, h('label', { for: 'wl-pw' }, 'WLAN-Passwort'), h('input', { id: 'wl-pw', type: 'password', maxlength: 63, autocomplete: 'off' })), h('p', { class: 'leise', style: 'margin-top:10px' }, WECHSEL + ' Das Passwort geht unverschlüsselt durchs jetzige WLAN.')],
    'Verbinden', () => ladeWlan({ aktion: 'verbinden', ssid: $('wl-name').value, passwort: $('wl-pw').value }));
  offen = false;
  if (ok) toast('Wechsel läuft');
};
$('ap-auf').onclick = async () => toast(await ladeWlan({ aktion: 'ap' }) || 'Einrichtungs-WLAN ist 10 Minuten offen');
// ---------- MQTT ----------
let mq = null;
async function ladeMqtt(par) {   // Rückgabe: Fehlertext oder ''
  try { mq = await hole('/mqtt', false, par); } catch (e) { return fehlerText(e); }
  const ziel = `${mq.host}:${mq.port}`;
  $('mqtttext').textContent = { aus: 'Ausgeschaltet.', verbunden: `Verbunden mit ${ziel}, ${mq.gesendet}-mal gesendet.`, verbindet: `Verbindung zu ${ziel} wird aufgebaut …`, fehler: `Keine Verbindung zu ${ziel}: ${mq.fehler}. Neuer Versuch läuft von selbst.` }[mq.stand];
  $('mqtt-ein').textContent = mq.an ? 'Ändern …' : 'Einrichten …';
  $('mqtt-aus').hidden = !mq.an;
  return '';
}
$('mqtt-ein').onclick = async () => {
  const f = await ladeMqtt();
  if (f) return toast(f);
  const feld = (id, text, attr) => h('div', { class: 'feld' }, h('label', { for: id }, text), h('input', { id, type: 'text', maxlength: 64, autocomplete: 'off', autocapitalize: 'none', spellcheck: 'false', ...attr }));
  const ok = await dialog('Home Assistant verbinden', [feld('mq-host', 'Adresse des Brokers (Name oder IP)', { value: mq.host, placeholder: 'homeassistant.local' }), feld('mq-port', 'Port', { value: mq.port, inputmode: 'numeric', maxlength: 5 }),
    feld('mq-name', 'Anmeldename', { value: mq.name }), feld('mq-pw', 'Passwort', { type: 'password', placeholder: mq.passwort_gesetzt ? 'unverändert' : '' }),
    h('p', { class: 'leise', style: 'margin-top:10px' }, 'Name und Passwort gehen unverschlüsselt durchs Heimnetz: am Broker einen eigenen Zugang nur für das Board anlegen.')],
    'Verbinden', () => ladeMqtt({ an: 1, host: $('mq-host').value.trim(), port: $('mq-port').value.trim(), name: $('mq-name').value.trim(), ...($('mq-pw').value || !mq.passwort_gesetzt ? { passwort: $('mq-pw').value } : {}) }));
  if (ok) toast('Gespeichert');
};
$('mqtt-aus').onclick = async () => toast(await ladeMqtt({ an: 0, host: mq.host, port: mq.port, name: mq.name }) || 'MQTT ausgeschaltet');
// ---------- Rückfall-Check: Was ändert sich, wenn die Original-Regelung übernimmt? ----------
function abweichungen() {   // [Anweisung, …]; leer = nichts
  const l = [], p = st.panel, esp = st.esp_soll;
  if (espSchalter()) {
    if (!p.gueltig) l.push('Die Knöpfe am Panel sind gerade nicht lesbar: bitte selbst vergleichen.');
    else {
      SCHALTER.forEach((n, i) => { if (p.s[i] !== esp.s[i]) l.push(`${n} (S${i + 1}) am Panel auf ${schalterText(i, esp.s[i])} stellen, steht auf ${schalterText(i, p.s[i])}.`); });
      ['Heizkreispumpe', 'Mischerkreispumpe'].forEach((n, i) => { const b = 2 << i; if ((i === 0 || mischer()) && (p.pumpen ^ esp.pumpen) & b) l.push(`${n} am Panel auf ${esp.pumpen & b ? 'Abschalt' : 'Automatik'} stellen.`); });
    }
  }
  if (espKanaele()) {
    const u = st.uhr['45'] === undefined ? null : hex(st.uhr['45']), k = hex(st.cpu_sieht.kanal);
    if (u === null) l.push('Die Schaltuhr antwortet nicht: ihre Programme bitte selbst prüfen.');
    else KANAELE.forEach(([n, m]) => { if ((m !== 0x22 || mischer()) && !(u & m) !== !(k & m)) l.push(`${n}: jetzt ${k & m ? 'ein' : 'aus'}, nach der Schaltuhr ${u & m ? 'ein' : 'aus'}.`); });
  }
  return l;
}
function rueckfallListe() {
  if (!st.steuerung) return [h('p', {}, 'Der ESP liest nur mit. An der Heizung ändert sich nichts.')];
  const l = abweichungen(), n = lern ? lern.tage.filter(t => t.bekannt && !t.unklar).length : 0;
  return [l.length ? h('p', {}, 'Dann gelten Panel und Schaltuhr. Diese Unterschiede vorher angleichen, die Liste aktualisiert sich:') : h('p', {}, 'Dann gelten Panel und Schaltuhr. Im Moment stimmen sie mit dem ESP überein.'),
    l.length ? h('ul', { id: 'rf-liste' }, l.map(x => h('li', {}, x))) : null,
    espKanaele() ? h('p', { class: 'leise' }, `Verglichen ist nur der jetzige Zustand. Die Zeiten in der Schaltuhr kann der ESP nicht lesen (${n} von 7 Tagen gelernt): bitte dort nachsehen.` + (st.progmodus === 'Erweitert' ? ' Zeiträume über Mitternacht oder mehr als 4 am Tag kann die Schaltuhr nicht.' : '') + ' Von Hand geschaltete Kanäle gehen verloren.') : null,
    espSchalter() && lern && sonder().some(e => e.an) ? h('p', { class: 'leise' }, 'Die abweichenden Einstellwerte (Seite „Programme“) kann das Panel nicht: Dann gilt durchgehend die Stellung der Knöpfe.') : null].filter(Boolean);
}
async function frageRueckfall(titel, oben, ok, pruefen) {
  if (st.steuerung) await ladeLernen();
  return frageLive(titel, oben, rueckfallListe, ok, pruefen);
}
async function frageLive(titel, oben, liste, ok, pruefen) {   // liste() wird jede Sekunde neu gefragt
  const feld = h('div', {}, liste());
  let alt = feld.textContent;
  const t = setInterval(() => { const neu = liste(), s = neu.map(e => e.textContent).join(''); if (s !== alt) { alt = s; feld.replaceChildren(...neu); } }, 1000);
  const r = await dialog(titel, [...oben.map(x => h('p', {}, x)), feld], ok, pruefen);
  clearInterval(t);
  return r;
}
// Umstellen auf einen ESP-Betrieb: zeigt vorher, welche Werte gelten werden
async function frageUebernahme(w, t) {
  const schalter = (w === 1 || w === 3) && !espSchalter(), kanaele = (w === 1 || w === 2) && !espKanaele();
  if (kanaele) await ladeLernen();
  const gelernt = kanaele && lern && lern.vollstaendig && JSON.stringify(lern.gelernt) !== JSON.stringify(lern.esp);
  const haken = h('input', { type: 'checkbox', id: 'ue-lernen', checked: true });
  const oben = kanaele ? [gelernt ? h('label', { for: 'ue-lernen' }, haken, ' Die gelernten Zeiten der Schaltuhr als ESP-Programme übernehmen')
    : lern && lern.vollstaendig ? 'Zeitprogramme: Die ESP-Programme entsprechen den gelernten Zeiten der Schaltuhr.'
      : `Zeitprogramme: Es gelten die ESP-Programme auf der Seite „Programme“, nicht die Zeiten der Schaltuhr. Die kann der ESP nur durch Beobachten lernen (${lern ? lern.tage.filter(x => x.bekannt && !x.unklar).length : 0} von 7 Tagen). Bitte vorher vergleichen.`] : [];
  const liste = () => {
    if (!schalter) return [];
    const p = st.panel;
    if (!p.gueltig || p.s[3] > 5) return [h('p', { class: 'fehlertext' }, p.gueltig ? 'Die Programmwahl am Panel steht auf Diagnose: Es würden die zuletzt im ESP gespeicherten Einstellwerte gelten.' : 'Die Knöpfe am Panel sind gerade nicht lesbar: Es würden die zuletzt im ESP gespeicherten Einstellwerte gelten.'),
      h('ul', { id: 'ue-liste' }, SCHALTER.map((n, i) => h('li', {}, `${n}: ${schalterText(i, st.esp_soll.s[i])}`)))];
    const pumpen = [['Heizkreispumpe', 2], ['Mischerkreispumpe', 4]].filter(([, b]) => b === 2 || mischer());
    return [h('p', {}, 'Der ESP übernimmt die jetzigen Einstellungen vom Panel:'),
      h('ul', { id: 'ue-liste' }, SCHALTER.map((n, i) => h('li', {}, `${n}: ${schalterText(i, p.s[i])}`)), pumpen.map(([n, b]) => h('li', {}, `${n}: ${p.pumpen & b ? 'Abschalt' : 'Automatik'}`)))];
  };
  if (!await frageLive(t + '?', oben, liste, 'Umstellen')) return;
  await setze({ steuerung: w, ...(gelernt && haken.checked ? { lernen: 'uebernehmen' } : {}) }, t);
  if (kanaele) ladeLernen();
}
// ---------- Firmware-Update ----------
const KOPF = 256, STUECK = 32768;
let up = null, upSendet = false, build0 = '';
async function ladeUpdate() {
  if (upSendet) return;
  try { up = await hole('/update'); } catch (e) { return; }   // offline meldet ladeStatus
  maleUpdate();
}
function maleUpdate() {
  const s = up.stand, mb = x => (x / 1048576).toLocaleString('de-DE', { minimumFractionDigits: 1, maximumFractionDigits: 1 });
  $('fwtext').textContent = `Es läuft Version ${up.laufend}. ` + (s === 'empfang' ? `Version ${up.version} wird übertragen: ${mb(up.empfangen)} von ${mb(up.groesse)} MB.` + (upSendet ? '' : ' Die Übertragung ist unterbrochen.')
    : s === 'bereit' ? `Version ${up.version} ist übertragen und geprüft.` : s === 'schreibt' ? `Version ${up.version} wird installiert. Bitte nichts ausschalten.` : s === 'fehler' ? up.fehler + '.'
      : up.probe ? `Sie ist auf Probe: Diese Seite bitte offen lassen, nach 3 Minuten gilt die Version als bestätigt. Sonst kehrt in ${Math.ceil(up.probe_rest_s / 60)} min die alte zurück.` : '');
  const b = $('fwbalken'); b.hidden = s !== 'empfang' && s !== 'schreibt'; b.value = up.groesse ? 100 * (s === 'schreibt' ? up.geschrieben : up.empfangen) / up.groesse : 0;
  $('fw-datei').disabled = upSendet || up.probe || s === 'schreibt'; $('fw-rein').hidden = s !== 'bereit'; $('fw-weg').hidden = upSendet || !['bereit', 'empfang', 'fehler'].includes(s);
}
async function expertenToken() {
  if (exp) return true;
  if (!cod) await ladeCodierung();
  if (cod) await anmelden();
  return !!exp;
}
async function sendeStueck(datei, ab, n) {
  const r = await fetch('/update_teil', { method: 'POST', headers: { 'Content-Type': 'application/octet-stream', 'X-Offset': ab, 'X-Token': exp.token }, body: datei.slice(ab, ab + n), cache: 'no-store', signal: AbortSignal.timeout(30000) });
  if (!r.ok) throw Object.assign(new Error(await r.text()), { antwort: true });
  return r.json();
}
async function uebertrage(datei) {
  const anfang = new Uint8Array(await datei.slice(0, 4).arrayBuffer());
  if (datei.size <= KOPF || String.fromCharCode(...anfang) !== 'X4FW') return toast('Das ist keine Update-Datei (.x4fw).');
  if (!await expertenToken()) return;
  upSendet = true;
  let fehler = 0;
  try {
    up = await sendeStueck(datei, 0, KOPF);
    while (up.stand === 'empfang') {
      maleUpdate();
      if (!exp) throw Object.assign(new Error('Expertenmodus beendet, Übertragung abgebrochen'), { antwort: true });
      const vor = up.empfangen;
      try {
        up = await sendeStueck(datei, vor, STUECK);
        if (up.empfangen > vor) fehler = 0; else fehler++;
      } catch (e) {
        if (e.antwort) throw e;
        fehler++;
        await new Promise(r => setTimeout(r, 1000));
        try { up = await hole('/update'); } catch (x) { /* nächster Versuch */ }
      }
      if (fehler > 20) throw Object.assign(new Error('Verbindung zu schlecht, Übertragung abgebrochen'), { antwort: true });
      freigabeUhr();
    }
  } catch (e) { toast(fehlerText(e)); }
  upSendet = false;
  await ladeUpdate();
  if (up && up.stand === 'bereit') installiere();
}
const nummer = v => (v.match(/^\d+(\.\d+)*/) || ['0'])[0].split('.').map(Number);
function aelter(a, b) { const x = nummer(a), y = nummer(b); for (let i = 0; i < 4; i++) { const d = (x[i] || 0) - (y[i] || 0); if (d) return d < 0; } return false; }
async function installiere() {
  if (!await expertenToken()) return;
  const oben = [`Bisher läuft ${up.laufend}.` + (aelter(up.version, up.laufend) ? ' Achtung: Die Datei ist ÄLTER.' : ''), 'Das Installieren dauert etwa eine Minute. Danach ist die neue Version auf Probe: Diese Seite mindestens 3 Minuten offen lassen. Meldet sie sich nicht, startet nach 12 Minuten wieder die alte.',
    'Bis zum Ende der Probezeit arbeitet die Original-Regelung, nach einem Fehlschlag unter Umständen dauerhaft.'];
  if (!await frageRueckfall(`Version ${up.version} installieren?`, oben, 'Installieren', async () => {
    try { up = await sende('/update', { aktion: 'installieren', token: exp ? exp.token : '' }); return ''; } catch (e) { return fehlerText(e); }
  })) return;
  maleUpdate();
}
$('fw-datei').onclick = () => $('fw-wahl').click();
$('fw-wahl').onchange = ev => { const f = ev.target.files[0]; ev.target.value = ''; if (f) uebertrage(f); };
$('fw-rein').onclick = installiere;
$('fw-weg').onclick = async () => { if (!await expertenToken()) return; try { up = await sende('/update', { aktion: 'verwerfen', token: exp.token }); maleUpdate(); } catch (e) { toast(fehlerText(e)); } };
// ---------- Einstellungen als Datei ----------
$('sich-datei').onclick = async () => {
  try {
    const [l, c, s] = [await hole('/lernen'), await hole('/codierung'), await hole('/status.json')];
    const esp = s.steuerung === 1 || s.steuerung === 3, soll = esp ? s.esp_soll : s.panel;   // steuert der ESP die Schalter nicht, gilt das Panel
    if (!esp && !s.panel.gueltig) return toast('Die Stellungen am Panel sind gerade nicht lesbar. Bitte gleich noch einmal versuchen.');
    const schalter = [...soll.s];
    if (schalter[3] > 5) return toast('Bitte zuerst die Diagnose beenden (S4).');
    datei(`trimatik_einstellungen_${heute()}.json`, JSON.stringify({ art: 'trimatik-x4-einstellungen', version: 1, datum: heute(), progmodus: s.progmodus, programme: l.esp, sonder: l.sonder, schalter, pumpen: soll.pumpen & 6, codierung_nur_info: c.aktuell }, null, 1), 'application/json');
  } catch (e) { toast(fehlerText(e)); }
};
// Erst alles prüfen, dann senden. '' = in Ordnung
function pruefeSicherung(d) {
  if (!d || d.art !== 'trimatik-x4-einstellungen') return 'Das ist keine Sicherungsdatei der Einstellungen.';
  if (d.version !== 1) return 'Diese Dateiversion kennt die Seite nicht.';
  const orig = d.progmodus === 'Original';
  const zeitOk = x => typeof x === 'string' && /^\d\d:\d\d-\d\d:\d\d$/.test(x) && (([a, b]) => !isNaN(a) && !isNaN(b) && a !== b && !(orig && a > b))(lies(x));
  const liste = (l, n, f) => Array.isArray(l) && l.length === n && l.every(f);
  if (!orig && d.progmodus !== 'Erweitert' || !liste(d.programme, 4, k => liste(k, 7, t => Array.isArray(t) && t.length <= (orig ? 4 : 10) && t.every(zeitOk)))) return 'Die Zeitprogramme in der Datei sind beschädigt.';
  if (!liste(d.schalter, 6, (v, i) => Number.isInteger(v) && v >= 0 && v <= (i === 3 ? 5 : 15)) || ![0, 2, 4, 6].includes(d.pumpen)) return 'Die Schalterstellungen in der Datei sind beschädigt.';
  // fehlt in Sicherungen vor 1.4
  if (d.sonder !== undefined && !(Array.isArray(d.sonder) && d.sonder.length <= 8 && d.sonder.every(x => typeof x === 'string' && /^[01],[123],(\d|1[0-5]),[1-7]{1,7},\d\d:\d\d-\d\d:\d\d$/.test(x) && (([a, b]) => !isNaN(a) && !isNaN(b) && a !== b && a < 1440)(lies(x.split(',')[4])))) ) return 'Die Abweichungen in der Datei sind beschädigt.';
  return '';
}
async function spieleEin(d) {
  const mitSchaltern = espSchalter();
  if (!await frage('Einstellungen einspielen?', `Sicherung vom ${d.datum}: Die jetzigen Zeitprogramme im ESP werden ersetzt${d.sonder ? ', ebenso die abweichenden Einstellwerte' : ''}. ` + (mitSchaltern ? 'Auch die Schalterstellungen gelten danach sofort.' : 'Die Schalter bleiben unverändert, weil der ESP sie gerade nicht steuert.') + ' Die Codierung wird nicht geändert.', 'Einspielen')) return;
  try {
    await hole('/set', false, { progmodus: 'erweitert' });   // nimmt jede Tagesgruppe an, der gesicherte Modus folgt am Schluss
    for (let k = 0; k < 4; k++) {
      const gruppen = {};
      d.programme[k].forEach((t, i) => (gruppen[t.join(',')] = gruppen[t.join(',')] || []).push(i + 1));
      for (const [zeiten, tage] of Object.entries(gruppen)) await hole('/set', false, { prog: k, tage: tage.join(''), zeiten });
    }
    if (d.sonder) await hole('/set', false, { sonder: d.sonder.join(';') });
    if (d.progmodus === 'Original') await hole('/set', false, { progmodus: 'original' });
    if (mitSchaltern) await hole('/set', false, { ...Object.fromEntries(d.schalter.map((v, i) => ['s' + (i + 1), v])), pumpen: d.pumpen.toString(16) });
    const l = await hole('/lernen');
    toast(JSON.stringify(l.esp) === JSON.stringify(d.programme) && (!d.sonder || JSON.stringify(l.sonder) === JSON.stringify(d.sonder)) ? 'Einstellungen eingespielt und geprüft' : 'Eingespielt, aber die Programme weichen ab. Bitte prüfen.');
  } catch (e) { toast('Nicht vollständig eingespielt: ' + fehlerText(e)); }
  ladeLernen(); ladeStatus();
}
$('sich-laden').onclick = () => $('sich-wahl').click();
$('sich-wahl').onchange = async ev => {
  const f = ev.target.files[0];
  if (!f) return;
  let d = null;
  try { if (f.size < 100000) d = JSON.parse(await f.text()); } catch (e) { /* unten gemeldet */ }
  ev.target.value = '';
  const fehler = pruefeSicherung(d);
  if (fehler) toast(fehler); else spieleEin(d);
};
$('cod-datei').onclick = () => datei(`codierung_${heute()}.json`, JSON.stringify({ bytes_64_67: cod.aktuell, empfangen: datum(cod.stand), codes: Object.fromEntries(CODES.map(([, c]) => [c[0], c[1](cod.aktuell.map(hex))])) }, null, 1), 'application/json');
$('logfilter').oninput = maleLog;
$('logpause').onclick = () => { logPause = !logPause; $('logpause').setAttribute('aria-pressed', String(logPause)); $('logpause').textContent = logPause ? 'Fortsetzen' : 'Anhalten'; ladeLog(); };
$('logdatei').onclick = () => datei(`buslog_${heute()}.txt`, logZeilen.join('\n') + '\n', 'text/plain');
addEventListener('hashchange', wechsel);
let gr; addEventListener('resize', () => { clearTimeout(gr); gr = setTimeout(() => seite === 'verlauf' && maleVerlauf(), 150); });
document.addEventListener('visibilitychange', () => { if (!document.hidden) ladeStatus(); });
let takt = 0;
setInterval(() => {
  if (document.hidden) return;
  ladeStatus();
  if (seite === 'buslog') ladeLog();
  if (seite === 'einstellungen') { ladeWlan(); ladeMqtt(); ladeUpdate(); }
  if (++takt % 20 === 0) { if (seite === 'verlauf') ladeVerlauf(); if (seite === 'meldungen') ladeMeldungen(); }
}, 3000);
