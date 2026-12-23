// Bedienung am gezeichneten Bedienfeld wie am Original (Betriebsanleitung S. 12-15).
//   Maus: linke Taste dreht nach links, rechte nach rechts; Tastatur: Pfeile.
//   Touch: Antippen wählt nur aus (Fehltipp verstellt nichts), eingestellt wird mit − und + in der Leiste unter dem Bedienfeld.
//   Schaltuhr: Am Original hält man eine Taste und dreht. Hier bleibt die Taste nach dem Anklicken gedrückt, bis man sie wieder
//   anklickt, eine andere drückt oder 6 s nichts tut (= loslassen, dann wird gespeichert).
const PANEL_WARTEN = 900, TASTE_HALTEN = 6000, AUSWAHL_HALTEN = 180000, SCHRITT = 10;
const gedreht = {};                       // S1..S6: noch nicht gesendete Stellungen
let tippen = matchMedia('(pointer: coarse)').matches;   // zuletzt mit dem Finger bedient
let gewaehlt = null;                      // Touch: 's0'..'s5', 'pump_a', 'pump_b'
let drehT, tasteT, auswahlT, panelText = '', drehWinkel = 0;
const U = { modus: 'normal', k: 0, slot: [1, 1, 1, 1], tag: null, sensor: 0, entwurf: null };   // tag: 0 = alle, 1..7, null = automatisch

function sag(t) { panelText = t; $('bf-text').textContent = t; }

// ---------- Drehknöpfe S1-S6, Heizkreisschalter ----------
function dreheSchalter(i, d) {
  if (!st) return;
  if (!espSchalter()) return sag('Es gelten die Knöpfe an der Anlage. Drehen geht hier erst, wenn der ESP die Einstellwerte steuert (Einstellungen).');
  const alt = i in gedreht ? gedreht[i] : st.esp_soll.s[i], neu = Math.max(0, Math.min(i === 3 && !exp ? 5 : 15, alt + d));   // S4: Diagnosestellungen nur im Expertenmodus
  if (neu === alt) return sag(`${SCHALTER[i]}: ${schalterText(i, alt)}${i === 3 && !exp ? '. Die Diagnosestellungen 1 bis 10 gibt es nur im Expertenmodus.' : ' (Anschlag)'}`);
  gedreht[i] = neu;
  sag(`${SCHALTER[i]}: ${schalterText(i, neu)}`);
  zeichnePanel();
  clearTimeout(drehT);                    // erst senden, wenn der Knopf steht: Zwischenstellungen sollen nicht wirken
  drehT = setTimeout(sendeSchalter, PANEL_WARTEN);
}
async function sendeSchalter() {
  if (gedreht[3] >= 6 && !await diagnoseFreigeben()) { delete gedreht[3]; sag('Diagnose nicht eingestellt.'); zeichnePanel(); if (!Object.keys(gedreht).length) return; }
  const g = { ...gedreht }, par = Object.fromEntries(Object.entries(g).map(([i, v]) => ['s' + (+i + 1), v]));
  const ok = await setzeSchalter(par);
  for (const i in g) if (gedreht[i] === g[i]) delete gedreht[i];
  if (!ok) sag('Nicht übernommen. Es gilt die angezeigte Stellung.');
  else if (!Object.keys(gedreht).length) sag(Object.keys(g).map(i => `${SCHALTER[i]}: ${schalterText(+i, st.esp_soll.s[i])} übernommen${abweichend(i) !== null ? `, zurzeit gilt aber die Abweichung ${schalterText(+i, abweichend(i))}` : ''}`).join(', '));
  zeichnePanel();
}
async function schaltePumpe(p) {
  if (!st) return;
  if (!espSchalter()) return sag('Es gelten die Schalter an der Anlage.');
  if (p === 1 && !mischer()) return sag('Heizkreis B (Mischerkreis) ist an dieser Anlage nicht vorhanden.');
  const neu = st.esp_soll.pumpen ^ (2 << p);
  if (await setze({ pumpen: neu.toString(16) })) sag(`Heizkreis ${'AB'[p]}: ${neu & (2 << p) ? 'Abschaltbetrieb' : 'Automatik'}`);
}

