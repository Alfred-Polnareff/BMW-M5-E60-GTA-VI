"""Catalogue de conduite du jeu (fichier PSIN de data.rpf, 59 morceaux) : extrait le profil d'une voiture, puis l'ajoute au catalogue du jeu.

Même format d'écart que table.py. Taille totale constante : la place vient de deux listes de noms de débogage que le jeu ne lit jamais (sortes 0x101 et 0x10f de la section LSNS).
"""
import struct, zlib
import table as T
u = T.u
DEBUT, MORCEAUX, TAILLE, RACINE, REPERTOIRE = 473280512, 59, 3811200, 62, 7


def lire_archive(chemin):
    """[(position, taille rangée, contenu)] des 59 morceaux."""
    out = []
    with open(chemin, 'rb') as f:
        f.seek(DEBUT)
        for _ in range(MORCEAUX):
            a = f.tell(); r = f.read(400000); z = zlib.decompressobj(); x = z.decompress(r); assert z.eof; n = len(r)-len(z.unused_data); out.append((a, n, x)); f.seek((a+n+15) & ~15)
    return out


def sections(b):
    q, out = 0, {}
    while q < len(b): n = struct.unpack_from('>I', b, q+4)[0]; out[bytes(b[q:q+4])] = (q, n); q += n
    assert q == len(b); return out


class P(T.R):
    def __init__(s, b):
        s.b = b; s.sec = sections(b); r = s.sec[b'LRSC'][0]; s.nst, s.nen, s.nbl = (u('H', b, r+8+o-0x10) for o in (0x48, 0x4a, 0x4c)); q = s.sec[b'LSCH'][0]+8; m = q+32*s.nst; s.S, s.ordre = {}, []
        for i in range(s.nst):
            o = q+32*i; n = u('H', b, o+0x1e); h = u('I', b, o); s.ordre.append(h); s.S[h] = (u('I', b, o+0x18), [struct.unpack_from('<IIBBHI', b, m+16*j) for j in range(n)], b[o:o+32], b[m:m+16*n]); m += 16*n
        assert m == sum(s.sec[b'LSCH']); s.B = []; a = 8+16*s.nbl
        for i in range(s.nbl): k, z, p = struct.unpack_from('<IIQ', b, 8+16*i); assert p == 0xaaaaaaaaaaaaaaaa; a += -a % 16; s.B.append((k, z, a)); a += z
        assert a+(-a % 16) == s.sec[b'PSIN'][1] and u('I', b, r+8+0x10) == RACINE

    def donnees(s): v, n, c = struct.unpack_from('<QHH', s.b, s.B[RACINE-1][2]); assert n == c; return struct.unpack_from(f'<{n}Q', s.b, s.ref(v)[1])

    def cle(s, v): return u('I', s.b, s.ref(v)[1]+8)


def ecart(stock, voiture, cle):
    """Profil « cle » de la voiture. Les 1 097 profils du jeu doivent avoir le même contenu dans les deux catalogues."""
    A, B = P(stock), P(voiture); CA, CB = T.Contenu(A), T.Contenu(B); DA, DB = A.donnees(), B.donnees(); assert len(DA) == 1097 and all(CA.pointe(x) == CB.pointe(y) for x, y in zip(DA, DB)); assert A.ordre == B.ordre
    neufs = [v for v in DB[len(DA):] if B.cle(v) == cle]; assert len(neufs) == 1 and cle not in {A.cle(v) for v in DA}; K = T.Copie(A, B); L = [K.ligne(neufs[0], True)[0]]; debut, D, Z = {}, bytearray(), []
    for k, x in K.blocs.items(): D += bytes(-len(D) % 16); debut[k] = len(D); Z.append((k, len(x), len(D))); D += x
    rel = sorted(debut[k]+o for k, o in K.relocs); out = T.MAGIE+struct.pack('<8I', zlib.crc32(stock), len(stock), 0, len(Z), len(rel), 1, 0, len(D))+b''.join(struct.pack('<3I', *t) for t in Z)+struct.pack(f'<{len(rel)}I', *rel)
    out += bytes(-len(out) % 8)+struct.pack('<Q', *L); out += bytes(-len(out) % 16)+D; return out, dict(blocs=len(Z), liens=len(rel), octets=len(D), oublis=K.oublis())


def controle(b):
    """Somme finale du fichier, comme le jeu la calcule."""
    b = bytearray(b); f = len(b)-20; assert b[f:f+8] == b'CHKS\0\0\0\x14' and b[-4:] == b'zppp'; struct.pack_into('>II', b, f+8, 0, 0); h = 0x3fac7125
    for x in b: h = ((h+(x if x < 128 else x-256))*0x401) & 0xffffffff; h ^= h >> 6
    h = h*9 & 0xffffffff; struct.pack_into('>II', b, f+8, len(b), (h ^ h >> 11)*0x8001 & 0xffffffff); return bytes(b)


def fusion(stock, ecarts):
    A = P(stock); blocs = [(k, stock[a:a+z]) for k, z, a in A.B]; refs = list(A.donnees())
    for e in ecarts:
        crc, lon, C, Z, rel, L, S, D = T.lire(e); assert crc == zlib.crc32(stock) and lon == len(stock) and not C and not S; base = len(blocs); D = bytearray(D)
        for r in rel: struct.pack_into('<Q', D, r, u('Q', D, r)+base)
        blocs += [(k, bytes(D[o:o+z])) for k, z, o in Z]; refs += [x+base for x in L]
    blocs.append((REPERTOIRE, struct.pack(f'<{len(refs)}Q', *refs))); k, x = blocs[RACINE-1]; blocs[RACINE-1] = k, struct.pack('<QHH', len(blocs), len(refs), len(refs))+x[12:]
    out = bytearray(b'PSIN\0\0\0\0'); pas = lambda: out.extend(b'\x70'*(-len(out) % 16))
    for k, x in blocs: out += struct.pack('<IIQ', k, len(x), 0xaaaaaaaaaaaaaaaa)
    for k, x in blocs: pas(); out += x
    pas(); struct.pack_into('>I', out, 4, len(out)); plus = len(out)-A.sec[b'PSIN'][1]; a, n = A.sec[b'LSNS']; nb = u('I', stock, a+8); H = [list(struct.unpack_from('<II', stock, a+12+8*i)) for i in range(nb)]; q = a+12+8*nb; noms = []
    for h in H:
        t, z = h; ote = min(plus, z) if t in (0x101, 0x10f) else 0; h[1] -= ote; noms.append(stock[q:q+z-ote]); q += z; plus -= ote
    assert plus == 0, 'plus de place pour une conduite de plus'; assert q == a+n
    for s in (b'LSCH', b'LENM'): i, z = A.sec[s]; out += stock[i:i+z]
    x = struct.pack('<I', nb)+b''.join(struct.pack('<II', *h) for h in H)+b''.join(noms); out += b'LSNS'+struct.pack('>I', len(x)+8)+x
    for s in (b'LGID', b'LRSC', b'CHKS'):
        i, z = A.sec[s]; y = bytearray(stock[i:i+z])
        if s == b'LRSC': struct.pack_into('<H', y, 8+0x4c-0x10, len(blocs))
        out += y
    assert len(out) == len(stock); return controle(out)
