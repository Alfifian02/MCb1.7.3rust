"""Parser PSB minimal (v2-v4, tanpa enkripsi/MDF) -- untuk membongkar .mtn/.psb/.pimg/.pbd."""
import struct, itertools

class PSB:
    def __init__(self, data):
        self.b = data
        assert data[:4] == b'PSB\0', 'bukan PSB (mungkin MDF/terkompresi)'
        self.ver, self.enc = struct.unpack_from('<HH', data, 4)
        nf = 12 if self.ver >= 4 else 9
        f = struct.unpack_from('<%dI' % nf, data, 8)
        self.hdr_len, self.off_names, self.off_strings, self.off_strdata, self.off_choff, self.off_chlen, self.off_chdata, self.off_entries = f[:8]
        self.extra = f[9:12] if self.ver >= 4 else None   # offsets, lengths, data
        self.names = self._load_names()
        self.strings = self._load_strings()
        self.choff = self._uarr(self.off_choff)[0]
        self.chlen = self._uarr(self.off_chlen)[0]

    # --- util
    def _uarr(self, pos):
        b = self.b
        ct = b[pos] - 0xC; pos += 1
        cnt = int.from_bytes(b[pos:pos+ct], 'little'); pos += ct
        es = b[pos] - 0xC; pos += 1
        vals = [int.from_bytes(b[pos+i*es:pos+(i+1)*es], 'little') for i in range(cnt)]
        return vals, pos + cnt*es

    def _load_names(self):
        # Nama kunci disimpan sebagai double-array trie: A = base, C = check (induk), E = simpul daun tiap nama.
        # Simpul n punya induk C[n]; karakternya n - A[induk]. Daun berkarakter 0 (terminator).
        base, p = self._uarr(self.off_names)
        check, p = self._uarr(p)
        leaves, p = self._uarr(p)
        res = []
        for n in leaves:
            out = []
            guard = 0
            while True:
                par = check[n]
                out.append(n - base[par])
                n = par
                guard += 1
                if n == 0 or guard > 512: break
            if out and out[0] == 0: out = out[1:]
            res.append(bytes(reversed(out)).decode('utf-8', 'replace'))
        return res

    def _load_strings(self):
        offs, _ = self._uarr(self.off_strings)
        out = []
        for o in offs:
            s = self.off_strdata + o
            e = self.b.index(b'\0', s)
            out.append(self.b[s:e].decode('utf-8', 'replace'))
        return out

    # --- value
    def value(self, pos, base=None):
        b = self.b
        t = b[pos]; pos += 1
        if t == 0 or t == 1: return None, pos
        if t == 2: return False, pos
        if t == 3: return True, pos
        if t == 4: return 0, pos
        if 5 <= t <= 12:
            n = t - 4
            return int.from_bytes(b[pos:pos+n], 'little', signed=True), pos + n
        if 0x0D <= t <= 0x10:
            n = t - 0x0C
            return ('arr', int.from_bytes(b[pos:pos+n], 'little')), pos + n
        if 0x15 <= t <= 0x18:
            n = t - 0x14
            i = int.from_bytes(b[pos:pos+n], 'little')
            return self.strings[i], pos + n
        if 0x19 <= t <= 0x1C:
            n = t - 0x18
            i = int.from_bytes(b[pos:pos+n], 'little')
            return Res(self, i, False), pos + n
        if 0x22 <= t <= 0x25:
            n = t - 0x21
            i = int.from_bytes(b[pos:pos+n], 'little')
            return Res(self, i, True), pos + n
        if t == 0x1D: return 0.0, pos
        if t == 0x1E: return struct.unpack_from('<f', b, pos)[0], pos + 4
        if t == 0x1F: return struct.unpack_from('<d', b, pos)[0], pos + 8
        if t == 0x20:   # array
            offs, end = self._uarr(pos - 1 + 1)
            return [self.value(end + o)[0] for o in offs], end
        if t == 0x21:   # object
            ids, p = self._uarr(pos)
            offs, end = self._uarr(p)
            d = {}
            for k, o in zip(ids, offs):
                d[self.names[k]] = self.value(end + o)[0]
            return d, end
        raise ValueError('tipe 0x%x @0x%x' % (t, pos - 1))

    def root(self):
        return self.value(self.off_entries)[0]

class Res:
    def __init__(self, psb, i, extra): self.psb, self.i, self.extra = psb, i, extra
    def data(self):
        p = self.psb
        if self.extra:
            offs = p._uarr(p.extra[0])[0]; lens = p._uarr(p.extra[1])[0]; base = p.extra[2]
        else:
            offs, lens, base = p.choff, p.chlen, p.off_chdata
        return p.b[base + offs[self.i]: base + offs[self.i] + lens[self.i]]
    def __repr__(self): return '<res%s#%d %dB>' % ('X' if self.extra else '', self.i, len(self.data()))

def dump(v, depth=0, maxdepth=3, maxitems=12, out=None):
    pad = '  ' * depth
    if isinstance(v, dict):
        if depth >= maxdepth: return pad + '{...%d keys: %s}' % (len(v), ','.join(list(v)[:8]))
        lines = []
        for i, (k, x) in enumerate(v.items()):
            if i >= maxitems: lines.append(pad + '  ... +%d' % (len(v) - maxitems)); break
            if isinstance(x, (dict, list)): lines.append(pad + '%s:' % k + '\n' + dump(x, depth + 1, maxdepth, maxitems))
            else: lines.append(pad + '%s: %r' % (k, x))
        return '\n'.join(lines)
    if isinstance(v, list):
        if depth >= maxdepth: return pad + '[...%d items]' % len(v)
        lines = []
        for i, x in enumerate(v):
            if i >= maxitems: lines.append(pad + '  ... +%d' % (len(v) - maxitems)); break
            if isinstance(x, (dict, list)): lines.append(pad + '[%d]' % i + '\n' + dump(x, depth + 1, maxdepth, maxitems))
            else: lines.append(pad + '[%d] %r' % (i, x))
        return '\n'.join(lines)
    return pad + repr(v)