// ---------- Schaltuhr ----------
const tagesListe = t => t === 0 ? [0, 1, 2, 3, 4, 5, 6] : [t - 1];
// Gilt die echte Schaltuhr, zeigt das Bedienfeld nur, was der ESP an ihr gesehen hat, nie die (dann unwirksamen) ESP-Programme
const uhrProg = k => espKanaele() ? lern.esp[k] : lern.beobachtet[k];
const tagIndex = t => { const j = jetztMin(); return t ? t - 1 : j ? j.tag : 0; };
const gleicheTage = k => uhrProg(k).every((d, i) => (espKanaele() || lern.tage[i].bekannt) && d.join() === uhrProg(k)[0].join());
function uhrTag(k) {   // ohne Auswahl: alle Tage, wenn sie gleich sind, sonst heute
  if (U.tag !== null) return U.tag;
  const j = jetztMin();
  return gleicheTage(k) ? 0 : (j ? j.tag + 1 : 1);
}
const quelle = (k, t) => uhrProg(k)[tagIndex(t)];
const passt = (k, t) => !uhrGrenze(quelle(k, t).map(lies));
function zeitraeume(k, t) {               // 4 Plätze [ein, aus], null = --:--
  if (U.entwurf && U.entwurf.k === k && U.entwurf.t === t) return U.entwurf.z;
  const z = quelle(k, t).map(x => lies(x).map(v => isNaN(v) ? null : v)).slice(0, 4);   // "?" = noch nicht gesehen
  while (z.length < 4) z.push([null, null]);
  return z;
}
const tagText = t => t === 0 ? 'alle Tage' : TAGE[t - 1];
const zeitText = v => v === null ? '--:--' : uhr(v);
const uhrKopf = () => `${KANAELE[U.k][0]}, ${tagText(uhrTag(U.k))}, Zeitraum ${U.slot[U.k]}`;
function uhrText() {
  const k = U.k, t = uhrTag(k);
  if ((U.modus === 'rot' || U.modus === 'blau') && !espKanaele()) {
    const d = tagIndex(t), g = lern.tage[d], f = quelle(k, t)[U.slot[k] - 1], v = zeitraeume(k, t)[U.slot[k] - 1][U.modus === 'rot' ? 0 : 1], u = st.uhr['45'];
    const was = U.modus === 'rot' ? 'ein' : 'aus';
    sag(`${KANAELE[k][0]}, ${tagText(t)}, Zeitraum ${U.slot[k]}: ` + (v !== null ? `${was} um ${zeitText(v)}.` : f ? `Wann die Schaltuhr ${was}schaltet, hat der ESP noch nicht gesehen.` : g.bekannt ? 'kein Programm an der Schaltuhr.' : 'bisher nichts gesehen.')
      + (g.bekannt ? '' : ` Vom ${TAGE[d]} sind ${g.gesehen} % beobachtet.`) + (u === undefined ? '' : ` Jetzt ist der Kanal ${hex(u) & KANAELE[k][1] ? 'ein' : 'aus'}.`));
  } else if (U.modus === 'rot' || U.modus === 'blau') {
    const v = zeitraeume(k, t)[U.slot[k] - 1][U.modus === 'rot' ? 0 : 1];
    sag(`${uhrKopf()}: ${U.modus === 'rot' ? 'ein' : 'aus'} um ${zeitText(v)}. ` + (!passt(k, t) ? `Das Programm kann die Schaltuhr nicht (${uhrGrenze(quelle(k, t).map(lies))}). Alle Zeiten: ${quelle(k, t).map(x => x.replace('-', '–')).join(', ')}. Ändern unter „Programme“.`
      : !espKanaele() ? 'Nur Anzeige: Zurzeit gilt die Schaltuhr an der Anlage.' : tippen ? 'Mit − und + ändern, „Fertig“ speichert.' : 'Am Drehknopf ändern, Taste noch einmal drücken zum Speichern.' + (t === 0 && !gleicheTage(k) ? ' Achtung: Die Tage sind verschieden, gespeichert wird für alle.' : '')));
  } else if (U.modus === 'wahl') sag(`${KANAELE[k][0]}: Zeitraum ${U.slot[k]} gewählt. Mit ${tippen ? '− und +' : 'dem Drehknopf'} 1 bis 4 wählen, dann ${tippen ? '„Ein“ oder „Aus“' : 'rot oder blau'} drücken.`);
  else if (U.modus === 'tag') sag(`Schaltzeiten für: ${tagText(U.tag)}. ${tippen ? 'Mit − und +' : 'Am Drehknopf'} ändern, dann rot oder blau drücken.`);
  else if (U.modus === 'uhr') sag(st.zeit === '--' ? 'Der ESP hat noch keine Uhrzeit.' : `Uhrzeit des ESP: ${st.zeit} Uhr.`);
}
function taste(modus, k = U.k) {
  if (!st || !lern) return;
  const war = U.modus === modus && (U.k === k || !['rot', 'blau', 'wahl'].includes(modus));
  gewaehlt = null;
  loslassen();
  if (war) return;
  if (k === 1 && !mischer() && ['rot', 'blau', 'wahl'].includes(modus)) return sag('Kanal 2 (Mischerkreis) ist an dieser Anlage nicht vorhanden.');
  U.modus = modus; U.k = k;
  if (modus === 'tag' && U.tag === null) U.tag = 0;
  if (modus === 'frage') { U.sensor = 0; }
  uhrText(); zeichnePanel(); halten();
}
function halten() {
  clearTimeout(tasteT); clearTimeout(auswahlT);
  tasteT = setTimeout(loslassen, U.modus === 'frage' ? 30000 : tippen ? 15000 : TASTE_HALTEN);
  auswahlT = setTimeout(() => { U.tag = null; U.slot = [1, 1, 1, 1]; U.entwurf = null; zeichnePanel(); }, AUSWAHL_HALTEN);   // wie am Original nach 3 min
}
function loslassen() {
  clearTimeout(tasteT);
  const m = U.modus;
  U.modus = 'normal';
  if ((m === 'rot' || m === 'blau') && U.entwurf && U.entwurf.neu) speichereZeitraum();
  else if (m !== 'normal') sag('');
  zeichnePanel();
}
async function speichereZeitraum() {
  const e = U.entwurf, [an, ab] = e.z[U.slot[e.k] - 1];
  for (const [i, [ein, aus]] of e.z.entries()) {   // gesendet werden alle vier, also auch alle prüfen
    if ((ein === null) !== (aus === null)) return sag(`${KANAELE[e.k][0]}, Zeitraum ${i + 1}: Es fehlt noch die ${ein === null ? 'Einschaltzeit (rote' : 'Ausschaltzeit (blaue'} Taste). Bis dahin ist nichts gespeichert.`);
    if (ein !== null && aus <= ein) return sag(`Nicht gespeichert: Zeitraum ${i + 1}, „aus“ (${uhr(aus)}) muss nach „ein“ (${uhr(ein)}) liegen.`);
  }
  e.neu = false;
  if (e.t === 0 && !gleicheTage(e.k) && !await frage('Für alle Tage speichern?', 'Die Wochentage haben bisher verschiedene Schaltzeiten. Sie werden alle durch die angezeigten ersetzt.', 'Für alle speichern')) {
    U.entwurf = null; sag('Nicht gespeichert.'); return zeichnePanel();
  }
  const zeiten = e.z.filter(x => x[0] !== null && x[1] !== null).map(x => uhr(x[0]) + '-' + uhr(x[1])).join(',');
  const ok = await setze({ prog: e.k, tage: tagesListe(e.t).map(d => d + 1).join(''), zeiten });
  if (U.entwurf === e) U.entwurf = null;
  await ladeLernen();
  sag(ok ? `${KANAELE[e.k][0]}, ${tagText(e.t)}: ` + (an === null ? 'Zeitraum gelöscht.' : `${uhr(an)} bis ${uhr(ab)} gespeichert.`) : 'Nicht gespeichert.');
}
function dreheUhr(d, schritt = SCHRITT) {
  if (!st || !lern) return;
  drehWinkel += d * 24;
  const k = U.k;
  if (U.modus === 'rot' || U.modus === 'blau') {
    const t = uhrTag(k);
    if (espKanaele() && passt(k, t)) {
      const n = U.modus === 'rot' ? 0 : 1, max = n ? 1440 : 1430, z = zeitraeume(k, t).map(x => [...x]), v = z[U.slot[k] - 1][n];
      z[U.slot[k] - 1][n] = v === null ? (d > 0 ? 0 : null) : d < 0 && v === 0 ? null : Math.max(0, Math.min(max, d > 0 ? (Math.floor(v / schritt) + 1) * schritt : (Math.ceil(v / schritt) - 1) * schritt));
      U.entwurf = { k, t, z, neu: true };
    }
  } else if (U.modus === 'wahl') U.slot[k] = Math.max(1, Math.min(4, U.slot[k] + d));
  else if (U.modus === 'tag') U.tag = (U.tag + d + 8) % 8;
  else if (U.modus === 'frage') { const n = sensoren().length; U.sensor = (U.sensor + d + n) % n; }
  else if (U.modus === 'uhr') { zeichnePanel(); return sag('Die Uhrzeit stellt sich selbst. Stellen von Hand folgt in einer späteren Version.'); }
  else { zeichnePanel(); return sag('Erst eine Taste der Schaltuhr drücken, dann drehen.'); }
  uhrText(); zeichnePanel(); halten();
}
function sensoren() {   // Kennziffern wie am Original
  return [['1', 'Außen', '31'], ['2', 'Vorlauf Mischer', '32'], ['3', 'Kessel', '33'], ['5', 'Warmwasser', '35'], ['7', 'Raum', '37']].map(([nr, name, a]) => {
    const v = cpu(a);
    return [nr, name, v === null || v === 0xFF ? null : a === '31' ? Math.round((v > 127 ? v - 256 : v) / 4) : Math.ceil(v / 2)];
  }).filter(x => x[2] !== null || x[0] === '3');
}
async function werkseinstellung() {
  if (!st || !lern) return;
  loslassen();
  if (!espKanaele()) return sag('Zurzeit gilt die Schaltuhr an der Anlage.');
  if (!await frage('Schaltzeiten zurücksetzen?', 'Alle Kanäle laufen danach an allen Tagen von 06:00 bis 22:00. Die jetzigen Programme im ESP gehen verloren.', 'Zurücksetzen')) return;
  let ok = true;
  for (let k = 0; k < 4 && ok; k++) ok = await setze({ prog: k, tage: '1234567', zeiten: '06:00-22:00' });
  U.entwurf = null; U.tag = null; U.slot = [1, 1, 1, 1];
  await ladeLernen();
  sag(ok ? 'Werkseinstellung: alle Kanäle täglich 06:00 bis 22:00.' : 'Zurücksetzen nicht vollständig. Bitte die Programme prüfen.');
}

