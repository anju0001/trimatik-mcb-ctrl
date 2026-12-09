# Aus-Fenster zu festen Uhrzeiten: python3 windows.py <dev> <log> <start HH:MM:SS> <aus-sek>:<ein-sek> ...
import sys, os, time, datetime
dev, out, start = sys.argv[1], sys.argv[2], sys.argv[3]
os.system(f'stty -F {dev} 115200 raw -echo -hupcl')
fd = os.open(dev, os.O_RDWR | os.O_NONBLOCK); L = open(out, 'a', buffering=1); buf = b''
def log(s): L.write(f'{time.strftime("%H:%M:%S")} {s}\n')
def pump_until(ts):
    global buf
    while time.time() < ts:
        try: d = os.read(fd, 256)
        except BlockingIOError: d = b''
        if not d: time.sleep(0.01); continue
        buf += d
        while b'\n' in buf:
            l, buf = buf.split(b'\n', 1); log(l.decode(errors='replace').strip())
t = datetime.datetime.combine(datetime.date.today(), datetime.time.fromisoformat(start)).timestamp()
for w in sys.argv[4:]:
    off, on = map(float, w.split(':'))
    pump_until(t); os.write(fd, b'x\n'); log(f'# >>> AUS {off:g} s'); print(time.strftime('%H:%M:%S'), 'AUS', off, flush=True)
    t += off
    pump_until(t); os.write(fd, b'x\n'); log('# >>> EIN'); print(time.strftime('%H:%M:%S'), 'EIN', flush=True)
    t += on
pump_until(t)
