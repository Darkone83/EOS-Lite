"""Quiet periods that end while a loader starts must not take the scan off the bus.
The test ends one about every 60 probes. The real rate is one in 160 ms. The jump at the end
of a scan pass can miss a START, as in replay.py, so allow one loss in 2000 periods.
python3 review/stay.py build/eos_lite.elf   (needs pyelftools, unicorn 2.1.4)"""
import sys
sys.dont_write_bytecode = True
import sim
from sim import *
STAY = 776
r = random.Random(11); bad = 0
class Stay(Sim):
    stay = 0; ended = 0
    def step(s, u, pc, size, x):
        super().step(u, pc, size, x)
        # The quiet counter runs out at a random step of the scan.
        if s.i < len(s.frames) and s.idle <= pc < s.idle+3200 and s.w[(pc-s.pc)//4] >> 20 == 0x804 and r.randrange(60) == 0:
            u.reg_write(X+27, 1); s.ended += 1
    def run(s, frames, **k):
        s.ended = 0; w = s.u.mem_write
        def start(u, pc, size, x): w(CTL+STAY, struct.pack('<I', s.stay))
        h = s.u.hook_add(UC_HOOK_CODE, start, begin=s.pc, end=s.pc); v = super().run(frames, **k); s.u.hook_del(h); return v
s = Stay(sys.argv[1]); tab = {1: (None, 0x3ffff), 2: (0x80000, 0x7ffff), 10: (0x40000, 0x3ffff)}
def rd(g): return (4, 0xff000000 | r.randrange(1 << 24), g)
def iow(p, v, g): return (2, v << 16 | p, g)
for early, pads in ((0, 0), (1, 10), (2, 20), (3, 30)):
    for tco in (2, 5, 11) if not early else (5,):
        fr = []
        for _ in range(300):
            b = r.choice((1, 2, 10)); g = r.randrange(200, 700)
            fr += [iow(0xef, b, g), iow(0xef, b, r.randrange(4, 30))]+[rd(r.choice((0, 1, 4, 13))) for _ in range(4)]+[iow(0xee, 5, r.randrange(200, 700))]
        s.stay = 1 << 30
        # The end of the test is a quiet period too, so let the last one leave.
        n = len(fr)
        def step(u, pc, size, x, s=s):
            if s.i >= n: u.mem_write(CTL+STAY, bytes(4))
        h = s.u.hook_add(UC_HOOK_CODE, step, begin=s.idle, end=s.idle)
        res = dict(s.run(fr, early=early, tco=tco, od=pads*4, lag=100+pads*4, tab=tab)); s.u.hook_del(h)
        lost = n-res.get('good', 0); ok = lost*2000 <= s.ended and set(res) <= {'good', 'no_sync'}; bad += not ok
        print('setting %d, tCO %2d ns: %d cycles, %d periods ended' % (early, tco, n, s.ended), res, '' if ok else '<-- losses', flush=True)
s.stay = 0; res = dict(s.run([rd(400) for _ in range(300)], tab=tab)); ok = any('STOPPED' in k for k in res); bad += not ok
print('without a loader it returns as before', 'ok' if ok else ('WRONG', res))
print('PASS' if not bad else 'FAIL %d' % bad); sys.exit(bool(bad))