// ---------- Touch: auswählen, dann mit der Leiste einstellen ----------
function waehle(was) {
  if (!st) return;
  const neu = gewaehlt === was ? null : was;
  if (U.modus !== 'normal') loslassen();
  gewaehlt = null;
  if (neu && !espSchalter()) sag('Es gelten die Knöpfe und Schalter an der Anlage. Ändern geht hier erst, wenn der ESP die Einstellwerte steuert (Einstellungen).');
  else if (neu === 'pump_b' && !mischer()) sag('Heizkreis B (Mischerkreis) ist an dieser Anlage nicht vorhanden.');
  else { gewaehlt = neu; sag(''); }
  zeichnePanel();
}
function leisteDrehen(d, schritt) {
  if (gewaehlt) { if (gewaehlt[0] === 's') dreheSchalter(+gewaehlt[1], d); } else if (U.modus !== 'normal') dreheUhr(d, schritt);
}
function zeichneLeiste(z) {
  if (gewaehlt && !espSchalter()) gewaehlt = null;
  const m = U.modus, kanal = ['rot', 'blau', 'wahl'].includes(m), zeige = tippen && (gewaehlt || m !== 'normal');
  $('bf-leiste').hidden = !zeige;
  if (!zeige) return;
  let name, wert;
  const pumpe = gewaehlt && gewaehlt[0] === 'p';
  if (pumpe) { const p = gewaehlt === 'pump_a' ? 0 : 1; name = 'Heizkreis ' + 'AB'[p]; wert = z.pumpen & (2 << p) ? 'Abschaltbetrieb' : 'Automatik'; }
  else if (gewaehlt) { const i = +gewaehlt[1]; name = SCHALTER[i]; wert = schalterText(i, z.s[i]); }
  else if (m === 'wahl') { name = KANAELE[U.k][0]; wert = 'Zeitraum ' + U.slot[U.k]; }
  else if (kanal) { name = uhrKopf(); wert = (m === 'rot' ? 'ein ' : 'aus ') + zeitText(zeitraeume(U.k, uhrTag(U.k))[U.slot[U.k] - 1][m === 'rot' ? 0 : 1]); }
  else if (m === 'tag') { name = 'Schaltzeiten für'; wert = tagText(U.tag); }
  else if (m === 'uhr') { name = 'Uhrzeit des ESP'; wert = st.zeit; }
  else { const l = sensoren(), [nr, n, v] = l[U.sensor % l.length]; name = `Kennziffer ${nr}, ${n}`; wert = v === null ? 'kein Wert' : String(v).replace('-', '−') + ' °C'; }
  const setzeText = (id, t) => { if ($(id).textContent !== t) $(id).textContent = t; };
  setzeText('bl-name', name); setzeText('bl-wert', wert);
  for (const id of ['bl-minus', 'bl-plus']) $(id).hidden = pumpe || m === 'uhr';
  for (const x of ['rot', 'blau', 'wahl']) { $('bl-' + x).hidden = !kanal; $('bl-' + x).setAttribute('aria-pressed', String(m === x)); }
  $('bl-um').hidden = !pumpe;
}

