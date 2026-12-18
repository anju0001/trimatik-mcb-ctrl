// Ansteuerung von bedienfeld.svg (IDs siehe gen_bedienfeld.py). Wird in Web-UI und Vorschau benutzt.
// bedienfeld(root, zustand): root = Element, das das SVG enthält; zustand siehe unten (alle Felder optional).
//   s: [S1..S6] Codes 0..15 (wie die CPU sie sieht), pumpen: Bit 1 = HK A Abschalt, Bit 2 = HK B Abschalt,
//   gruen/rot: LED an, lcd: Text mit bis zu 4 Zeichen (Ziffern, Leerzeichen, "-"), doppelpunkt: bool,
//   grad: °C-Zeichen, tage: [1..7] Tage mit Dreieck, kanaele: je Kanal {n: gewählter Zeitraum 1..4, auf, ab: Ein-/Ausschaltzeit gesetzt} oder Zahl n

function knobAngle(n, code) {   // gleiche Formel wie knob_angle() im Generator
  if (n === 1 || n === 2 || n === 5 || n === 6) return -150 + code * 20;
  if (n === 3) return code === 0 ? -160 : -140 + (code - 1) * 300 / 14;
  if (n === 4) return -56.25 + code * 22.5;
  return 0;
}

const SEG = { '0': 'abcdef', '1': 'bc', '2': 'abged', '3': 'abgcd', '4': 'fgbc', '5': 'afgcd', '6': 'afgedc',
              '7': 'abc', '8': 'abcdefg', '9': 'abcfgd', '-': 'g', ' ': '' };

function bedienfeld(root, z) {
  const $ = id => root.querySelector('#' + id);
  const on = (id, v) => { const e = $(id); if (e) e.classList.toggle('on', !!v); };
  if (z.s) z.s.forEach((c, i) => {
    const g = $('s' + (i + 1));
    if (g) g.setAttribute('transform', `rotate(${knobAngle(i + 1, c)} ${g.dataset.cx} ${g.dataset.cy})`);
  });
  if (z.pumpen !== undefined) {
    $('pump_a').classList.toggle('ab', !!(z.pumpen & 2));
    $('pump_b').classList.toggle('ab', !!(z.pumpen & 4));
  }
  if (z.gruen !== undefined) on('led_gn', z.gruen);
  if (z.rot !== undefined) on('led_rt', z.rot);
  if (z.lcd !== undefined) {
    const t = String(z.lcd).padStart(4, ' ').slice(-4);
    for (let i = 0; i < 4; i++) for (const s of 'abcdefg') on(`lcd_d${i}_${s}`, (SEG[t[i]] || '').includes(s));
  }
  if (z.doppelpunkt !== undefined) on('lcd_colon', z.doppelpunkt);
  if (z.grad !== undefined) on('lcd_unit', z.grad);
  if (z.tage) for (let d = 1; d <= 7; d++) on('lcd_day' + d, z.tage.includes(d));
  if (z.kanaele) z.kanaele.forEach((x, k) => {
    const { n, auf, ab } = typeof x === 'number' ? { n: x, auf: x > 0, ab: x > 0 } : x;
    on(`lcd_k${k}_auf`, auf);
    on(`lcd_k${k}_ab`, ab);
    for (let j = 1; j <= 4; j++) on(`lcd_k${k}_b${j}`, j <= n);
  });
}

// Zustand aus /status.json der Firmware (cpu_sieht = was die CPU sieht, uhr 1F 3A = Anzeigewert / 2)
function zustandAusStatus(st) {
  const z = { s: st.cpu_sieht.s, pumpen: st.cpu_sieht.pumpen, gruen: st.led.gruen, rot: st.led.rot,
              doppelpunkt: false, grad: true };
  const v = st.cpu && st.cpu['3A'] ? parseInt(st.cpu['3A'], 16) : NaN;
  if (!isNaN(v) && v !== 0xFF) z.lcd = String(Math.ceil(v / 2));
  z.tage = [1, 2, 3, 4, 5, 6, 7];   // Normalanzeige der Uhr: alle Tagesdreiecke an
  return z;
}

if (typeof module !== 'undefined') module.exports = { bedienfeld, zustandAusStatus, knobAngle };
