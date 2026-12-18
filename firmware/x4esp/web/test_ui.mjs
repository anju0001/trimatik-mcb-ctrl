// Browsertest der Web-UI gegen web/mock_server.py (Chrome headless über CDP, ohne Zusatzpakete).
//   node web/test_ui.mjs <ordner für Bildschirmfotos>
import { spawn } from 'node:child_process';
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
const hier = dirname(fileURLToPath(import.meta.url)), ziel = process.argv[2] || 'ui_bilder';
mkdirSync(ziel, { recursive: true });
const profil = mkdtempSync(join(tmpdir(), 'x4ui-'));
const zeile = (p, strom, re) => new Promise((ok, nein) => { let t = ''; p[strom].on('data', d => { t += d; const m = re.exec(t); if (m) ok(m); }); p.on('exit', () => nein(new Error('beendet: ' + t))); });
const srv = spawn('python3', [join(hier, 'mock_server.py'), '0']), chrome = spawn('google-chrome', ['--headless=new', '--remote-debugging-port=0', '--user-data-dir=' + profil, '--no-first-run', '--disable-gpu', 'about:blank']);
let fehler = 0;
const pruefe = (n, ok, info = '') => { console.log((ok ? 'ok     ' : 'FEHLER ') + n + (ok ? '' : ' ' + JSON.stringify(info))); if (!ok) fehler++; };
try {
  const [[, basis], [, ws]] = await Promise.all([zeile(srv, 'stdout', /(http:\S+)/), zeile(chrome, 'stderr', /listening on (ws:\S+)/)]);
  const s = new WebSocket(ws); await new Promise(r => s.onopen = r);
  let id = 0; const offen = new Map(), probleme = [];
  s.onmessage = e => { const m = JSON.parse(e.data);
    if (m.id) { const p = offen.get(m.id); offen.delete(m.id); m.error ? p[1](new Error(m.error.message)) : p[0](m.result); }
    if (m.method === 'Runtime.exceptionThrown') probleme.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
    if (m.method === 'Runtime.consoleAPICalled' && m.params.type === 'error') probleme.push(m.params.args.map(a => a.value).join(' ')); };
  let sess; const cdp = (method, params = {}) => new Promise((a, b) => { offen.set(++id, [a, b]); s.send(JSON.stringify({ id, method, params, sessionId: sess })); });
  const { targetId } = await cdp('Target.createTarget', { url: 'about:blank' });
  sess = (await cdp('Target.attachToTarget', { targetId, flatten: true })).sessionId;
  await cdp('Runtime.enable'); await cdp('Page.enable');
  const js = async x => { const r = await cdp('Runtime.evaluate', { expression: x, awaitPromise: true, returnByValue: true }); if (r.exceptionDetails) throw new Error(x + ': ' + (r.exceptionDetails.exception?.description)); return r.result.value; };
  const bis = async (n, x, ms = 10000) => { const t = Date.now(); let v; while (Date.now() - t < ms) { v = await js(x).catch(() => false); if (v) { pruefe(n, true); return; } await new Promise(r => setTimeout(r, 25)); } pruefe(n, false, await js('document.querySelector("#toast").textContent+" | "+document.querySelector("#dlg-fehler").textContent')); };
  const mock = async d => {   // danach gleich abfragen statt auf den 3-s-Takt zu warten
    const r = await (await fetch(basis + 'mock', { method: 'POST', body: JSON.stringify(d) })).json();
    if (Object.keys(d).length) await js('ladeStatus()').catch(() => 0);
    return r;
  };
  const groesse = (w, hh, mobil) => cdp('Emulation.setDeviceMetricsOverride', { width: w, height: hh, deviceScaleFactor: 1, mobile: mobil });
  const thema = v => cdp('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-color-scheme', value: v }] });
  const bild = async n => { const h = await js('document.documentElement.scrollHeight'), w = await js('innerWidth'); const r = await cdp('Page.captureScreenshot', { captureBeyondViewport: true, clip: { x: 0, y: 0, width: w, height: Math.min(h, 2600), scale: 1 } }); writeFileSync(join(ziel, n + '.png'), Buffer.from(r.data, 'base64')); };
  const neu = async seite => { await cdp('Page.navigate', { url: 'about:blank' }); await cdp('Page.navigate', { url: basis + '#' + seite }); };
  const da = { uebersicht: '#kacheln .kachel', programme: '.tag-zeile', verlauf: '#charts svg', meldungen: '.meldung', einstellungen: '#fuehler select', codierung: '#codtab td', buslog: null };
  const fertig = x => x === 'buslog' ? 'document.querySelector("#log").textContent.length>100' : `!!document.querySelector('${da[x]}')`;

  for (const [g, w, hh, t] of [['pc', 1100, 800, 'light'], ['handy', 360, 740, 'dark']]) {
    await groesse(w, hh, g === 'handy'); await thema(t);
    for (const x in da) {
      await neu(x); await bis(`${g} ${x} geladen`, fertig(x));
      pruefe(`${g} ${x} nicht zu breit`, await js('document.documentElement.scrollWidth<=innerWidth'), await js('document.documentElement.scrollWidth'));
      await bild(`${g}_${x}`);
    }
  }
  await groesse(1100, 800, false); await thema('light');
  const kl = x => `[...document.querySelectorAll('button')].find(b=>b.offsetParent&&b.textContent==='${x}').click()`;
  const letzte = async () => (await mock({})).sets.at(-1);
  // Übersicht
  await neu('uebersicht'); await bis('Außen negativ', `document.querySelector('#kacheln').textContent.includes('-4,5') || document.querySelector('#kacheln').textContent.includes('−4,5')`);
  pruefe('Mischerkreis ausgeblendet', !(await js(`document.querySelector('#kanaele').textContent.includes('Mischer')`)));
  await js(`(()=>{const s=document.querySelector('#soll4');s.value=11;s.dispatchEvent(new Event('change'))})()`);
  await bis('Neigung gesetzt', `st.esp_soll.s[4]===11`);
  await js(`document.querySelector('[data-k="2Aus"]').click()`); await bis('Warmwasser von Hand aus', `st.cpu_sieht.hand_kanal==='44'&&st.cpu_sieht.kanal==='BB'`);
  await js(`document.querySelector('[data-k="3Aus"]').click()`); await bis('Zirkulation dazu, Warmwasser bleibt', `st.cpu_sieht.hand_kanal==='CC'&&st.cpu_sieht.kanal==='33'`);
  await js(`document.querySelector('[data-k="2Programm"]').click()`); await bis('nur Warmwasser freigegeben', `st.cpu_sieht.hand_kanal==='88'`);
  await js(`document.querySelector('[data-k="3Programm"]').click()`); await bis('alles frei', `st.cpu_sieht.hand_kanal==='00'`);
  await mock({ steuerung: 0, modus: 'Bypass (mitlesen)' });
  await js(`(()=>{const s=document.querySelector('#soll4');s.value=3;s.dispatchEvent(new Event('change'))})()`);
  await bis('Ablehnung 409 sichtbar', `document.querySelector('#toast').textContent.includes('nicht vom ESP')`);
  await bis('Mitlesen: Felder gesperrt', `document.querySelector('#soll4').disabled`);
  await mock({ 'cpu_sieht.s': [7, 9, 10, 8, 9, 4] }); await bis('Diagnosestellung: keine Messwerte', `document.querySelector('#kacheln').textContent.includes('Kessel–')`);
  await mock({ reset: 1, 'cpu.32': '50' }); await bis('Mischerkreis erscheint', `document.querySelector('#kanaele').textContent.includes('Mischerkreis')&&document.querySelector('#kacheln').textContent.includes('40,0')`);
  await mock({ 'bus.cpu_still_ms': 60000 }); await bis('Regelung still', `document.querySelector('#lage').textContent.includes('sendet nichts')`);
  await mock({ ausfall: true }); await bis('Board weg gemeldet', `!document.querySelector('#offline').hidden`); await mock({ reset: 1 }); await bis('Board wieder da', `document.querySelector('#offline').hidden`);
  // Bedienung am gezeichneten Bedienfeld
  const maus2 = async (id, knopf = 'left') => { const [x, y] = await js(`(()=>{const e=document.getElementById('${id}');e.scrollIntoView({block:'center'});const b=e.getBoundingClientRect();return [b.x+b.width/2,b.y+b.height/2]})()`);
    for (const type of ['mousePressed', 'mouseReleased']) await cdp('Input.dispatchMouseEvent', { type, x, y, button: knopf, buttons: type === 'mousePressed' ? (knopf === 'left' ? 1 : 2) : 0, clickCount: 1 }); };
  const text = x => `document.querySelector('#bf-text').textContent.includes('${x}')`;
  const lcd = `[0,1,2,3].map(i=>'abcdefg'.split('').filter(s=>document.querySelector('#lcd_d'+i+'_'+s).classList.contains('on')).join('')).map(s=>({'':' ',abcdef:'0',bc:'1',abdeg:'2',abcdg:'3',bcfg:'4',acdfg:'5',acdefg:'6',abc:'7',abcdefg:'8',abcdfg:'9',g:'-'}[s]||'?')).join('')`;
  const balkenN = k => `[1,2,3,4].filter(j=>document.querySelector('#lcd_k${k}_b'+j).classList.contains('on')).length`;
  await neu('uebersicht'); await bis('Bedienfeld bereit', `!!lern&&!!st&&${lcd}==='  72'`);
  const vorher = (await mock({})).sets.length;
  await maus2('h_s5', 'left'); await maus2('h_s5', 'left'); await maus2('h_s5', 'right');
  pruefe('links/rechts dreht S5', await js('gedreht[4]') === 8, await js('gedreht'));
  await bis('S5 nach Ruhe gesendet', `st.esp_soll.s[4]===8&&!(4 in gedreht)`);
  { const n = (await mock({})).sets; pruefe('nur eine Übertragung für 3 Klicks', n.length === vorher + 1 && n.at(-1).s5 === '8', n.slice(vorher)); }
  for (let i = 0; i < 5; i++) await maus2('h_s4', 'right');
  pruefe('S4 endet vor den Diagnosestellungen', await js('gedreht[3]') === 5); await bis('S4 gesendet', `st.esp_soll.s[3]===5`);
  pruefe('Nachbau lehnt Diagnose ohne Freigabe ab', await js(`fetch('/set',{method:'POST',body:new URLSearchParams({s4:9})}).then(r=>r.status)`) === 409);
  pruefe('Befehle nur per POST', (await js(`Promise.all(['/set?s1=3','/meldungen?loeschen=0','/codierung?sichern=1'].map(u=>fetch(u).then(r=>r.status)))`)).join() === '405,405,405');
  const tippe = (id, v) => js(`document.getElementById('${id}').value='${v}'`), ok = () => js(`document.querySelector('#dlg-ok').click()`);
  await js(`document.querySelector('#bf-experte').click()`); await bis('Passwort auf der Übersicht', `!!document.querySelector('#pw-neu')&&document.querySelector('#dlg').open`);
  await tippe('pw-neu', 'geheim-123'); await tippe('pw-neu2', 'geheim-123'); await ok(); await bis('Anmeldung auf der Übersicht', `!!document.querySelector('#pw')`);
  await tippe('pw', 'geheim-123'); await ok(); await bis('Expertenmodus auf der Übersicht', `!!exp&&!document.querySelector('#dlg').open&&document.querySelectorAll('#soll3 option').length===16`);
  await maus2('h_s4', 'right'); await bis('Diagnose fragt nach', `document.querySelector('#dlg').open&&document.querySelector('#dlg-titel').textContent==='Diagnose einschalten?'`);
  await js(`document.querySelector('#dlg').close()`); await bis('Diagnose abgelehnt: S4 bleibt', `!(3 in gedreht)&&st.esp_soll.s[3]===5`);
  for (let i = 0; i < 3; i++) await maus2('h_s4', 'right');
  await bis('Diagnose fragt erneut', `document.querySelector('#dlg').open`); await ok(); await bis('Diagnose 3 eingestellt', `st.esp_soll.s[3]===8&&!(3 in gedreht)`);
  await maus2('h_s4', 'right'); await bis('weiter ohne Rückfrage', `st.esp_soll.s[3]===9&&!document.querySelector('#dlg').open`); await bild('diagnose');
  await js(`document.querySelector('#bf-experte').click()`); await bis('Ende stellt S4 zurück', `!exp&&st.esp_soll.s[3]===5&&document.querySelectorAll('#soll3 option').length===6`);
  await maus2('h_pump_a'); await bis('Heizkreisschalter A', `(st.esp_soll.pumpen&2)&&document.querySelector('#pump_a').classList.contains('ab')`);
  await maus2('h_rot1'); await bis('Kanal 2 ohne Mischer', text('nicht vorhanden'));
  await maus2('h_rot2'); await bis('Warmwasser ein 6:00', `${lcd}===' 600'&&${balkenN(2)}===1`);
  for (let i = 0; i < 3; i++) await maus2('h_dreh', 'right');
  await bis('gedreht auf 6:30', `${lcd}===' 630'`); await maus2('h_rot2'); await bis('Einschaltzeit für alle Tage gespeichert', `lern.esp[2].every(d=>d.join()==='06:30-22:00')`);
  await maus2('h_rot2', 'right'); await bis('rot+blau: Auswahl 1---', `${lcd}==='1---'`); await maus2('h_rot2', 'right');
  await maus2('h_beide2'); await maus2('h_dreh', 'right'); await bis('Zeitraum 2 gewählt', `${lcd}==='2---'&&${balkenN(2)}===2`); await bild('panel_auswahl');
  pruefe('Markierung mittig um die Tasten', await js(`['rot','blau'].every(f=>{const r=document.querySelector('#r_'+f+'2'),t=[...document.querySelectorAll('#bf circle')].find(c=>c!==r&&c.getAttribute('r')==='12'&&c.getAttribute('cx')===r.getAttribute('cx')&&c.getAttribute('cy')===r.getAttribute('cy'));return !!t&&r.classList.contains('an')})`));
  await maus2('h_rot2'); await bis('Zeitraum 2 leer', `${lcd}==='----'`);
  await maus2('h_dreh', 'right'); await maus2('h_dreh', 'right'); await maus2('h_blau2'); await bis('halber Zeitraum nicht gespeichert', `lern.esp[2][0].length===1&&U.entwurf.z[1][0]===10`);
  for (let i = 0; i < 8; i++) await maus2('h_dreh', 'right');
  await maus2('h_blau2'); await bis('Zeitraum 2 gespeichert', `lern.esp[2][6].join()==='06:30-22:00,00:10-01:10'`);
  await maus2('h_rot2'); for (let i = 0; i < 2; i++) await maus2('h_dreh'); await maus2('h_blau2'); for (let i = 0; i < 8; i++) await maus2('h_dreh');
  await maus2('h_blau2'); await bis('Zeitraum 2 gelöscht', `lern.esp[2].every(d=>d.join()==='06:30-22:00')`);
  await maus2('h_tag'); for (let i = 0; i < 6; i++) await maus2('h_dreh', 'right'); await bis('Samstag gewählt', `U.tag===6&&document.querySelector('#lcd_day6').classList.contains('on')&&!document.querySelector('#lcd_day1').classList.contains('on')`);
  await maus2('h_rot0'); await bis('über Mitternacht erklärt', text('Mitternacht')); pruefe('Uhr nennt alle Zeiten', await js(text('22:00–06:00'))); await maus2('h_dreh'); await maus2('h_rot0');
  pruefe('Mitternachtsprogramm unverändert', await js(`lern.esp[0][5].join()`) === '22:00-06:00');
  const grenze = `[...document.querySelectorAll('.uhrgrenze')].map(e=>e.hidden?'':e.querySelector('ul').textContent)`;
  pruefe('Hinweis Uhrgrenze auf beiden Seiten', (await js(grenze)).join() === 'Heizkreis: Sa (über Mitternacht),Heizkreis: Sa (über Mitternacht)', await js(grenze));
  await js(`setze({prog:2,tage:'1234567',zeiten:'01:00-02:00,03:00-04:00,05:00-06:00,07:00-08:00,09:00-10:00'}).then(ladeLernen)`);
  await bis('5 Zeiträume gemeldet', `(${grenze})[0].includes('Warmwasser: alle Tage (5 Zeiträume)')`); await bild('uhrgrenze');
  await maus2('h_sfeger'); await bis('Prüfschalter erklärt', text('nur an der Anlage'));
  await maus2('h_frage'); await bis('Außen 1: -4', `${lcd}==='1 -4'||${lcd}==='1 -5'`); await maus2('h_dreh', 'right'); await bis('Kessel 3: 72', `${lcd}==='3 72'`); await maus2('h_frage');
  await maus2('h_uhr'); await bis('Uhrzeit 14:05', `${lcd}==='1405'`); await maus2('h_uhr'); await bis('zurück zur Kesseltemperatur', `${lcd}==='  72'`);
  await maus2('h_werk'); await bis('Werkseinstellung fragt', `document.querySelector('#dlg').open`); await js(`document.querySelector('#dlg-ok').click()`); await bis('Werkseinstellung', `lern.esp.every(k=>k.every(d=>d.join()==='06:00-22:00'))`); await bis('Hinweis Uhrgrenze weg', `[...document.querySelectorAll('.uhrgrenze')].every(e=>e.hidden)`);
  await mock({ steuerung: 0, modus: 'Bypass (mitlesen)' }); await maus2('h_s1'); await bis('Mitlesen: Knopf gesperrt', text('Knöpfe an der Anlage')); pruefe('nichts vorgemerkt', await js('Object.keys(gedreht).length') === 0);
  await mock({ reset: 1 });
  // Lampen blinken im echten Takt (alle 1,7 s im Wechsel), unabhängig vom Abruf des Status
  const lampen = `['led_gn','led_rt'].map(i=>getComputedStyle(document.getElementById(i)).fill!=='rgb(43, 43, 51)')`;
  await mock({ 'led.stoerung': true, 'led.rot_blinkt': true }); await bis('Blinken beginnt', `document.querySelector('#bf').classList.contains('blinkt')`);
  { const folge = []; let gleich = 0; for (const t = Date.now(); Date.now() - t < 6000;) { const [g, r] = await js(lampen); if (g === r) gleich++; if (!folge.length || folge.at(-1)[0] !== g) folge.push([g, Date.now()]); await new Promise(r => setTimeout(r, 40)); }
    const d = folge.slice(2).map((x, i) => x[1] - folge[i + 1][1]); pruefe('immer genau eine Lampe an', gleich === 0, gleich); pruefe('Wechsel alle 1,7 s', d.length >= 2 && d.every(x => Math.abs(x - 1700) < 150), d); }
  await mock({ 'led.rot_blinkt': false, 'led.rot': 0 }); await bis('nur Grün blinkt', `!document.querySelector('#bf').classList.contains('rotblinkt')&&document.querySelector('#bf').classList.contains('blinkt')`);
  pruefe('Rot bleibt dabei dunkel, Grün läuft', await js(`getComputedStyle(document.getElementById('led_rt')).animationName==='none'&&!${lampen}[1]&&getComputedStyle(document.getElementById('led_gn')).animationName==='led_gn'`));
  await mock({ 'led.stoerung': false }); await bis('Blinken endet', `!document.querySelector('#bf').classList.contains('blinkt')`);
  // Touch im Handyformat: Antippen wählt, − und + stellen ein
  await groesse(360, 740, true); await cdp('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 1 }); await neu('uebersicht'); await bis('Handy bereit', `!!lern&&!!st`);
  const tipp = async (id, ms = 0) => { const p = await js(`(()=>{const e=document.getElementById('${id}');if(!e.closest('#bf-leiste'))e.scrollIntoView({block:'center',inline:'center'});const b=e.getBoundingClientRect(),x=b.x+b.width/2,y=b.y+b.height/2;return [x,y,document.elementFromPoint(x,y)===e]})()`);
    if (!p[2]) pruefe('antippbar: ' + id, false, p);
    await cdp('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x: p[0], y: p[1] }] }); if (ms) await new Promise(r => setTimeout(r, ms)); await cdp('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }); };
  const wert = x => `!document.querySelector('#bf-leiste').hidden&&document.querySelector('#bl-wert').textContent==='${x}'`, weg = `document.querySelector('#bf-leiste').hidden`;
  const anz = (await mock({})).sets.length;
  await tipp('h_s5'); await bis('Antippen wählt Neigung', wert('1,4') + `&&tippen&&document.querySelector('#r_s5').classList.contains('an')`);
  pruefe('Antippen verstellt nichts', !(await js('4 in gedreht')) && (await mock({})).sets.length === anz);
  pruefe('große Tasten', await js(`['bl-minus','bl-plus'].every(i=>{const b=document.getElementById(i).getBoundingClientRect();return b.width>=44&&b.height>=44&&b.left>=0&&b.right<=360})`));
  await tipp('bl-plus'); await tipp('bl-plus'); await tipp('bl-minus'); await bis('+ + − stellt eine Raste', `st.esp_soll.s[4]===10&&!(4 in gedreht)`); await bild('touch_knopf');
  await tipp('h_s4'); await bis('anderer Knopf gewählt', `document.querySelector('#r_s4').classList.contains('an')&&!document.querySelector('#r_s5').classList.contains('an')`);
  await tipp('h_pump_a'); await bis('Schalter nur gewählt', wert('Automatik') + `&&document.querySelector('#bl-minus').hidden`); await tipp('bl-um'); await bis('umgeschaltet', wert('Abschaltbetrieb') + `&&(st.esp_soll.pumpen&2)`); await tipp('bl-um'); await bis('zurückgeschaltet', wert('Automatik'));
  await tipp('bl-fertig'); await bis('Fertig schließt', weg);
  await tipp('h_rot2'); await bis('Einschaltzeit gewählt', wert('ein 06:00')); await tipp('bl-plus'); await bis('eine Stufe', wert('ein 06:10')); await tipp('bl-plus', 900); pruefe('Halten läuft weiter', await js(`U.entwurf.z[0][0]`) >= 390, await js(`U.entwurf.z[0][0]`)); await bild('touch_uhr');
  const ein = await js(`uhr(U.entwurf.z[0][0])`); await tipp('bl-wahl'); await bis('gespeichert, Zeitraum wählbar', `lern.esp[2].every(d=>d[0]==='${ein}-22:00')&&` + wert('Zeitraum 1')); await tipp('bl-plus'); await bis('Zeitraum 2', wert('Zeitraum 2'));
  await tipp('bl-rot'); await bis('Zeitraum 2 ein leer', wert('ein --:--')); await tipp('bl-fertig'); await bis('Uhr losgelassen', weg + `&&U.modus==='normal'`);
  pruefe('Seite nicht breiter als das Handy', await js('document.documentElement.scrollWidth') <= 360);
  await cdp('Emulation.setTouchEmulationEnabled', { enabled: false }); await groesse(1100, 800, false); await neu('uebersicht'); await bis('wieder Maus', `!!lern&&!!st`); await maus2('h_s5'); await bis('Maus dreht sofort, ohne Leiste', `gedreht[4]===9&&${weg}`); await bis('gesendet', `!(4 in gedreht)`);
  await mock({ reset: 1 });
  // Programme
  await neu('programme'); await bis('Wochenplan', `document.querySelectorAll('.tag-zeile').length===7`);
  { const spur = d => js(`[...document.querySelectorAll('.tag-zeile')[${d}].querySelectorAll('.spur i:not(.jetzt)')].map(i=>Math.round(parseFloat(i.style.left)*14.4)+'-'+Math.round((parseFloat(i.style.left)+parseFloat(i.style.width))*14.4)).join()`);
    const sa = await spur(5), so = await spur(6);
    pruefe('Sa 22–6 läuft bis Sonntag früh', sa === '1320-1440' && so === '0-360,360-1320', [sa, so]); }
  await js(`document.querySelectorAll('.tag-zeile')[0].click()`); await bis('Editor offen', `document.querySelector('#dlg').open`);
  await js(kl('Zeitraum hinzufügen')); await bild('editor');
  const r = await js(`(()=>{const a=document.querySelectorAll('.griff')[0].getBoundingClientRect(),b=document.querySelector('.ed-spur').getBoundingClientRect();return [a.x+a.width/2,a.y+20,b.width]})()`);
  const maus = (type, x) => cdp('Input.dispatchMouseEvent', { type, x, y: r[1], button: 'left', buttons: 1, clickCount: 1, pointerType: 'mouse' });
  await maus('mousePressed', r[0]); await maus('mouseMoved', r[0] + r[2] / 24); await maus('mouseReleased', r[0] + r[2] / 24);
  pruefe('Ziehen um 1 h', await js(`document.querySelector('.zeitraum input').value`) === '07:00', await js(`document.querySelector('.zeitraum input').value`));
  await js(`(()=>{const i=document.querySelectorAll('.zeitraum input')[3];i.value='2560';i.dispatchEvent(new Event('input'))})()`); await js(`document.querySelector('#dlg-ok').click()`);
  await bis('falsche Uhrzeit abgelehnt', `document.querySelector('#dlg-fehler').textContent.includes('hh:mm')`);
  await js(`(()=>{const i=document.querySelectorAll('.zeitraum input')[3];i.value='24:00';i.dispatchEvent(new Event('input'))})()`); await js(kl('Mo–Fr')); await js(`document.querySelector('#dlg-ok').click()`);
  await bis('gespeichert für Mo–Fr', `!document.querySelector('#dlg').open && lern.esp[0][4].join()===lern.esp[0][0].join() && lern.esp[0][0][0]==='07:00-22:00' && lern.esp[0][0][1].endsWith('24:00')`);
  pruefe('Tage 1-5 gesendet', (await letzte()).tage === '12345', await letzte());
  // Einstellungen
  await neu('einstellungen'); await bis('Einstellungen', `!!document.querySelector('#level input')`);
  await bis('RTC fehlt', `[...document.querySelectorAll('#technik dd')].at(-1)?.textContent==='nicht angeschlossen'`); await mock({ rtc: 'ok' }); await bis('RTC läuft', `[...document.querySelectorAll('#technik dd')].at(-1).textContent==='läuft'`); await mock({ rtc: 'keine' });
  await js(`document.querySelector('#progmodus input[value=Original]').click()`); await bis('Wechsel nach Original begründet abgelehnt', `document.querySelector('#toast').textContent.includes('Uhrmodell')&&document.querySelector('#progmodus input[value=Erweitert]').checked`);
  await js(`document.querySelector('#level input[value="0"]').click()`); await bis('Nachfrage', `document.querySelector('#dlg').open`); await js(kl('Abbrechen'));
  await bis('Abbruch ändert nichts', `!document.querySelector('#dlg').open&&st.steuerung===1&&document.querySelector('#level input[value="1"]').checked`);
  await js(`document.querySelector('#level input[value="0"]').click()`); await js(kl('Umstellen')); await bis('auf Mitlesen gestellt', `st.steuerung===0&&document.querySelector('#level input[value="0"]').checked`);
  await js(`(()=>{const s=document.querySelectorAll('#fuehler select')[0];s.value='vorlauf';s.dispatchEvent(new Event('change'))})()`);
  await bis('Fühler getauscht', `st.temperaturen[0].rolle==='vorlauf'&&st.temperaturen[1].rolle==='ruecklauf'`);
  // Einstellungen sichern und einspielen
  await js(`window.__orig=URL.createObjectURL;URL.createObjectURL=b=>{b.text().then(t=>window.__sich=t);return 'blob:test'};HTMLAnchorElement.prototype.click=function(){}`);
  await js(`document.querySelector('#sich-datei').click()`); await bis('Sicherung erzeugt', `!!window.__sich&&JSON.parse(window.__sich).programme.length===4`);
  const gesichert = JSON.parse(await js('window.__sich')); pruefe('Sicherung vollständig', gesichert.schalter.length === 6 && gesichert.programme[0][5].join() === '22:00-06:00' && gesichert.codierung_nur_info.length === 4, gesichert);
  const waehle = d => js(`(()=>{const t=new DataTransfer();t.items.add(new File([${JSON.stringify(typeof d === 'string' ? d : JSON.stringify(d))}],'s.json'));const i=document.querySelector('#sich-wahl');i.files=t.files;i.dispatchEvent(new Event('change'))})()`);
  const anzVor = (await mock({})).sets.length;
  for (const [was, d] of [['kein JSON', 'xx'], ['fremde Datei', { a: 1 }], ['Diagnosestellung', { ...gesichert, schalter: [1, 1, 1, 9, 1, 1] }], ['kaputte Zeit', { ...gesichert, programme: [[['99:00-10:00'], [], [], [], [], [], []], ...gesichert.programme.slice(1)] }]]) {
    await js(`document.querySelector('#toast').textContent=''`); await waehle(d); await bis('abgelehnt: ' + was, `/beschädigt|keine Sicherungsdatei/.test(document.querySelector('#toast').textContent)`);
  }
  pruefe('Abgelehntes sendet nichts', (await mock({})).sets.length === anzVor && !(await js(`document.querySelector('#dlg').open`)));
  const neuDatei = { ...gesichert, schalter: gesichert.schalter.map((v, i) => i === 4 ? 3 : v), programme: gesichert.programme.map((k, i) => i === 2 ? k.map((t, d) => d < 5 ? ['05:00-08:00', '16:00-21:00'] : []) : k) };
  const sVor = await js('st.esp_soll.s.join()'); await mock({ steuerung: 1, modus: 'ESP aktiv' });
  await waehle(neuDatei); await bis('Einspielen fragt', `document.querySelector('#dlg').open&&document.querySelector('#dlg-titel').textContent==='Einstellungen einspielen?'`); await bild('einspielen'); await js(`document.querySelector('#dlg-ok').click()`);
  await bis('eingespielt und geprüft', `document.querySelector('#toast').textContent==='Einstellungen eingespielt und geprüft'`); await bis('Stand stimmt', `st.esp_soll.s[4]===3&&lern.esp[2][0].length===2&&lern.esp[2][6].length===0`);
  await mock({ steuerung: 0, modus: 'Bypass (mitlesen)' });
  await waehle(gesichert); await bis('zurück: fragt', `document.querySelector('#dlg').open&&document.querySelector('#dlg-inhalt').textContent.includes('Schalter bleiben unverändert')`); await js(`document.querySelector('#toast').textContent='';document.querySelector('#dlg-ok').click()`); await bis('zurückgespielt', `document.querySelector('#toast').textContent==='Einstellungen eingespielt und geprüft'&&JSON.stringify(lern.esp)===${JSON.stringify(JSON.stringify(gesichert.programme))}`);
  pruefe('Mitlesen: Schalter nicht eingespielt', await js('st.esp_soll.s[4]') === 3); await mock({ 'esp_soll.s': sVor.split(',').map(Number), 'cpu_sieht.s': sVor.split(',').map(Number) });
  // Meldungen, Codierung, Verlauf, Log
  await neu('meldungen'); await bis('Meldungen', `document.querySelectorAll('.meldung').length===2`);
  pruefe('kein HTML aus Meldungen', !(await js(`!!document.querySelector('.meldung b')`)));
  pruefe('Wiederholungen gezählt', await js(`document.querySelectorAll('.meldung')[0].textContent.includes('(3-mal)')&&!document.querySelectorAll('.meldung')[1].textContent.includes('-mal')`));
  pruefe('Löschen erst nach Quittieren', await js(`document.querySelector('#alle-weg').disabled&&![...document.querySelectorAll('.meldung button')].some(b=>b.textContent==='Löschen')`));
  await js(`fetch('/meldungen',{method:'POST',body:new URLSearchParams({loeschen:0})}).then(r=>r.status)`); pruefe('offene Meldungen bleiben auch per Adresse', await js(`fetch('/meldungen').then(r=>r.json()).then(l=>l.length)`) === 2);
  await js(kl('Quittieren')); await bis('eine löschbar', `!document.querySelector('#alle-weg').disabled&&[...document.querySelectorAll('.meldung button')].map(b=>b.textContent).join()==='Löschen,Quittieren'`); await bild('meldungen_loeschen');
  await js(kl('Löschen')); await bis('einzeln gelöscht', `document.querySelectorAll('.meldung').length===1`);
  await js(kl('Alle quittieren')); await bis('quittiert, Zähler weg', `document.querySelector('#zahl').hidden`);
  await js(kl('Quittierte löschen')); await bis('alle gelöscht', `!document.querySelector('.meldung')&&document.querySelector('#meldungen').textContent==='Keine Meldungen.'&&document.querySelector('#alle-weg').disabled`);
  await neu('codierung'); await bis('Abweichung markiert', `document.querySelectorAll('tr.anders').length===1&&document.querySelector('tr.anders').textContent.startsWith('13')`);
  await js(kl('Im ESP sichern')); await js(kl('Ersetzen')); await bis('gesichert', `document.querySelectorAll('tr.anders').length===0&&document.querySelector('#cod-sichern').disabled`);
  // Expertenmodus
  await mock({ reset: 1 }); await neu('codierung'); await bis('Codierung geladen', `!!cod&&!!st&&!!cod.aktuell&&!cod.passwort`);
  await mock({ steuerung: 1, modus: 'ESP aktiv' });
  const fuelle = (id, v) => js(`document.getElementById('${id}').value='${v}'`), okTaste = () => js(`document.querySelector('#dlg-ok').click()`);
  await js(kl('Codierung ändern …')); await bis('erst Passwort festlegen', `document.querySelector('#dlg-titel').textContent==='Passwort festlegen'&&document.querySelector('#dlg').open`);
  await fuelle('pw-neu', 'kurz'); await fuelle('pw-neu2', 'kurz'); await okTaste(); await bis('zu kurz', `document.querySelector('#dlg-fehler').textContent.includes('8 bis 64')`);
  await fuelle('pw-neu', 'geheim-123'); await fuelle('pw-neu2', 'geheim-123'); await okTaste(); await bis('Anmeldung', `!!document.querySelector('#pw')`);
  await fuelle('pw', 'falsch-123'); await okTaste(); await bis('falsches Passwort', `document.querySelector('#dlg-fehler').textContent==='Passwort falsch'&&exp===null`);
  await fuelle('pw', 'geheim-123'); await okTaste(); await bis('freigeschaltet', `!!exp&&document.querySelectorAll('#codtab select').length===15`);
  await js(`(()=>{const s=document.querySelector('[aria-label="Codierung 23 neu"]');s.value=1;s.dispatchEvent(new Event('change'))})()`); pruefe('Bit 23 gesetzt', await js(`exp.werte.map(hex2).join('')`) === 'A8116088', await js(`exp.werte.map(hex2).join('')`));
  await js(kl('Prüfen und schreiben …')); await bis('Codierung 23 allein warnt', `document.querySelectorAll('#dlg tr').length===2&&document.querySelector('#dlg-inhalt').textContent.includes('Verbrühungen')`); await js(`document.querySelector('#dlg').close()`);
  await js(`(()=>{const s=document.querySelector('[aria-label="Codierung 06 neu"]');s.value=11;s.dispatchEvent(new Event('change'))})()`); await bild('experte');
  await js(kl('Prüfen und schreiben …')); await bis('Gegenüberstellung mit Warnung', `document.querySelectorAll('#dlg tr').length===3&&document.querySelector('#dlg-inhalt').textContent.includes('Verbrühungen')`); await bild('experte_frage');
  await okTaste(); await bis('Fortschritt', `cod.schreiben==='lesen'&&document.querySelector('#experte').textContent.includes('von 4')`); await bis('geschrieben', `cod.schreiben==='fertig'&&cod.aktuell.join('')==='B8116088'&&exp===null`);
  pruefe('Bestätigung verlangt', await js(`document.querySelector('#codtext').textContent.includes('noch nicht bestätigt')`));
  await mock({ codierung: null }); await neu('codierung'); await bis('Codierung fehlt erklärt', `document.querySelector('#codtext').textContent.includes('Noch nicht empfangen')`);
  await neu('verlauf'); await bis('3 Diagramme', `document.querySelectorAll('#charts svg').length===3`);
  await js(`document.querySelector('#charts svg').focus()`); await bis('Ablesen per Tastatur', `!document.querySelector('.tip').hidden&&document.querySelector('.tip').textContent.includes('Kessel')`); await bild('verlauf_tip');
  await js(kl('7 Tage')); await bis('7 Tage', `verlauf.schritt_s===900&&document.querySelectorAll('#charts svg').length===3`); await bild('verlauf_7d');
  await js(kl('Als Tabelle')); await bis('Tabelle', `document.querySelectorAll('#vtabelle tr').length>100`);
  await mock({ verlauf: false }); await neu('verlauf'); await bis('leerer Verlauf erklärt', `document.querySelector('#verlaufhinweis').textContent.includes('Noch keine')`);
  await neu('buslog'); await bis('Log', fertig('buslog')); await js(`(()=>{const f=document.querySelector('#logfilter');f.value='1f 25';f.dispatchEvent(new Event('input'))})()`);
  pruefe('Logfilter', await js(`document.querySelector('#log').textContent.split('\\n').every(z=>z.includes('1F 25'))`));
  pruefe('keine JavaScript-Fehler', probleme.length === 0, probleme);
  s.close();
} catch (e) { console.log('FEHLER ' + e.stack); fehler++; }
finally {
  srv.kill();
  await new Promise(r => { chrome.on('exit', r); chrome.exitCode === null ? chrome.kill() : r(); });
  // Hilfsprozesse von Chrome schreiben kurz nach dem Ende noch ins Profil: Aufräumen darf das Ergebnis nicht verfälschen
  try { rmSync(profil, { recursive: true, force: true, maxRetries: 20, retryDelay: 100 }); } catch (e) { console.log('Hinweis: Profil bleibt liegen: ' + profil); }
}
console.log(fehler ? fehler + ' Fehler' : 'alles bestanden'); process.exitCode = fehler ? 1 : 0;
