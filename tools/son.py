"""Zones du son dans audio.rpf : écart entre l'archive du jeu et celle de la voiture (donnees\\audio.bin), puis application.

Une zone rangée (zlib) est décrite par son contenu décodé : seuls les octets changés sont notés. Une zone brute porte ses octets neufs.
"""
import struct, zlib
MAGIE = b'CVAUD01\0'


def lire_zone(chemin, position, taille):
    with open(chemin, 'rb') as f: f.seek(position); r = f.read(taille)
    assert len(r) == taille; return r


def decoder(r):
    if r[:1] != b'\x78' or (r[0] << 8 | r[1]) % 31: return None
    z = zlib.decompressobj()
    try: x = z.decompress(r)
    except zlib.error: return None
    return x if z.eof and not z.unused_data.strip(b'\0') else None


def morceaux(a, b, trou=16):
    """[(début, octets neufs)] ; deux changements séparés de moins de « trou » octets font un seul morceau."""
    assert len(a) == len(b); out = []; i, n = 0, len(a)
    while i < n:
        if a[i:i+4096] == b[i:i+4096]: i += 4096; continue
        if a[i] == b[i]: i += 1; continue
        f = d = i
        while i < n and i-f <= trou:
            if a[i] != b[i]: f = i
            i += 1
        out.append((d, b[d:f+1])); i = f+1
    return out


def ecart(jeu, voiture, plages):
    out, bilan = [], []
    for p, t in plages:
        a, b = lire_zone(jeu, p, t), lire_zone(voiture, p, t); x, y = decoder(a), decoder(b); brut = x is None
        if brut: x, y = a, b
        assert y is not None and len(x) == len(y), hex(p); M = morceaux(x, y); assert M, ('zone sans changement', p)
        out.append(struct.pack('<QIIII', p, t, 0 if brut else len(x), zlib.crc32(a), len(M))+b''.join(struct.pack('<II', d, len(o))+o+bytes(-len(o) % 4) for d, o in M)); bilan.append((p, t, 'brute' if brut else len(x), len(M), sum(len(o) for _, o in M)))
    return MAGIE+struct.pack('<II', len(out), 0)+b''.join(out), bilan


def lire(d):
    assert d[:8] == MAGIE; n = struct.unpack_from('<I', d, 8)[0]; q = 16; out = []
    for _ in range(n):
        p, t, z, crc, m = struct.unpack_from('<QIIII', d, q); q += 24; M = []
        for _ in range(m): a, l = struct.unpack_from('<II', d, q); M.append((a, d[q+8:q+8+l])); q += 8+l+(-l % 4)
        out.append((p, t, z, crc, M))
    assert q == len(d); return out


def appliquer(jeu, ecarts):
    """{position: contenu final décodé} ; un morceau déjà pris par une autre voiture refuse tout le son de la suivante."""
    zones, pris, refus = {}, {}, []
    for v, e in enumerate(ecarts):
        L = lire(e)
        if any(a < f and d < a+len(o) for p, _, _, _, M in L for a, o in M for d, f in pris.get(p, ())): refus.append(v); continue
        for p, t, z, crc, M in L:
            if p not in zones: r = lire_zone(jeu, p, t); assert zlib.crc32(r) == crc; zones[p] = bytearray(decoder(r) if z else r)
            for a, o in M: zones[p][a:a+len(o)] = o; pris.setdefault(p, []).append((a, a+len(o)))
    return zones, refus
