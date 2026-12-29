"""python3 review/replay.py build/eos_lite.elf   (needs pyelftools, unicorn 2.1.4)"""
import sys
sys.dont_write_bytecode = True
from sim import *
s = Sim(sys.argv[1]); r = random.Random(7); bad = 0
# A branch out of range compiles to two instructions and shifts the samples.
f = (s.idle-s.pc)//4; f = next(i for i in range(f, len(s.w)) if s.w[i:i+1] == [0x13] and s.w[i+2] >> 20 == 0x804 and s.w[i+7] >> 20 == 0x804 and s.w[i+2] & 127 == s.w[i+7] & 127 == 115)
near = sum((w & 0x707f) == 0x6063 and (((w >> 31 and -4096) | (w & 0x80) << 4 | w >> 20 & 0x7e0 | w >> 7 & 0x1e)//4+i) == f for i, w in enumerate(s.w))
print('sampling path spacing', 'ok' if near == 388 else 'SHIFTED', near); bad += near != 388
def rd(g, a=None): return (4, 0xff000000 | (r.randrange(1 << 24) if a is None else a), g)
def go(name, fr, must=True, **k):
    global bad
    res = dict(s.run(fr, **k)); want = sum(f[0] == 4 for f in fr); ok = res.get('good', 0) == want and not any('LFRAME' in x or 'XYC' in x for x in res)
    bad += must and not ok; print('%-30s' % name, res, 'max WAIT', s.maxwait, '' if ok else '<-- losses', flush=True)
for t in (2, 5, 8, 11): go('steady, tCO %d ns' % t, [rd(r.choice((0, 1, 2, 4, 13))) for _ in range(1500)], tco=t)
go('20000 consecutive offsets', [rd(1, i) for i in range(20000)])
for t in (2, 5, 11): go('after pauses, tCO %d ns' % t, [rd(r.randrange(5, 700)) for _ in range(1500)], must=False, tco=t)
fr = []
for _ in range(500): fr += [(r.choice((0, 2, 6)), r.randrange(1 << 16), 60), rd(r.randrange(10, 40))]
go('writes and I/O, then reads', fr)
ev = [struct.unpack('<BBHI', s.u.mem_read(BUF+20+8*i, 8)) for i in range(14)]
want = [(c, a, n) for n, (c, a, _) in enumerate(fr[::2])][:14]
ok = all(e[0] == c and e[3] == n and (c == 6 or e[2] == a) for e, (c, a, n) in zip(ev, want))
print('  logged cycles', 'ok' if ok else ('WRONG', ev, want)); bad += not ok
off = [*range(0x100, 0x120), *range(0x122, 0x140), *range(0x147, 0x150), *range(0x20, 0x30)]
go('gaps of 2 and 7, then a jump', [rd(0, o) for o in off])
g = struct.unpack('<5I', s.u.mem_read(BUF, 20)); k = struct.unpack('<4I', s.u.mem_read(BUF+168, 16)); j = struct.unpack('<4I', s.u.mem_read(BUF+200, 16))
ok = g == (0, 0, 2, 2, 0x30) and k == (32, 2 << 24 | 0x122, 62, 7 << 24 | 0x147) and j == (0, 0x100, 71, 0x20)
print('  logged gaps', 'ok' if ok else ('WRONG', g, k, j)); bad += not ok
for d in (0, 20, 40, 80): go('output delay %.1f ns' % (d/8), [rd(r.choice((0, 1, 5))) for _ in range(500)], od=d)
for l in (80, 100, 120, 160): go('input delay %.1f ns' % (l/8), [rd(r.choice((0, 1, 5))) for _ in range(500)], lag=l)
for e, pads in ((0, (0, 5, 10)), (1, (5, 10, 15)), (2, (10, 15, 20, 25)), (3, (20, 25, 30))):
    for p in pads: go('setting %d, pads %d ns' % (e, p), [rd(r.choice((0, 0, 1, 4, 12))) for _ in range(400)], early=e, od=p*4, lag=100+p*4)
# Xenium registers and bank switching.
def ior(p, g): return (0, p, g)
def iow(p, v, g): return (2, v << 16 | p, g)
def chk(name, fr, n=None, must=True, **k):
    global bad
    res = dict(s.run(fr, **k)); ok = res == {'good': len(fr)} or res == {'good': sum(1 for f in fr if s_own(f)), 'other_ok': sum(1 for f in fr if not s_own(f))}
    bad += must and not ok; print('%-34s' % name, res, 'max WAIT', s.maxwait, '' if ok else '<-- losses', flush=True)
def s_own(f): return f[0] == 4 or f[0] in (0, 2) and own_port(f[1])
tab = {1: (None, 0x3ffff), 3: (0, 0x3ffff), 4: (0x40000, 0x3ffff), 5: (0x80000, 0x7ffff), 9: (0, 0xfffff)}
def mix(n, gaps):
    out = []
    for _ in range(n):
        c = r.randrange(14); g = r.choice(gaps)
        if c < 6: out.append(rd(g))
        elif c == 6: out.append(ior(r.choice((0xee, 0xef)), g))
        elif c == 7: out.append(iow(0xee, r.randrange(256), g))
        elif c == 8: out.append(iow(0xef, r.randrange(256), g))
        elif c == 9: out.append(iow(0xec, r.choice([4, 4, 4, *(i for i in range(256) if i & 63 not in (5, 13))]), g))
        elif c == 10: out.append(iow(0xed, r.randrange(256), g))
        elif c == 11: out.append(ior(0xec, g))
        elif c == 12: out.append(ior(0xed, g))
        else: out.append((r.choice((0, 2)), r.choice((0x4e, 0x2d, 0x30, 0x12e, 0x102e, 0x2f8, 0x3f7, 0x400, 0x13f8, 0x80, 0xeb, 0xf0, 0x1ec, 0x1ee, 0xaed, 0xcfe, 0x10ef)) | (r.randrange(256) << 16), max(g, 14)))
    return out
for t in (2, 5, 8, 11): chk('registers and banks, tCO %d ns' % t, mix(1500, (1, 2, 4, 9, 13)), tco=t, tab=tab)
for t in (2, 11): chk('same, back to back, tCO %d ns' % t, mix(1500, (0,)), tco=t, tab=tab)
# A read right after each unclaimed port, while the first 14 are being logged.
for t in (2, 11):
    for q in (0x80, 0x2d, 0x4e, 0x12e, 0x2f8, 0x3f7, 0x400, 0xcfe): chk('read after port 0x%x, tCO %d ns' % (q, t), [f for _ in range(60) for c in (0, 2) for f in ((c, q | r.randrange(256) << 16, 14), rd(0))], tco=t, tab=tab)
for miss in (1200, 2100): chk('same, flash miss %d ns' % miss, mix(1500, (1, 2, 4, 9)), tab=tab, miss=miss)
for e, pads in ((0, (0, 10)), (1, (5, 15)), (2, (10, 25)), (3, (20, 30))):
    for p in pads: chk('registers, setting %d, pads %d ns' % (e, p), mix(500, (1, 4, 12)), early=e, od=p*4, lag=100+p*4, tab=tab)
# Page buffer traffic, as the loader sends it.
def same(name):
    global bad
    m = s.u.mem_read; ok = m(CTL+168, 64) == s.reg and m(CTL+232, 256) == s.page
    bad += not ok; print('  registers and buffer', 'ok' if ok else 'WRONG')
for g in (0, 1, 3, 20):
    d = [r.randrange(256) for _ in range(256)]
    fr = [iow(0xec, 4, 9)]+[iow(0xed, v, g) for v in d]+[f for i in (0x20, 0x21, 0x22) for f in (iow(0xec, i, g), ior(0xed, g))]
    fr += [iow(0xec, 4, g)]+[ior(0xed, g) for _ in d]+[f for i in (0x20, 0x21, 0x22) for f in (iow(0xec, i, g), ior(0xed, g))]
    chk('page out and back, gap %d' % g, fr, must=g > 0, tab=tab)
    if g: same('')
# Chunks that start anywhere in the page, written and read out of order.
fr = []
for k in (240, 0, 16, 128, 255, 7):
    n = min(16, 256-k); fr += [iow(0xec, 0x23, 20), iow(0xed, k, 20), iow(0xec, 4, 20)]+[iow(0xed, r.randrange(256), 30) for _ in range(n)]
    fr += [iow(0xec, 0x20, 20), ior(0xed, 20), iow(0xec, 0x21, 20), ior(0xed, 20), iow(0xec, 0x22, 20), ior(0xed, 20), iow(0xec, 4, 20)]+[ior(0xed, 30) for _ in range(n)]
chk('chunks at any position', fr, tab=tab); same('')
# A start must finish its own cycle, return to C, and leave STATUS busy.
for e in range(4):
    for i in (5, 13):
        fr = [iow(0xec, i, 9), iow(0xed, 1, 9)]; res = dict(s.run(fr, early=e, od=e*40, lag=100+e*40, tab=tab))
        t = s.now/8000-s.r*0; ok = res == {'good': 2} and s.u.mem_read(CTL+168+6, 1)[0] == 1 and s.u.mem_read(CTL+168+5, 1)[0] == 1 and not s.oe
        bad += not ok; print('start, register %d, setting %d' % (i, e), res, 'returned %#x after %.1f us' % (s.raw, t), '' if ok else '<-- WRONG')
# Where the abort starts: 0 START, 1 command, 2 to 9 address, 10 and 11 turnaround.
for e, pads in ((0, (0, 10)), (1, (5, 15)), (2, (10, 25)), (3, (20, 30))):
    for q in pads:
        go('1.6, setting %d, pads %d ns' % (e, q), [rd(r.choice((0, 0, 1, 4, 12))) for _ in range(1500)], early=e, od=q*4, lag=100+q*4)
        print('  LFRAME# first low in cell', dict(sorted(s.cell.items())))
# Super I/O and serial port, with a PC that has the port open or not.
for d, q in ((0, 0), (2, 25)):
    s.run([rd(9) for _ in range(300)]+[ior(0xef, 9) for _ in range(300)], early=d, od=q*4, lag=100+q*4, tab=tab); print('BIOS and bank reads, pads %d ns: first WAIT late by' % q, s.late)
def serial(name, fr, text=None, must=True, **k):
    global bad
    res = dict(s.run(fr, tab=tab, **k)); m = s.u.mem_read
    head, tail = m(CTL+500, 1)[0], m(CTL+501, 1)[0]; ring = m(CTL+512, 256); left = bytes(ring[(tail+i) & 255] for i in range((head-tail) & 255))
    out = s.pc_got+s.fifo+left; ok = res == {'good': len(fr)} and (text is None or out == text)
    bad += must and not ok; print('%-40s' % name, res, 'first WAIT late by', s.late, 'max WAIT', s.maxwait, '' if ok else '<-- WRONG', flush=True)
def smix(n, gaps):
    out = []
    for _ in range(n):
        p = r.choice((0x2e, 0x2e, 0x2f, 0x3f8, 0x3f9, 0x3fa, 0x3fb, 0x3fc, 0x3fd, 0x3fd, 0x3fe, 0x3ff)); g = r.choice(gaps)
        out.append(ior(p, g) if r.random() < .5 else iow(p, r.choice((0x55, 0xaa, 0x26, 0x27, 3, 0x83, 0x1f, r.randrange(256))), g) if p not in (0x3fd, 0x3fe) else ior(p, g))
        if r.random() < .3: out.append(rd(g))
    return out
for d in (True, False):
    for t in (2, 5, 8, 11): serial('serial and reads, tCO %d ns, port %s' % (t, 'open' if d else 'closed'), smix(1200, (2, 4, 9, 13)), tco=t, dtr=d)
for e, pads in ((0, (0, 10)), (1, (5, 15)), (2, (10, 25)), (3, (20, 30))):
    for q in pads: serial('serial, setting %d, pads %d ns' % (e, q), smix(500, (4, 12)), early=e, od=q*4, lag=100+q*4)
msg = bytes(r.randrange(1, 256) for _ in range(240))
serial('burst of 240 bytes without polling', [iow(0x3f8, c, 20) for c in msg], msg)
big = bytes(r.randrange(1, 256) for _ in range(3000)); fr = []
for c in big: fr += [ior(0x3fd, 20), iow(0x3f8, c, 20)]
serial('3000 bytes, status read before each', fr, big, pick=100000)
fr = [f for _ in range(200) for f in (ior(0x3fd, 20), ior(0x3f8, 20))]
serial('200 bytes from the PC', fr, pc=msg[:200]); ok = s.popped == s.taken == msg[:200]; bad += not ok; print('  received', 'ok' if ok else 'WRONG')
stop = [iow(0x3f8, 65, 4) for _ in range(300)]+[ior(0x3fd, 4) for _ in range(20100)]
for g in (False, True):
    serial('cable pulled' if g else 'PC stops reading', stop, pick=1 << 60, pulled=g)
    v = [v for q, v in s.seen if q == 0x3fd]; ok = not v[10] & 0x20 and (v[-1] == 255 if g else not v[-1] & 0x20); bad += not ok; print('  waits' if not g else '  lets go', 'ok' if ok else 'WRONG')
fr = [iow(0x3fb, 0x83, 20), iow(0x3f8, 1, 20), iow(0x3f9, 0, 20), iow(0x3fb, 3, 20)]
serial('baud rate setup sends one byte, as ModXo', fr, b'\x01')
serial('0xAA empties the buffers', [iow(0x2e, 0x55, 4)]+[iow(0x3f8, 66, 4) for _ in range(100)]+[iow(0x2e, 0xaa, 4)]+[rd(4) for _ in range(50)], pick=1 << 60, pc=b'12345678'); m = s.u.mem_read(CTL+500, 2); ok = m[0] == m[1] and not s.pc_send; bad += not ok; print('  empty', 'ok' if ok else 'WRONG', 'left', len(s.pc_send))
print('FAIL' if bad else 'PASS'); sys.exit(bool(bad))
