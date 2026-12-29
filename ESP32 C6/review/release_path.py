"""Check that the way from reset release to the bus scan runs from SRAM.

python review/release_path.py build/eos_lite.elf [path to riscv32-esp-elf-objdump]
"""
import re, subprocess, sys
elf, tool = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else 'riscv32-esp-elf-objdump'
text = subprocess.run([tool, '-d', '--disassemble=exchange', elf], capture_output=True, text=True, check=True).stdout
calls = [(int(a, 16), n) for a, n in re.findall(r'# ([0-9a-f]+) <([^>+]+)', text) if 0x42000000 <= int(a, 16) < 0x43000000]
# These run while reset is held, or only once when LFRAME# first goes high.
fine = {'warm_reset', 'recovery_reset', 'recovery_begin', 'banks_select_boot', 'banks_restart', 'transport_hold_d0',
        'gpio_pulldown_dis', 'serial_powerup', 'banks_power_on', 'recovery_undo_reset', 'recovery_power_on'}
bad = sorted({n for _, n in calls} - fine)
print('from flash:', ', '.join(sorted({n for _, n in calls})) or 'nothing')
print('FAIL ' + ', '.join(bad) if bad else 'PASS')
sys.exit(bool(bad))
