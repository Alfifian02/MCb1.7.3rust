"""Dekoder .pbd ("KBAD100"): serialisasi mirip MessagePack; string UTF-16LE, integer little-endian."""
import struct, json, sys

def decode(data):
    assert data[:7] == b'KBAD100', 'bukan KBAD100'
    pos = 8
    def u(n):
        nonlocal pos
        v = int.from_bytes(data[pos:pos+n], 'little'); pos += n; return v
    def s(n):
        nonlocal pos
        v = data[pos:pos+n*2].decode('utf-16-le'); pos += n*2; return v
    def val():
        nonlocal pos
        t = data[pos]; pos += 1
        if t <= 0x7f: return t
        if t >= 0xe0: return t - 256
        if 0x80 <= t <= 0x8f: return {val(): val() for _ in range(t & 0x0f)}
        if 0x90 <= t <= 0x9f: return [val() for _ in range(t & 0x0f)]
        if 0xa0 <= t <= 0xbf: return s(t & 0x1f)
        if t == 0xc0: return None
        if t == 0xc2: return False
        if t == 0xc3: return True
        if t == 0xca: v = struct.unpack_from('<f', data, pos)[0]; pos += 4; return v
        if t == 0xcb: v = struct.unpack_from('<d', data, pos)[0]; pos += 8; return v
        if t in (0xcc, 0xcd, 0xce, 0xcf): return u(1 << (t - 0xcc))
        if t in (0xd0, 0xd1, 0xd2, 0xd3):
            n = 1 << (t - 0xd0); return int.from_bytes(data[pos:pos+n], 'little', signed=True) if (pos := pos + n) else 0
        if t == 0xd9: return s(u(1))
        if t == 0xda: return s(u(2))
        if t == 0xdc: return [val() for _ in range(u(2))]
        if t == 0xdd: return [val() for _ in range(u(4))]
        if t == 0xde: return {val(): val() for _ in range(u(2))}
        if t == 0xdf: return {val(): val() for _ in range(u(4))}
        raise ValueError('tipe 0x%02x @%d' % (t, pos - 1))
    v = val()
    return v, pos

if __name__ == '__main__':
    d = open(sys.argv[1], 'rb').read()
    v, end = decode(d)
    print('terbaca %d dari %d byte' % (end, len(d)))
    print(json.dumps(v, ensure_ascii=False, indent=1))
