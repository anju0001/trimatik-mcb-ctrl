#!/usr/bin/env python3
"""Hantek DSO5000-Protokoll (Voltcraft DSO-3062C = Hantek DSO5062B).
Quelle: mikrocontroller.net/articles/Hantek_Protokoll, github.com/uberdaff/dsoc-extended"""
import usb.core, struct, time

VID, PID = 0x049f, 0x505a
EP_OUT, EP_IN = 0x01, 0x82

class DSO:
    def __init__(self, timeout=3000):
        self.dev = usb.core.find(idVendor=VID, idProduct=PID)
        if self.dev is None:
            raise RuntimeError("DSO nicht gefunden")
        if self.dev.is_kernel_driver_active(0):
            self.dev.detach_kernel_driver(0)
        try:
            cfg = self.dev.get_active_configuration()
        except usb.core.USBError:
            cfg = None
        if cfg is None:
            self.dev.set_configuration()
        self.timeout = timeout
        self.rbuf = bytearray()
        self.sync()

    def sync(self, tries=5):
        # Gelegentlich wird das erste Paket verschluckt -> Echo wiederholen, bis es sauber zurückkommt
        for i in range(tries):
            self.drain()
            tag = bytes([0x40 + i])
            self.send(b"\x00" + tag)
            try:
                c, d = self.recv_t(1000)
                if c == 0x80 and d == tag:
                    return
            except usb.core.USBTimeoutError:
                pass
        raise IOError("Sync fehlgeschlagen")

    def recv_t(self, timeout):
        old, self.timeout = self.timeout, timeout
        try:
            return self.recv()
        finally:
            self.timeout = old

    def send(self, payload, marker=0x53):
        pkt = bytes([marker]) + struct.pack("<H", len(payload) + 1) + bytes(payload)
        self.dev.write(EP_OUT, pkt + bytes([sum(pkt) & 0xFF]), self.timeout)

    def recv(self):
        """Liest genau ein gerahmtes Paket; gibt (cmd, payload) zurück."""
        while len(self.rbuf) < 3 or len(self.rbuf) < struct.unpack("<H", self.rbuf[1:3])[0] + 3:
            self.rbuf += bytes(self.dev.read(EP_IN, 0x10000, self.timeout))
        n = struct.unpack("<H", self.rbuf[1:3])[0] + 3
        pkt, self.rbuf = bytes(self.rbuf[:n]), self.rbuf[n:]
        if sum(pkt[:-1]) & 0xFF != pkt[-1]:
            raise IOError("Prüfsummenfehler: " + pkt[:32].hex(" "))
        return pkt[3], pkt[4:-1]

    def cmd(self, payload, marker=0x53):
        self.send(payload, marker)
        c, data = self.recv()
        if c != payload[0] | 0x80:
            raise IOError(f"unerwartete Antwort {c:#x}")
        return data

    def drain(self):
        self.rbuf.clear()
        try:
            while True:
                self.dev.read(EP_IN, 0x10000, 200)
        except usb.core.USBTimeoutError:
            pass

    def echo(self, data=b"\x01\x02\x03\x04"):
        return self.cmd(b"\x00" + data)

    def _multi(self, payload, marker=0x53):
        """Mehrpaket-Antwort (Datei/Samples/Screenshot): sub 0 Start, 1 Daten, 2 Ende, 3 Fehler."""
        self.send(payload, marker)
        out, start = bytearray(), None
        while True:
            c, d = self.recv()
            sub = d[0]
            if sub == 0x00:
                start = d[1:]
            elif sub == 0x01:
                out += d[1:]
            elif sub == 0x02:
                return start, bytes(out), d[1:]
            else:
                raise IOError(f"Fehlerpaket sub={sub:#x} {d.hex(' ')}")

    def read_file(self, path):
        _, data, _ = self._multi(b"\x10\x00" + path.encode())
        return data

    def lock(self, on):     return self.cmd(bytes([0x12, 0x01, int(on)]))
    def stop(self, on):     return self.cmd(bytes([0x12, 0x00, int(on)]))

    def settings_raw(self):
        self.lock(True)
        try:
            return self.cmd(b"\x01")
        finally:
            self.lock(False)

    def samples(self, ch, tries=30):
        """Erster Versuch liefert oft sub=0x03 -> wiederholen."""
        for i in range(tries):
            try:
                return self._samples(ch)
            except IOError:
                if i == tries - 1:
                    raise
                self.drain(); time.sleep(0.3)

    def _samples(self, ch):
        """ch 0=CH1, 1=CH2 -> Rohwerte als int8-Liste (Bildschirmkoordinaten, 25 Counts/div)."""
        self.send(bytes([0x02, 0x01, ch]))
        out, n = bytearray(), None
        while True:
            c, d = self.recv()
            sub = d[0]
            if sub == 0x00:
                n = int.from_bytes(d[1:4], "little")
            elif sub == 0x01:
                out += d[2:]          # d[1] = Kanalbyte
            elif sub == 0x02:
                break
            else:
                raise IOError(f"Sample-Fehler sub={sub:#x} (Kanal aus / STOP?)")
        if n is not None and n != len(out):
            raise IOError(f"Länge {len(out)} != angekündigt {n}")
        return [b - 256 if b > 127 else b for b in out]

