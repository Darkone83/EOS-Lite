#!/usr/bin/env python3
"""EOS Lite Manager: BIOS banks, LED colors, and firmware over USB.

Works on Windows, macOS, and Linux with Python 3.9 or later. The first start
downloads what is missing (PySide6 and esptool) into .eos-lite-manager in your
home folder. It doesn't change your other Python packages.

Disconnect the board from the console before you connect USB.
Run without a command to open the window. Commands:

  python eos_lite_manager.py list
  python eos_lite_manager.py flash bios.bin --name "My BIOS" --color blue --boot
  python eos_lite_manager.py flash big.bin --bank recovery
  python eos_lite_manager.py boot 2
  python eos_lite_manager.py boot loader
  python eos_lite_manager.py color 2 FF8000
  python eos_lite_manager.py rename 2 "Other BIOS"
  python eos_lite_manager.py save 2 copy.bin
  python eos_lite_manager.py erase 3
  python eos_lite_manager.py brightness 40
  python eos_lite_manager.py backup
  python eos_lite_manager.py restore full-flash.bin
  python eos_lite_manager.py restore-banks "Backup 01" --bank 1 --bank 5
  python eos_lite_manager.py firmware
  python eos_lite_manager.py loader my-packed-loader.bin
  python eos_lite_manager.py loader my-packed-loader.bin --clean
  python eos_lite_manager.py remove-loader --start 2
  python eos_lite_manager.py recovery-mode my-packed-recovery.bin

"loader" backs up the board, then replaces only the loader. Your banks and settings
stay. With --clean, it erases the board, installs everything again, and puts your
banks and settings back from the backup.

"restore-banks" also reads the backups that EOS Lite Updater saves on the Xbox.

To choose a port, add -p before the command, such as -p COM9 on Windows,
-p /dev/cu.usbmodem101 on macOS, or -p /dev/ttyACM0 on Linux.
"""
import argparse, collections, hashlib, importlib.util, os, re, struct, subprocess, sys, tempfile, threading, time, zlib

MANAGER = '1.5'
FLASH_BYTES = 0x800000

SLOT = 0x40000
META, IMAGE, RECOVERY_AT = 0x190000, 0x200000, 0x400000
RESCUE_AT = 0x700000                     # image for recovery mode, since r0.13.0
MORE_AT = 0x500000                       # banks 5 to 12, since r0.14.0
IMAGE_BYTES = 0x200000
TABLES = (META + 0x1000, META + 0x2000)
SETTINGS_AT = META + 0x3000              # one page, written by the loader
OLD_BIOS = 0x180000                      # where r0.7.2 and earlier keep the BIOS
SIZES = {SLOT << i: i for i in range(3)}
REC = 4
LOADER_AT, LOADER_BYTES = 0x100000, 0x100000   # part of the image that the packer fills
# A bank has an index: 0 to 3 for banks 1 to 4, 4 for recovery, and 5 to 12 for banks 5 to 12.
MAIN, MORE = range(4), range(5, 13)
BANKS = (*MAIN, *MORE, REC)              # in the order that people expect
IDS = (3, 4, 5, 6, 13, *range(16, 24))   # power-on choice: an 0xEF value, or 16 to 23 for banks 5 to 12
LOADER_ID, OLD_RECOVERY_ID = 1, 10       # r0.8.0 used 10 for recovery
LABEL = ('bank 1', 'bank 2', 'bank 3', 'bank 4', 'recovery', *('bank %d' % i for i in range(5, 13)))
UNSET = 0xFFFFFF
COLORS = dict(red=0xFF0000, green=0x00FF00, blue=0x0000FF, yellow=0xFFC000, orange=0xFF5000,
              cyan=0x00FFFF, magenta=0xFF00FF, purple=0x8000FF, white=0xF0F0F0, off=0x000000)
DEFAULT_COLOR = (0x0000FF, 0x00FF00, 0xFFC000, 0xFF00FF, 0xFF5000,
                 0x00FFFF, 0x8000FF, 0xF0F0F0, 0xFF0000, 0x0000FF, 0x00FF00, 0xFFC000, 0xFF00FF)
LAYOUT = struct.Struct('<4sBB2x' + '8s' * 4 + '4x4s12s4x4sBBBBB3sI' + '16s' * 5 + '92s')


class Stop(Exception):
    pass


# Setup. Packages go into a private environment, because many systems don't
# let pip change the main Python.
PACKAGES = {'PySide6.QtWidgets': 'PySide6_Essentials>=6.5', 'esptool': 'esptool>=4.7,<6'}
FIND = """import importlib.util as u, importlib.metadata as d, re, sys
def ok(n):
    try:
        if not u.find_spec(n): return False
    except (ImportError, ValueError): return False
    if n != 'esptool': return True
    try: v = tuple(map(int, re.findall('[0-9]+', d.version(n))[:2]))
    except d.PackageNotFoundError: return True
    return (4, 7) <= v < (6,)
"""


def missing(names):
    space = {}
    exec(FIND, space)
    return [n for n in names if not space['ok'](n)]


def setup_folder():
    # Not in AppData: Python from the Microsoft Store sees a different copy of it.
    return os.path.join(os.path.expanduser('~'), '.eos-lite-manager', 'python%d.%d' % sys.version_info[:2])


def prepare(names):
    """Return None if this Python has the packages, or the path of a Python that does."""
    if not missing(names):
        return None
    if os.environ.get('EOS_LITE_SETUP'):
        raise Stop('Setup finished, but these are still missing: %s. Delete %s, then start again.'
                   % (', '.join(PACKAGES[n] for n in missing(names)), setup_folder()))
    folder = setup_folder()
    python = os.path.join(folder, *(('Scripts', 'python.exe') if os.name == 'nt' else ('bin', 'python')))

    def works(code):
        try:
            return subprocess.run([python, '-c', code] + list(names), stdout=subprocess.DEVNULL,
                                  stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL).returncode == 0
        except OSError:
            return False
    if works(FIND + 'sys.exit(not all(map(ok, sys.argv[1:])))'):
        return python
    print('First start: downloading %s.\nThis happens once and needs an internet connection.\n'
          % ' and '.join(re.match(r'\w+', PACKAGES[n]).group().replace('_Essentials', '') for n in names), flush=True)
    if not works('import pip'):             # new, incomplete, or made by a Python that is gone
        done = subprocess.run([sys.executable, '-m', 'venv', '--clear', folder], stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
        if done.returncode:
            words = done.stdout.decode('utf-8', 'replace').strip()
            if 'ensurepip' in words or 'No module named venv' in words:
                raise Stop('This Python cannot create environments yet. On Debian and Ubuntu, run this, then start again:'
                           '\n\n    sudo apt install python3-venv')
            raise Stop('Could not create %s.\n\n%s' % (folder, words[-900:]))
    if subprocess.run([python, '-m', 'pip', 'install', '--disable-pip-version-check'] + [PACKAGES[n] for n in names],
                      stdin=subprocess.DEVNULL).returncode:
        raise Stop('The download did not finish. Check your internet connection, then start again. '
                   'The messages before this one say what went wrong.')
    print('\nReady.', flush=True)
    return python


def start_again(python, args):
    """Run this script with another Python. Return its exit code."""
    env = dict(os.environ, EOS_LITE_SETUP='1')
    command = [python, os.path.abspath(__file__)] + list(args)
    if os.name == 'nt':
        return subprocess.call(command, env=env)
    os.execve(python, command, env)


def port_problem(port):
    """Linux: say how to get access to a port that belongs to a group."""
    if not port or not sys.platform.startswith('linux') or not os.path.exists(port) or os.access(port, os.R_OK | os.W_OK):
        return None
    import grp
    try:
        group = grp.getgrgid(os.stat(port).st_gid).gr_name
    except KeyError:
        group = 'dialout'
    if group == 'root':
        return 'Your user cannot open %s. Add a udev rule for USB ID 303a:1001, then connect the board again.' % port
    return ('Your user cannot open %s. Run this command, sign out, and sign in again:\n\n    sudo usermod -aG %s "$USER"'
            % (port, group))


# Partitions that this tool writes to: name, offset, size.
EXPECTED = (('bank_meta', META, 0x10000), ('bank0', IMAGE, IMAGE_BYTES))
RESCUE = ('rescue', RESCUE_AT, 0x100000)
LAYOUTS = ({('stage', RECOVERY_AT, 0x200000)}, {('stage', RECOVERY_AT, 0x100000), RESCUE})   # to r0.12.1, and since


def known_layout(table):
    """Check a partition table. Banks and loader are in the same place in both versions."""
    found = parse_partitions(table)
    return set(EXPECTED) <= found and any(x <= found for x in LAYOUTS)


def has_rescue_space(flash):
    return RESCUE in parse_partitions(flash.read(0x8000, 0xC00))


def has_rescue(flash):
    return has_rescue_space(flash) and loader_sizes(flash.read(RESCUE_AT, 16)) is not None


def parse_partitions(b):
    found = set()
    for k in range(0, len(b) - 31, 32):
        if b[k:k+2] != b'\xaa\x50':
            break
        at, size = struct.unpack('<II', b[k+4:k+12])
        found.add((b[k+12:k+28].split(b'\0')[0].decode('ascii', 'replace'), at, size))
    return found


class Board:
    """Flash access through esptool."""
    def __init__(self, port=None, progress=None):
        self.port, self.progress = port, progress or (lambda percent: None)

    def run(self, *args):
        problem = port_problem(self.port)
        if problem:
            raise Stop(problem)
        cmd = [sys.executable, '-m', 'esptool', '--chip', 'esp32c6']
        if self.port:
            cmd += ['-p', self.port]
        try:                                 # esptool 5 spells read_flash with a hyphen
            from importlib.metadata import version
            if int(version('esptool').split('.')[0]) >= 5:
                args = (args[0].replace('_', '-'),) + args[1:]
        except (ImportError, ValueError):
            pass
        quiet = {'creationflags': subprocess.CREATE_NO_WINDOW} if os.name == 'nt' else {}
        job = subprocess.Popen(cmd + [str(a) for a in args], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               stdin=subprocess.DEVNULL, env=dict(os.environ, PYTHONUNBUFFERED='1', PYTHONIOENCODING='utf-8'), **quiet)
        text = ''
        for piece in iter(lambda: job.stdout.read1(4096), b''):
            text += piece.decode('utf-8', 'replace')
            seen = re.findall(r'(\d+(?:\.\d+)?) ?%', text[-400:])
            if seen:
                self.progress(min(100.0, float(seen[-1])))
        if job.wait():
            if 'No module named' in text and 'esptool' in text:
                raise Stop('esptool is not installed. Close this app and start it again to install it.')
            raise Stop('esptool could not finish. Check that the board is off the console, and check the USB cable and port. '
                       'If the board does not respond, hold BOOT while you connect USB, then try again.\n\n' + text.strip()[-900:])

    def check(self):
        """Refuse to write banks to a board that has a different layout."""
        if not known_layout(self.read(0x8000, 0xC00)):
            raise Stop('This board does not have the EOS Lite partition layout. Install the EOS Lite firmware first.')

    def read(self, at, n):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, 'read.bin')
            self.run('read_flash', hex(at), hex(n), path)
            with open(path, 'rb') as f:
                data = f.read()
        if len(data) != n:
            raise Stop('esptool returned %d of %d bytes.' % (len(data), n))
        return data

    def write(self, at, data):           # esptool erases, writes, and checks the hash
        self.write_all({at: data})

    def write_all(self, parts, erase=False):
        """erase: clear the whole flash first, in the same esptool session."""
        with tempfile.TemporaryDirectory() as d:
            args = ['--erase-all'] if erase else []
            for at, data in parts.items():
                path = os.path.join(d, '%x.bin' % at)
                with open(path, 'wb') as f:
                    f.write(data)
                args += [hex(at), path]
            self.run('write_flash', *args)


class ImageFile:
    """An 8 MiB flash image, for tests without a board."""
    def __init__(self, path):
        self.path = path

    def check(self):
        pass

    def read(self, at, n):
        with open(self.path, 'rb') as f:
            f.seek(at)
            return f.read(n)

    def write_all(self, parts, erase=False):
        if erase:
            self.write(0, b'\xff' * FLASH_BYTES)
        for at, data in parts.items():
            self.write(at, data)

    def write(self, at, data):
        with open(self.path, 'r+b') as f:
            f.seek(at)
            f.write(data)


class Copy:
    """A flash image in memory."""
    def __init__(self, data):
        self.data = data

    def read(self, at, n):
        return self.data[at:at+n]


class Part:
    """One area of the flash, read once. esptool needs seconds for each read."""
    def __init__(self, flash, at, n):
        self.at, self.data = at, flash.read(at, n)

    def read(self, at, n):
        return self.data[at-self.at:at-self.at+n]


