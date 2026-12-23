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
  // Warmwasser jetzt aufheizen: S4 nur Warmwasser, HK aus, WW ein; Einstellwerte und Handvorgaben bleiben
  const wwKnopf = `document.querySelector('#ww-jetzt')`, wwText = x => `document.querySelector('#ww-text').textContent.includes('${x}')`;
  await js(`document.querySelector('[data-k="2Aus"]').click()`); await bis('Warmwasser vorher von Hand aus', `st.cpu_sieht.hand_kanal==='44'`);
  const s4 = await js('st.esp_soll.s[3]'); await js(wwKnopf + '.click()');
  await bis('Warmwasser jetzt', `st.warmwasser_jetzt.aktiv&&st.cpu_sieht.s[3]===5&&(parseInt(st.cpu_sieht.kanal,16)&0x77)===0x44&&${wwKnopf}.textContent==='Aufheizen abbrechen'&&${wwText('50 °C')}`);
  pruefe('Programmwahl bleibt gespeichert', await js(`st.esp_soll.s[3]===${s4}&&+document.querySelector('#soll3').value===${s4}`)); await bild('warmwasser_jetzt');
  await js(`document.querySelector('[data-k="3Aus"]').click()`); await bis('Zirkulation dabei schaltbar, Handvorgabe WW bleibt aus', `st.cpu_sieht.hand_kanal==='CC'&&st.cpu_sieht.hand_wert==='00'&&st.warmwasser_jetzt.aktiv`);
  await js(wwKnopf + '.click()'); await bis('abgebrochen, alles wie vorher', `!st.warmwasser_jetzt.aktiv&&st.cpu_sieht.s[3]===${s4}&&${wwKnopf}.textContent==='Warmwasser jetzt aufheizen'`);
  await js(`setze({frei:'kanal'})`); await js(wwKnopf + '.click()'); await bis('läuft wieder', `st.warmwasser_jetzt.aktiv`);
  await js(`document.querySelector('[data-k="2Aus"]').click()`); await bis('Warmwasser von Hand aus beendet es', `!st.warmwasser_jetzt.aktiv&&st.cpu_sieht.hand_kanal==='44'`); await js(`setze({frei:'kanal'})`);
  await js(`setze({s3:0})`); await bis('S3 aus: Knopf gesperrt', `${wwKnopf}.disabled&&${wwText('steht auf')}`); await js(`setze({s3:10})`);
  await mock({ steuerung: 0, modus: 'Bypass (mitlesen)' }); await bis('Mitlesen: Warmwasserknopf gesperrt', `${wwKnopf}.disabled&&${wwText('ESP steuert')}`);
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
  // ESP-Programme folgen der Schaltuhr, bis jemand sie von Hand ändert (oben geschehen)
  await js(`ladeLernen()`); await bis('von Hand geändert: Knopf zum Folgen', `lern.folgt===false&&!document.querySelector('#lernen-ok').hidden&&document.querySelector('#lerntext').textContent.includes('von Hand geändert')`);
  await js(`(()=>{setze({lernen:'uebernehmen'}).then(ladeLernen)})()`); await bis('folgt wieder', `lern.folgt===true&&document.querySelector('#lernen-ok').hidden&&!document.querySelector('#lerntext').textContent.includes('von Hand')`);
  // Die echte Schaltuhr gilt: keine ESP-Programme zeigen, nur Gelerntes (heute = Fr)
  await mock({ steuerung: 0, modus: 'Bypass (mitlesen)', 'uhr.45': '11' }); await bis('Schaltuhr meldet nur Heizkreis', `st.steuerung===0&&st.uhr['45']==='11'`);
  await js(`(()=>{loslassen();U.tag=null;lern.esp=[0,1,2,3].map(()=>Array(7).fill(['06:00-22:00']));lern.tage.forEach(t=>{t.bekannt=false;t.unklar=false;t.gesehen=0});lern.tage[4].gesehen=3;lern.beobachtet=[0,1,2,3].map(()=>Array.from({length:7},()=>[]));lern.beobachtet[0][4]=['?-?'];zeichnePanel()})()`);
  const pfeil = (k, p) => `document.querySelector('#lcd_k${k}_${p}').classList.contains('on')`;
  pruefe('nur Heizkreis: Pfeil nach oben und ein Strich', await js(`${balkenN(0)}===1&&${pfeil(0, 'auf')}&&!${pfeil(0, 'ab')}&&[${balkenN(2)},${balkenN(3)}].join()==='0,0'&&!${pfeil(2, 'auf')}&&!${pfeil(3, 'auf')}&&!${pfeil(3, 'ab')}`)); await bild('uhr_teilwissen');
  await maus2('h_rot3'); await bis('Zirkulation: nichts gesehen', text('bisher nichts gesehen')); pruefe('Anteil und Zustand genannt', await js(`document.querySelector('#bf-text').textContent.includes('3 % beobachtet')&&document.querySelector('#bf-text').textContent.includes('ist der Kanal aus')`), await js(`document.querySelector('#bf-text').textContent`)); await maus2('h_rot3');
  await maus2('h_rot0'); await bis('Heizkreis: Einschaltzeit offen', text('hat der ESP noch nicht gesehen')); await maus2('h_rot0');
  await js(`(()=>{lern.beobachtet[0][4]=['05:30-?'];zeichnePanel()})()`); await maus2('h_rot0'); await bis('gesehene Zeit im LCD', `${lcd}===' 530'`); await maus2('h_rot0');
  await js(`(()=>{lern.tage.forEach(t=>{t.bekannt=true;t.gesehen=100});lern.beobachtet[0].fill(['05:30-21:00']);zeichnePanel()})()`); pruefe('alle Tage gleich gelernt', await js(`uhrTag(0)===0&&${pfeil(0, 'ab')}&&${balkenN(3)}===0`)); await maus2('h_blau3'); await bis('Zirkulation: kein Programm', text('kein Programm an der Schaltuhr')); await maus2('h_blau3'); await js(`ladeLernen()`);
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
  const fw = t => `document.querySelector('#technik dt').textContent==='Firmware'&&document.querySelector('#technik dd').textContent==='${t}'`;
  await bis('Firmware-Version', fw('1.0.0 (abc1234), Build 12ab34cd')); await mock({ 'system.update': 'auf Probe' }); await bis('Firmware auf Probe', fw('1.0.0 (abc1234), Build 12ab34cd, noch auf Probe')); await mock({ 'system.update': 'freigegeben' });
  const rtc = (n, w) => `[...document.querySelectorAll('#technik dt')].find(e=>e.textContent==='${n}')?.nextElementSibling.textContent.includes('${w}')`;
  await bis('RTC fehlt', rtc('Batterie-Uhr (RTC)', 'nicht angeschlossen')); await mock({ rtc: 'ok' }); await bis('RTC Datum und Uhrzeit', rtc('Batterie-Uhr (RTC)', '2026'));
  pruefe('RTC Abweichung', await js(rtc('Abweichung der RTC', 'ging 0,34 s nach'))); pruefe('RTC Batterie ungeprüft', await js(rtc('Batterie der RTC', 'noch nicht geprüft'))); await bild('rtc');
  await mock({ 'rtc_info.batterie': 'gehalten', 'rtc_info.batterie_zeit': 1797500000, 'rtc_info.abweichung_ms': 1200 }); await bis('RTC Batterie hielt', rtc('Batterie der RTC', 'hielt beim Einschalten am')); pruefe('RTC geht vor', await js(rtc('Abweichung der RTC', '1,20 s vor')));
  await mock({ 'rtc_info.batterie': 'leer' }); await bis('RTC Batterie leer', rtc('Batterie der RTC', 'leer oder fehlt')); await mock({ rtc: 'ungueltig', 'rtc_info.zeit': 0 }); await bis('RTC ungestellt', rtc('Batterie-Uhr (RTC)', 'noch nicht gestellt')); await mock({ rtc: 'keine' });
  await js(`document.querySelector('#progmodus input[value=Original]').click()`); await bis('Wechsel nach Original begründet abgelehnt', `document.querySelector('#toast').textContent.includes('Uhrmodell')&&document.querySelector('#progmodus input[value=Erweitert]').checked`);
  await js(`document.querySelector('#level input[value="0"]').click()`); await bis('Nachfrage', `document.querySelector('#dlg').open`); await js(kl('Abbrechen'));
  await bis('Abbruch ändert nichts', `!document.querySelector('#dlg').open&&st.steuerung===1&&document.querySelector('#level input[value="1"]').checked`);
  await js(`document.querySelector('#level input[value="0"]').click()`); await bis('Nachfrage vor dem Umstellen', `document.querySelector('#dlg').open`); await js(kl('Umstellen')); await bis('auf Mitlesen gestellt', `st.steuerung===0&&document.querySelector('#level input[value="0"]').checked`);
  await js(`(()=>{const s=document.querySelectorAll('#fuehler select')[0];s.value='vorlauf';s.dispatchEvent(new Event('change'))})()`);
  await bis('Fühler getauscht', `st.temperaturen[0].rolle==='vorlauf'&&st.temperaturen[1].rolle==='ruecklauf'`);
  // WLAN
  const wlanText = t => `document.querySelector('#wlantext').textContent.includes('${t}')`;
  await bis('WLAN-Netze', `document.querySelectorAll('#wlannetze .kanal').length===2&&${wlanText('schwach')}&&document.querySelector('#wlannetze b')===null&&document.querySelector('#aptext').textContent.includes('ohne Passwort')`);
  pruefe('verbundenes Netz ohne Knöpfe', await js(`document.querySelectorAll('#wlannetze .kanal')[0].querySelectorAll('button').length===0`));
  const neuesNetz = async pw => { await js(`document.querySelector('#wlan-neu').click()`); await bis('Netze gefunden', `document.querySelector('#dlg').open&&document.querySelectorAll('#wl-liste option').length===3`);
    await js(`(()=>{const s=document.querySelector('#wl-liste');s.value='Werkstatt';s.dispatchEvent(new Event('change'));document.querySelector('#wl-pw').value='${pw}';document.querySelector('#dlg-ok').click()})()`); };
  await neuesNetz('kurz'); await bis('kurzes Passwort abgelehnt', `document.querySelector('#dlg').open&&document.querySelector('#dlg-fehler').textContent.includes('8 bis 63')`); await bild('wlan_dialog');
  await js(`document.querySelector('#wl-pw').value='falschfalsch';document.querySelector('#dlg-ok').click()`); await bis('Probe läuft', `!document.querySelector('#dlg').open&&${wlanText('wird probiert')}&&document.querySelector('#wlan-neu').disabled`);
  await bis('Wechsel gescheitert, altes Netz bleibt', `${wlanText('falsches Passwort')}&&wl.verbunden==='Heimnetz'&&wl.netze.length===2`);
  await neuesNetz('richtigrichtig'); await bis('Wechsel geglückt', `wl.verbunden==='Werkstatt'&&wl.netze[0]==='Werkstatt'&&wl.netze.length===3&&${wlanText('gut')}`); await bild('wlan');
  await js(`[...document.querySelectorAll('#wlannetze button')].at(-1).click()`); await js(`(async()=>{const d=document.querySelector('#dlg'),zu=new Promise(r=>d.addEventListener('close',r,{once:true}));${kl('Abbrechen')};await zu})()`); pruefe('Löschen abgebrochen', await js('wl.netze.length===3'));
  await js(`[...document.querySelectorAll('#wlannetze button')].at(-1).click()`); await js(`document.querySelector('#dlg-ok').click()`); await bis('Netz gelöscht', 'wl.netze.length===2');
  // MQTT
  const mqttText = t => `document.querySelector('#mqtttext').textContent.includes('${t}')`;
  const mqtt = async (host, pw) => { await js(`document.querySelector('#mqtt-ein').click()`); await bis('MQTT-Dialog', `document.querySelector('#dlg').open&&!!document.querySelector('#mq-host')`);
    await js(`document.querySelector('#mq-host').value='${host}';document.querySelector('#mq-name').value='board';document.querySelector('#mq-pw').value='${pw}'`); };
  await bis('MQTT ab Werk aus', `${mqttText('Ausgeschaltet')}&&document.querySelector('#mqtt-aus').hidden`);
  await mqtt('', 'geheim'); await bild('mqtt_dialog'); await js(`document.querySelector('#dlg-ok').click()`); await bis('MQTT: Adresse fehlt', `document.querySelector('#dlg').open&&document.querySelector('#dlg-fehler').textContent.includes('Adresse')`);
  await js(`document.querySelector('#mq-host').value='falsch';document.querySelector('#dlg-ok').click()`); await bis('MQTT: Fehler sichtbar', `!document.querySelector('#dlg').open&&${mqttText('nicht gefunden')}&&!document.querySelector('#mqtt-aus').hidden`);
  await mqtt('192.168.1.9', ''); pruefe('MQTT: Passwort nicht vorbelegt', await js(`document.querySelector('#mq-pw').value===''&&document.querySelector('#mq-pw').placeholder==='unverändert'`));
  await js(`document.querySelector('#dlg-ok').click()`); await bis('MQTT: anderer Broker braucht das Passwort neu', `document.querySelector('#dlg-fehler').textContent.includes('neu eingeben')`);
  await js(`document.querySelector('#mq-pw').value='geheim';document.querySelector('#dlg-ok').click()`); await bis('MQTT verbunden', mqttText('Verbunden mit 192.168.1.9:1883')); await bild('mqtt');
  await mock({ steuerung: 1 }); await js('ladeMqtt()'); pruefe('MQTT läuft beim Steuern weiter', await js(mqttText('Verbunden mit'))); await mock({ steuerung: 0 });
  await js(`document.querySelector('#mqtt-aus').click()`); await bis('MQTT ausgeschaltet', `${mqttText('Ausgeschaltet')}&&mq.host==='192.168.1.9'&&mq.passwort_gesetzt`);
  await js(`document.querySelector('#ap-auf').click()`); await bis('Einrichtungs-WLAN offen', `document.querySelector('#ap-auf').disabled&&document.querySelector('#aptext').textContent.includes('gerade offen')`);
  // Seite im Einrichtungs-WLAN
  await mock({ reset: true }).catch(() => 0); await groesse(360, 740, true);
  await cdp('Page.navigate', { url: basis + 'setup' }); await bis('Einrichtung: Netze', `document.querySelectorAll('#n option').length===3`);
  await js(`(()=>{const s=document.querySelector('#n');s.value='Werkstatt';s.dispatchEvent(new Event('change'));document.querySelector('#p').value='falschfalsch';document.querySelector('#b').click()})()`);
  await bis('Einrichtung: Fehler', `document.querySelector('#stand').textContent.includes('falsches Passwort')&&!document.querySelector('#b').disabled`); pruefe('Einrichtung nicht zu breit', await js('document.documentElement.scrollWidth<=innerWidth')); await bild('einrichtung');
  await js(`document.querySelector('#p').value='richtigrichtig';document.querySelector('#b').click()`); await bis('Einrichtung: verbunden', `document.querySelector('#stand').textContent.includes('http://192.168.2.77/')`);
  await groesse(1100, 800, false); await mock({ steuerung: 0 }).catch(() => 0); await neu('einstellungen'); await bis('zurück in den Einstellungen', `st&&st.steuerung===0&&!!document.querySelector('#level input')`);
  // Abweichende Einstellwerte
  await mock({ steuerung: 1, modus: 'ESP aktiv' }); await neu('programme'); await bis('Abweichungen bereit', `!!lern&&!!st&&st.steuerung===1&&!!document.querySelector('#sonderhinweis').textContent`);
  const wwGrund = await js('st.esp_soll.s[2]'), setzeFeld = (id, v) => js(`(()=>{const e=document.getElementById('${id}');e.value='${v}';e.dispatchEvent(new Event('input'));e.dispatchEvent(new Event('change'))})()`);
  const tagTaste = t => js(`[...document.querySelectorAll('#dlg .ed-tage button')].find(b=>b.textContent==='${t}').click()`), dlgFehler = x => `document.querySelector('#dlg').open&&document.querySelector('#dlg-fehler').textContent.includes('${x}')`;
  await js(`document.querySelector('#sonder-neu').click()`); await bis('Vorschlag Warmwasser 60 °C', `document.querySelector('#dlg').open&&document.querySelector('#so-wert').selectedOptions[0].textContent==='60 °C'&&document.querySelector('#so-info').textContent.includes('verbrühen')`); await bild('abweichung_dialog');
  await tagTaste('Sa'); await ok(); await bis('ohne Tag abgelehnt', dlgFehler('mindestens einen Tag'));
  await tagTaste('Fr'); await setzeFeld('so-von', '14:00'); await setzeFeld('so-bis', '14:00'); await ok(); await bis('gleiche Zeiten abgelehnt', dlgFehler('verschieden'));
  await setzeFeld('so-bis', '16:00'); await ok(); await bis('Abweichung gilt, Einstellwert bleibt', `lern.sonder.join()==='1,3,15,5,14:00-16:00'&&st.esp_soll.zeit[2]===15&&st.cpu_sieht.s[2]===15&&st.esp_soll.s[2]===${wwGrund}`);
  await js(`document.querySelector('#sonder-neu').click()`); await tagTaste('Sa'); await tagTaste('Fr'); await setzeFeld('so-von', '15:00'); await setzeFeld('so-bis', '17:00'); await ok(); await bis('Überschneidung abgelehnt', dlgFehler('ueberschneiden'));
  await setzeFeld('so-was', '0'); await setzeFeld('so-wert', '9'); await ok(); await bis('zweite für die Raumtemperatur', `lern.sonder.join(';')==='1,3,15,5,14:00-16:00;1,1,9,5,15:00-17:00'&&document.querySelectorAll('#sonderliste .kanal').length===2`); await bild('abweichungen');
  await js(`setze({prog:2,tage:'5',zeiten:'06:00-15:00'}).then(ladeLernen)`); await bis('Lücke im Programm Warmwasser gemeldet', `document.querySelector('#sonderliste').textContent.includes('nicht durchgehend')`);
  await js(`setze({prog:2,tage:'5',zeiten:'06:00-22:00'}).then(ladeLernen)`); await bis('Lücke behoben', `!document.querySelector('#sonderliste').textContent.includes('nicht durchgehend')`);
  await groesse(360, 740, true); pruefe('Abweichungen am Handy nicht zu breit', await js('document.documentElement.scrollWidth<=innerWidth')); await groesse(1100, 800, false);
  await neu('uebersicht'); await bis('Übersicht nennt die Abweichung', `document.querySelector('#soll').textContent.includes('Jetzt gilt 60 °C')&&+document.querySelector('#soll2').value===${wwGrund}`); await bild('abweichung_uebersicht');
  await mock({ zeit: 'Fr 16:00' }); await bis('danach wieder der Einstellwert', `st.esp_soll.zeit[2]===null&&st.cpu_sieht.s[2]===${wwGrund}&&!document.querySelector('#soll').textContent.includes('Jetzt gilt 60')`); await mock({ zeit: 'Fr 14:05' });
  await neu('programme'); await bis('Liste wieder da', `document.querySelectorAll('#sonderliste .kanal').length===2`);
  await js(`document.querySelectorAll('#sonderliste button')[0].click()`); await bis('Ändern geöffnet', `document.querySelector('#dlg').open&&document.querySelector('#so-von').value==='14:00'`); await js(`document.querySelector('#so-an').checked=false`); await ok();
  await bis('ausgeschaltet', `lern.sonder[0]==='0,3,15,5,14:00-16:00'&&st.esp_soll.zeit[2]===null&&document.querySelector('#sonderliste').textContent.includes('ausgeschaltet')`);
  await js(`document.querySelectorAll('#sonderliste button')[3].click()`); await bis('Löschen fragt', `document.querySelector('#dlg').open`); await ok(); await bis('gelöscht', `lern.sonder.length===1&&document.querySelectorAll('#sonderliste .kanal').length===1`);
  await mock({ steuerung: 0, modus: 'Bypass (mitlesen)' }); await bis('Mitlesen: Hinweis', `st.steuerung===0&&(zeigeSonder(),document.querySelector('#sonderhinweis').textContent.includes('Wirkt erst'))`);
  await neu('einstellungen'); await bis('wieder Einstellungen', `st&&st.steuerung===0&&!!document.querySelector('#level input')`);
  // Einstellungen sichern und einspielen
  await js(`window.__orig=URL.createObjectURL;URL.createObjectURL=b=>{b.text().then(t=>window.__sich=t);return 'blob:test'};HTMLAnchorElement.prototype.click=function(){}`);
  await js(`document.querySelector('#sich-datei').click()`); await bis('Sicherung erzeugt', `!!window.__sich&&JSON.parse(window.__sich).programme.length===4`);
  const gesichert = JSON.parse(await js('window.__sich')); pruefe('Sicherung vollständig', gesichert.schalter.length === 6 && gesichert.programme[0][5].join() === '22:00-06:00' && gesichert.codierung_nur_info.length === 4 && gesichert.sonder.join() === '0,3,15,5,14:00-16:00', gesichert);
  const waehle = d => js(`(()=>{const t=new DataTransfer();t.items.add(new File([${JSON.stringify(typeof d === 'string' ? d : JSON.stringify(d))}],'s.json'));const i=document.querySelector('#sich-wahl');i.files=t.files;i.dispatchEvent(new Event('change'))})()`);
  const anzVor = (await mock({})).sets.length;
  for (const [was, d] of [['kein JSON', 'xx'], ['fremde Datei', { a: 1 }], ['Diagnosestellung', { ...gesichert, schalter: [1, 1, 1, 9, 1, 1] }], ['kaputte Abweichung', { ...gesichert, sonder: ['1,4,15,5,14:00-16:00'] }], ['kaputte Zeit', { ...gesichert, programme: [[['99:00-10:00'], [], [], [], [], [], []], ...gesichert.programme.slice(1)] }]]) {
    await js(`document.querySelector('#toast').textContent=''`); await waehle(d); await bis('abgelehnt: ' + was, `/beschädigt|keine Sicherungsdatei/.test(document.querySelector('#toast').textContent)`);
  }
  pruefe('Abgelehntes sendet nichts', (await mock({})).sets.length === anzVor && !(await js(`document.querySelector('#dlg').open`)));
  const neuDatei = { ...gesichert, schalter: gesichert.schalter.map((v, i) => i === 4 ? 3 : v), sonder: ['1,3,15,6,10:00-14:00'], programme: gesichert.programme.map((k, i) => i === 2 ? k.map((t, d) => d < 5 ? ['05:00-08:00', '16:00-21:00'] : []) : k) };
  const sVor = await js('st.esp_soll.s.join()'); await mock({ steuerung: 1, modus: 'ESP aktiv' });
  await waehle(neuDatei); await bis('Einspielen fragt', `document.querySelector('#dlg').open&&document.querySelector('#dlg-titel').textContent==='Einstellungen einspielen?'`); await bild('einspielen'); await js(`document.querySelector('#dlg-ok').click()`);
  await bis('eingespielt und geprüft', `document.querySelector('#toast').textContent==='Einstellungen eingespielt und geprüft'`); await bis('Stand stimmt', `st.esp_soll.s[4]===3&&lern.esp[2][0].length===2&&lern.esp[2][6].length===0&&lern.sonder.join()==='1,3,15,6,10:00-14:00'`);
  await mock({ steuerung: 0, modus: 'Bypass (mitlesen)' });
  await waehle(gesichert); await bis('zurück: fragt', `document.querySelector('#dlg').open&&document.querySelector('#dlg-inhalt').textContent.includes('Schalter bleiben unverändert')`); await js(`document.querySelector('#toast').textContent='';document.querySelector('#dlg-ok').click()`); await bis('zurückgespielt', `document.querySelector('#toast').textContent==='Einstellungen eingespielt und geprüft'&&JSON.stringify(lern.esp)===${JSON.stringify(JSON.stringify(gesichert.programme))}`);
  pruefe('Mitlesen: Schalter nicht eingespielt', await js('st.esp_soll.s[4]') === 3); await mock({ 'esp_soll.s': sVor.split(',').map(Number), 'cpu_sieht.s': sVor.split(',').map(Number) });
  // Meldungen, Codierung, Verlauf, Log
  await mock({ reset: 1, 'cpu.32': '50' }); await neu('uebersicht'); await bis('externe Fühler neben dem Mischer-Vorlauf', `(()=>{const k=[...document.querySelectorAll('.kachel span')].map(e=>e.textContent);return k.includes('Vorlauf Mischer')&&k.includes('Vorlauf extern')&&k.includes('Rücklauf extern')&&k.includes('Kessel')})()`); await bild('extern');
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
  pruefe('Abweichung vom Werk ohne Expertenmodus', await js(`!exp&&!document.querySelector('#codwerk').hidden&&document.querySelector('#codwerk').textContent.includes('Eine Codierung weicht')&&document.querySelector('#codwerk li').textContent==='13 Nachlauf Speicherladepumpe: 00 · nein (ab Werk 01 · ja)'&&document.querySelectorAll('#codtab td.abw').length===1`), await js(`document.querySelector('#codwerk').textContent`));
  await js(`document.querySelector('#codroh').open=true`); pruefe('Rohwerte erklärt', await js(`(()=>{const t=document.querySelector('#codrohtext').textContent;return document.querySelectorAll('#codrohtext li').length===20&&t.includes('Erste Ziffer A = 10: Codierung 06 Kessel höchstens, 85 °C')&&t.includes('Zweite Ziffer 8: Codierung 05 Vorlauf höchstens (Mischerkreis), 75 °C')&&t.includes('Byte 66: 60 (ab Werk 68)')&&t.includes('binär 0110 0000')&&t.includes('0 = Codierung 13 Nachlauf Speicherladepumpe: nein')&&t.includes('1 = Codierung 27 Pumpenlogik Heizkreis B: ein')})()`), await js(`document.querySelector('#codrohtext').textContent`));
  await mock({ codierung: ['A8', '11', '68', '90'] }); await neu('codierung'); await bis('Codierung 24 weicht ab', `document.querySelector('#codwerk li')?.textContent==='24 Kessel-Anfahrschaltung: 01 · ein (ab Werk 00 · aus)'`); await js(`document.querySelector('#codroh').open=true`); await bild('codierung_werk');
  await mock({ codierung: ['A8', '11', '68', '80'] }); await neu('codierung'); await bis('Werkszustand gemeldet', `document.querySelector('#codwerk').textContent.startsWith('Alle Codierungen entsprechen')&&!document.querySelector('td.abw')`); await mock({ reset: 1 }); await neu('codierung'); await bis('Codierung wieder geladen', `!!cod&&!!st&&!!cod.aktuell&&!cod.passwort`);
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
  pruefe('externe Fühler in der Legende', await js(`[...document.querySelectorAll('.legende span')].filter(e=>e.querySelector('.extern')).map(e=>e.textContent).join()==='Vorlauf extern,Rücklauf extern'`), await js(`document.querySelector('.legende').textContent`));
  await js(`document.querySelector('#charts svg').focus()`); await bis('Ablesen per Tastatur', `!document.querySelector('.tip').hidden&&document.querySelector('.tip').textContent.includes('Kessel')`); await bild('verlauf_tip');
  await js(kl('7 Tage')); await bis('7 Tage', `verlauf.schritt_s===900&&document.querySelectorAll('#charts svg').length===3`); await bild('verlauf_7d');
  await js(kl('Als Tabelle')); await bis('Tabelle', `document.querySelectorAll('#vtabelle tr').length>100`);
  await js(`window.echt=datei;datei=(n,x)=>{window.expo=[n,x]};document.querySelector('#export').click()`); await bis('Export fragt', `document.querySelector('#dlg').open&&document.querySelector('#ex-zeit').value==='7'`); await bild('export');
  await js(`document.querySelector('#ex-zeit').value='0';document.querySelector('#dlg-ok').click()`); await bis('Export alles trotz Störung', `!!window.expo&&!document.querySelector('#dlg').open`, 15000);
  pruefe('CSV vollständig', await js(`(()=>{const z=expo[1].trim().split('\\r\\n');return expo[0].endsWith('.csv')&&z.length===1+11*256+128-1&&z[0].includes('Zeit;Außen °C;Kessel °C')&&/^\\d\\d\\.\\d\\d\\.\\d{4} \\d\\d:\\d\\d;-5,2;60,5;50,0;;57,0;45,0;(100)?$/.test(z[1])})()`), await js(`expo[1].slice(0,200)+' '+expo[1].trim().split('\\r\\n').length`));
  await js(`window.expo=null;document.querySelector('#export').click()`); await bis('Export fragt wieder', `document.querySelector('#dlg').open`); await js(`document.querySelector('#ex-zeit').value='1';document.querySelector('#dlg-ok').click()`); await bis('Export 24 h', `!!window.expo&&Math.abs(expo[1].trim().split('\\r\\n').length-720)<=2`); await js(`datei=window.echt`);
  await mock({ verlauf: false }); await neu('verlauf'); await bis('leerer Verlauf erklärt', `document.querySelector('#verlaufhinweis').textContent.includes('Noch keine')`);
  await neu('buslog'); await bis('Log', fertig('buslog')); await js(`(()=>{const f=document.querySelector('#logfilter');f.value='1f 25';f.dispatchEvent(new Event('input'))})()`);
  pruefe('Logfilter', await js(`document.querySelector('#log').textContent.split('\\n').every(z=>z.includes('1F 25'))`));
  // Umstellen auf den ESP übernimmt die Knöpfe am Panel, nicht alte Sollwerte
  await mock({ reset: true, steuerung: 0, modus: 'Bypass (mitlesen)', 'panel.s': [7, 9, 6, 1, 3, 5], 'esp_soll.s': [7, 9, 1, 2, 8, 4] }); await groesse(1100, 800, false); await neu('einstellungen'); await bis('Mitlesen mit alten Sollwerten', `st&&st.steuerung===0&&st.esp_soll.s[2]===1&&!!document.querySelector('#level input')`);
  await js(`URL.createObjectURL=b=>{b.text().then(t=>window.__sich=t);return 'blob:test'};HTMLAnchorElement.prototype.click=function(){};document.querySelector('#sich-datei').click()`);
  await bis('Sicherung beim Mitlesen nimmt das Panel', `!!window.__sich&&JSON.parse(window.__sich).schalter.join()==='7,9,6,1,3,5'`);
  await js(`document.querySelector('#level input[value="1"]').click()`); await bis('Übernahme gezeigt', `document.querySelector('#dlg').open&&!!document.querySelector('#ue-liste')`);
  pruefe('Werte vom Panel genannt', await js(`(()=>{const t=document.querySelector('#dlg-inhalt').textContent;return t.includes('Warmwasser: 42 °C')&&t.includes('Programmwahl: Normal/Abschalt')&&t.includes('Neigung: 0,7')&&t.includes('Niveau: +3')&&t.includes('Heizkreispumpe: Automatik')&&t.includes('von 7 Tagen')&&!document.querySelector('#ue-lernen')})()`), await js(`document.querySelector('#dlg-inhalt').textContent`)); await bild('uebernahme');
  await mock({ 'panel.s': [7, 9, 7, 1, 3, 5] }); await bis('Knopf gedreht, Liste folgt', `document.querySelector('#ue-liste').textContent.includes('Warmwasser: 44 °C')`);
  await js(kl('Umstellen')); await bis('ESP steuert mit den Werten vom Panel', `st.steuerung===1&&st.esp_soll.s.join()==='7,9,7,1,3,5'&&!document.querySelector('#dlg').open`);
  await mock({ steuerung: 0, 'panel.gueltig': false }); await bis('wieder Mitlesen', `st.steuerung===0&&document.querySelector('#level input[value="0"]').checked`); await js(`document.querySelector('#level input[value="3"]').click()`); await bis('Panel nicht lesbar: gesagt', `document.querySelector('#dlg').open&&document.querySelector('#dlg-inhalt').textContent.includes('nicht lesbar')`); await js(kl('Abbrechen')); await bis('abgebrochen', `!document.querySelector('#dlg').open&&st.steuerung===0`);
  // Firmware-Update und Rückfall-Check
  await bis('Version im Titel', `document.querySelector('header strong').textContent==='Trimatik v1.0.0'&&document.title==='Trimatik v1.0.0'`);
  await mock({ reset: true }); await groesse(1100, 800, false); await neu('einstellungen'); await bis('Firmware-Karte', `document.querySelector('#fwtext').textContent.includes('Es läuft Version 1.0.0')`); pruefe('Link zu den Releases', await js(`(()=>{const a=document.querySelector('#fw-quelle');return a.offsetParent!==null&&a.href.endsWith('/trimatik-mcb-ctrl/releases')&&a.rel.includes('noreferrer')})()`));
  const datei = (v, sig, magic = 'X4FW') => `(()=>{const n=100000,b=new Uint8Array(256+n),e=new TextEncoder();b.set(e.encode('${magic}'));b[7]=1;new DataView(b.buffer).setUint32(8,n,true);b.set(e.encode('${v}'),12);b[92]=${sig};for(let i=256;i<b.length;i++)b[i]=i*7;uebertrage(new File([b],'t.x4fw'))})()`;
  const fwText = x => `document.querySelector('#fwtext').textContent.includes('${x}')`;
  await js(datei('2.0.0', 70, 'ABCD')); await bis('fremde Datei abgelehnt', `document.querySelector('#toast').textContent.includes('keine Update-Datei')`);
  await js(datei('2.0.0', 0)); await bis('Passwort nötig', `document.querySelector('#dlg').open&&!!document.querySelector('#pw-neu')`);
  await js(`document.querySelector('#pw-neu').value=document.querySelector('#pw-neu2').value='geheim123';document.querySelector('#dlg-ok').click()`); await bis('Anmeldung', `!!document.querySelector('#pw')&&document.querySelector('#dlg').open`);
  await js(`document.querySelector('#pw').value='geheim123';document.querySelector('#dlg-ok').click()`); await bis('falsche Signatur abgelehnt', `document.querySelector('#toast').textContent.includes('Signatur')&&!upSendet`);
  await js(datei('0.9.0', 70)); await bis('Übertragung trotz Abbrüchen', `document.querySelector('#dlg').open&&document.querySelector('#dlg-titel').textContent==='Version 0.9.0 installieren?'`);
  pruefe('ältere Version genannt', await js(`document.querySelector('#dlg-inhalt').textContent.includes('ÄLTER')`));
  pruefe('Rückfall-Liste', await js(`(()=>{const t=document.querySelector('#rf-liste').textContent;return t.includes('Warmwasser (S3) am Panel auf 50 °C stellen, steht auf aus')&&t.includes('Programmwahl (S4) am Panel auf Normal/Absenk')&&t.includes('nach der Schaltuhr ein')===(st.cpu_sieht.kanal!=='FF'&&t.includes('nach der Schaltuhr'))})()`), await js(`document.querySelector('#dlg-inhalt').textContent`)); await bild('update_frage');
  await mock({ 'panel.s': [7, 9, 10, 2, 9, 4], 'uhr.45': 'DD' }); await bis('Liste hakt ab', `!document.querySelector('#rf-liste')&&document.querySelector('#dlg-inhalt').textContent.includes('stimmen sie mit dem ESP überein')`);
  await js(kl('Abbrechen')); await bis('bereit, noch nicht installiert', `${fwText('übertragen und geprüft')}&&!document.querySelector('#fw-rein').hidden&&!document.querySelector('#dlg').open`); await bild('update_bereit');
  await js(`document.querySelector('#fw-weg').click()`); await bis('verworfen', `document.querySelector('#fw-rein').hidden&&up.stand==='leer'`);
  await js(datei('2.0.0', 70)); await bis('neue Version bereit', `document.querySelector('#dlg').open&&document.querySelector('#dlg-titel').textContent==='Version 2.0.0 installieren?'&&!document.querySelector('#dlg-inhalt').textContent.includes('ÄLTER')`);
  await js(`window.alteSeite=1;document.querySelector('#dlg-ok').click()`); await bis('wird installiert', fwText('wird installiert')); await bis('neue Seite geladen, auf Probe', `!window.alteSeite&&${fwText('Version 2.0.0')}&&${fwText('auf Probe')}&&document.querySelector('#fw-datei').disabled`, 15000); await bild('update_probe');
  await mock({ steuerung: 1 }); await js(`document.querySelector('#level input[value="0"]').click()`); await bis('Rückfall-Check beim Umstellen', `document.querySelector('#dlg').open&&document.querySelector('#dlg-inhalt').textContent.includes('Dann gelten Panel und Schaltuhr')`); await js(kl('Abbrechen'));
  // Gezeichnete Schaltuhr: Ein abgelehnter Zeitraum geht nicht mit, wenn ein anderer gespeichert wird
  await mock({ reset: true }); await neu('uebersicht'); await bis('Schaltuhr bereit', `!!lern&&!!st`);
  const anzZeit = (await mock({})).sets.length;
  await js(`U.k=2;U.slot=[1,1,2,1];U.entwurf={k:2,t:1,z:[[540,480],[1080,1200],[null,null],[null,null]],neu:true};speichereZeitraum()`);
  await bis('abgelehnter Zeitraum genannt', `document.querySelector('#bf-text').textContent.includes('Zeitraum 1')`);
  pruefe('nichts gesendet', (await mock({})).sets.length === anzZeit, (await mock({})).sets.slice(anzZeit));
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