FMT = {1: "<B", 2: "<h", 8: "<q"}
VB_TABLE = [m * 10**i for i in range(4) for m in (0.002, 0.005, 0.01)]   # 2 mV..10 V /div (vor Tastkopf)
TB_TABLE = [m * 10**i for i in range(11) for m in (2e-9, 4e-9, 8e-9)]    # 2 ns..80 s /div (laut dsoconn evtl. versetzt)

def parse_inf(text):
    import re
    return [(n, int(s)) for n, s in re.findall(r"\[([A-Z0-9-]+)\]\s+(\d+)", text)
            if n not in ("TOTAL", "VERSION")]

def decode_settings(raw, layout):
    out, pos = {}, 0
    for name, size in layout:
        if pos + size > len(raw):
            break
        out[name] = struct.unpack_from(FMT[size], raw, pos)[0]
        pos += size
    return out, pos

def screenshot(d, path):
    """0x20: 800x480 RGB565 (bzw. 8-Bit-Palette bei alten Modellen) -> PNG über PIL oder PPM."""
    _, data, _ = d._multi(b"\x20")
    return data

def channel_info(st, ch):
    p = f"VERT-CH{ch+1}-"
    probe = 10 ** st[p + "PROBE"]
    return dict(on=bool(st[p + "DISP"]), vdiv=VB_TABLE[st[p + "VB"]] * probe, probe=probe,
                coupling=["DC", "AC", "GND"][st[p + "COUP"]], pos=st[p + "POS"])

def encode_settings(values, layout, base):
    """Schreibt geänderte Felder in eine Kopie des Roh-Blocks."""
    buf, pos = bytearray(base), 0
    for name, size in layout:
        if name in values:
            struct.pack_into(FMT[size], buf, pos, values[name])
        pos += size
    return bytes(buf)

class Scope(DSO):
    """DSO mit Settings-Zugriff per Feldnamen."""
    def __init__(self, *a, **kw):
        super().__init__(*a, **kw)
        self.layout = parse_inf(self.read_file("/protocol.inf").decode())

    def get(self):
        raw = self.settings_raw()
        return decode_settings(raw, self.layout)[0], raw

    def set(self, **changes):
        """z.B. set(**{'HORIZ-TB': 21}). Liest frisch, ändert nur die Felder, schreibt, verifiziert."""
        st, raw = self.get()
        new = encode_settings(changes, self.layout, raw)
        r = self.cmd(b"\x11" + new)
        if r[:1] != b"\x00":
            raise IOError(f"Write settings Status {r.hex()}")
        time.sleep(0.5)
        st2, _ = self.get()
        bad = {k: (v, st2[k]) for k, v in changes.items() if st2[k] != v}
        if bad:
            raise IOError(f"nicht übernommen: {bad}")
        return {k: (st[k], st2[k]) for k in changes}

KEY_SINGLE, KEY_RUNSTOP = 0x12, 0x13
TRIG_STATES = ["stop", "ready", "auto", "trig'd", "scan", "astop", "armed"]

def press(d, key):
    menu = d.cmd(bytes([0x13, key, 0x01]))
    d.echo(b"\x00"); time.sleep(0.2)
    return menu

def save_screen(d, path):
    from PIL import Image
    import colorsys
    data = screenshot(d, None)
    im = Image.frombytes("P", (800, 480), data)
    pal = [0, 0, 0]
    for i in range(1, 256):
        r, g, b = colorsys.hsv_to_rgb((i * 0.618) % 1, 0.7, 1)
        pal += [int(r * 255), int(g * 255), int(b * 255)]
    im.putpalette(pal)
    im.convert("RGB").save(path)