// ---------- Zeichnen ----------
function zeichnePanel() {
  if (!st) return;
  const ek = $('bf-experte');
  ek.textContent = exp ? 'Expertenmodus beenden' : 'Expertenmodus …';
  ek.disabled = !exp && !cod;
  const z = zustandAusStatus(st), bf = $('bf');
  z.s = z.s.map((c, i) => i in gedreht ? gedreht[i] : c);
  if (lern) {
    z.kanaele = KANAELE.map((_, k) => {
      if (k === 1 && !mischer()) return { n: 0, auf: false, ab: false };
      if (!espKanaele() && !quelle(k, uhrTag(k))[U.slot[k] - 1]) return { n: 0, auf: false, ab: false };   // nichts gesehen
      const [an, ab] = zeitraeume(k, uhrTag(k))[U.slot[k] - 1];
      return { n: U.slot[k], auf: an !== null || !espKanaele(), ab: ab !== null };   // ein gesehen: Pfeil auch ohne bekannte Uhrzeit
    });
    const t = uhrTag(U.k);
    if (U.modus === 'rot' || U.modus === 'blau') {
      const v = zeitraeume(U.k, t)[U.slot[U.k] - 1][U.modus === 'rot' ? 0 : 1];
      Object.assign(z, { lcd: v === null ? '----' : uhr(v).replace(':', '').replace(/^0/, ' '), doppelpunkt: true, grad: false, tage: tagesListe(t).map(d => d + 1) });
    } else if (U.modus === 'wahl') Object.assign(z, { lcd: U.slot[U.k] + '---', grad: false, tage: tagesListe(t).map(d => d + 1) });
    else if (U.modus === 'tag') z.tage = tagesListe(U.tag).map(d => d + 1);
    else if (U.modus === 'uhr') { const j = jetztMin(); Object.assign(z, { lcd: j ? uhr(j.min).replace(':', '').replace(/^0/, ' ') : '----', doppelpunkt: true, grad: false, tage: j ? [j.tag + 1] : [] }); }
    else if (U.modus === 'frage') {
      const l = sensoren(), [nr, name, v] = l[U.sensor % l.length];
      Object.assign(z, { lcd: nr + String(v === null ? '--' : v).padStart(3, ' '), doppelpunkt: true, grad: true });
      sag(`Kennziffer ${nr}, ${name}: ${v === null ? 'kein Wert' : String(v).replace('-', '−') + ' °C'}. Mit ${tippen ? '− und +' : 'dem Drehknopf'} weiterschalten.`);
    }
  }
  bedienfeld(bf, z);
  bf.classList.toggle('tippen', tippen);
  bf.classList.toggle('blinkt', st.led.stoerung);
  bf.classList.toggle('rotblinkt', st.led.rot_blinkt);
  zeichneLeiste(z);
  bf.querySelectorAll('.gewaehlt').forEach(e => e.classList.toggle('an', tippen && !!gewaehlt && e.id === 'r_' + (gewaehlt[0] === 's' ? 's' + (+gewaehlt[1] + 1) : gewaehlt)));
  const d = $('dreh');
  d.setAttribute('transform', `rotate(${drehWinkel} ${d.dataset.cx} ${d.dataset.cy})`);
  bf.querySelectorAll('.hit').forEach(e => {
    const m = /^h_(rot|blau|beide|uhr|tag|frage)(\d?)$/.exec(e.id);
    if (!m) return;
    const an = m[2] === '' ? U.modus === m[1] : +m[2] === U.k && (U.modus === m[1] || (U.modus === 'wahl' && m[1] !== 'beide'));
    const ring = $('r_' + m[1] + m[2]);
    if (ring) ring.classList.toggle('an', an);
    e.setAttribute('aria-pressed', String(an));
  });
  z.s.forEach((c, i) => { const e = $('h_s' + (i + 1)); e.setAttribute('aria-valuemin', 0); e.setAttribute('aria-valuemax', i === 3 && !exp ? 5 : 15); e.setAttribute('aria-valuenow', c); e.setAttribute('aria-valuetext', schalterText(i, c)); });
  ['a', 'b'].forEach((x, p) => $('h_pump_' + x).setAttribute('aria-checked', String(!(z.pumpen & (2 << p)))));
}