class Table:
    """The bank table. A slot is None, 'part', or a size code."""
    def __init__(self):
        self.slot = [None] * 13
        self.color = [UNSET] * 13
        self.name = [''] * 13
        self.boot, self.brightness, self.sequence = IDS[0], 32, 0
        self.extra = bytes(92)           # first byte: the bank that the loader starts
        self.loader = False              # not stored in the table
        self.version = None              # firmware, not stored either
        self.rescue = False              # image for recovery mode
        self.rescue_space = False        # the partition for it
        self.loader_info = self.rescue_info = None   # Packed, without data
        self.settings = None

    @property
    def rec(self):
        return self.slot[REC]

    @rec.setter
    def rec(self, code):
        self.slot[REC] = code

    @property
    def groups(self):
        """The areas that banks can use. Older firmware has only the first."""
        return (MAIN, MORE) if self.rescue_space and self.version and self.version >= (0, 14, 0) else (MAIN,)

    @classmethod
    def parse(cls, b):
        """Read the first page, and the second if there is one."""
        if len(b) < 256 or zlib.crc32(b[:252]) != struct.unpack('<I', b[252:256])[0]:
            return None
        v = LAYOUT.unpack(b[:252])
        if v[0] != b'EOSB' or v[1:3] != (1, 4) or v[9] != b'LITE' or v[10] != 1:
            return None
        t = cls()
        slots, rgb = v[3:7], v[8]
        t.boot, t.brightness, used, size, rec_rgb, t.sequence = v[11:17]
        t.extra = v[22]
        if t.boot == OLD_RECOVERY_ID:
            t.boot = IDS[REC]
        for i in MAIN:
            t.slot[i] = {0: None, 3: 'part'}.get(slots[i][0], slots[i][1])
            t.color[i] = int.from_bytes(rgb[3*i:3*i+3], 'big')
        t.rec, t.color[REC] = size if used else None, int.from_bytes(rec_rgb, 'big')
        t.name[:5] = [n.rstrip(b'\0').decode('ascii', 'replace') for n in v[17:22]]
        x = b[256:512]
        if (len(x) == 256 and x[:6] == b'EOSX\x01\x08' and zlib.crc32(x[:252]) == struct.unpack('<I', x[252:])[0]
                and struct.unpack('<I', x[8:12])[0] == t.sequence):
            for n, i in enumerate(MORE):
                state, size = x[12+8*n:14+8*n]
                t.slot[i] = {0: None, 3: 'part'}.get(state, size)
                t.color[i] = int.from_bytes(x[14+8*n:17+8*n], 'big')
                t.name[i] = x[76+16*n:92+16*n].rstrip(b'\0').decode('ascii', 'replace')
        elif t.extra[1]:                 # the write of this copy did not finish
            return None
        return t

    def pack(self):
        def state(i):
            s = self.slot[i]
            return bytes([0 if s is None else 3 if s == 'part' else 1 if s == 0 else 2, s if isinstance(s, int) else 0])
        name = [n.encode('ascii', 'replace')[:16].ljust(16, b'\0') for n in self.name]
        e = [state(i) + b'\0\0' + (i * SLOT if isinstance(self.slot[i], int) else 0).to_bytes(3, 'little') + b'\0' for i in MAIN]
        rgb = b''.join(self.color[i].to_bytes(3, 'big') for i in MAIN)
        self.extra = self.extra[:1] + bytes([any(self.slot[i] is not None for i in MORE)]) + self.extra[2:]
        b = LAYOUT.pack(b'EOSB', 1, 4, *e, b'COLR', rgb, b'LITE', 1, self.boot, self.brightness,
                        self.rec is not None, self.rec or 0, self.color[REC].to_bytes(3, 'big'),
                        self.sequence, *name[:5], self.extra)
        x = b'EOSX\x01\x08\0\0' + struct.pack('<I', self.sequence)
        x += b''.join(state(i) + self.color[i].to_bytes(3, 'big') + b'\0\0\0' for i in MORE)
        x = (x + b''.join(name[i] for i in MORE)).ljust(252, b'\0')
        return b + struct.pack('<I', zlib.crc32(b)) + x + struct.pack('<I', zlib.crc32(x))

    def copy(self):
        t = Table.parse(self.pack())
        t.loader, t.version = self.loader, self.version
        t.rescue, t.rescue_space = self.rescue, self.rescue_space
        t.loader_info, t.rescue_info, t.settings = self.loader_info, self.rescue_info, self.settings
        return t

    def size(self, i):
        s = self.slot[i]
        return SLOT << s if isinstance(s, int) else 0

    def free(self, group=None):
        return [i for g in ([group] if group else self.groups) for i in g if self.slot[i] is None]

    def set_auto(self, bank_id):
        self.extra = bytes([bank_id]) + self.extra[1:]

    def clear(self, i):
        if self.extra[0] == IDS[i]:
            self.set_auto(0)
        for k in range(i, i + (1 if i == REC else self.size(i) // SLOT)):
            self.slot[k] = None
        self.color[i], self.name[i] = UNSET, ''

    def put(self, i, code):
        self.slot[i] = code
        if i != REC:
            for k in range(i + 1, i + (1 << code)):
                self.slot[k] = 'part'


def number(i):
    """The bank number that people see."""
    return i + 1 if i in MAIN else i


def address(i):
    """Where a bank is in flash."""
    return RECOVERY_AT if i == REC else IMAGE + i * SLOT if i in MAIN else MORE_AT + (i - MORE[0]) * SLOT


def starts(code, group):
    """The slots where a BIOS of this size can start."""
    return group[::1 << code]


def span(i, code):
    a = number(i)
    return ('Bank %d' % a, 'Banks %d and %d' % (a, a + 1), 'Banks %d to %d' % (a, a + 3))[code]


def load(flash):
    """Return the newest valid table and the address to write next."""
    both = flash.read(TABLES[0], 0x1200)
    found = [Table.parse(both[k:k+512]) for k in (0, 0x1000)]
    best = max((k for k in (0, 1) if found[k]), key=lambda k: found[k].sequence, default=None)
    return (None, TABLES[0]) if best is None else (found[best], TABLES[1-best])


def save(flash):
    """Write the older copy, so an interrupted write leaves one good table."""
    def commit(t):
        _, at = load(flash)
        t.sequence += 1
        flash.write(at, t.pack().ljust(4096, b'\xff'))
    return commit


def has_code(b):
    """The Xbox starts with the X-codes at 0x80. The last 512 bytes can be blank,
    because the MCPX boot ROM hides them."""
    return any(b[0x80:0x90]) and b[0x80:0x90] != b'\xff' * 16


def shrink(b):
    """Remove mirroring: a 1 MiB file of four equal parts is a 256 KiB BIOS."""
    while len(b) > SLOT and b[:len(b)//2] == b[len(b)//2:]:
        b = b[:len(b)//2]
    return b


def backup_name():
    return 'eos-lite-backup-%s.bin' % time.strftime('%Y%m%d-%H%M%S')


def loader_sizes(head):
    """Check the start of the packed XBE. Return its unpacked and packed sizes."""
    big, small = struct.unpack('<II', head[:8])
    good = 0x10000 <= big <= 0x400000 and 0x1000 <= small <= 0x98000 - 8 and small < big
    return (big, small) if good else None


def has_loader(flash):
    return loader_sizes(flash.read(IMAGE + LOADER_AT, 16)) is not None


def lzx_whole(bank, big, small):
    """eos_pack_v2.py: each block starts with its packed and unpacked size."""
    at, total = 8, 0
    while at < 8 + small and total < big:
        packed, plain = struct.unpack('<HH', bank[at:at+4])
        if not packed or not 0 < plain <= 0x8000:
            return False
        at, total = at + 4 + packed, total + plain
    return (at, total) == (8 + small, big)


def lz4_whole(bank, big, small):
    """eos_pack.py: one LZ4 block. Unpack it and look for an XBE."""
    s, out, i = bank[8:8+small], bytearray(), 0

    def more(n, i):
        while n >= 15:
            n, i = n + s[i], i + 1
            if s[i-1] != 255:
                break
        return n, i
    try:
        while len(out) <= big:
            token = s[i]
            n, i = more(token >> 4, i + 1)
            out += s[i:i+n]
            i += n
            if i >= small:
                return i == small and len(out) == big and out[:4] == b'XBEH'
            back = s[i] | s[i+1] << 8
            n, i = more(token & 15, i + 2)
            n += 4
            if not 0 < back <= len(out):
                return False
            piece = bytes(out[-back:][:n])
            out += (piece * (n // len(piece) + 1))[:n]
    except IndexError:
        pass
    return False


def kernel_version(b):
    """Return the boot kernel's version, such as (1, 6), or None. 1.5.0 has no banner."""
    if hashlib.md5(b[0x180000:0x1C0000]).hexdigest() == '6b26c881090968d0cbaa6df5476b87c0':
        return 1, 5
    return banner(b[0x1BFF00:0x1C0000])


TAG = 0xDF000                            # in the half that goes on the board. See eos_tag.py.
TAG_KINDS = {1: 'loader', 2: 'recovery'}
TITLE = {'loader': 'EOS Lite Loader', 'recovery': 'EOS Lite Recovery'}
# What a packed image is. version and needs come from its tag, and kernel from its banner.
Packed = collections.namedtuple('Packed', 'kind version needs kernel name data')


def read_tag(b):
    """Return (kind, version, oldest firmware, checksum), or None without a tag."""
    v = struct.unpack('<4sBB3B3BI', b[:16])
    return (TAG_KINDS.get(v[2]), v[3:6], v[6:9], v[9]) if v[:2] == (b'EOSP', 1) else None


def on_board(flash, at, kind):
    """What is known about an image on the board. Its checksum would need the whole image."""
    if loader_sizes(flash.read(at, 16)) is None:
        return None
    end = Part(flash, at + 0xBFF00, TAG + 16 - 0xBFF00)
    tag = read_tag(end.read(at + TAG, 16)) or (None, None, (0, 0, 0))
    return Packed(kind, tag[1], tag[2], banner(end.read(at + 0xBFF00, 0x100)), TITLE[kind], None)


def banner(b):
    found = re.search(rb'__ (\d+)\.(\d+)\.\d+ ', b)
    return tuple(map(int, found.groups())) if found else None


def read_packed(path, kind='loader'):
    """Check a packed image and its tag. An image without a tag is fine."""
    data, name = read_loader(path), os.path.basename(path)
    tag = read_tag(data[TAG:])
    if not tag:
        return Packed(kind, None, (0, 0, 0), kernel_version(b'\0' * LOADER_AT + data), name, data)
    if zlib.crc32(data[:TAG] + b'\xff' * 16 + data[TAG+16:]) != tag[3]:
        raise Stop('%s is damaged. Its checksum does not match. Pack it again, or copy it again.' % name)
    if tag[0] != kind:
        raise Stop('%s is %s, not %s. Nothing was written.' % (name, TITLE.get(tag[0], 'another product'), TITLE[kind]))
    return Packed(kind, tag[1], tag[2], kernel_version(b'\0' * LOADER_AT + data), name, data)


def packed_kind(path):
    """'loader' or 'recovery', to decide what to do with a file."""
    with open(path, 'rb') as f:
        f.seek(LOADER_AT + TAG)
        b = f.read(16)
    return (read_tag(b) or ('loader',))[0] if len(b) == 16 else 'loader'


def title(p):
    return '%s %s' % (TITLE[p.kind], dotted(p.version)) if p.version else TITLE[p.kind]


# Compatibility. Files that can never work raise Stop where they are read. Everything
# else is a finding, so that older versions stay possible.
NOTE, WARN = 'note', 'warning'


class Change:
    """The board as it is, and as it would be."""
    def __init__(self, table=None, firmware=None, loader=None, rescue=None, banks=None):
        self.table = t = table or Table()
        self.was, self.firmware = t.version, firmware or t.version or (0, 0, 0)
        self.new_firmware = firmware
        self.new_loader, self.new_rescue = loader, rescue
        self.old_loader, self.old_rescue = t.loader_info, t.rescue_info
        self.loader = loader or t.loader_info
        self.rescue = rescue or t.rescue_info
        self.more = any(t.size(i) for i in MORE) if banks is None else any(i in MORE for i in banks)


def older(new, old):
    return bool(new and old and new.version and old.version and new.version < old.version)


def new_kernel(p):
    return bool(p and p.kernel and p.kernel >= (1, 6))


HAVE = 'The board would have %s.'       # newer firmware solves a finding that ends with this
# Level, what the finding is about, test, words. A warning that is already true today shows
# only if the change installs what it is about.
RULES = (
    (WARN, 'new_loader', lambda c: new_kernel(c.loader) and c.firmware < (0, 14, 4),
     lambda c: 'The loader uses the PrometheOS 1.6 kernel, which often fails to start with firmware before 0.14.4. '
               + HAVE % dotted(c.firmware)),
    (WARN, 'new_rescue', lambda c: new_kernel(c.rescue) and c.firmware < (0, 14, 4),
     lambda c: 'The recovery mode image uses the PrometheOS 1.6 kernel, which often fails to start with firmware before '
               '0.14.4. ' + HAVE % dotted(c.firmware)),
    (WARN, 'new_loader', lambda c: c.loader and c.loader.needs > c.firmware and not (new_kernel(c.loader) and c.firmware < (0, 14, 4)),
     lambda c: '%s needs firmware %s or later. ' % (title(c.loader), dotted(c.loader.needs)) + HAVE % dotted(c.firmware)),
    (WARN, 'new_rescue', lambda c: c.rescue and c.rescue.needs > c.firmware >= (0, 13, 0) and not (new_kernel(c.rescue) and c.firmware < (0, 14, 4)),
     lambda c: '%s needs firmware %s or later. ' % (title(c.rescue), dotted(c.rescue.needs)) + HAVE % dotted(c.firmware)),
    (WARN, 'new_firmware', lambda c: c.more and c.firmware < (0, 14, 0),
     lambda c: 'Banks 5 to 12 hold BIOS files. Firmware before 0.14.0 cannot use these banks, and can overwrite them. '
               'The app backs up the board first.'),
    (WARN, 'new_firmware', lambda c: c.rescue and c.firmware < (0, 13, 0),
     lambda c: 'Firmware before 0.13.0 has no recovery mode, so the installed image would not start.'),
    (WARN, 'new_loader', lambda c: c.more and c.loader and c.loader.version and c.loader.version < (0, 4, 0),
     lambda c: '%s does not list banks 5 to 12. The BIOS files there stay, but you cannot choose them on the Xbox.' % title(c.loader)),
    (NOTE, None, lambda c: older(c.new_loader, c.old_loader),
     lambda c: 'This loader is older than the installed one, %s. It ignores settings that it does not know.' % dotted(c.old_loader.version)),
    (NOTE, None, lambda c: older(c.new_rescue, c.old_rescue),
     lambda c: 'This recovery image is older than the installed one, %s.' % dotted(c.old_rescue.version)),
    (NOTE, None, lambda c: any(p and not p.version for p in (c.new_loader, c.new_rescue)),
     lambda c: 'This image has no version tag, so the app cannot check which firmware it needs.'),
    (NOTE, None, lambda c: c.new_firmware and c.was and c.new_firmware < c.was,
     lambda c: 'This firmware is older than the installed one, %s.' % dotted(c.was)),
)


def findings(change):
    today = Change(change.table)
    return [(level, words(change)) for level, about, test, words in RULES
            if test(change) and (level == NOTE or getattr(change, about) or not test(today))]


def newer_helps(found):
    return any(HAVE[:-3] in words for words in warnings(found))


def warnings(found):
    return [words for level, words in found if level == WARN]


def accept(found, allow, say=print):
    """For the commands: show every finding, and ask once if one is a warning. --yes is not enough."""
    for level, words in found:
        say('%s: %s' % (level.capitalize(), words))
    if not warnings(found) or allow:
        return
    if not sys.stdin or not sys.stdin.isatty():
        raise Stop('Add --allow-incompatible to go ahead. Nothing was written.')
    if input('This can leave you with a board that does not start. Type continue to go ahead: ').strip().lower() != 'continue':
        raise Stop('Canceled. Nothing was written.')


def read_loader(path):
    """Check an image from eos_pack.py or eos_pack_v2.py. Return the part with the loader."""
    with open(path, 'rb') as f:
        b = f.read(IMAGE_BYTES + 1)
    name = os.path.basename(path)
    if len(b) != IMAGE_BYTES:
        raise Stop('%s is not a 2 MiB loader image. Use the output of eos_pack.py or eos_pack_v2.py.' % name)
    sizes = loader_sizes(b[LOADER_AT:])
    first = b[0x100000:0x180000]
    lzx = sizes and lzx_whole(first + b[0x1E0000:0x1F8000], *sizes)
    lz4 = sizes and not lzx and sizes[1] <= len(first) - 8 and lz4_whole(first, *sizes)
    if not lzx and not lz4:
        raise Stop('%s has no complete loader in it. Pack it again.' % name)
    # PrometheOS changed from LZ4 to LZX in 1.6. The wrong one never starts.
    kernel = kernel_version(b)
    if kernel and lz4 and kernel >= (1, 6):
        raise Stop('%s cannot start. Its boot kernel is version %d.%d, which needs LZX, but the loader is packed '
                   'as LZ4. Pack it again with eos_pack_v2.py and the same template.' % ((name,) + kernel))
    if kernel and lzx and kernel < (1, 6):
        raise Stop('%s cannot start. Its boot kernel is version %d.%d, which needs LZ4, but the loader is packed '
                   'as LZX. Pack it again with eos_pack.py and the same template.' % ((name,) + kernel))
    if not has_code(b[0x180000:0x1C0000]):
        raise Stop('%s has no boot kernel at 0x180000. Pack it with a complete Xenium image as the template.' % name)
    return b[LOADER_AT:]


def bundled_loader(kind='Loader'):
    """Return the loader or recovery image that comes with this tool, or None."""
    here = os.path.dirname(os.path.abspath(__file__))
    for d in (os.path.join(here, '..', 'prebuilt'), os.path.join(here, 'prebuilt'), here):
        if os.path.isdir(d):
            found = [n for n in os.listdir(d) if re.fullmatch(r'EOS-Lite-%s-[\d.]+\.bin' % kind, n)]
            if found:
                best = max(found, key=lambda n: [int(x) for x in re.findall(r'\d+', n)])
                return os.path.normpath(os.path.join(d, best))
    return None


def loader_name(path):
    return os.path.splitext(os.path.basename(path))[0].replace('-', ' ')


def install_rescue(flash, path, say):
    """Write the image for recovery mode. The Xbox can't change it."""
    data = read_packed(path, 'recovery').data
    if not has_rescue_space(flash):
        raise Stop('Recovery mode needs EOS Lite firmware 0.13.0 or later. Update the firmware first. Your banks stay '
                   'in place. Nothing was written.')
    say('Writing the recovery mode image.')
    flash.write(RESCUE_AT, data)


def install_both(flash, parts, loader, say):
    """Set up a board that has no loader yet. Keep any BIOS that is installed."""
    read_loader(loader)
    if known_layout(flash.read(0x8000, 0xC00)) and has_loader(flash):
        raise Stop('This board already has a loader. Connect to it, then select Update next to EOS Lite Loader. '
                   'Nothing was written.')
    flash.write_all(parts)
    for wait in (2, 3, 5, None):         # the port can go away while the board restarts
        if isinstance(flash, Board):
            time.sleep(wait or 0)
        try:
            flash.check()
            break
        except Stop:
            if wait is None:
                raise
    t, _ = load(flash)
    if t is None:
        t = first_use(flash, say, os.path.join(new_folder(), 'banks-before-setup.bin'))
    install_loader(flash, t, loader, say)
    rescue = bundled_loader('Recovery')
    if rescue and has_rescue_space(flash):
        install_rescue(flash, rescue, say)
    return describe(flash)


def app_version(app):
    found = re.search(rb'EOS Lite (\d+)\.(\d+)\.(\d+) ready', app)
    return tuple(map(int, found.groups())) if found else None


def dotted(version):
    return '%d.%d.%d' % version if version else 'unknown'


def need_firmware(version):
    if not version or version < (0, 11, 0):
        raise Stop('The loader needs EOS Lite firmware 0.11.0 or later. Update the firmware first. Nothing was written.')


def bank_label(t, i):
    if i == REC:
        return 'Recovery bank'
    return span(i, t.slot[i] or 0)


def bank_list(t):
    """The BIOS files on the board, one line each."""
    return ['%s (%s, %d KB)' % (t.name[i] or 'No name', bank_label(t, i).lower(), t.size(i) // 1024)
            for i in BANKS if t.size(i)] if t else []


BACKUPS = os.path.join(os.path.expanduser('~'), 'EOS Lite Backups')
FULL = 'full-flash.bin'


def new_folder(root=None):
    """Create a folder for one backup."""
    base = os.path.join(root or BACKUPS, time.strftime('%Y-%m-%d %H%M%S'))
    for k in range(1, 100):
        path = base if k == 1 else '%s (%d)' % (base, k)
        try:
            os.makedirs(path)
            return path
        except FileExistsError:
            pass
    raise Stop('Could not create a backup folder in %s.' % (root or BACKUPS))


def store_file(path, data):
    """Write a file, then read it back."""
    with open(path, 'xb') as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    with open(path, 'rb') as f:
        if f.read() != data:
            raise Stop('%s did not save correctly. Check the disk.' % path)


# Loader settings: one page. The loader ignores a page without the right checksum.
def settings_ok(p):
    return bool(p) and len(p) == 256 and p[:4] == b'EOSS' and p[4] >= 1 and sum(p[:254]) & 0xFFFF == p[254] | p[255] << 8


def settings_text(p):
    """Say what the settings are. Return a list of lines."""
    if not p or p == b'\xff' * 256:
        return ['Loader settings: defaults']
    if not settings_ok(p):
        return ['Loader settings: damaged']
    out, v = ['Loader settings:'], p[4]
    out.append('  Theme: ' + ('from the hard drive' if v >= 5 and p[234] and p[235] else 'number %d' % (p[5] + 1)))
    track = p[7:231].split(b'\0')[0].decode('ascii', 'replace') if v >= 2 else ''
    out.append('  Music: %s%s' % ('on' if v >= 2 and p[6] else 'off', ', ' + track if track else ''))
    if v >= 3:
        out.append('  Fan: ' + ('%d%%' % p[232] if p[231] else 'automatic'))
    if v >= 4:
        out.append('  Automatic start: after %d seconds' % p[233])
    if v >= 6:
        out.append('  System information card: ' + ('on' if p[240] & 2 else 'off'))
        out.append('  Menu layout: ' + ('Classic', 'Grid', 'Bubbles', 'Orbit')[p[240] >> 3 & 3])
    if v >= 7:
        out.append('  Drives: ' + dict(enumerate(('hard drive and DVD', 'no DVD, legacy', 'no DVD, modern', 'two hard drives'))).get(p[241], 'unknown'))
    return out


# Backup folders. EOS Lite Updater on the Xbox writes and reads the same files:
#   Bank 05 Name.bin, Recovery bank.bin   one file per BIOS
#   Loader.bin                            2 MiB, for the Updater or this app
#   Board.eos                             bank table, settings, and checksums
# This app adds the whole flash, the settings as a file, and a text file.
BOARD_FILE, BOARD_BYTES = 'Board.eos', 2048


def slot_of(i):
    """The Updater numbers banks from 0 to 11, and recovery is 12."""
    return i if i in MAIN else 12 if i == REC else i - 1


def bank_file(t, i):
    """The Updater finds a file by this name, so it must match."""
    if i == REC:
        return 'Recovery bank.bin'
    name = ''.join(c if ' ' < c <= '~' and c not in '"*+,/:;<=>?\\|' else ' ' for c in t.name[i])
    return 'Bank %02d%s.bin' % (number(i), ' ' + name.rstrip(' ') if t.name[i] else '')


def pack_board(t, banks, settings):
    b, pages = bytearray(BOARD_BYTES), t.pack()
    more = MORE in t.groups
    b[:10] = b'EOSK\x01\0\0\0' + bytes([settings is not None, 12 if more else 4])
    for i, data in banks.items():
        b[0x20+8*slot_of(i):0x28+8*slot_of(i)] = struct.pack('<II', len(data), zlib.crc32(data))
    b[0x100:0x200] = pages[:256]
    if more:
        b[0x200:0x300] = pages[256:512]
    if settings is not None:
        b[0x300:0x400] = settings
    b[-4:] = struct.pack('<I', zlib.crc32(bytes(b[:-4])))
    return bytes(b)


class Saved:
    """What a backup has in it: banks by index, the table, and the loader settings."""
    def __init__(self, path, table, banks, settings):
        self.path, self.table, self.banks, self.settings = path, table, banks, settings

    @property
    def has_settings(self):
        """Blank is fine: that board used the defaults."""
        return self.settings == b'\xff' * 256 or settings_ok(self.settings)


def saved_image(path, data):
    t = load(Copy(data))[0]
    if not t:
        raise Stop('This backup has no list of banks. Add its BIOS files one by one.')
    return Saved(path, t, {i: read_bank(Copy(data), t, i) for i in BANKS if t.size(i)}, data[SETTINGS_AT:SETTINGS_AT+256])


def read_backup(path):
    """Read a backup folder from this app or from the Updater, or one of the main files in it."""
    if os.path.isdir(path):
        names = [n for n in (FULL, BOARD_FILE) if os.path.isfile(os.path.join(path, n))]
        if not names:
            raise Stop('%s is not a complete backup. It has no %s and no %s.' % (path, FULL, BOARD_FILE))
        path = os.path.join(path, names[0])
    folder = os.path.dirname(os.path.abspath(path))
    if os.path.getsize(path) != BOARD_BYTES:
        return saved_image(folder, read_full(path))
    with open(path, 'rb') as f:
        b = f.read()
    if b[:5] != b'EOSK\x01' or zlib.crc32(b[:-4]) != struct.unpack('<I', b[-4:])[0]:
        raise Stop('%s is damaged, or is not from EOS Lite.' % os.path.basename(path))
    t = Table.parse(b[0x100:0x300])
    if not t and any(b[0x100:0x200]):
        raise Stop('The bank list in this backup is damaged.')
    t, banks = t or Table(), {}
    for i in BANKS:
        n, crc = struct.unpack('<II', b[0x20+8*slot_of(i):0x28+8*slot_of(i)])
        if n:
            name = bank_file(t, i)
            try:
                with open(os.path.join(folder, name), 'rb') as f:
                    banks[i] = f.read(n + 1)
            except FileNotFoundError:
                raise Stop('This backup is not complete. %s is missing.' % name)
            if n != t.size(i) or len(banks[i]) != n or zlib.crc32(banks[i]) != crc:
                raise Stop('%s is damaged.' % name)
    return Saved(folder, t, banks, b[0x300:0x400] if b[8] else None)


def back_up(flash, say, root=None):
    """Save the whole flash, and what is on it as files. Return (folder, image)."""
    say('Reading the whole board. This can take a few minutes.')
    image = flash.read(0, FLASH_BYTES)
    if len(image) != FLASH_BYTES:
        raise Stop('The board returned an incomplete image.')
    folder = new_folder(root)

    def store(name, data):
        store_file(os.path.join(folder, name), data)
    store(FULL, image)
    t = describe(Copy(image))
    settings = image[SETTINGS_AT:SETTINGS_AT+256]
    lines = ['EOS Lite backup, %s' % time.strftime('%Y-%m-%d %H:%M'), '',
             '%s is the whole board. The Bank files are your BIOS files.' % FULL]
    if t:
        lines += ['To restore this backup on the Xbox, copy the folder to E:\\%s, and name it' % os.path.basename(BACKUPS),
                  'Backup 01, or another number that is free. Then use EOS Lite Updater.']
    lines += ['', 'Firmware: ' + dotted(app_version(image[0x10000:0x190000]))]
    if t:
        saved = saved_image(folder, image)
        for i, data in saved.banks.items():
            store(bank_file(t, i), data)
        if t.loader:
            store('Loader.bin', b'\xff' * LOADER_AT + image[IMAGE+LOADER_AT:IMAGE+LOADER_AT+LOADER_BYTES])
        if settings_ok(settings):
            store('settings.bin', settings)
        lines += ['', summary(t), ''] + settings_text(settings)
        store(BOARD_FILE, pack_board(t, saved.banks, settings))    # last: a folder with it is complete
        again = read_backup(os.path.join(folder, BOARD_FILE))
        if again.banks != saved.banks or again.settings != settings:
            raise Stop('The backup did not save correctly. Check the disk. Nothing was written to the board.')
    elif has_code(image[IMAGE+OLD_BIOS:][:SLOT]) and not loader_sizes(image[IMAGE+LOADER_AT:][:16]):
        store('Installed BIOS.bin', image[IMAGE+OLD_BIOS:IMAGE+OLD_BIOS+SLOT])
    with open(os.path.join(folder, 'Read me.txt'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines) + '\n')
    say('Saved the backup in %s' % folder)
    return folder, image


def firmware_for(image=None):
    """Return the files and version of the newer firmware: this app's, or the board's own."""
    folder = firmware_folder()
    parts, words = read_firmware(folder) if folder else (None, '0.0.0')
    ours = tuple(map(int, words.split('.')))
    if image:
        theirs = app_version(image[0x10000:0x190000])
        if theirs and theirs > ours:
            keep = {0x0: image[:0x8000], 0x8000: image[0x8000:0x9000], 0x10000: image[0x10000:0x190000]}
            return {at: b.rstrip(b'\xff') for at, b in keep.items()}, theirs
    return parts, ours if parts else None


def newest(installed):
    """The firmware version that a clean install would write."""
    return max(firmware_for()[1] or (0, 0, 0), installed or (0, 0, 0))


def replace_loader(flash, new, say, root=None):
    """Back up, then write only the loader. Banks, settings, and the power-on choice stay."""
    flash.check()
    folder, image = back_up(flash, say, root)
    need_firmware(app_version(image[0x10000:0x190000]))
    say('Writing the loader. The banks and settings stay in place.')
    try:
        flash.write(IMAGE + LOADER_AT, new.data)
        say('Checking the loader.')
        if flash.read(IMAGE + LOADER_AT, LOADER_BYTES) != new.data:
            raise Stop('The board does not hold what was written.')
    except Stop as e:
        raise Stop('The update did not finish, so the loader may not start. Your banks and settings did not change. '
                   'Connect the board and update again. The backup is in:\n%s\n\n%s' % (folder, e))
    return folder


def fits(saved, groups, chosen=None):
    """Split the banks of a backup into those that this board has room for, and the others."""
    have = [i for i in BANKS if i in saved.banks and (chosen is None or i in chosen)]
    return [i for i in have if i == REC or any(i in g for g in groups)], [i for i in have if i in MORE and MORE not in groups]


def covered(t, i, n):
    """The banks that a BIOS of n bytes at i replaces."""
    end = i + 1 if i == REC else i + n // SLOT
    return [k for k in BANKS if t.size(k) and (k == i if REC in (i, k) else k < end and k + t.size(k) // SLOT > i)]


def restore_banks(flash, t, saved, chosen, say, settings=True, start=True):
    """Write banks from a backup as if the user had added them. The table is new. Only
    names, colors, and choices come from the backup. Return a list of lines."""
    commit, done, todo = save(flash), [], [i for i in BANKS if i in chosen]
    boot, auto = t.boot, t.extra[0]
    try:
        for i in todo:
            data, name = saved.banks[i], saved.table.name[i] or bank_label(saved.table, i)
            if len(data) not in SIZES or not has_code(data):
                done.append('%s: skipped, because it is not a BIOS' % name)
                continue
            old = covered(t, i, len(data))
            for k in old:                # don't leave a half-written bank listed
                t.clear(k)
            if old:
                commit(t)
            say('Writing %s to %s.' % (name, LABEL[i]))
            flash.write(address(i), data)
            t.put(i, SIZES[len(data)])
            t.name[i], t.color[i] = saved.table.name[i], saved.table.color[i]
            commit(t)
            done.append('%s: restored to %s' % (name, LABEL[i]))
        if settings:
            if saved.has_settings:
                say('Writing the loader settings.')
                flash.write(SETTINGS_AT, saved.settings.ljust(4096, b'\xff'))
                t.settings = saved.settings
                done.append('Loader settings: restored')
            else:
                done.append('Loader settings: skipped, because %s' % ('they are damaged' if saved.settings else 'the backup has none'))
        # What starts comes last, so that the loader starts if something stops before this.
        there = [IDS[i] for i in BANKS if t.size(i)] + [LOADER_ID] * t.loader
        if start:
            t.brightness = saved.table.brightness
            boot, auto = saved.table.boot, saved.table.extra[0]
        t.boot = next((b for b in (boot, t.boot, LOADER_ID, *there) if b in there), LOADER_ID)
        t.set_auto(auto if auto in there else 0)
        commit(t)
    except Stop as e:
        raise Stop('The restore did not finish. The backup is safe in:\n%s\n\nDone so far:\n%s\n\nConnect the board, then use '
                   'Restore banks with that folder to write the rest.\n\n%s' % (saved.path, '\n'.join(done) or 'Nothing', e))
    return done


def clean_install(flash, new, say, root=None, saved=None, chosen=None, settings=True, start=True, empty=False):
    """Back up, erase everything, install, and put back what was chosen. saved is another
    backup, or None for the one that this makes. Return (table, folder, lines)."""
    flash.check()
    folder, image = back_up(flash, say, root)
    parts, version = firmware_for(image)
    need_firmware(version)
    parts, t = dict(parts), Table()
    if not empty and not saved:
        saved = saved_image(folder, image) if load(Copy(image))[0] else None
    t.boot, t.loader, t.version, t.sequence = LOADER_ID, True, version, 1
    t.loader_info = new._replace(data=None)
    if RESCUE in parse_partitions(parts[0x8000]):
        t.rescue_space = True
        ours = bundled_loader('Recovery')
        if has_rescue(Copy(image)):
            parts[RESCUE_AT] = image[RESCUE_AT:RESCUE_AT+LOADER_BYTES]
            t.rescue_info = on_board(Copy(image), RESCUE_AT, 'recovery')
        elif ours:
            p = read_packed(ours, 'recovery')
            parts[RESCUE_AT], t.rescue_info = p.data, p._replace(data=None)
        t.rescue = RESCUE_AT in parts
    parts[TABLES[0]] = t.pack().ljust(4096, b'\xff')
    parts[IMAGE + LOADER_AT] = new.data
    say('Erasing the board, then writing EOS Lite %s and the loader. Keep USB connected.' % dotted(version))
    try:
        flash.write_all(parts, erase=True)
    except Stop as e:
        raise Stop('The installation did not finish, so the board can be empty. Your backup is safe in:\n%s\n\n'
                   'To go back, use Restore a complete backup with %s from that folder.\n\n%s' % (folder, FULL, e))
    lines = []
    if saved:
        good, left = fits(saved, t.groups, chosen)
        lines = restore_banks(flash, t, saved, good, say, settings, start)
        lines += ['%s: skipped, because this firmware has no banks 5 to 12' % (saved.table.name[i] or LABEL[i]) for i in left]
    return t, folder, lines


def remove_loader(flash, t, boot, say, root=None):
    """Leave a board that starts a BIOS by itself. Return the backup folder."""
    if boot not in [IDS[i] for i in BANKS if t.size(i)]:
        raise Stop('Without the loader, the board needs a BIOS that it can start. Add one first, and choose it.')
    folder, _ = back_up(flash, say, root)
    t.boot = boot                        # first, so that the board always has something to start
    save(flash)(t)
    say('Erasing the loader. The banks and settings stay in place.')
    flash.write(IMAGE + LOADER_AT, b'\xff' * LOADER_BYTES)
    t.loader, t.loader_info = False, None
    return folder


def read_full(path):
    """Check a full backup. Return its data."""
    if os.path.isdir(path):
        path = os.path.join(path, FULL)
    with open(path, 'rb') as f:
        b = f.read(FLASH_BYTES + 1)
    if len(b) != FLASH_BYTES or b[0] != 0xE9 or not known_layout(b[0x8000:0x8C00]):
        raise Stop('%s is not a full EOS Lite backup. Choose %s from a backup folder. Nothing was written.'
                   % (os.path.basename(path), FULL))
    return b


def restore(flash, data, say):
    say('Erasing the board, then writing the backup. Keep USB connected.')
    flash.write_all({0: data}, erase=True)
    return describe(Copy(data))


def describe(flash):
    """Load the table, and add what is not stored in it."""
    meta = Part(flash, TABLES[0], SETTINGS_AT + 256 - TABLES[0])
    t = load(meta)[0]
    if t:
        first = Part(flash, 0x8000, 0x48000)            # partitions, and the start of the firmware
        t.version = app_version(first.read(0x10000, 0x40000))
        t.settings = meta.read(SETTINGS_AT, 256)
        t.loader_info = on_board(flash, IMAGE + LOADER_AT, 'loader')
        t.rescue_space = RESCUE in parse_partitions(first.read(0x8000, 0xC00))
        t.rescue_info = on_board(flash, RESCUE_AT, 'recovery') if t.rescue_space else None
        t.loader, t.rescue = bool(t.loader_info), bool(t.rescue_info)
    return t


def install_loader(flash, t, path, say):
    new = read_packed(path)
    need_firmware(app_version(flash.read(0x10000, 0x40000)))
    say('Writing the loader. The banks stay in place.')
    flash.write(IMAGE + LOADER_AT, new.data)
    t.boot, t.loader, t.loader_info = LOADER_ID, True, new._replace(data=None)
    save(flash)(t)


def lost_banks(flash):
    """For a board without a table: the banks that hold something anyway."""
    groups = [(IMAGE, MAIN)] + ([(MORE_AT, MORE)] if has_rescue_space(flash) else [])
    found = []
    for at, group in groups:
        b = flash.read(at, len(group) * SLOT)
        found += [i for n, i in enumerate(group) if has_code(b[n*SLOT:])]
    return found


def lost_words(lost):
    return ('This board has no list of banks, but there is data in %s. If you used these banks before, the list was damaged.'
            % ', '.join(LABEL[i] for i in lost))


def first_use(flash, say, path=None, new_list=False):
    """Create the table. Keep the installed BIOS as bank 1."""
    image = flash.read(IMAGE, IMAGE_BYTES)
    t = Table()
    old = image[OLD_BIOS:OLD_BIOS+SLOT]
    lost = lost_banks(flash)
    if lost and not new_list:
        raise Stop(lost_words(lost) + ' To get your banks back, use restore-banks with a backup. To start with empty banks '
                   'instead, add --new-list. Nothing was written.')
    if lost:
        back_up(flash, say, os.path.dirname(path) if path else None)
    elif any(x != 255 for x in image):
        path = os.path.abspath(path or backup_name())
        with open(path, 'wb') as f:
            f.write(image)
        say('First use. Saved the current 2 MiB image to %s' % path)
    if loader_sizes(image[LOADER_AT:]) and has_code(old):
        t.boot, t.loader = LOADER_ID, True
        say('Kept the loader that is installed.')
    elif has_code(old):
        flash.write(IMAGE, old)
        t.put(0, 0)
        t.name[0], t.color[0] = 'Original', DEFAULT_COLOR[0]
        say('Copied the installed BIOS to bank 1.')
    save(flash)(t)
    return t


def new_table(flash):
    """An empty table for a restore on a board without one."""
    t = Table()
    first = Part(flash, 0x8000, 0x48000)
    t.version, t.rescue_space = app_version(first.read(0x10000, 0x40000)), RESCUE in parse_partitions(first.read(0x8000, 0xC00))
    t.loader_info = on_board(flash, IMAGE + LOADER_AT, 'loader')
    t.loader = bool(t.loader_info)
    t.boot = LOADER_ID if t.loader else IDS[0]
    return t


def write_firmware(flash, parts, say, table, root=None):
    """Install the firmware. If it can't use every bank, back up first."""
    version = app_version(parts[0x10000])
    if table and version < (0, 14, 0) and any(table.size(i) for i in MORE):
        back_up(flash, say, root)
    flash.write_all(parts)


def place(t, code):
    """Choose a slot. Return (slot, move), where move is (from, to) or None."""
    need = 1 << code
    free = t.free(MAIN)
    if code == 0 and free:               # fill half-used pairs first
        return min(free, key=lambda i: ((i ^ 1) in free, i)), None
    for i in starts(code, MAIN):
        if all(k in free for k in range(i, i + need)):
            return i, None
    if MORE in t.groups:
        free_more = t.free(MORE)
        fits = [i for i in starts(code, MORE) if all(k in free_more for k in range(i, i + need))]
        if fits:                         # keep the larger gaps whole
            def gap(i):
                return sum(all(k in free_more for k in range(g, g + n)) for n in (2, 4) for g in starts(n // 2, MORE)
                           if g <= i < g + n)
            return min(fits, key=lambda i: (gap(i), i)), None
    if code != 1 or len(free) != 2:
        return None, None
    # 512 KiB with one free slot in each pair: move a 256 KiB bank across.
    a, b = free
    return a & 2, (a ^ 1, b)


def summary(t):
    out = ['%-9s %s%s' % ('loader', 'installed' if t.loader else 'not installed', '  <- power-on' if t.boot == LOADER_ID else '')]
    for i in BANKS:
        n = t.size(i)
        if i in MORE and MORE not in t.groups and not n:
            continue
        if n:
            c = 'unset' if t.color[i] == UNSET else 'off' if not t.color[i] else '%06X' % t.color[i]
            out.append('%-9s %5d KiB  color %-6s %s%s' % (LABEL[i], n // 1024, c, t.name[i],
                       '  <- power-on' if t.boot == IDS[i] else ''))
        elif t.slot[i] == 'part':
            out.append('%-9s used by the bank before it' % LABEL[i])
        else:
            out.append('%-9s empty' % LABEL[i])
    out.append('Free: %d KiB. LED brightness: %d of 255.' % (len(t.free()) * 256, t.brightness))
    return '\n'.join(out)


def bank_arg(s):
    s = s.lower()
    if s in ('recovery', 'r'):
        return REC
    if s.isdigit() and 1 <= int(s) <= 12:
        return int(s) - 1 if int(s) <= 4 else int(s)
    raise argparse.ArgumentTypeError('use 1 to 12, or recovery')


def boot_arg(s):
    return LOADER_ID if s.lower() == 'loader' else IDS[bank_arg(s)]


def color_arg(s):
    s = s.lower().lstrip('#')
    if s in COLORS:
        return COLORS[s]
    try:
        if len(s) == 6:
            v = int(s, 16)
            return 0xFEFEFE if v == UNSET else v      # FFFFFF means unset in the EOS table
    except ValueError:
        pass
    raise argparse.ArgumentTypeError('use RRGGBB or one of: ' + ', '.join(COLORS))


def brightness_arg(s):
    v = int(s)
    if not 0 <= v <= 255:
        raise argparse.ArgumentTypeError('use 0 to 255')
    return v


def read_bios(path, keep_size=False):
    """Check a BIOS file. Return its data and its size on disk."""
    with open(path, 'rb') as f:
        data = f.read((1 << 20) + 1)
    if len(data) not in SIZES:
        raise Stop('A BIOS file must be exactly 256 KiB, 512 KiB, or 1 MiB. %s is not.' % os.path.basename(path))
    small = data if keep_size else shrink(data)
    if not has_code(small):
        raise Stop('This file has no startup code at 0x80, so it is not a BIOS. Nothing was written.')
    return small, len(data)


def do_flash(flash, t, path, say, at=None, name=None, color=None, boot=False, keep_size=False):
    data, on_disk = read_bios(path, keep_size)
    if len(data) != on_disk:
        say('The file repeats the same %d KiB, so it needs only that much space.' % (len(data) // 1024))
    code, commit, move = SIZES[len(data)], save(flash), None
    if at is None:
        at, move = place(t, code)
        if at is None:
            raise Stop('No room for %d KiB in one piece. %d KiB is free.\nErase a bank, or use recovery.\n\n%s'
                       % (len(data) // 1024, len(t.free()) * 256, summary(t)))
    elif at != REC:
        group = MAIN if at in MAIN else MORE
        if group not in t.groups:
            raise Stop('Banks 5 to 12 need EOS Lite firmware 0.14.0 or later. Update the firmware first. Your banks stay in place.')
        if at not in starts(code, group):
            raise Stop('A %d KiB BIOS must start at bank %s.' % (
                len(data) // 1024, ' or '.join(str(number(i)) for g in t.groups for i in starts(code, g))))
        if t.slot[at] == 'part':
            raise Stop('Bank %d is part of a larger bank. Erase that bank first.' % number(at))
        others = [LABEL[k] for k in range(at + 1, at + (1 << code)) if isinstance(t.slot[k], int)]
        if others:
            raise Stop('This BIOS would also cover %s. Erase it first.' % ' and '.join(others))
    if move:
        src, dst = move
        say('Moving bank %d to bank %d to make room.' % (src + 1, dst + 1))
        flash.write(IMAGE + dst * SLOT, flash.read(IMAGE + src * SLOT, SLOT))
        keep, auto = (t.color[src], t.name[src]), t.extra[0] == IDS[src]
        t.clear(src)
        t.put(dst, 0)
        if auto:
            t.set_auto(IDS[dst])
        t.color[dst], t.name[dst] = keep
        if t.boot == IDS[src]:
            t.boot = IDS[dst]
        commit(t)
    if color is None:                    # keep the color of a bank that is replaced
        color = t.color[at] if t.size(at) and t.color[at] != UNSET else DEFAULT_COLOR[at]
    auto = t.extra[0]
    if t.size(at):                       # don't leave a half-written bank listed
        t.clear(at)
        commit(t)
    say('Writing %d KiB to %s.' % (len(data) // 1024, LABEL[at]))
    flash.write(address(at), data)
    t.put(at, code)
    t.name[at] = (name or os.path.splitext(os.path.basename(path))[0])[:16]
    t.color[at] = color
    if auto == IDS[at]:
        t.set_auto(auto)
    if boot or t.boot != LOADER_ID and not any(IDS[i] == t.boot and t.size(i) for i in BANKS):
        t.boot = IDS[at]
    commit(t)


def erase(flash, t, at):
    t.clear(at)
    left = [IDS[i] for i in BANKS if t.size(i)]
    if t.boot == IDS[at] and left:
        t.boot = left[0]
    save(flash)(t)


def read_bank(flash, t, at):
    return flash.read(address(at), t.size(at))


FIRMWARE = ((0x0, 'bootloader.bin'), (0x8000, 'partition-table.bin'), (0x10000, 'eos_lite.bin'))


def firmware_folder():
    here = os.path.dirname(os.path.abspath(__file__))
    for d in (os.path.join(here, '..', 'prebuilt'), os.path.join(here, 'prebuilt'), here):
        if all(os.path.isfile(os.path.join(d, n)) for _, n in FIRMWARE):
            return os.path.normpath(d)
    return None


def read_firmware(folder):
    """Check the three files. Return {address: data} and the version. The folder can
    be prebuilt, or the build folder of ESP-IDF, which has two of them in subfolders."""
    parts = {}
    for at, n in FIRMWARE:
        path = os.path.join(folder, n)
        for sub in ('bootloader', 'partition_table'):
            if not os.path.isfile(path):
                path = os.path.join(folder, sub, n)
        if not os.path.isfile(path):
            path = os.path.join(folder, n)
        if not os.path.isfile(path):
            raise Stop('%s is missing from %s.' % (n, folder))
        with open(path, 'rb') as f:
            parts[at] = f.read()
    for at, limit in ((0x0, 0x8000), (0x10000, 0x180000)):
        b = parts[at]
        if len(b) < 64 or b[0] != 0xE9 or struct.unpack('<H', b[12:14])[0] != 13 or len(b) > limit:
            raise Stop('The firmware files are not for the ESP32-C6. Nothing was written.')
    if not known_layout(parts[0x8000]):
        raise Stop('The partition file is not for EOS Lite. Nothing was written.')
    version = re.search(rb'EOS Lite (\d+\.\d+\.\d+) ready', parts[0x10000])
    if not version:
        raise Stop('eos_lite.bin is not EOS Lite firmware. Nothing was written.')
    return parts, version.group(1).decode()


def confirm(yes, words):
    print(words)
    if yes:
        return
    if not sys.stdin or not sys.stdin.isatty():
        raise Stop('Add --yes to go ahead without a question. Nothing was written.')
    if input('Type yes to continue: ').strip().lower() != 'yes':
        raise Stop('Canceled. Nothing was written.')


def complain(words):
    print('Error: ' + words, file=sys.stderr)
    if os.name == 'nt' and not (sys.stderr and sys.stderr.isatty()):
        import ctypes
        ctypes.windll.user32.MessageBoxW(None, words, 'EOS Lite Manager', 0x10)
    return 1


def main(argv=None, say=print):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('-p', '--port', help='serial port, such as COM9')
    p.add_argument('--image', help='use an 8 MiB flash image file instead of a board')
    c = p.add_subparsers(dest='cmd')
    c.add_parser('list', help='show banks')
    q = c.add_parser('flash', help='add or replace a BIOS')
    q.add_argument('file')
    q.add_argument('--bank', type=bank_arg, help='1 to 12, or recovery. Default: wherever it fits')
    q.add_argument('--name')
    q.add_argument('--color', type=color_arg)
    q.add_argument('--boot', action='store_true', help='start this bank at power-on')
    q.add_argument('--keep-size', action='store_true', help="don't remove repeated data")
    c.add_parser('erase', help='free a bank').add_argument('bank', type=bank_arg)
    c.add_parser('boot', help='choose the power-on bank').add_argument('id', metavar='bank', type=boot_arg, help='1 to 12, recovery, or loader')
    incompatible = dict(action='store_true', help='go ahead when versions do not match. --yes does not cover this')
    new_list = dict(action='store_true', help='start an empty list of banks if the old one is lost')
    q.add_argument('--new-list', **new_list)
    q = c.add_parser('loader', help='install or update the loader')
    q.add_argument(
        'file', nargs='?', help='output of eos_pack.py or eos_pack_v2.py. Default: the one that comes with this tool')
    q.add_argument('--clean', action='store_true', help='erase the board, install everything, and put banks and settings back')
    q.add_argument('--restore-from', metavar='BACKUP', help='with --clean: use this backup instead of the one that is made now')
    q.add_argument('--bank', type=bank_arg, action='append', help='with --clean: put back only this bank. You can repeat it')
    q.add_argument('--no-settings', action='store_true', help="with --clean: don't put loader settings back")
    q.add_argument('--no-restore', action='store_true', help='with --clean: leave all banks empty')
    q.add_argument('--yes', action='store_true', help="don't ask before erasing the board")
    q.add_argument('--allow-incompatible', **incompatible)
    q.add_argument('--new-list', **new_list)
    q.add_argument('--backup-to', metavar='FOLDER', help='default: EOS Lite Backups in your home folder')
    q = c.add_parser('remove-loader', help='remove the loader, so that the Xbox starts a BIOS by itself')
    q.add_argument('--start', type=bank_arg, required=True, metavar='BANK', help='what starts when the Xbox turns on')
    q.add_argument('--yes', action='store_true', help="don't ask first")
    q.add_argument('--backup-to', metavar='FOLDER', help='default: EOS Lite Backups in your home folder')
    q = c.add_parser('recovery-mode', help='install the image for recovery mode')
    q.add_argument(
        'file', nargs='?', default=bundled_loader('Recovery'), help='packed 2 MiB image. Default: the one that comes with this tool')
    q.add_argument('--allow-incompatible', **incompatible)
    q = c.add_parser('color', help='set a bank LED color')
    q.add_argument('bank', type=bank_arg)
    q.add_argument('color', type=color_arg)
    c.add_parser('brightness', help='set LED brightness').add_argument('level', type=brightness_arg)
    q = c.add_parser('rename', help='rename a bank')
    q.add_argument('bank', type=bank_arg)
    q.add_argument('name')
    q = c.add_parser('save', help='copy a bank to a file')
    q.add_argument('bank', type=bank_arg)
    q.add_argument('file')
    q = c.add_parser('firmware', help='install the firmware and keep the banks')
    q.add_argument(
        'folder', nargs='?', help='folder with the three firmware files. Default: prebuilt')
    q.add_argument('--loader', action='store_true', help='install the loader that comes with this tool too')
    q.add_argument('--allow-incompatible', **incompatible)
    c.add_parser('backup', help='save the whole board, and each BIOS as a file').add_argument(
        'folder', nargs='?', help='default: EOS Lite Backups in your home folder')
    q = c.add_parser('restore', help='erase the board and write a full backup')
    q.add_argument('file', help='a backup folder, or %s from it' % FULL)
    q.add_argument('--yes', action='store_true', help="don't ask before erasing the board")
    q = c.add_parser('restore-banks', help='put back banks or settings from a backup of this tool or EOS Lite Updater')
    q.add_argument('file', help='a backup folder')
    q.add_argument('--bank', type=bank_arg, action='append', help='only this bank. You can repeat it. Default: all')
    q.add_argument('--no-banks', action='store_true', help='only the settings')
    q.add_argument('--no-settings', action='store_true', help='only the banks')
    q.add_argument('--start', action='store_true', help='also what starts at power-on, and the LED brightness')
    q.add_argument('--yes', action='store_true', help="don't ask before replacing banks")
    p.add_argument('--version', action='version', version='EOS Lite Manager ' + MANAGER)
    a = p.parse_args(argv)
    try:
        other = prepare(([] if a.cmd else ['PySide6.QtWidgets']) + ([] if a.image else ['esptool']))
    except (Stop, OSError) as e:
        return complain(str(e))
    if other:
        return start_again(other, sys.argv[1:] if argv is None else argv)
    if not a.cmd:
        return window(a.port, a.image)
    flash = ImageFile(a.image) if a.image else Board(a.port)
    try:
        if a.cmd == 'loader' or a.cmd == 'firmware' and a.loader:
            if a.cmd == 'firmware' or not a.file:
                a.file = bundled_loader()
            if not a.file:
                raise Stop('No loader image comes with this copy of the tool. Give the packed image.')
        if a.cmd == 'firmware':
            folder = a.folder or firmware_folder()
            if not folder:
                raise Stop('Firmware files not found. Give the folder that contains them.')
            parts, version = read_firmware(folder)
            now = describe(flash) if known_layout(flash.read(0x8000, 0xC00)) else None
            accept(findings(Change(now, firmware=app_version(parts[0x10000]), loader=read_packed(a.file) if a.loader else None)),
                   a.allow_incompatible, say)
            say('Installing EOS Lite %s. The banks stay in place.' % version)
            if a.loader:
                say(summary(install_both(flash, parts, a.file, say)))
            else:
                write_firmware(flash, parts, say, now)
            say('Done.')
            return 0
        if a.cmd == 'restore':
            data = read_full(a.file)
            confirm(a.yes, 'This erases the whole board, then writes %s.' % a.file)
            t = restore(flash, data, say)
            say(summary(t) if t else 'Done.')
            return 0
        flash.check()
        if a.cmd == 'recovery-mode':
            if not a.file:
                raise Stop('Name the packed image. This tool has none of its own.')
            accept(findings(Change(describe(flash), rescue=read_packed(a.file, 'recovery'))), a.allow_incompatible, say)
            install_rescue(flash, a.file, say)
            say('Installed. ' + HOW_TO_START_RECOVERY)
            return 0
        if a.cmd == 'backup':
            back_up(flash, say, a.folder)
            return 0
        if a.cmd == 'flash':
            read_bios(a.file, a.keep_size)      # find problems before any write
        elif a.cmd == 'loader':
            new = read_packed(a.file)
            if not a.clean and (a.restore_from or a.bank or a.no_settings or a.no_restore):
                raise Stop('--restore-from, --bank, --no-settings, and --no-restore need --clean. Nothing was written.')
        t = describe(flash)
        if a.cmd == 'restore-banks':
            saved, t = read_backup(a.file), t or new_table(flash)
            good, left = fits(saved, t.groups, () if a.no_banks else a.bank)
            for i in left:
                say('Skipping %s. This board has no banks 5 to 12.' % LABEL[i])
            missing_banks = [LABEL[i] for i in a.bank or () if i not in saved.banks]
            if missing_banks:
                raise Stop('This backup has nothing in %s. Nothing was written.' % ', '.join(missing_banks))
            if not good and a.no_settings:
                raise Stop('There is nothing to restore.')
            old = {k for i in good for k in covered(t, i, len(saved.banks[i]))}
            confirm(a.yes or not old, 'This replaces:\n  ' + '\n  '.join('%s, %s' % (LABEL[k], t.name[k]) for k in BANKS if k in old)
                    if old else 'This writes to empty banks only.')
            say('\n'.join(restore_banks(flash, t, saved, good, say, not a.no_settings, a.start)))
            say(summary(t))
            return 0
        if a.cmd == 'loader' and a.clean:
            saved = read_backup(a.restore_from) if a.restore_from else None
            table = saved.table if saved else t
            banks = [] if a.no_restore or not table else [i for i in BANKS if table.size(i) and (not a.bank or i in a.bank)]
            version = newest(app_version(flash.read(0x10000, 0x40000)))
            need_firmware(version)
            accept(findings(Change(t, firmware=version, loader=new, banks=banks)), a.allow_incompatible, say)
            confirm(a.yes, 'This backs up the board, erases all of it, and installs EOS Lite %s and the loader.\n' % dotted(version)
                    + ('Then it puts back: ' + ', '.join(LABEL[i] for i in banks) if banks else 'All banks will be empty.'))
            t, folder, lines = clean_install(flash, new, say, a.backup_to, saved, banks, not a.no_settings, True, a.no_restore)
            say('\n'.join(lines + ['', 'The backup is in %s' % folder, summary(t)]))
            return 0
        if t is None:
            if a.cmd == 'list':
                lost = lost_banks(flash)
                say(lost_words(lost) if lost else NO_TABLE)
                return 0
            first_use(flash, say, new_list=getattr(a, 'new_list', False))
            t = describe(flash)
        if a.cmd == 'loader':
            accept(findings(Change(t, loader=new)), a.allow_incompatible, say)
        if a.cmd == 'loader' and t.loader:
            folder = replace_loader(flash, new, say, a.backup_to)
            say('Updated the loader. Your banks and settings did not change. The backup is in %s' % folder)
            t.loader_info = new._replace(data=None)
        elif a.cmd == 'loader':
            install_loader(flash, t, a.file, say)
        elif a.cmd == 'remove-loader':
            if not t.loader:
                raise Stop('The loader is not installed.')
            if not t.size(a.start):
                raise Stop('%s is empty. Choose a bank with a BIOS. Nothing was written.' % LABEL[a.start].capitalize())
            confirm(a.yes, NO_LOADER + ('' if t.rescue else '\nRecovery mode is not installed. Install it first if you want a way to repair the '
                                        'board without a PC.'))
            say('Removed the loader. The backup is in %s' % remove_loader(flash, t, IDS[a.start], say, a.backup_to))
        elif a.cmd == 'boot':
            if not (t.loader if a.id == LOADER_ID else t.size(IDS.index(a.id))):
                raise Stop('That bank is empty.' if a.id != LOADER_ID else 'The loader is not installed.')
            t.boot = a.id
            save(flash)(t)
        elif a.cmd == 'flash':
            do_flash(flash, t, a.file, say, a.bank, a.name, a.color, a.boot, a.keep_size)
        elif a.cmd != 'list':
            if a.cmd != 'brightness' and not t.size(a.bank):
                raise Stop('%s is empty.' % LABEL[a.bank].capitalize())
            if a.cmd == 'erase':
                erase(flash, t, a.bank)
            elif a.cmd == 'save':
                data = read_bank(flash, t, a.bank)
                with open(a.file, 'xb') as f:
                    f.write(data)
            else:
                if a.cmd == 'color':
                    t.color[a.bank] = a.color
                elif a.cmd == 'rename':
                    t.name[a.bank] = a.name[:16]
                else:
                    t.brightness = a.level
                save(flash)(t)
        say(summary(t))
        return 0
    except (Stop, OSError) as e:
        print('Error: %s' % e, file=sys.stderr)
        return 1


NO_LOADER = ('Without the loader, the Xbox goes straight to the BIOS that you choose. There is no menu to change it, so you need '
             'this app and USB. If the BIOS does not start, recovery mode does not start by itself. The space of the loader '
             'does not become a bank.')
HOW_TO_START_RECOVERY = ('It starts when the loader fails again and again. To start it yourself, connect the Recovery pads on the board '
                         '(GPIO 22 to ground) before you turn the console on. Open them again afterward.')
NO_TABLE = ('No bank table yet. The board starts its current BIOS.\n'
            'The first change creates the table and keeps that BIOS as bank 1.')


def ports():
    """List serial ports as (device, label, is an ESP32), boards first."""
    try:
        from serial.tools import list_ports
    except ImportError:
        return []
    found = []
    for p in list_ports.comports():
        if p.vid is None and os.name != 'nt':    # built-in and Bluetooth ports
            continue
        ours = p.vid == 0x303A
        found.append((not ours, p.device, os.path.basename(p.device) + (' - ESP32 board' if ours else ' - other device')))
    return [(device, label, not other) for other, device, label in sorted(found)]


try:
    from PySide6 import QtCore, QtGui, QtWidgets
    from PySide6.QtCore import Qt
except ImportError as problem:           # the commands still work
    QtWidgets, QT_PROBLEM = None, str(problem)

STYLE = '''
* { font-size: 13px; color: #E8E9ED; }
QMainWindow, QDialog, #page { background: #14161B; }
#bar { background: #1A1D24; border-bottom: 1px solid #272B35; }
#foot { background: #1A1D24; border-top: 1px solid #272B35; }
#brand { font-size: 17px; font-weight: 600; }
#h1 { font-size: 22px; font-weight: 600; }
#h2 { font-size: 15px; font-weight: 600; }
#name { font-size: 14px; font-weight: 600; }
#dim { color: #A2A8B6; }
#warn { color: #FFB38A; }
#good { color: #7FD6A2; }
#number { background: #282C37; border-radius: 13px; font-weight: 600; }
#card { background: #1D2028; border: 1px solid #292D38; border-radius: 10px; }
#card[empty="true"] { background: transparent; border: 1px dashed #333846; }
#notice { background: #2C221D; border: 1px solid #6B4632; border-radius: 10px; }
#badge { background: #3A2A22; color: #FFB08A; border-radius: 9px; padding: 2px 10px; font-size: 12px; }
QPushButton, QToolButton { background: #282C37; border: 1px solid #353A47; border-radius: 7px; padding: 7px 14px; }
QPushButton:hover, QToolButton:hover { background: #313643; }
QPushButton:pressed, QToolButton:pressed { background: #232730; }
QPushButton:focus, QToolButton:focus, QComboBox:focus, QLineEdit:focus { border-color: #FF8A5B; }
QPushButton:disabled, QToolButton:disabled, QComboBox:disabled { color: #626878; background: #1F222A; border-color: #292D38; }
QPushButton#main { background: #FF8A5B; border-color: #FF8A5B; color: #1B1210; font-weight: 600; }
QPushButton#main:hover { background: #FF9C73; }
QPushButton#main:pressed { background: #EC7848; }
QPushButton#main:focus { border-color: #F2F3F6; }
QPushButton#main:disabled { background: #4A362D; border-color: #4A362D; color: #94786B; }
QPushButton#danger { background: #B9404A; border-color: #B9404A; font-weight: 600; }
QPushButton#danger:focus { border-color: #F2F3F6; }
QPushButton#danger:disabled { background: #40272C; border-color: #40272C; color: #8F7176; }
QPushButton#tab { background: transparent; border: 1px solid transparent; color: #A2A8B6; padding: 7px 16px; }
QPushButton#tab:hover { background: #232730; }
QPushButton#tab:checked { background: #282C37; color: #E8E9ED; font-weight: 600; }
QPushButton#tab:focus { border-color: #FF8A5B; }
QToolButton::menu-indicator { image: none; width: 0; }
QComboBox, QLineEdit { background: #101217; border: 1px solid #333846; border-radius: 7px; padding: 7px 10px; selection-background-color: #FF8A5B; selection-color: #1B1210; }
QComboBox::drop-down { border: 0; width: 22px; }
QComboBox QAbstractItemView, QMenu { background: #22252E; border: 1px solid #353A47; padding: 4px; selection-background-color: #343A48; outline: 0; }
QMenu::item { padding: 7px 22px 7px 12px; border-radius: 5px; }
QMenu::item:selected { background: #343A48; }
QMenu::item:disabled { color: #626878; }
QMenu::separator { height: 1px; background: #353A47; margin: 4px 8px; }
QSlider::groove:horizontal { height: 4px; background: #333846; border-radius: 2px; }
QSlider::sub-page:horizontal { background: #FF8A5B; border-radius: 2px; }
QSlider::handle:horizontal { background: #F2F3F6; width: 16px; height: 16px; margin: -6px 0; border-radius: 8px; }
QSlider::sub-page:horizontal:disabled { background: #4A362D; }
QSlider::handle:horizontal:disabled { background: #626878; }
QProgressBar { background: #101217; border: 0; border-radius: 3px; max-height: 6px; }
QProgressBar::chunk { background: #FF8A5B; border-radius: 3px; }
QPlainTextEdit { background: #101217; border: 1px solid #292D38; border-radius: 8px; color: #B6BBC7; font-size: 12px; }
QScrollArea, #list { background: transparent; border: 0; }
QScrollBar:vertical { background: transparent; width: 16px; padding-left: 6px; }
QScrollBar::handle:vertical { background: #3A4050; border-radius: 5px; min-height: 30px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; }
QCheckBox, QRadioButton { spacing: 9px; }
QRadioButton { font-weight: 600; }
QRadioButton::indicator { width: 15px; height: 15px; border: 1px solid #59617A; border-radius: 8px; background: #101217; }
QRadioButton::indicator:checked { width: 9px; height: 9px; background: #FF8A5B; border: 4px solid #101217; }
QRadioButton:focus { color: #FFB38A; }
QCheckBox:disabled { color: #626878; }
QCheckBox::indicator { width: 17px; height: 17px; border: 1px solid #59617A; border-radius: 5px; background: #101217; }
QCheckBox::indicator:checked { width: 11px; height: 11px; background: #FF8A5B; border: 4px solid #101217; }
QCheckBox:focus { color: #FFB38A; }
QToolTip { background: #22252E; border: 1px solid #353A47; padding: 5px; }
'''


if QtWidgets:
    def text(words, kind=None, wrap=False):
        w = QtWidgets.QLabel(words)
        w.setTextFormat(Qt.PlainText)
        w.setWordWrap(wrap)
        if kind:
            w.setObjectName(kind)
        return w

    def button(words, click=None, kind=None, tip=None):
        w = QtWidgets.QPushButton(words)
        w.setCursor(Qt.PointingHandCursor)
        if kind:
            w.setObjectName(kind)
        if click:
            w.clicked.connect(lambda *_: click())
        if tip:
            w.setToolTip(tip)
        return w

    def shown(rgb):
        return QtGui.QColor('#4A5163') if rgb in (UNSET, 0) else QtGui.QColor.fromRgb(rgb)

    def size_text(n):
        return '%d KB' % (n // 1024) if n < 1 << 20 else ('%.2f' % (n / (1 << 20))).rstrip('0').rstrip('.') + ' MB'

    def open_folder(path):
        QtGui.QDesktopServices.openUrl(QtCore.QUrl.fromLocalFile(path))

    def scrolling():
        """Return a scroll area and the column inside it."""
        area = QtWidgets.QScrollArea()
        area.setWidgetResizable(True)
        area.setHorizontalScrollBarPolicy(Qt.ScrollBarAlwaysOff)
        holder = QtWidgets.QWidget(objectName='list')
        col = QtWidgets.QVBoxLayout(holder)
        col.setContentsMargins(22, 18, 22, 18)
        col.setSpacing(8)
        area.setWidget(holder)
        area.viewport().setAutoFillBackground(False)
        return area, col

    class Combo(QtWidgets.QComboBox):
        def wheelEvent(self, event):         # scroll the page, don't change the choice
            event.ignore()

        def paintEvent(self, event):
            super().paintEvent(event)
            p = QtGui.QPainter(self)
            p.setRenderHint(QtGui.QPainter.Antialiasing)
            p.setPen(QtGui.QPen(QtGui.QColor('#979DAB' if self.isEnabled() else '#4A5163'), 1.6, c=Qt.RoundCap))
            x, y = self.width() - 18, self.height() / 2 - 2
            p.drawPolyline([QtCore.QPointF(x - 4, y), QtCore.QPointF(x, y + 4), QtCore.QPointF(x + 4, y)])

    class Led(QtWidgets.QAbstractButton):
        """A round LED swatch. Click it to change the color."""
        def __init__(self, rgb, name='', chosen=False):
            super().__init__()
            self.rgb, self.chosen = rgb, chosen
            self.setFixedSize(38, 38)
            self.setCursor(Qt.PointingHandCursor)
            self.setToolTip(name)
            self.setAccessibleName(name)

        def paintEvent(self, _):
            p = QtGui.QPainter(self)
            p.setRenderHint(QtGui.QPainter.Antialiasing)
            c, mid = shown(self.rgb), QtCore.QPointF(19, 19)
            if self.rgb not in (UNSET, 0) and self.isEnabled():
                glow = QtGui.QRadialGradient(mid, 19)
                near, far = QtGui.QColor(c), QtGui.QColor(c)
                near.setAlpha(130 if self.underMouse() else 85)
                far.setAlpha(0)
                glow.setColorAt(0.35, near)
                glow.setColorAt(1, far)
                p.setPen(Qt.NoPen)
                p.setBrush(glow)
                p.drawEllipse(mid, 19, 19)
            ring = self.chosen or self.hasFocus()
            p.setPen(QtGui.QPen(QtGui.QColor('#F2F3F6' if ring else '#14161B'), 2))
            p.setBrush(c)
            p.drawEllipse(mid, 10.5, 10.5)

    class Usage(QtWidgets.QWidget):
        """How much of the bank space is in use, in bank colors."""
        def __init__(self):
            super().__init__()
            self.table = None
            self.setFixedSize(240, 8)

        def show_table(self, t):
            self.table = t
            self.update()

        def paintEvent(self, _):
            if not self.table:
                return
            p = QtGui.QPainter(self)
            p.setRenderHint(QtGui.QPainter.Antialiasing)
            p.setPen(Qt.NoPen)
            slots = [i for g in self.table.groups for i in g]
            unit, x = (self.width() + 3) / len(slots), 0
            for i in slots:
                if self.table.slot[i] == 'part':
                    continue
                n = max(1, self.table.size(i) // SLOT)
                p.setBrush(shown(self.table.color[i]) if self.table.size(i) else QtGui.QColor('#282C37'))
                p.drawRoundedRect(QtCore.QRectF(x * unit, 0, n * unit - 3, 8), 3, 3)
                x += n

    class Job(QtCore.QObject):
        log, percent = QtCore.Signal(str), QtCore.Signal(float)
        done, failed = QtCore.Signal(object), QtCore.Signal(str)

        def start(self, work):
            def body():
                try:
                    self.done.emit(work())
                except (Stop, OSError) as e:
                    self.failed.emit(str(e))
                except Exception as e:       # show it instead of failing silently
                    self.failed.emit('Unexpected error: %r' % e)
            threading.Thread(target=body, daemon=True).start()

    class Dialog(QtWidgets.QDialog):
        def __init__(self, parent, title, detail=None):
            super().__init__(parent)
            self.setWindowTitle(title)
            self.setMinimumWidth(480)
            self.box = QtWidgets.QVBoxLayout(self)
            self.box.setContentsMargins(24, 22, 24, 20)
            self.box.setSpacing(12)
            self.box.addWidget(text(title, 'h2', True))
            if detail:
                words = text(detail, 'dim', True)
                words.setTextInteractionFlags(Qt.TextSelectableByMouse)
                self.box.addWidget(words)

        def finish(self, words, kind='main', cancel='Cancel'):
            row = QtWidgets.QHBoxLayout()
            row.addStretch()
            if cancel:
                row.addWidget(button(cancel, self.reject))
            self.ok = button(words, self.accept, kind)
            self.ok.setDefault(True)
            row.addWidget(self.ok)
            if kind != 'danger' and not self.findChild(QtWidgets.QLineEdit):
                self.ok.setFocus()
            self.box.addSpacing(6)
            self.box.addLayout(row)
            self.buttons = row
            return self

        def choice(self, words, code):
            """Add a button at the left that ends the dialog with a code."""
            self.buttons.insertWidget(0, button(words, lambda: self.done(code)))
            return self

    class AddDialog(Dialog):
        def __init__(self, parent, t, path, at=None):
            data, on_disk = read_bios(path)
            self.code, self.table = SIZES[len(data)], t
            size = size_text(len(data))
            detail = '%s · %s' % (os.path.basename(path), size)
            if on_disk != len(data):
                detail += '. The file repeats this data to fill %s, so only one copy is stored.' % size_text(on_disk)
            super().__init__(parent, 'Add BIOS', detail)
            form = QtWidgets.QFormLayout()
            form.setHorizontalSpacing(18)
            form.setVerticalSpacing(12)
            form.setFieldGrowthPolicy(QtWidgets.QFormLayout.ExpandingFieldsGrow)
            form.setLabelAlignment(Qt.AlignLeft)
            # Files from a backup are called "Bank 01 Name.bin", or "Bank 1 - Name.bin" before 1.5.
            stem = re.sub(r'^(Banks? [\dto and]+ - |Recovery bank - |Bank \d\d (?=.))', '', os.path.splitext(os.path.basename(path))[0])
            self.name = QtWidgets.QLineEdit(stem[:16])
            self.name.setMaxLength(16)
            form.addRow('Name', self.name)
            self.where = Combo()
            slot, move = place(t, self.code)
            if slot is not None:
                self.where.addItem('Automatic (%s%s)' % (span(slot, self.code).lower(), ', moves bank %d' % number(move[0]) if move else ''), None)
            for i in (i for g in t.groups for i in starts(self.code, g)):
                covered = [k for k in range(i, i + (1 << self.code)) if isinstance(t.slot[k], int)]
                if t.slot[i] != 'part' and all(k == i for k in covered):
                    self.where.addItem(span(i, self.code) + (' (replaces %s)' % (t.name[i] or 'the BIOS there') if covered else ''), i)
            self.where.addItem('Recovery bank%s' % (' (replaces %s)' % (t.name[REC] or 'the BIOS there') if t.size(REC) else ''), REC)
            if at is not None and self.where.findData(at) >= 0:
                self.where.setCurrentIndex(self.where.findData(at))
            form.addRow('Location', self.where)
            chips = QtWidgets.QHBoxLayout()
            chips.setSpacing(0)
            self.chips = []
            for n, rgb in COLORS.items():
                chip = Led(rgb, n.capitalize())
                chip.clicked.connect(lambda _=False, c=rgb: self.pick(c))
                chips.addWidget(chip)
                self.chips.append(chip)
            chips.addStretch()
            form.addRow('LED color', chips)
            self.boot = QtWidgets.QCheckBox('Start this BIOS when the Xbox turns on' + (', instead of the loader' if t.loader and t.boot == LOADER_ID else ''))
            self.box.addLayout(form)
            self.box.addWidget(self.boot)
            self.note = text('', 'warn', True)
            self.box.addWidget(self.note)
            self.finish('Add BIOS')
            self.color = None
            self.where.currentIndexChanged.connect(self.changed)
            self.auto, self.touched = slot, False
            self.changed()

        def pick(self, rgb, touched=True):
            self.color, self.touched = rgb, self.touched or touched
            for c in self.chips:
                c.chosen = c.rgb == rgb
                c.update()

        def changed(self):
            at = self.where.currentData()
            real = self.auto if at is None else at
            if not self.touched:
                old = self.table.color[real]
                self.pick(old if self.table.size(real) and old != UNSET else DEFAULT_COLOR[real], False)
            room = '' if self.auto is not None else ('No free space is large enough for this BIOS. To make room, '
                                                     'cancel and erase a bank, or choose one to replace if it is listed. ')
            slow = 'A BIOS over 256 KB runs from flash, which is slower. Try this one before you rely on it.' if self.code else ''
            hidden = ('EOS Lite Loader 0.3.2 and earlier do not list banks 5 to 12. You can still start this BIOS at power-on. '
                      if self.table.loader and real in MORE else '')
            self.note.setText(room + hidden + slow)
            self.note.setVisible(bool(room + hidden + slow))

    class Wrapped(QtWidgets.QLabel):
        """Text that keeps the height that it needs. A layout in a frame does not ask for it."""
        def __init__(self):
            super().__init__()
            self.setTextFormat(Qt.PlainText)
            self.setWordWrap(True)

        def fit(self):
            n = self.heightForWidth(self.width())
            if n != self.minimumHeight():
                self.setMinimumHeight(n)
                self.parentWidget().setMinimumHeight(n + 26)        # the frame and its margins
                QtCore.QTimer.singleShot(0, self.window().adjustSize)

        def resizeEvent(self, event):
            super().resizeEvent(event)
            self.fit()

    def note_card():
        """A framed card for findings. Return it and its text."""
        card = QtWidgets.QFrame(objectName='notice')
        col = QtWidgets.QVBoxLayout(card)
        col.setContentsMargins(16, 12, 16, 12)
        words = Wrapped()
        col.addWidget(words)
        return card, words

    def show_findings(card, words, found):
        words.setText('\n\n'.join(('Warning: ' if level == WARN else 'Note: ') + w for level, w in found))
        words.fit()
        card.setVisible(bool(found))

    class CompatibilityDialog(Dialog):
        """Everything that can go wrong with this combination, before anything is written."""
        FIRMWARE = 2

        def __init__(self, parent, found, firmware):
            super().__init__(parent, 'These versions do not match', 'You can go ahead, but read this first.')
            self.setMinimumWidth(560)
            card, words = note_card()
            show_findings(card, words, found)
            self.box.addWidget(card)
            self.finish('Continue anyway', 'danger')
            if firmware:
                self.choice('Update firmware first…', self.FIRMWARE)
            cancel = next(b for b in self.findChildren(QtWidgets.QPushButton) if b.text() == 'Cancel')
            self.ok.setDefault(False)
            self.ok.setAutoDefault(False)
            cancel.setDefault(True)
            cancel.setFocus()

    class Choices(QtWidgets.QWidget):
        """Check boxes for what a backup, or this board, has."""
        changed = QtCore.Signal()

        def __init__(self):
            super().__init__()
            self.col = QtWidgets.QVBoxLayout(self)
            self.col.setContentsMargins(0, 0, 0, 0)
            self.col.setSpacing(7)
            self.boxes = {}

        def show_banks(self, source, groups, settings, start, now=None, start_on=True):
            """source: the table with the banks. now: the board's table, to say what is replaced."""
            while self.col.count():
                w = self.col.takeAt(0).widget()
                w.hide()
                w.deleteLater()
            self.boxes = {}
            for i in BANKS:
                if not source.size(i):
                    continue
                words, room = '%s (%s, %s)' % (source.name[i] or 'No name', bank_label(source, i).lower(), size_text(source.size(i))), True
                if i in MORE and MORE not in groups:
                    words, room = words + '. Needs firmware 0.14.0 or later', False
                elif now:
                    old = covered(now, i, source.size(i))
                    if old:
                        words += '. Replaces ' + ' and '.join(now.name[k] or LABEL[k] for k in old)
                self.add(i, words, room, room)
            self.add('settings', 'Loader settings, such as theme, fan, and drive setup' if settings else 'Loader settings: none in this backup', settings, settings)
            if start:
                self.add('start', 'What starts at power-on, and the LED brightness', True, start_on)
            self.changed.emit()

        def add(self, key, words, usable, on):
            box = QtWidgets.QCheckBox(words)
            box.setEnabled(usable)
            box.setChecked(on)
            box.toggled.connect(lambda *_: self.changed.emit())
            self.col.addWidget(box)
            self.boxes[key] = box

        def on(self, key):
            return key in self.boxes and self.boxes[key].isChecked()

        def banks(self):
            return [i for i in BANKS if self.on(i)]

    class UpdateDialog(Dialog):
        """Update the loader in place, or install everything again and put the banks back."""
        def __init__(self, parent, t, new, version):
            super().__init__(parent, 'Update the loader?', '%s\n%s' % (
                title(new) if new.version else 'No version tag', new.name))
            self.setMinimumWidth(600)
            self.table, self.new, self.version, self.saved, self.root = t, new, version, None, BACKUPS
            self.simple = QtWidgets.QRadioButton('Update (recommended)')
            self.simple.setChecked(True)
            self.clean = QtWidgets.QRadioButton('Clean install')
            for r, words in ((self.simple, 'Replaces only the loader. Your banks, names, colors, and settings stay in place.'),
                             (self.clean, 'Erases the board, installs EOS Lite %s and the loader, then puts back what you choose.' % dotted(version))):
                self.box.addWidget(r)
                line = text(words, 'dim', True)
                line.setContentsMargins(27, 0, 0, 4)
                self.box.addWidget(line)
            self.panel = QtWidgets.QFrame(objectName='card')
            col = QtWidgets.QVBoxLayout(self.panel)
            col.setContentsMargins(16, 14, 16, 14)
            col.setSpacing(10)
            row = QtWidgets.QHBoxLayout()
            row.addWidget(text('Put back'))
            self.source = Combo()
            for words, code in (('What is on the board now', 'now'), ('Another backup…', 'other'), ('Nothing. Start with empty banks', 'none')):
                self.source.addItem(words, code)
            self.source.activated.connect(self.source_chosen)
            row.addWidget(self.source, 1)
            col.addLayout(row)
            area = QtWidgets.QScrollArea()
            area.setWidgetResizable(True)
            area.setHorizontalScrollBarPolicy(Qt.ScrollBarAlwaysOff)
            self.choices = Choices()
            self.choices.setObjectName('list')
            area.setWidget(self.choices)
            area.viewport().setAutoFillBackground(False)
            area.setMinimumHeight(215)
            self.area = area
            col.addWidget(area)
            self.box.addWidget(self.panel)
            row = QtWidgets.QHBoxLayout()
            self.where = text('', 'dim', True)
            row.addWidget(self.where, 1)
            row.addWidget(button('Change…', self.change))
            self.box.addLayout(row)
            self.card, self.words = note_card()
            self.box.addWidget(self.card)
            self.finish('Back up and update')
            self.simple.toggled.connect(self.refresh)
            self.choices.changed.connect(self.refresh)
            self.fill()
            self.where.setText('A backup of the whole board goes to: ' + self.root)

        def groups(self):
            return (MAIN, MORE) if self.version >= (0, 14, 0) else (MAIN,)

        def fill(self):
            t = self.saved.table if self.saved else self.table
            has = self.saved.has_settings if self.saved else t.settings == b'\xff' * 256 or settings_ok(t.settings)
            self.choices.show_banks(t, self.groups(), has, True)

        def found(self):
            if not self.clean.isChecked():
                return findings(Change(self.table, loader=self.new))
            banks = [] if self.source.currentData() == 'none' else self.choices.banks()
            return findings(Change(self.table, firmware=self.version, loader=self.new, banks=banks))

        def refresh(self, *_):
            clean = self.clean.isChecked()
            self.panel.setVisible(clean)
            self.area.setVisible(self.source.currentData() != 'none')
            show_findings(self.card, self.words, self.found())
            self.ok.setText('Back up, erase, and install' if clean else 'Back up and update')
            self.ok.setObjectName('danger' if clean else 'main')
            self.ok.style().unpolish(self.ok)
            self.ok.style().polish(self.ok)
            QtCore.QTimer.singleShot(0, self.adjustSize)

        def source_chosen(self, *_):
            if self.source.currentData() == 'other':
                saved = choose_backup(self)
                if saved:
                    self.saved = saved
                    self.source.setItemText(1, 'Another backup: ' + os.path.basename(saved.path))
                elif not self.saved:
                    self.source.setCurrentIndex(0)
            elif self.source.currentData() == 'now':
                self.saved = None
                self.source.setItemText(1, 'Another backup…')
            self.fill()

        def change(self):
            root = QtWidgets.QFileDialog.getExistingDirectory(self, 'Choose a backup folder', os.path.dirname(self.root))
            if root:
                self.root = root
                self.where.setText('A backup of the whole board goes to: ' + root)

    class RestoreBanksDialog(Dialog):
        def __init__(self, parent, t, saved):
            super().__init__(parent, 'Restore banks from a backup', saved.path)
            self.setMinimumWidth(560)
            area = QtWidgets.QScrollArea()
            area.setWidgetResizable(True)
            area.setHorizontalScrollBarPolicy(Qt.ScrollBarAlwaysOff)
            self.choices = Choices()
            self.choices.setObjectName('list')
            area.setWidget(self.choices)
            area.viewport().setAutoFillBackground(False)
            area.setMinimumHeight(200)
            self.box.addWidget(area)
            self.box.addWidget(text('Banks that you do not choose stay as they are.', 'dim', True))
            self.finish('Restore')
            self.choices.changed.connect(self.check)
            self.choices.show_banks(saved.table, t.groups, saved.has_settings, True, t, False)

        def check(self):
            self.ok.setEnabled(any(b.isChecked() for b in self.choices.boxes.values()))

    class RemoveDialog(Dialog):
        def __init__(self, parent, t):
            super().__init__(parent, 'Remove the loader?', NO_LOADER)
            self.setMinimumWidth(540)
            row = QtWidgets.QHBoxLayout()
            row.addWidget(text('When the Xbox turns on, start'))
            self.start = Combo()
            self.start.addItem('Choose a BIOS', None)
            for i in BANKS:
                if t.size(i):
                    self.start.addItem('%s (%s)' % (t.name[i] or 'No name', bank_label(t, i).lower()), IDS[i])
            row.addWidget(self.start, 1)
            self.box.addLayout(row)
            self.box.addWidget(text('Start this BIOS from the loader once before you remove it, so that you know it works.', 'warn', True))
            if not t.rescue:
                self.box.addWidget(text('Recovery mode is not installed. With it, you can repair the board on the Xbox. Install it first, on the '
                                        'Board page.', 'warn', True))
            self.box.addWidget(text('A backup of the whole board goes to: ' + BACKUPS, 'dim', True))
            self.finish('Back up and remove', 'danger')
            self.ok.setEnabled(False)
            self.start.currentIndexChanged.connect(lambda *_: self.ok.setEnabled(bool(self.start.currentData())))

    def choose_backup(parent):
        """Ask for a backup folder of this app or the Updater."""
        path = QtWidgets.QFileDialog.getOpenFileName(
            parent, 'Choose %s or %s from a backup folder' % (BOARD_FILE, FULL), BACKUPS if os.path.isdir(BACKUPS) else '',
            'Backups (%s *.bin);;All files (*)' % BOARD_FILE)[0]
        if path:
            try:
                return read_backup(path)
            except (Stop, OSError) as e:
                Dialog(parent, 'This backup does not work', str(e)).finish('Close', None, cancel=None).exec()

    def step(n, words):
        row = QtWidgets.QHBoxLayout()
        row.setSpacing(12)
        dot = text(str(n), 'number')
        dot.setFixedSize(26, 26)
        dot.setAlignment(Qt.AlignCenter)
        row.addWidget(dot)
        row.addWidget(text(words, None, True), 1)
        return row

    class Window(QtWidgets.QMainWindow):
        def __init__(self, port=None, image=None):
            super().__init__()
            self.image, self.table, self.busy, self.job = image, None, False, None
            self.wanted, self.found, self.backup_folder = port, None, None
            self.setWindowTitle('EOS Lite Manager')
            self.resize(900, 780)
            self.setMinimumSize(760, 600)
            self.setAcceptDrops(True)
            page = QtWidgets.QWidget(objectName='page')
            self.setCentralWidget(page)
            col = QtWidgets.QVBoxLayout(page)
            col.setContentsMargins(0, 0, 0, 0)
            col.setSpacing(0)
            col.addWidget(self.top_bar())
            self.pages = QtWidgets.QStackedWidget()
            for p in (self.welcome(), self.banks_page(), self.board_page()):
                self.pages.addWidget(p)
            col.addWidget(self.pages, 1)
            col.addWidget(self.footer())
            self.find_ports()
            self.refresh()
            self.watch = QtCore.QTimer(self)    # notice a board that is plugged in
            self.watch.timeout.connect(self.look)
            self.watch.start(1500)

        # Layout
        def top_bar(self):
            bar = QtWidgets.QFrame(objectName='bar')
            row = QtWidgets.QHBoxLayout(bar)
            row.setContentsMargins(22, 0, 22, 0)
            bar.setFixedHeight(58)
            row.setSpacing(6)
            row.addWidget(text('EOS Lite Manager', 'brand'))
            row.addSpacing(18)
            self.tabs = []
            for n, words in enumerate(('BIOS banks', 'Board'), 1):
                tab = button(words, lambda n=n: self.go(n), 'tab')
                tab.setCheckable(True)
                row.addWidget(tab)
                self.tabs.append(tab)
            row.addStretch()
            self.connected = text('', 'good')
            row.addWidget(self.connected)
            row.addSpacing(8)
            self.leave_button = button('Disconnect', self.leave)
            self.leave_button.setMinimumHeight(34)
            row.addWidget(self.leave_button)
            return bar

        def welcome(self):
            w = QtWidgets.QWidget()
            outer = QtWidgets.QHBoxLayout(w)
            col = QtWidgets.QVBoxLayout()
            outer.addStretch()
            outer.addLayout(col)
            outer.addStretch()
            col.setSpacing(12)
            col.addStretch()
            col.addWidget(text('Connect your EOS Lite board', 'h1'))
            col.addSpacing(4)
            col.addLayout(step(1, 'Take the board off the console.'))
            col.addLayout(step(2, 'Plug it into this computer with a USB data cable.'))
            col.addLayout(step(3, 'Select Connect.'))
            col.addWidget(text("Don't use this app while the console powers the board.", 'warn'))
            card = QtWidgets.QFrame(objectName='card')
            card.setFixedWidth(560)
            inner = QtWidgets.QVBoxLayout(card)
            inner.setContentsMargins(18, 16, 18, 16)
            inner.setSpacing(10)
            self.hint = text('', 'dim', True)
            inner.addWidget(self.hint)
            row = QtWidgets.QHBoxLayout()
            row.setSpacing(10)
            self.port = Combo()
            self.port.setAccessibleName('Port')
            self.port.currentIndexChanged.connect(lambda *_: self.enable())
            self.connect_button = button('Connect', self.read_board, 'main')
            row.addWidget(self.port, 1)
            row.addWidget(self.connect_button)
            inner.addLayout(row)
            col.addSpacing(6)
            col.addWidget(card)
            col.addSpacing(14)
            col.addWidget(text('New board, or a board that does not respond?', 'name'))
            row = QtWidgets.QHBoxLayout()
            row.setSpacing(10)
            self.first_firmware = button('Install firmware…', self.install_firmware)
            self.first_restore = button('Restore a backup…', self.restore)
            row.addWidget(self.first_firmware)
            row.addWidget(self.first_restore)
            row.addStretch()
            col.addLayout(row)
            col.addStretch()
            return w

        def heading(self, title, detail):
            words = QtWidgets.QVBoxLayout()
            words.setSpacing(2)
            words.addWidget(text(title, 'h2'))
            words.addWidget(text(detail, 'dim', True))
            return words

        def banks_page(self):
            area, col = scrolling()
            card = QtWidgets.QFrame(objectName='card')
            row = QtWidgets.QHBoxLayout(card)
            row.setContentsMargins(16, 12, 12, 12)
            row.setSpacing(16)
            words = QtWidgets.QVBoxLayout()
            words.setSpacing(2)
            words.addWidget(text('When the Xbox turns on, start', 'name'))
            self.start_text = text('', 'dim', True)
            words.addWidget(self.start_text)
            row.addLayout(words, 1)
            self.start = Combo()
            self.start.setMinimumWidth(240)
            self.start.setAccessibleName('What starts when the Xbox turns on')
            self.start.activated.connect(self.start_chosen)
            row.addWidget(self.start)
            col.addWidget(card)
            col.addSpacing(10)

            head = QtWidgets.QHBoxLayout()
            head.setSpacing(12)
            words = QtWidgets.QVBoxLayout()
            words.setSpacing(4)
            words.addWidget(text('BIOS banks', 'h2'))
            line = QtWidgets.QHBoxLayout()
            line.setSpacing(10)
            self.usage = Usage()
            self.space = text('', 'dim')
            line.addWidget(self.usage)
            line.addWidget(self.space, 1)
            words.addLayout(line)
            head.addLayout(words, 1)
            self.add_button = button('Add BIOS…', self.choose_bios, 'main', 'You can also drop a .bin file on this window')
            head.addWidget(self.add_button)
            col.addLayout(head)
            self.rows = QtWidgets.QVBoxLayout()
            self.rows.setSpacing(8)
            col.addLayout(self.rows)
            col.addSpacing(10)
            col.addLayout(self.heading('Recovery bank', 'A spare BIOS up to 1 MB, in its own space.'))
            self.recovery = QtWidgets.QVBoxLayout()
            col.addLayout(self.recovery)
            col.addStretch()
            return area

        def setting(self, title, *controls):
            """A card with a title, a line of text, and controls. Return the card and the line."""
            card = QtWidgets.QFrame(objectName='card')
            row = QtWidgets.QHBoxLayout(card)
            row.setContentsMargins(16, 12, 12, 12)
            row.setSpacing(10)
            words = QtWidgets.QVBoxLayout()
            words.setSpacing(2)
            words.addWidget(text(title, 'name'))
            line = text('', 'dim', True)
            words.addWidget(line)
            row.addLayout(words, 1)
            for c in controls:
                row.addWidget(c)
            return card, line

        def board_page(self):
            area, col = scrolling()
            self.loader_button = button('Update…', self.choose_loader)
            self.firmware_button = button('Update…', self.install_firmware)
            self.remove_button = button('Remove…', self.remove_loader)
            self.rescue_button = button('Install…', self.choose_rescue)
            self.backup_button = button('Back up…', self.backup)
            self.restore_button = button('Restore…', self.restore)
            self.banks_button = button('Restore banks…', self.restore_banks)
            self.level = QtWidgets.QSlider(Qt.Horizontal)
            self.level.setRange(0, 255)
            self.level.setFixedWidth(170)
            self.level.setAccessibleName('LED brightness')
            self.level_text = text('')
            self.level_text.setFixedWidth(40)
            self.level_save = button('Save', self.save_level)
            self.level.valueChanged.connect(self.level_moved)
            col.addLayout(self.heading('Software on the board', 'Updates keep your banks and settings. The app backs up the board before it changes the loader.'))
            card, self.firmware_text = self.setting('EOS Lite firmware', self.firmware_button)
            col.addWidget(card)
            card, self.loader_text = self.setting('EOS Lite Loader', self.remove_button, self.loader_button)
            col.addWidget(card)
            card, self.rescue_text = self.setting('Recovery mode', self.rescue_button)
            col.addWidget(card)
            col.addSpacing(10)
            col.addLayout(self.heading('Backup', 'Back up before you change anything important.'))
            card, line = self.setting('Whole board', self.restore_button, self.backup_button)
            line.setText('Saves everything as one file, and each BIOS as its own file. Restore erases the board first.')
            col.addWidget(card)
            card, line = self.setting('Banks and settings', self.banks_button)
            line.setText('Puts back only what you choose, from a backup of this app or of EOS Lite Updater on the Xbox.')
            col.addWidget(card)
            col.addSpacing(10)
            col.addLayout(self.heading('LED', 'Set the color of each BIOS on the BIOS banks page.'))
            card, line = self.setting('Brightness', self.level, self.level_text, self.level_save)
            line.setText('Applies to every color.')
            col.addWidget(card)
            col.addStretch()
            return area

        def footer(self):
            foot = QtWidgets.QFrame(objectName='foot')
            col = QtWidgets.QVBoxLayout(foot)
            col.setContentsMargins(22, 10, 22, 10)
            col.setSpacing(8)
            row = QtWidgets.QHBoxLayout()
            self.status = text('', 'dim')
            self.status.setSizePolicy(QtWidgets.QSizePolicy.Ignored, QtWidgets.QSizePolicy.Preferred)
            self.bar = QtWidgets.QProgressBar()
            self.bar.setTextVisible(False)
            self.bar.setFixedWidth(220)
            self.bar.hide()
            self.more = button('Show log', self.toggle_log)
            row.addWidget(self.status, 1)
            row.addWidget(self.bar)
            row.addWidget(self.more)
            col.addLayout(row)
            self.log = QtWidgets.QPlainTextEdit(readOnly=True)
            fixed = QtGui.QFontDatabase.systemFont(QtGui.QFontDatabase.FixedFont)
            self.log.setStyleSheet('font-family: "%s";' % fixed.family())
            self.log.setFixedHeight(130)
            self.log.hide()
            col.addWidget(self.log)
            return foot

        def toggle_log(self):
            self.log.setVisible(self.log.isHidden())
            self.more.setText('Show log' if self.log.isHidden() else 'Hide log')

        def go(self, n):
            self.pages.setCurrentIndex(n if self.table else 0)
            for k, tab in enumerate(self.tabs, 1):
                tab.setChecked(k == self.pages.currentIndex())
                tab.setVisible(bool(self.table))

        def gap_card(self, gap):
            card = QtWidgets.QFrame(objectName='card')
            card.setProperty('empty', True)
            row = QtWidgets.QHBoxLayout(card)
            row.setContentsMargins(16, 8, 12, 8)
            row.setSpacing(10)
            a, b = number(gap[0]), number(gap[-1])
            row.addWidget(text('Bank %d' % a if a == b else 'Banks %d %s %d' % (a, 'and' if b == a + 1 else 'to', b)))
            row.addWidget(text('Empty', 'dim'))
            row.addStretch()
            row.addWidget(button('Add BIOS…', lambda: self.choose_bios(gap[0])))
            return card

        def card(self, i):
            t, n = self.table, self.table.size(i)
            card = QtWidgets.QFrame(objectName='card')
            card.setProperty('empty', not n)
            row = QtWidgets.QHBoxLayout(card)
            row.setContentsMargins(12, 8, 12, 8)
            row.setSpacing(10)
            label = bank_label(t, i)
            if not n:
                row.addSpacing(4)
                row.addWidget(text('Empty' if i == REC else label))
                if i != REC:
                    row.addWidget(text('Empty', 'dim'))
                row.addStretch()
                row.addWidget(button('Add BIOS…', lambda: self.choose_bios(i)))
                return card
            led = Led(t.color[i], 'Change the LED color')
            led.clicked.connect(lambda: self.color_menu(i, led))
            row.addWidget(led)
            words = QtWidgets.QVBoxLayout()
            words.setSpacing(1)
            words.addWidget(text(t.name[i] or label, 'name'))
            line = text((size_text(n) if i == REC else '%s · %s' % (label, size_text(n)))
                        + (' · Loader starts it automatically' if t.loader and t.extra[0] == IDS[i] else ''), 'dim')
            line.setToolTip('Bank ID 0x%X' % (IDS[i] if i not in MORE else 14))
            words.addWidget(line)
            row.addLayout(words, 1)
            if t.boot == IDS[i]:
                badge = text('Starts at power-on', 'badge')
                badge.setFixedHeight(24)
                row.addWidget(badge)
            row.addWidget(button('Replace…', lambda: self.choose_bios(i)))
            more = QtWidgets.QToolButton(text='More')
            more.setAccessibleName('More actions for ' + label.lower())
            more.setPopupMode(QtWidgets.QToolButton.InstantPopup)
            menu = QtWidgets.QMenu(more)
            menu.addAction('Rename…', lambda: self.rename(i))
            menu.addAction('Change LED color…', lambda: self.color_menu(i, led))
            menu.addAction('Save to file…', lambda: self.save_bank(i))
            menu.addSeparator()
            menu.addAction('Erase…', lambda: self.erase(i))
            more.setMenu(menu)
            row.addWidget(more)
            return card

        def refresh(self):
            t = self.table
            at = self.pages.currentIndex()
            self.go(max(1, at) if t else 0)
            self.connected.setVisible(bool(t))
            self.leave_button.setVisible(bool(t))
            if t:
                self.connected.setText('●  Connected to ' + ('image file' if self.image else os.path.basename(self.port.currentData() or 'the board')))
                for box in (self.rows, self.recovery):
                    while box.count():
                        old = box.takeAt(0).widget()
                        if old:
                            old.hide()
                            old.deleteLater()
                for i in MAIN:
                    if t.slot[i] != 'part':
                        self.rows.addWidget(self.card(i))
                gap = []                     # one row for empty banks next to each other
                for i in MORE if MORE in t.groups or t.free(MORE) != list(MORE) else ():
                    if t.slot[i] is None:
                        gap.append(i)
                    if gap and (t.slot[i] is not None or i == MORE[-1]):
                        self.rows.addWidget(self.gap_card(gap))
                        gap = []
                    if t.size(i):
                        self.rows.addWidget(self.card(i))
                self.recovery.addWidget(self.card(REC))
                free, room = len(t.free()) * SLOT, sum(map(len, t.groups)) * SLOT
                self.space.setText('Full' if not free else 'Empty' if free == room else '%s of %s free' % (size_text(free), size_text(room)))
                self.usage.show_table(t)
                self.usage.setAccessibleName(summary(t))
                self.show_start()
                self.show_versions()
                self.level.setValue(t.brightness)
            self.enable()

        def show_start(self):
            t = self.table
            self.start.clear()
            if t.loader:
                self.start.addItem('EOS Lite Loader', LOADER_ID)
            for i in BANKS:
                if t.size(i):
                    self.start.addItem('%s (%s)' % (t.name[i] or 'No name', bank_label(t, i).lower()), IDS[i])
            k = self.start.findData(t.boot)
            if k < 0:
                self.start.insertItem(0, 'Nothing chosen' if self.start.count() else 'Nothing to start', None)
                k = 0
            self.start.setCurrentIndex(k)
            auto = next((t.name[i] or bank_label(t, i) for i in BANKS if t.size(i) and t.extra[0] == IDS[i]), None)
            self.start_text.setText(
                ('The loader opens, then starts %s automatically.' % auto if auto else 'The loader shows a menu where you choose a BIOS.')
                if t.boot == LOADER_ID and t.loader else
                'The Xbox goes straight to this BIOS.' if self.start.currentData() else
                'Add a BIOS, or install the loader on the Board page.')

        def show_versions(self):
            t = self.table
            try:
                _, new = firmware_for()
            except (Stop, OSError):
                new = None
            if t.version is None:
                words = 'Version unknown.'
            else:
                words = 'Version %s is installed.' % dotted(t.version)
            old = bool(new and t.version and t.version < new)
            if old or t.version is None and new:
                words += ' Version %s comes with this app. Your banks stay in place.' % dotted(new)
            elif new and t.version == new:
                words += ' It is up to date.'
            self.firmware_text.setText(words)
            self.firmware_button.setText('Update…' if old else 'Install again…')
            self.loader_text.setText(('Version %s is installed.' % dotted(t.loader_info.version) if t.loader_info and t.loader_info.version else
                                      'Installed. It has no version tag.') + ' An update keeps your banks and settings.' if t.loader else
                                     'Not installed. It adds a menu on the Xbox where you choose, flash, and manage BIOS files. Your banks stay in place.')
            self.loader_button.setText('Update…' if t.loader else 'Install…')
            self.remove_button.setVisible(t.loader)
            self.rescue_text.setText(
                'Needs firmware 0.13.0 or later. Update the firmware first.' if not t.rescue_space else
                ('Version %s is installed. ' % dotted(t.rescue_info.version) if t.rescue_info and t.rescue_info.version else 'Installed. ')
                + HOW_TO_START_RECOVERY if t.rescue else
                'Not installed. It repairs the board from the Xbox if the loader fails. Your banks stay in place.')
            self.rescue_button.setText('Replace…' if t.rescue else 'Install…')
            self.rescue_button.setEnabled(t.rescue_space and not self.busy)

        def enable(self):
            here = not self.busy
            for name in ('port', 'first_firmware', 'first_restore', 'add_button', 'level', 'backup_button',
                         'restore_button', 'rescue_button', 'firmware_button', 'loader_button', 'remove_button', 'banks_button', 'leave_button', 'start'):
                if hasattr(self, name):
                    getattr(self, name).setEnabled(here)
            if not hasattr(self, 'bar'):
                return
            ready = here and (bool(self.image) or bool(self.port.currentData()))
            self.connect_button.setEnabled(ready)
            self.first_firmware.setEnabled(ready)
            self.first_restore.setEnabled(ready)
            for box in (self.rows, self.recovery):
                for k in range(box.count()):
                    box.itemAt(k).widget().setEnabled(here)
            if self.table and not self.table.rescue_space:
                self.rescue_button.setEnabled(False)
            self.level_moved()

        def level_moved(self, *_):
            v = self.level.value()
            self.level_text.setText('%d%%' % round(v * 100 / 255))
            self.level_save.setEnabled(bool(self.table) and not self.busy and v != self.table.brightness)

        # Work runs on a thread. The window changes only when it finishes.
        def flash(self):
            if self.image:
                return ImageFile(self.image)
            return Board(self.port.currentData(), self.job.percent.emit)

        def run(self, title, work, done):
            if self.busy:
                return
            self.busy, self.job = True, Job(self)
            self.status.setText(title + '…')
            self.log.appendPlainText('> ' + title)
            self.bar.setRange(0, 0)
            self.bar.show()
            self.enable()
            # Signals from the thread go to methods of this window, queued, so
            # that nothing touches a widget from another thread.
            self.on_done = done
            for signal, method in ((self.job.log, self.job_log), (self.job.percent, self.moved),
                                   (self.job.done, self.job_done), (self.job.failed, self.job_failed)):
                signal.connect(method, Qt.QueuedConnection)
            flash, say = self.flash(), self.job.log.emit
            self.job.start(lambda: work(flash, say))

        @QtCore.Slot(str)
        def job_log(self, words):
            self.log.appendPlainText(words)
            self.status.setText(words.splitlines()[0] if words else '')
            self.bar.setRange(0, 0)          # a new step starts

        @QtCore.Slot(object)
        def job_done(self, value):
            self.busy = False
            self.bar.hide()
            self.status.setText('Done')
            self.on_done(value)
            self.refresh()

        @QtCore.Slot(str)
        def job_failed(self, words):
            self.busy = False
            self.bar.hide()
            self.table = None                # it may be out of date, so read the board again
            self.status.setText('Not connected')
            self.log.appendPlainText(words)
            self.refresh()
            self.tell('That did not work', words)

        @QtCore.Slot(float)
        def moved(self, percent):
            self.bar.setRange(0, 100)
            self.bar.setValue(int(percent))

        def loaded(self, t):
            self.table = t

        def change(self, title, edit):
            """Change a copy of the table, save it, then show it."""
            t = self.table.copy()

            def work(flash, say):
                if edit(flash, t) != 'saved':
                    save(flash)(t)
                return t
            self.run(title, work, self.loaded)

        # Actions
        def look(self):
            if not self.busy and not self.table and not self.image and not self.port.view().isVisible():
                self.find_ports()

        def find_ports(self):
            found = [] if self.image else ports()
            if found == self.found:
                return
            boards = {device for device, _, ours in found if ours}
            new = boards - {device for device, _, ours in self.found or () if ours}
            keep = self.port.currentData() or self.wanted
            self.found = found
            self.port.clear()
            if self.image:
                self.port.addItem('Flash image file', self.image)
            for device, label, _ in found:
                self.port.addItem(label, device)
            if self.wanted and self.port.findData(self.wanted) < 0:
                self.port.addItem(self.wanted, self.wanted)
            if not self.port.count():
                self.port.addItem('No ports found', None)
            pick = keep if keep and (keep in boards or keep == self.wanted) else next(iter(sorted(new)), keep)
            if pick and self.port.findData(pick) >= 0:
                self.port.setCurrentIndex(self.port.findData(pick))
            self.hint.setText('Using a flash image file instead of a board.' if self.image else
                              'Found a board.' if len(boards) == 1 else
                              'Found %d boards. Choose one.' % len(boards) if boards else
                              'Looking for a board. If it does not show up, try another cable, or hold BOOT on the board while you plug it in.')
            self.enable()

        def leave(self):
            self.table = None
            self.status.setText('')
            self.refresh()
            self.look()

        def read_board(self):
            def work(flash, say):
                flash.check()
                t = describe(flash)
                return t, [] if t else lost_banks(flash)

            def done(result):
                if result[0]:
                    return self.loaded(result[0])
                QtCore.QTimer.singleShot(0, lambda: self.set_up(result[1]))
            self.run('Reading the board', work, done)

        def set_up(self, lost=()):
            d = Dialog(self, 'The list of banks is missing' if lost else 'Set up this board',
                       lost_words(lost) + '\n\nRestore your banks from a backup, or set up a new, empty list. Setup backs up the whole '
                       'board first.' if lost else
                       'This board has no list of banks yet. Setup saves what is on it now to a file on this '
                       'computer. If a BIOS is installed, setup keeps it as bank 1.')
            d.finish('Set up a new list' if lost else 'Set up', 'danger' if lost else 'main')
            if lost:
                d.choice('Restore from a backup…', 2)
            answer = d.exec()
            if answer == 2:
                def ready(t):
                    QtCore.QTimer.singleShot(0, lambda: self.restore_banks(t))
                return self.run('Reading the board', lambda flash, say: new_table(flash), ready)
            if answer != QtWidgets.QDialog.Accepted:
                return

            def work(flash, say):
                first_use(flash, say, os.path.join(new_folder(), 'banks-before-setup.bin'), True)
                return describe(flash)
            self.run('Setting up banks', work, self.loaded)

        def start_chosen(self, *_):
            boot = self.start.currentData()
            if boot and boot != self.table.boot:
                self.change('Saving what starts at power-on', lambda f, t: setattr(t, 'boot', boot))

        def pick(self, title, near=None):
            """Ask for a .bin file. Start where the current one is."""
            return QtWidgets.QFileDialog.getOpenFileName(
                self, title, os.path.dirname(near) if near else '', 'Binary files (*.bin);;All files (*)')[0]

        def bundled(self, kind='Loader'):
            """The image that comes with this app, if it works."""
            path = bundled_loader(kind)
            try:
                return path and read_loader(path) and path
            except (Stop, OSError) as e:
                self.log.appendPlainText('Ignored %s: %s' % (path, e))

        def choose_loader(self):
            path = self.bundled() or self.pick('Choose the packed loader image')
            if path:
                self.open_loader(path)

        def choose_rescue(self, path=None):
            path = path or self.bundled('Recovery') or self.pick('Choose the packed recovery image')
            if not path:
                return
            try:
                new = read_packed(path, 'recovery')
            except (Stop, OSError) as e:
                return self.tell('This file does not work', str(e))
            found = findings(Change(self.table, rescue=new))
            d = Dialog(self, 'Install recovery mode?', '%s\n%s\n\nThis goes to a separate area that the Xbox cannot change. '
                       'Your loader, banks, and settings stay in place.' % (title(new), os.path.normpath(path)))
            card, words = note_card()
            show_findings(card, words, found)
            d.box.addWidget(card)
            answer = d.finish('Install').choice('Choose another file…', 2).exec()
            if answer == 2:
                other = self.pick('Choose the packed recovery image', path)
                return self.choose_rescue(other) if other else None
            if answer == QtWidgets.QDialog.Accepted and self.compatible(found):
                def edit(flash, t):
                    install_rescue(flash, path, self.job.log.emit)
                    t.rescue, t.rescue_info = True, new._replace(data=None)
                    return 'saved'
                self.change('Installing recovery mode', edit)

        def compatible(self, found, firmware=False):
            """Show warnings, if there are any. Return True to go ahead."""
            if not warnings(found):
                return True
            answer = CompatibilityDialog(self, found, newer_helps(found) and not firmware).exec()
            if answer == CompatibilityDialog.FIRMWARE:
                QtCore.QTimer.singleShot(0, self.install_firmware)
            return answer == QtWidgets.QDialog.Accepted

        def open_loader(self, path):
            try:
                if packed_kind(path) == 'recovery':
                    return self.choose_rescue(path)
                new, version = read_packed(path), newest(self.table.version)
                need_firmware(self.table.version)
            except (Stop, OSError) as e:
                return self.tell('This file does not work', str(e))
            if self.table.loader:
                d = UpdateDialog(self, self.table, new, version)
                d.refresh()
            else:
                found = findings(Change(self.table, loader=new))
                d = Dialog(self, 'Install the loader?', '%s\n%s\n\nThe loader starts when the Xbox turns on. '
                           'Your banks and recovery stay in place.' % (title(new), os.path.normpath(path)))
                card, words = note_card()
                show_findings(card, words, found)
                d.box.addWidget(card)
                d.finish('Install')
            answer = d.choice('Choose another file…', 2).exec()
            if answer == 2:
                other = self.pick('Choose the packed loader image', path)
                if other:
                    self.open_loader(other)
            elif answer == QtWidgets.QDialog.Accepted and not self.compatible(d.found() if self.table.loader else found):
                return
            elif answer == QtWidgets.QDialog.Accepted and self.table.loader:
                if d.clean.isChecked():
                    source, c, saved = d.source.currentData(), d.choices, d.saved
                    chosen, settings, start = c.banks(), c.on('settings'), c.on('start')
                    return self.run('Installing the loader', lambda flash, say: clean_install(
                        flash, new, say, d.root, saved, chosen, settings, start, source == 'none'), self.updated)
                t = self.table.copy()

                def work(flash, say):
                    folder = replace_loader(flash, new, say, d.root)
                    t.loader_info = new._replace(data=None)
                    return t, folder, ['Your banks and settings did not change.']
                self.run('Updating the loader', work, self.updated)
            elif answer == QtWidgets.QDialog.Accepted:
                def edit(flash, t):
                    install_loader(flash, t, path, self.job.log.emit)
                    return 'saved'
                self.change('Installing the loader', edit)

        def updated(self, result):
            self.table, self.backup_folder, lines = result
            QtCore.QTimer.singleShot(0, lambda: self.report('The loader is updated', lines or ['All banks are empty.'], self.backup_folder))

        def report(self, words, lines, folder):
            d = Dialog(self, words, '\n'.join(lines) + '\n\nThe backup is in:\n' + folder)
            if d.finish('Close', cancel=None).choice('Open backup folder', 2).exec() == 2:
                open_folder(folder)

        def remove_loader(self):
            t = self.table.copy()
            if not bank_list(t):
                return self.tell('Add a BIOS first', 'Without the loader, the board needs a BIOS that it can start.')
            d = RemoveDialog(self, t)
            if d.exec() == QtWidgets.QDialog.Accepted:
                boot = d.start.currentData()

                def work(flash, say):
                    return t, remove_loader(flash, t, boot, say)

                def done(result):
                    self.table = result[0]
                    QtCore.QTimer.singleShot(0, lambda: self.report('The loader is removed', [
                        'The Xbox starts %s.' % (t.name[IDS.index(boot)] or LABEL[IDS.index(boot)])], result[1]))
                self.run('Removing the loader', work, done)

        def restore_banks(self, table=None):
            """table: for a board without a list of banks, so the window doesn't show it yet."""
            t, saved = (table or self.table).copy(), choose_backup(self)
            if not saved:
                return
            d = RestoreBanksDialog(self, t, saved)
            if d.exec() == QtWidgets.QDialog.Accepted:
                c = d.choices
                banks, settings, start = c.banks(), c.on('settings'), c.on('start')

                def work(flash, say):
                    return t, restore_banks(flash, t, saved, banks, say, settings, start)

                def done(result):
                    self.table = result[0]
                    QtCore.QTimer.singleShot(0, lambda: self.report('The banks are restored' if banks else 'The settings are restored', result[1], saved.path))
                self.run('Restoring banks', work, done)

        def choose_bios(self, at=None):
            path, _ = QtWidgets.QFileDialog.getOpenFileName(
                self, 'Choose a BIOS', self.backup_folder or '', 'BIOS files (*.bin *.rom);;All files (*)')
            if path:
                self.add(path, at)

        def add(self, path, at=None):
            try:
                size = os.path.getsize(path)
                if size == IMAGE_BYTES:
                    return self.open_loader(path)     # a packed loader, not a BIOS
                if size == FLASH_BYTES:
                    return self.restore(path)
                d = AddDialog(self, self.table, path, at)
            except (Stop, OSError) as e:
                return self.tell('This file does not work', str(e))
            if d.exec() == QtWidgets.QDialog.Accepted:
                at, name, color, boot = d.where.currentData(), d.name.text().strip(), d.color, d.boot.isChecked()

                def edit(flash, t):
                    do_flash(flash, t, path, self.job.log.emit, at, name, color, boot)
                    return 'saved'
                self.change('Adding ' + (name or 'BIOS'), edit)

        def color_menu(self, i, led):
            menu = QtWidgets.QMenu(self)
            for n, rgb in COLORS.items():
                pic = QtGui.QPixmap(28, 28)
                pic.fill(Qt.transparent)
                p = QtGui.QPainter(pic)
                p.setRenderHint(QtGui.QPainter.Antialiasing)
                p.setPen(Qt.NoPen)
                p.setBrush(shown(rgb))
                p.drawEllipse(4, 4, 20, 20)
                p.end()
                menu.addAction(QtGui.QIcon(pic), n.capitalize(), lambda c=rgb: self.set_color(i, c))
            menu.addSeparator()
            menu.addAction('Custom…', lambda: self.custom_color(i))
            menu.popup(led.mapToGlobal(QtCore.QPoint(0, led.height())))

        def custom_color(self, i):
            c = QtWidgets.QColorDialog.getColor(shown(self.table.color[i]), self, 'LED color')
            if c.isValid():
                self.set_color(i, color_arg(c.name()))

        def set_color(self, i, rgb):
            self.change('Saving the LED color', lambda f, t: t.color.__setitem__(i, rgb))

        def rename(self, i):
            d = Dialog(self, 'Rename ' + (self.table.name[i] or bank_label(self.table, i).lower()), 'Up to 16 characters.')
            line = QtWidgets.QLineEdit(self.table.name[i])
            line.setMaxLength(16)
            line.selectAll()
            d.box.addWidget(line)
            if d.finish('Rename').exec() == QtWidgets.QDialog.Accepted and line.text().strip():
                name = line.text().strip().encode('ascii', 'replace').decode()
                self.change('Renaming ' + LABEL[i], lambda f, t: t.name.__setitem__(i, name))

        def erase(self, i):
            t = self.table
            d = Dialog(self, 'Erase %s?' % (t.name[i] or LABEL[i]),
                       'This frees %s. Save the BIOS to a file first if you need a copy.' % size_text(t.size(i)))
            if d.finish('Erase', 'danger').exec() == QtWidgets.QDialog.Accepted:
                def edit(flash, x):
                    erase(flash, x, i)
                    return 'saved'
                self.change('Erasing ' + LABEL[i], edit)

        def save_level(self):
            v = self.level.value()
            self.change('Saving brightness', lambda f, t: setattr(t, 'brightness', v))

        def save_bank(self, i):
            t = self.table
            name = re.sub(r'[^\w.-]+', '-', t.name[i] or LABEL[i]) + '.bin'
            path = QtWidgets.QFileDialog.getSaveFileName(self, 'Save ' + (t.name[i] or LABEL[i]), name, 'Binary files (*.bin)')[0]
            if path:
                def work(flash, say):
                    data = read_bank(flash, t, i)
                    with open(path, 'wb') as f:
                        f.write(data)
                self.run('Reading ' + LABEL[i], work, lambda _: self.status.setText('Saved ' + path))

        def backup(self):
            d = Dialog(self, 'Back up the whole board?', 'The backup goes to a new folder in:\n%s' % BACKUPS)
            d.finish('Back up').choice('Choose another folder…', 2)
            answer, root = d.exec(), None
            if answer == 2:
                root = QtWidgets.QFileDialog.getExistingDirectory(self, 'Choose a backup folder')
            if answer == QtWidgets.QDialog.Accepted or root:
                def done(result):
                    folder = result[0]
                    self.status.setText('Saved the backup in ' + folder)

                    def tell():
                        d = Dialog(self, 'Backup saved', folder).finish('Close', cancel=None).choice('Open folder', 2)
                        if d.exec() == 2:
                            open_folder(folder)
                    QtCore.QTimer.singleShot(0, tell)
                self.run('Backing up the board', lambda flash, say: back_up(flash, say, root), done)

        def restore(self, path=None):
            path = path or QtWidgets.QFileDialog.getOpenFileName(
                self, 'Choose %s from a backup folder' % FULL, BACKUPS if os.path.isdir(BACKUPS) else '', 'Full backups (*.bin);;All files (*)')[0]
            if not path:
                return
            try:
                data = read_full(path)
                t = load(Copy(data))[0]
            except (Stop, OSError) as e:
                return self.tell('This file does not work', str(e))
            banks = '\n'.join('•  ' + b for b in bank_list(t)) or 'No BIOS banks.'
            d = Dialog(self, 'Restore this backup?', 'This erases the board, then writes back its firmware %s, loader, settings, and:\n\n%s'
                       % (dotted(app_version(data[0x10000:0x190000])), banks))
            if d.finish('Erase and restore', 'danger').exec() == QtWidgets.QDialog.Accepted:
                self.run('Restoring the backup', lambda flash, say: restore(flash, data, say), self.restored)

        def restored(self, t):
            self.table = t
            self.status.setText('Restored the backup')

        def pick_firmware(self, folder=None):
            path = self.pick('Choose eos_lite.bin, next to its bootloader and partition files', os.path.join(folder, 'x') if folder else None)
            if path:
                self.install_firmware(os.path.dirname(path))

        def install_firmware(self, folder=None):
            folder = folder or firmware_folder()
            if not folder:
                return self.pick_firmware()
            try:
                parts, version = read_firmware(folder)
            except (Stop, OSError) as e:
                return self.tell('The firmware files do not work', str(e))
            found = findings(Change(self.table, firmware=app_version(parts[0x10000]))) if self.table else []
            d = Dialog(self, 'Install EOS Lite %s?' % version,
                       os.path.normpath(folder) + '\n\nYour banks and loader stay in place. Only use this on an EOS Lite board, and keep USB connected until it finishes.')
            loader, box = self.bundled(), None
            if loader and not self.table:
                box = QtWidgets.QCheckBox('This is a new board. Also install %s' % loader_name(loader))
                d.box.addWidget(box)
            card, words = note_card()
            show_findings(card, words, found)
            d.box.addWidget(card)
            answer = d.finish('Install').choice('Choose another file…', 2).exec()
            if answer == 2:
                return self.pick_firmware(folder)
            if answer != QtWidgets.QDialog.Accepted or not self.compatible(found, True):
                return
            if box and box.isChecked():
                return self.run('Installing EOS Lite %s and the loader' % version,
                                lambda flash, say: install_both(flash, parts, loader, say), self.loaded)

            table = self.table

            def work(flash, say):
                now = table
                if not now:                  # a new board, or one that was not read yet
                    now = describe(flash) if known_layout(flash.read(0x8000, 0xC00)) else None
                    if warnings(findings(Change(now, firmware=app_version(parts[0x10000])))):
                        raise Stop('This firmware does not match what is on the board. Connect to the board first, then install the '
                                   'firmware on the Board page to see what that means. Nothing was written.')
                write_firmware(flash, parts, say, now)

            def done(_):
                if self.table:
                    self.table.version = app_version(parts[0x10000])
                    self.table.rescue_space = RESCUE in parse_partitions(parts[0x8000])
                self.status.setText('Installed EOS Lite %s%s' % (version, '' if self.table else '. Select Connect to set up its banks.'))
            self.run('Installing EOS Lite ' + version, work, done)

        def tell(self, title, detail):
            Dialog(self, title, detail).finish('Close', None, cancel=None).exec()

        # Drag and drop
        def dropped(self, event):
            files = [u.toLocalFile() for u in event.mimeData().urls() if u.isLocalFile()]
            return files[0] if len(files) == 1 and self.table and not self.busy else None

        def dragEnterEvent(self, event):
            if self.dropped(event):
                event.acceptProposedAction()

        def dropEvent(self, event):
            path = self.dropped(event)
            if path:
                event.acceptProposedAction()
                QtCore.QTimer.singleShot(0, lambda: self.add(path))

        def closeEvent(self, event):
            if self.busy:
                event.ignore()
                self.tell('Still working', 'Wait for the current task to finish. Closing now could leave the board incomplete.')


def screen_problem():
    """Linux: Qt stops without a clear message if a system library is missing."""
    if not sys.platform.startswith('linux') or os.environ.get('QT_QPA_PLATFORM'):
        return None
    if not os.environ.get('DISPLAY') and not os.environ.get('WAYLAND_DISPLAY'):
        return 'There is no desktop here, so the window cannot open. The commands still work. Add --help to see them.'
    import ctypes.util
    if not os.environ.get('WAYLAND_DISPLAY') and not ctypes.util.find_library('xcb-cursor'):
        return ('The window needs a system library. On Debian and Ubuntu, run this, then start again:\n\n'
                '    sudo apt install libxcb-cursor0')
    return None


def window(port=None, image=None):
    problem = screen_problem()
    if not problem and not QtWidgets:
        problem = 'The window could not load: %s' % QT_PROBLEM
        if sys.platform.startswith('linux'):
            problem += '\n\nOn Debian and Ubuntu, run this, then start again:\n\n    sudo apt install libegl1 libgl1 libxkbcommon0 libdbus-1-3 libfontconfig1'
    if problem:
        return complain(problem)
    app = QtWidgets.QApplication(sys.argv[:1])
    app.setApplicationName('EOS Lite Manager')
    app.setStyle('Fusion')
    app.setStyleSheet(STYLE)
    w = Window(port, image)
    w.show()
    return app.exec()


if __name__ == '__main__':
    if sys.version_info < (3, 9):
        sys.exit('EOS Lite Manager needs Python 3.9 or later. Get it from https://www.python.org/downloads/')
    try:
        code = main()
    except KeyboardInterrupt:
        code = 1
    sys.exit(code)
