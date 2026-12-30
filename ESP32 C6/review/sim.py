"""EOS Lite r0.14.4 linked-code replay with an independent clocked LPC host.
The host changes LAD tCO after each LCLK rise and samples on the rise.
Taken branches cost `pen` extra cycles. The C6 measured 2. Nothing here measures the C6 or an Xbox."""
import struct, random, sys
from collections import Counter
from elftools.elf.elffile import ELFFile
from unicorn import *
from unicorn.riscv_const import *
X, PC = UC_RISCV_REG_X0, UC_RISCV_REG_PC
C, T, H = 50, 240, 120                 # 125 ps units: CPU slot, LCLK, half LCLK
RING, BUF, CUR, ROW, ROM, END = 0x10000, 0x11000, 0x12000, 0x20000, 0x40000, 0x81000
OPEN, DONE = 0x80000008, 0x40006008
IMG = bytes((i*147+(i >> 5)*29+i//4+90) & 255 for i in range(1 << 18))
SETUP = 56
CTL, BIG = 0x13000, 0x100000
FLASH = bytes((i*89+(i >> 7)*13+(i >> 15)*41+7) & 255 for i in range(1 << 20))
def own_port(a): a &= 0xffff; return a & 0xfffc == 0xec or a & 0xfffe == 0x2e or a & 0xfff8 == 0x3f8
USB = 0x6000f000
class Sim:
    def __init__(s, elf):
        e = ELFFile(open(elf, 'rb')); st = e.get_section_by_name('.symtab')
        y = st.get_symbol_by_name('consume')[0]; s.pc = y['st_value']
        s.idle = st.get_symbol_by_name('consume_idle')[0]['st_value']
        sec = e.get_section(y['st_shndx']); o = s.pc-sec['sh_addr']; code = sec.data()[o:o+y['st_size']]
        s.w = [v for v, in struct.iter_unpack('<I', code)]
        u = s.u = Uc(UC_ARCH_RISCV, UC_MODE_RISCV32)
        u.mem_map(0x40800000, 0x80000); u.mem_write(s.pc, code); u.mem_map(0x10000, 0x80000); u.mem_write(ROM, IMG)
        u.mem_map(BIG, 0x100000); u.mem_write(BIG, FLASH)
        u.mmio_map(USB, 0x1000, s.usb_read, None, s.usb_write, None)
        u.hook_add(UC_HOOK_CODE, s.step, begin=s.pc, end=s.pc+len(code)-1)
    # --- USB Serial/JTAG. The PC takes a packet some time after it is sent. ---
    def usb_free(s):
        if s.sentat is not None and s.now-s.sentat > s.pick: s.pc_got += s.fifo; s.fifo = b''; s.sentat = None
        return s.sentat is None and len(s.fifo) < 64
    def usb_read(s, u, off, size, _):
        s.now += 24*C
        if off == 4: return (2 if s.usb_free() else 0) | (4 if s.pc_send else 0)
        if off == 0:
            if not s.pc_send: s.res['READ_EMPTY'] += 1; return 0
            v = s.pc_send[0]; s.pc_send = s.pc_send[1:]; s.popped += bytes([v]); return v
        if off == 0x24: return 5 if s.pulled else int(s.now//(160000*C)) & 0x7ff
        return 2 if off == 0x4c and s.dtr else 0
    def usb_write(s, u, off, size, v, _):
        s.now += 8*C
        if off == 0:
            if not s.usb_free(): s.res['FIFO_OVERRUN'] += 1
            s.fifo += bytes([v & 255])
        elif off == 4 and v & 1: s.sentat = s.now
    # --- bus -------------------------------------------------------------
    def host(s, t):                    # nibble driven by host at t, or None
        c = (t-s.tco)//T
        return s.drv.get(c)
    def dev(s, t):
        for w, v in reversed(s.outs):
            if w <= t: return v
        return None
    def lad(s, t):
        d = s.dev(t)
        if d is not None: return d
        h = s.host(t)
        return 15 if h is None else h
    def frame_low(s, t):               # LFRAME# as the console sees it
        for w, v in reversed(s.lf):
            if w <= t: return v
        return False
    # A 1.6 Xyclops answers every memory read, unless LFRAME# goes low after the
    # command and before its SYNC. LAD must be F when LFRAME# rises again.
    def xyclops(s, t, k, cmd, n):
        low = s.frame_low(t-1)
        if low and (k < 2 or cmd != 4): s.res['LFRAME_WRONG_TIME'] += 1
        if s.waslow and not low and s.lastlad != 15: s.res['LFRAME_ROSE_EARLY'] += 1
        s.waslow, s.lastlad = low, n
        if low and not s.aborted: s.aborted = True; s.cell[k] += 1
        if cmd == 4 and k == s.length+1 and not s.aborted: s.res['XYCLOPS_ANSWERED'] += 1
    def strobed(s, t):
        for w, v in reversed(s.strb):
            if w+s.sd <= t: return v
        return 0
    # --- LCLK rise -------------------------------------------------------
    def rise(s, r):
        t = r*T
        n = s.lad(t-1)
        # PARLIO
        if s.cap is None and s.strobed(t): s.cap = [] ; s.wait_excl = s.excl
        if s.cap is not None:
            if s.wait_excl: s.wait_excl = 0
            else:
                s.cap.append(n)
                if len(s.cap) == 12:
                    s.pub.append((t+s.dma, bytes(16*a+b for a, b in zip(s.cap[::2], s.cap[1::2])))); s.cap = None
        # contention: host and device both driving
        if s.host(t-1) is not None and s.dev(t-1) is not None: s.res['contention'] += 1
        if s.fr is None: return
        cmd, adr, start = s.fr; k = r-1-start       # cell just sampled
        if k < 0: return
        s.xyclops(t, k, cmd, n)
        own = cmd == 4 or cmd in (0, 2) and own_port(adr)
        if not own:
            if k >= s.length+14:   # idle clocks measured on a 1.4 console
                s.finish(r, 'other_ok' if s.grants == s.g0 else 'OTHER_DRIVEN')
            return
        if k < s.length+1: return
        if s.phase == 'sync':
            stable = s.dev(t-SETUP) == s.dev(t-1)
            if n == 5 : s.wait += 1; s.late = max(s.late, s.none); s.none = 0
            elif n == 0 and s.dev(t-1) is not None and s.wait:
                s.phase = 'tar' if cmd == 2 else 'lo'; s.setup_ok &= stable
            else:
                s.none += 1
                if s.none >= 13: s.finish(r, 'no_sync'); return
            if s.wait > 2000: s.finish(r, 'hang')
        elif s.phase == 'lo': s.lo = n; s.setup_ok &= stable_(s, t); s.phase = 'hi'
        elif s.phase == 'hi':
            s.setup_ok &= stable_(s, t); s.phase = 'tar'; s.val = s.lo | n << 4
        elif s.phase == 'tar': s.phase = 'tar2'
        elif s.phase == 'tar2':
            s.maxwait = max(s.maxwait, s.wait)
            if cmd == 4: ok = s.val == (IMG[adr & 0x3ffff] if s.big is None else FLASH[s.big | adr & s.mask])
            elif cmd == 2: ok = n == 15
            else: ok = s.serial_read(adr & 0xffff, s.val) if adr & 0xffff not in range(0xec, 0xf0) else s.val == s.ioread(adr & 3)
            if cmd == 2: (s.iowrite if adr & 0xffff in range(0xec, 0xf0) else s.serial_write)(adr & (3 if adr & 0xffff in range(0xec, 0xf0) else 0xffff), s.wdata)
            s.finish(r, ('good' if s.setup_ok else 'good_late_setup') if ok else 'WRONG_BYTE')
    # What the Super I/O must do, written from ModXo's uart_16550.c and LPC47M152.c.
    def serial_write(s, p, v):
        if p == 0x2e:
            if not s.cfg: s.cfg = v == 0x55
            elif v == 0xaa: s.cfg = False
            else: s.idx = v
        elif s.dtr and p == 0x3f8: s.want += bytes([v])
        elif s.dtr and p not in (0x2f, 0x3fd, 0x3fe): s.ur[p & 7] = v
    def serial_read(s, p, v):
        s.seen.append((p, v)); u = s.ur; n = p & 7
        if p == 0x2e: return v == (s.idx if s.cfg else 255)
        if p == 0x2f: return v == ({0x26: 0x2e, 0x27: 0}.get(s.idx, 255) if s.cfg and s.dtr else 255)
        if not s.dtr: return v == (255 if n == 5 else 0)
        if n == 0: s.taken += bytes([v]) if v else b''; return True
        if n == 5: return v & 0x9e == 0 or s.pulled and v == 255
        return v == (0 if n == 6 else u[n])
    # What the command registers must do, written from commands.h.
    def moved(s, v):
        s.ptr += 1; s.sum += v; s.reg[0x20] = s.ptr & 255; s.reg[0x21] = s.ptr >> 8 & 255; s.reg[0x22] = s.sum & 255
    def ioread(s, p):
        if p == 0: return s.index
        if p == 2: return 0x55
        if p == 3: return s.ef
        if s.index != 4: return s.reg[s.index & 63]
        v = s.page[s.ptr & 255]; s.moved(v); return v
    def iowrite(s, p, v):
        if p == 0:
            s.index = v
            if v == 4: s.ptr = s.reg[0x23]; s.sum = 0; s.reg[0x20:0x23] = bytes((s.ptr, 0, 0))
        elif p == 1:
            if s.index == 4: s.page[s.ptr & 255] = v; s.moved(v)
            else:
                s.reg[s.index & 63] = v
                if s.index & 63 in (5, 13): s.reg[5] = s.reg[6] = 1; s.gone = True
        elif p == 3:
            s.ef = v; b = s.tab.get(v & 15)
            if b: s.big, s.mask = b; s.reg[0x37] = v & 15
    def finish(s, r, what):
        s.res[what] += 1; s.log.append(what); s.fr = None; s.nextframe(r)
    def data(s, adr):
        s.wdata = adr >> 16 & 255; return [s.wdata & 15, s.wdata >> 4]
    def nextframe(s, r):
        s.i += 1
        if s.i >= len(s.frames): s.drv = {}; return
        cmd, adr, gap = s.frames[s.i]; a = r+gap
        seq = [0, cmd]
        if cmd == 4: seq += [(adr >> j) & 15 for j in range(28, -1, -4)]+[15]
        elif cmd == 6: seq += [(adr >> j) & 15 for j in range(28, -1, -4)]+[s.rnd.randrange(16) for _ in range(2)]+[15]
        else: seq += [(adr >> j) & 15 for j in range(12, -1, -4)]+([s.data(adr)] if 0 else s.data(adr) if cmd == 2 else [])+[15]
        s.drv = {a+j: v for j, v in enumerate(seq)}; s.length = len(seq)
        s.fr = (cmd, adr, a); s.phase = 'sync'; s.wait = s.none = 0; s.setup_ok = True; s.aborted = False; s.g0 = s.grants; s.lo = 0
    # --- CPU -------------------------------------------------------------
    def step(s, u, pc, size, _):
        s.now += C
        if s.on and pc != s.prev+4: s.now += C*s.pen
        s.prev = pc
        if pc == s.idle:
            s.on = True
            if s.i >= len(s.frames): u.reg_write(X+27, 1)
        while (s.r+1)*T <= s.now: s.r += 1; s.rise(s.r)
        while s.pub and s.pub[0][0] <= s.now:
            _, b = s.pub.pop(0); d = RING+12*(s.slot % 16)
            if struct.unpack('<I', u.mem_read(d, 4))[0] != OPEN: s.res['RING_FULL'] += 1; continue
            u.mem_write(BUF+8*(s.slot % 16), b); u.mem_write(d, struct.pack('<I', DONE)); s.slot += 1
        w = s.w[(pc-s.pc)//4]
        if w == s.fetch and s.miss:
            line = u.reg_read(X+5) >> 5
            if line != s.line and line << 5 >= BIG: s.line = line; s.now += s.miss
        if w & 127 != 115: return
        csr, op, src, dst = w >> 20, (w >> 12) & 7, (w >> 15) & 31, (w >> 7) & 31
        if csr == 0x804:
            t = s.now-s.lag
            u.reg_write(X+dst, s.lad(t) << 4 | (t % T < H))
        else:
            v = src if op == 5 else u.reg_read(X+src)
            at = s.now+s.od
            if csr == 0x803:
                s.lf.append((at, bool(v & 16))); del s.lf[:-6]; v &= 15
                if v and not s.oe: s.grants += 1; s.first = at; s.oet.append(at-(s.fr[2]*T+s.tco) if s.fr else None)
                s.oe = bool(v)
            else: s.out = v & 15; s.strb.append((s.now, v >> 4 & 1)); del s.strb[:-6]
            s.outs.append((at, s.out if s.oe else None)); del s.outs[:-12]
        u.reg_write(PC, pc+4)
    def run(s, frames, pen=2, tco=5, lag=100, od=0, sd=0, dma=480, excl=0, seed=0, phase=0, early=0, tab=None, miss=0, dtr=True, pc=b'', pick=400000, pulled=False):
        s.pulled = pulled
        s.dtr, s.pc_send, s.pick = dtr, pc, pick; s.fifo = s.pc_got = s.want = s.popped = s.taken = b''; s.sentat = None; s.cfg = False; s.idx = s.dlm = 0; s.ur = bytearray(8); s.seen = []; s.late = 0
        s.tab, s.miss, s.line, s.fetch = tab or {}, miss*8, 0, 0x0002c303; s.big = None; s.mask = 0x3ffff; s.ef = 1; s.wdata = 0
        s.index = s.ptr = s.sum = 0; s.reg = bytearray(64); s.page = bytearray(256); s.gone = False
        s.mode = early; s.u.mem_write(BUF, bytes(1024))
        u = s.u; s.pen, s.tco, s.lag, s.od, s.sd, s.dma, s.excl = pen, tco*8, lag, od, sd, dma, excl
        s.rnd = random.Random(seed); s.now = phase; s.r = 0; s.on = False; s.prev = 0; s.oe = False; s.out = 5
        s.outs = [(-1 << 40, None)]; s.strb = [(-1 << 40, 0)]; s.cap = None; s.pub = []; s.slot = 0; s.res = Counter(); s.log = []
        s.lf = [(-1 << 40, False)]; s.waslow = False; s.lastlad = 15; s.cell = Counter(); s.oet = []; s.frames = frames; s.i = -1; s.grants = 0; s.maxwait = 0; s.nextframe(20)
        for i in range(16):
            u.mem_write(RING+12*i, struct.pack('<III', OPEN, BUF+8*i, RING+12*((i+1) % 16))); u.mem_write(BUF+8*i, bytes(8))
        u.mem_write(CUR, struct.pack('<I', RING))
        for r, v in ((1, END), (2, 0x88000), (10, BUF), (11, ROW), (12, CTL), (13, s.mode)): u.reg_write(X+r, v)
        u.mem_write(CTL, bytes(1024)); u.mem_write(CTL, struct.pack('<IIBB', 0x3ffff, ROM, 0x55, 1))
        for i, (o, m) in s.tab.items(): u.mem_write(CTL+24+8*i, struct.pack('<II', *((m, ROM) if o is None else (m, BIG+o))))
        u.emu_start(s.pc, END, count=10**8); s.raw = u.reg_read(X+10)
        if s.i < len(s.frames): s.res['STOPPED_%#x' % (s.raw & 0x800003ff)] += 1
        return s.res
def stable_(s, t): return s.dev(t-SETUP) == s.dev(t-1)