// Maus: links/rechts klicken; Finger: antippen = auswählen (tipp)
function drehbar(el, drehen, wiederholen, tipp) {
  let gehalten = () => false;
  if (wiederholen) gehalten = halteTaste(el, e => e.button === 2 ? 1 : -1, drehen, () => !tippen);
  el.addEventListener('click', () => { if (tippen) tipp(); else if (!gehalten()) drehen(-1); });
  el.addEventListener('contextmenu', e => { e.preventDefault(); if (!tippen && !gehalten()) drehen(1); });
  el.addEventListener('keydown', e => { const d = { ArrowLeft: -1, ArrowDown: -1, ArrowRight: 1, ArrowUp: 1 }[e.key]; if (d) { e.preventDefault(); drehen(d); } });
}
// Gedrückt halten: läuft weiter, dann schneller. Rückgabe: Wurde gerade gehalten (dann zählt der Klick danach nicht)?
function halteTaste(el, richtung, drehen, erlaubt) {
  let t, oft = 0, lief = false;
  const stopp = () => { clearTimeout(t); oft = 0; };
  el.addEventListener('pointerdown', e => {
    stopp(); lief = false;
    if (!erlaubt()) return;
    const d = richtung(e), lauf = () => { lief = true; drehen(d, ++oft > 14 ? 60 : undefined); t = setTimeout(lauf, 110); };
    t = setTimeout(lauf, 450);
  });
  for (const x of ['pointerup', 'pointercancel', 'pointerleave']) el.addEventListener(x, stopp);
  return () => { const l = lief; lief = false; return l; };
}
function knopf(el, los, rechts) {
  el.addEventListener('click', los);
  el.addEventListener('contextmenu', e => { e.preventDefault(); if (rechts && !tippen) rechts(); });
  el.addEventListener('keydown', e => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); los(); } });
}
function hilfe() {
  $('bf-hilfe').textContent = tippen ? 'Knopf, Schalter oder Taste antippen, dann unten mit − und + einstellen. Zur Seite schieben zeigt das ganze Feld.'
    : 'Bedienung wie am Original: linke Maustaste dreht einen Knopf nach links, rechte nach rechts. Das „+“ zwischen rot und blau drückt beide Tasten.';
}
function baueBedienung() {
  // Vor allen anderen Ereignissen merken, womit bedient wird; nur der Klick selbst verrät es nicht in jedem Browser
  document.addEventListener('pointerdown', e => {
    const t = e.pointerType !== 'mouse';
    if (t === tippen) return;
    tippen = t; gewaehlt = null; hilfe(); zeichnePanel();
  }, true);
  hilfe();
  for (const [id, d] of [['bl-minus', -1], ['bl-plus', 1]]) {
    const gehalten = halteTaste($(id), () => d, leisteDrehen, () => !gewaehlt);   // Schalter nur einzeln: jede Raste wirkt
    $(id).addEventListener('click', () => { if (!gehalten()) leisteDrehen(d); });
    $(id).addEventListener('contextmenu', e => e.preventDefault());
  }
  for (const x of ['rot', 'blau', 'wahl']) $('bl-' + x).onclick = () => { if (U.modus !== x) taste(x); };
  $('bl-um').onclick = () => schaltePumpe(gewaehlt === 'pump_a' ? 0 : 1);
  $('bl-fertig').onclick = () => { if (gewaehlt) waehle(gewaehlt); else loslassen(); };
  knopf($('h_sfeger'), () => sag('Der Schornsteinfeger-Prüfschalter lässt sich nur an der Anlage betätigen. Auf „Hand“ laufen Brenner und alle Pumpen, der Temperaturregler begrenzt die Kesseltemperatur. Der ESP kann die Stellung nicht erkennen: Die Anzeige von Brenner und Pumpen stimmt in dieser Zeit nicht.'));
  $('bf-experte').onclick = () => exp ? abmelden() : anmelden();
  for (let i = 0; i < 6; i++) drehbar($('h_s' + (i + 1)), d => dreheSchalter(i, d), false, () => waehle('s' + i));
  drehbar($('h_dreh'), dreheUhr, true, () => sag(U.modus === 'normal' ? 'Erst eine Taste der Schaltuhr antippen, dann unten mit − und + einstellen.' : 'Bitte unten mit − und + einstellen.'));
  for (let k = 0; k < 4; k++) {
    knopf($('h_rot' + k), () => taste('rot', k), () => taste('wahl', k));
    knopf($('h_blau' + k), () => taste('blau', k), () => taste('wahl', k));
    knopf($('h_beide' + k), () => taste('wahl', k));
  }
  knopf($('h_uhr'), () => taste('uhr')); knopf($('h_tag'), () => taste('tag')); knopf($('h_frage'), () => taste('frage')); knopf($('h_werk'), werkseinstellung);
  ['a', 'b'].forEach((x, p) => knopf($('h_pump_' + x), () => tippen ? waehle('pump_' + x) : schaltePumpe(p)));
}

// ---------- Start (erst hier: app.js steht auf der Seite vor dieser Datei) ----------
baueBedienung();
wechsel();
ladeStatus().then(() => ladeCodierung());
