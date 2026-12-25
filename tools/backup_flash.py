# Read the whole flash in small blocks over one esptool connection (long streamed reads stall on this board's USB serial).
# A block that fails is re-read in smaller pieces after reconnecting.
import sys, hashlib
from esptool.cmds import detect_chip
port, size, out = sys.argv[1], int(sys.argv[2], 0), sys.argv[3]
def connect():
    return detect_chip(port, 115200).run_stub()
esp = connect()
def read(off, n, depth=0):
    global esp
    try:
        return esp.read_flash(off, n)
    except Exception as e:
        print(f'retry {off:#x}+{n:#x}: {e}', flush=True)
        try: esp._port.close()
        except Exception: pass
        esp = connect()
        if n <= 0x80 or depth > 6:
            if depth > 8: raise
            return read(off, n, depth + 1)
        h = n // 2
        return read(off, h, depth + 1) + read(off + h, h, depth + 1)
data = bytearray()
for off in range(0, size, 0x800):
    data += read(off, 0x800)
    if off % 0x80000 == 0: print(f'{off:#x}', flush=True)
open(out, 'wb').write(data)
print('done', len(data), hashlib.sha256(data).hexdigest())
esp.hard_reset()
