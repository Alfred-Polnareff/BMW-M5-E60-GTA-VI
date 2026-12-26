"""Table de démarrage (ressource 0x7a) : extrait ce qu'une voiture ajoute, puis le refusionne avec la table du jeu.

ecart(stock, voiture) -> octets de donnees\\table.bin : lignes neuves, clés du jeu remplacées, structures en plus. Aucune ligne du jeu n'est recopiée.
fusion(stock, [table.bin, ...]) -> (table complète, conflits). Le chargeur (chargeur.cpp) fait exactement la même fusion, octet pour octet.
"""
import struct, zlib
u = lambda f, b, o: struct.unpack_from('<'+f, b, o)[0]
RACINE, DONNEES, TAILLE_JEU, BLOC_DONNEES = 0xd25ffb01, 40, 26083328, 6
MAGIE = b'CVTAB01\0'
SIMPLE = {0x01: 1, 0x10: 1, 0x11: 1, 0x12: 2, 0x13: 2, 0x14: 4, 0x15: 4, 0x16: 8, 0x17: 8, 0x20: 2, 0x21: 4, 0x31: 8, 0x32: 16, 0x33: 16, 0x34: 16, 0x35: 16, 0x4a: 4, 0x4d: 4, 0x4f: 8, 0x60: 1, 0x61: 2, 0x62: 4, 0x63: 4, 0x64: 2, 0x65: 8}
LIENS = {0x42: 8, 0x07: 8, 0x50: 8, 0x52: 16, 0x5c: 16, 0x75: 16}      # texte, pointeur, tableau fixe, listes, table de hachage (groupes de 16 cases)


class R:
    """Structures, blocs et liens d'une table."""
    def __init__(s, b):
        s.b = b; s.nst, s.nen, s.nbl = (u('H', b, o) for o in (0x48, 0x4a, 0x4c)); st, it = (u('Q', b, o) & 0xfffffff for o in (0x28, 0x38)); s.S = {}; s.ordre = []
        for i in range(s.nst):
            o = st+32*i; m = u('Q', b, o+0x10) & 0xfffffff; n = u('H', b, o+0x1e); h = u('I', b, o); s.ordre.append(h)
            s.S[h] = (u('I', b, o+0x18), [struct.unpack_from('<IIBBHI', b, m+16*j) for j in range(n)], b[o:o+32], b[m:m+16*n])
        s.B = [(k, z, p & 0xfffffff) for k, z, p in (struct.unpack_from('<IIQ', b, it+16*i) for i in range(s.nbl))]

    def ref(s, v): k, z, a = s.B[(v & 0xfff)-1]; o = v >> 20; assert o <= z; return k, a+o, z-o

    def donnees(s):
        a = next(p for k, z, p in s.B if k == RACINE); n, c, v = struct.unpack_from('<IIQ', s.b, a+DONNEES); assert n == c; return struct.unpack_from(f'<{n}Q', s.b, s.ref(v)[1])


def membres(X, h):
    """Membres utiles d'une structure (0x100 décrit seulement l'élément d'une liste)."""
    return [m for m in X.S[h][1] if m[0] != 0x100]


def taille_element(X, e): return X.S[e[5]][0] if e[2] == 5 else SIMPLE.get(e[2]) or LIENS[e[2]]


class Contenu:
    """Contenu complet d'une ligne, liens suivis : sert à comparer deux tables quelle que soit la place des blocs."""
    def __init__(s, X): s.X, s.memo = X, {}

    def liste(s, h, m, n, v):
        if not n or not v: return ()
        e = s.X.S[h][1][m[4]]; k, a, reste = s.X.ref(v); z = taille_element(s.X, e); assert n*z <= reste
        return tuple(s.valeur(h, (0, 0, *e[2:]), a+i*z) for i in range(n)) if e[2] == 5 or e[2] in LIENS else s.X.b[a:a+n*z]

    def valeur(s, h, m, o):
        b, t, p = s.X.b, m[2], o+m[1]
        if t == 5: return s.fiche(m[5], p)
        if t == 7: v = u('Q', b, p); return s.pointe(v) if v else None
        if t == 0x42:
            v = u('Q', b, p)
            if not v: return None
            a = s.X.ref(v)[1]; return b[a:b.index(0, a)]
        if t == 0x5c: n, c, v = struct.unpack_from('<IIQ', b, p); return s.liste(h, m, n, v)
        if t == 0x52: v, n, c = struct.unpack_from('<QHH', b, p); return s.liste(h, m, n, v)
        if t == 0x75: n, c, v = struct.unpack_from('<IIQ', b, p); return (n, c, tuple(s.fiche(k, a+i*s.X.S[k][0]) for i in range(n))) if v and (r := s.X.ref(v)) and (k := r[0]) and (a := r[1]) else (n, c)
        if t == 0x50: e = s.X.S[h][1][m[4]]; z = taille_element(s.X, e); return tuple(s.valeur(h, (0, 0, *e[2:]), p+i*z) for i in range(m[5] & 0xffff))
        if t not in SIMPLE: return '?', t, b[p:p+16]
        return b[p:p+SIMPLE[t]]

    def fiche(s, h, o):
        c = (h, o)
        if c not in s.memo: s.memo[c] = (h, tuple(s.valeur(h, m, o) for m in membres(s.X, h)))
        return s.memo[c]

    def pointe(s, v): k, a, _ = s.X.ref(v); return s.fiche(k, a) if k in s.X.S else (k, a)


def changements(A, B):
    """Clés de 4 octets changées dans les lignes du jeu : (bloc, position dans le bloc, avant, après)."""
    CA, CB = Contenu(A), Contenu(B); DA, DB = A.donnees(), B.donnees(); assert DB[:len(DA)] == DA; out = {}

    def noter(bloc, p, x, y):
        c = bloc, p-A.B[bloc-1][2]; assert out.setdefault(c, (x, y)) == (x, y), 'liste partagée changée de deux façons'

    def marche(h, oa, ob, bloc):
        for m in membres(A, h): membre(h, m, oa, ob, bloc)

    def membre(h, m, oa, ob, bloc):
        x, y = CA.valeur(h, m, oa), CB.valeur(h, m, ob); t = m[2]
        if x == y: return
        if t == 5: return marche(m[5], oa+m[1], ob+m[1], bloc)
        if t in (0x5c, 0x52):
            (na, va), (nb, vb) = ((struct.unpack_from('<I', X.b, o)[0], u('Q', X.b, o+8)) if t == 0x5c else struct.unpack_from('<QH', X.b, o)[::-1] for X, o in ((A, oa+m[1]), (B, ob+m[1])))
            assert na == nb, (hex(h), hex(m[0]), 'liste agrandie', na, nb); e = A.S[h][1][m[4]]; z = taille_element(A, e); ka, pa, _ = A.ref(va); kb, pb, _ = B.ref(vb); assert ka == kb
            for i in range(na): membre(h, (0, 0, *e[2:]), pa+i*z, pb+i*z, va & 0xfff)
            return
        assert SIMPLE.get(t) == 4, (hex(h), hex(m[0]), hex(t)); noter(bloc, oa+m[1], u('I', x, 0), u('I', y, 0))
    n = 0
    for v in DA:
        if CA.pointe(v) == CB.pointe(v): continue
        k, a, _ = A.ref(v); kb, b, _ = B.ref(v); assert k == kb; marche(k, a, b, v & 0xfff); n += 1
    return n, [(*k, *v) for k, v in sorted(out.items())]


class Copie:
    """Recopie les lignes neuves et tout ce qu'elles citent, un bloc par sorte. Un contenu déjà dans la table du jeu, à la même place, est cité sur place."""
    def __init__(s, A, B): s.A, s.B = A, B; s.CA, s.CB = Contenu(A), Contenu(B); s.blocs = {}; s.numero = {}; s.relocs = []; s.memo = {}; s.egaux = {}; s.economie = 0; s.rangees = set(A.donnees()); s.connus = set()      # connus : mots expliqués (liens et longueurs de listes)

    def place(s, k, d, pas):
        # Le jeu lit un bloc de structures avec un pas fixe, la taille de la structure : aucun octet entre deux cases, sinon la ligne n'a pas de methodes et le jeu s'arrete (5457E97).
        if k not in s.blocs: s.blocs[k] = bytearray(); s.numero[k] = len(s.blocs)
        if k in s.B.S: assert len(d) % s.B.S[k][0] == 0, hex(k); pas = 1
        x = s.blocs[k]; x += bytes(-len(x) % pas); o = len(x); x += d; return o

    def lien(s, k, o): return o << 20 | s.numero[k]

    def du_jeu(s, v, n):
        """Vrai si ces octets sont les mêmes, à la même place, dans la table du jeu (blocs sans liens seulement)."""
        i, o = v & 0xfff, v >> 20
        if i > s.A.nbl: return False
        ka, za, pa = s.A.B[i-1]; kb, zb, pb = s.B.B[i-1]; return ka == kb and o+n <= za and s.A.b[pa+o:pa+o+n] == s.B.b[pb+o:pb+o+n]

    def ecrire(s, k, o, v, local):
        struct.pack_into('<Q', s.blocs[k], o, v); s.connus.add((k, o))
        if local: s.relocs.append((k, o))

    def meme(s, v, h=None, m=None, n=None):
        """Vrai si la table du jeu a déjà ce contenu complet à la même place."""
        i, o = v & 0xfff, v >> 20
        if i > s.A.nbl or s.A.B[i-1][0] != s.B.B[i-1][0] or o >= s.A.B[i-1][1]: return False
        try: return s.CA.pointe(v) == s.CB.pointe(v) if h is None else s.CA.liste(h, m, n, v) == s.CB.liste(h, m, n, v)
        except (AssertionError, KeyError, IndexError, ValueError, struct.error): return False

    def octets(s, v, n, pas):
        """Liste simple ou texte."""
        if s.du_jeu(v, n): s.economie += n; return v, False
        k, a, _ = s.B.ref(v); d = bytes(s.B.b[a:a+n]); c = (k, d)
        if c not in s.egaux: s.egaux[c] = s.lien(k, s.place(k, d, pas)) if n else 0
        return s.egaux[c], True

    def ligne(s, v, neuve=False):
        """Structure citée par un pointeur."""
        if v in s.memo: return s.memo[v], True
        if not neuve and (v in s.rangees or s.meme(v)): return v, False      # une ligne du jeu reste la ligne du jeu, même si une de ses clés change
        k, a, _ = s.B.ref(v); assert k in s.B.S, hex(k); z = s.B.S[k][0]; o = s.place(k, s.B.b[a:a+z], 16); s.memo[v] = s.lien(k, o); s.suivre(k, a, k, o); return s.memo[v], True

    def suivre(s, h, a, k, o):
        """a : place de la structure h dans la source ; k, o : sa copie."""
        b = s.B.b
        for m in membres(s.B, h): s.membre(h, m, a, k, o)

    def membre(s, h, m, a, k, o):
        b, t, p, q = s.B.b, m[2], a+m[1], o+m[1]
        if t == 5: s.suivre(m[5], p, k, q)
        elif t == 7:
            if v := u('Q', b, p): s.ecrire(k, q, *s.ligne(v))
        elif t == 0x42:
            if v := u('Q', b, p): x = s.B.ref(v)[1]; s.ecrire(k, q, *s.octets(v, b.index(0, x)+1-x, 1))
        elif t == 0x5c:
            n, c, v = struct.unpack_from('<IIQ', b, p); struct.pack_into('<II', s.blocs[k], q, n, n); s.connus.add((k, q))
            if v: s.ecrire(k, q+8, *s.liste(h, m, n, v))
        elif t == 0x52:
            v, n, c = struct.unpack_from('<QHH', b, p); struct.pack_into('<HH', s.blocs[k], q+8, n, n)
            if v: s.ecrire(k, q, *s.liste(h, m, n, v))
        elif t == 0x75:
            n, c, v = struct.unpack_from('<IIQ', b, p); s.connus.add((k, q))
            if v: s.ecrire(k, q+8, *s.groupes(n, v))
        elif t == 0x50:
            e = s.B.S[h][1][m[4]]
            if e[2] == 5 or e[2] in LIENS:
                z = taille_element(s.B, e)
                for i in range(m[5] & 0xffff): s.membre(h, (0, 0, *e[2:]), p+i*z, k, q+i*z)
        elif t not in SIMPLE: assert not any(b[p:p+8]), ('sorte inconnue', hex(h), hex(m[0]), hex(t), b[p:p+16].hex())

    def groupes(s, n, v):
        """Table de hachage : n groupes, la structure est celle du bloc."""
        if (v, n) in s.memo: return s.memo[v, n], True
        k, a, reste = s.B.ref(v); z = s.B.S[k][0]; assert n and n*z <= reste; o = s.place(k, s.B.b[a:a+n*z], 16); s.memo[v, n] = s.lien(k, o)
        for i in range(n): s.suivre(k, a+i*z, k, o+i*z)
        return s.memo[v, n], True

    def oublis(s):
        """Mots de 8 octets des lignes copiées qui ressemblent à un lien et que rien ne déclare."""
        su, out = s.connus, []
        for k, x in s.blocs.items():
            if k not in s.B.S: continue
            for o in range(0, len(x)-7, 8):
                v = u('Q', x, o); i, p = v & 0xfff, v >> 20
                if (k, o) not in su and v and not v & 0xff000 and 1 <= i <= s.B.nbl and p < s.B.B[i-1][1] and (p or v >> 12): out.append((k, o, v))
        return out

    def liste(s, h, m, n, v):
        e = s.B.S[h][1][m[4]]; z = taille_element(s.B, e); k, a, reste = s.B.ref(v); assert n*z <= reste
        if not n: return 0, False
        if e[2] != 5 and e[2] not in LIENS: return s.octets(v, n*z, 16)
        if (v, n) in s.memo: return s.memo[v, n], True
        if e[2] != 0x5 and e[2] != 7 and s.meme(v, h, m, n) or e[2] == 5 and h in s.A.S and s.meme(v, h, m, n): return v, False
        o = s.place(k, s.B.b[a:a+n*z], 16); s.memo[v, n] = s.lien(k, o)
        for i in range(n): s.membre(h, (0, 0, *e[2:]), a+i*z, k, o+i*z)
        return s.memo[v, n], True


def ecart(stock, voiture):
    A, B = R(stock), R(voiture); assert len(stock) == len(voiture) == TAILLE_JEU; n, C = changements(A, B); K = Copie(A, B); L = [K.ligne(v, True)[0] for v in B.donnees()[len(A.donnees()):]]
    neuves = [h for h in B.ordre if h not in A.S]; assert B.ordre == A.ordre+neuves and all(A.S[h][0] == B.S[h][0] and A.S[h][1] == B.S[h][1] for h in A.S)
    debut, D = {}, bytearray(); T = []
    for k, x in K.blocs.items(): assert len(x) <= 2**20, hex(k); D += bytes(-len(D) % 16); debut[k] = len(D); T.append((k, len(x), len(D))); D += x
    rel = sorted(debut[k]+o for k, o in K.relocs); assert len(set(rel)) == len(rel); sx = b''.join(B.S[h][2][:16]+bytes(8)+B.S[h][2][24:]+B.S[h][3] for h in neuves)
    out = MAGIE+struct.pack('<8I', zlib.crc32(stock), len(stock), len(C), len(T), len(rel), len(L), len(neuves), len(D))+b''.join(struct.pack('<4I', *c) for c in C)+b''.join(struct.pack('<3I', *t) for t in T)+struct.pack(f'<{len(rel)}I', *rel)
    out += bytes(-len(out) % 8)+struct.pack(f'<{len(L)}Q', *L)+sx; out += bytes(-len(out) % 16)+D
    return out, dict(lignes_du_jeu=n, cles=len(C), blocs=len(T), liens=len(rel), lignes=len(L), structures=len(neuves), octets=len(D), cite_sur_place=K.economie, oublis=K.oublis())


def rangement(b):
    """Règles de la table du jeu : longueur de chaque bloc de structures multiple de la structure, lignes au pas, et seulement des lignes dans un bloc de lignes."""
    X = R(b); D = X.donnees(); n = {}
    for v in D: n[v & 0xfff] = n.get(v & 0xfff, 0)+1
    z = lambda i: X.S[X.B[i-1][0]][0] if X.B[i-1][0] in X.S else 0
    return [('longueur', i+1) for i, (k, t, _) in enumerate(X.B) if k in X.S and t % X.S[k][0]]+[('pas', v) for v in D if z(v & 0xfff) and (v >> 20) % z(v & 0xfff)]+[('intrus', i) for i, c in n.items() if z(i) and c*z(i) != X.B[i-1][1]]


def lire(d):
    assert d[:8] == MAGIE; crc, lon, nc, nb, nr, nl, ns, nd = struct.unpack_from('<8I', d, 8); o = 40; C = [struct.unpack_from('<4I', d, o+16*i) for i in range(nc)]; o += 16*nc; T = [struct.unpack_from('<3I', d, o+12*i) for i in range(nb)]; o += 12*nb
    rel = struct.unpack_from(f'<{nr}I', d, o); o += 4*nr; o += -o % 8; L = struct.unpack_from(f'<{nl}Q', d, o); o += 8*nl; S = []
    for _ in range(ns): n = u('H', d, o+0x1e); S.append((u('I', d, o), d[o:o+32], d[o+32:o+32+16*n])); o += 32+16*n
    o += -o % 16; assert o+nd == len(d); return crc, lon, C, T, rel, L, S, d[o:]


def fusion(stock, tables):
    """Même ordre et mêmes places que le chargeur. La zone des noms de débogage (en-tête +0x40), jamais lue par le jeu, reçoit les données."""
    b = bytearray(stock); A = R(stock); zone = (u('Q', b, 0x40) & 0xfffffff); n = u('I', b, zone); cur = zone+4+8*n; cur += -cur % 16; fin = u('Q', b, 0x28) & 0xfffffff
    assert zone < cur < fin; pris, conflits = {}, []; blocs = [bytearray(b[(u('Q', b, 0x38) & 0xfffffff)+16*i:][:16]) for i in range(A.nbl)]; lignes = []; structs = []; vues = set(A.S)

    def place(d, pas=16):
        nonlocal cur
        cur += -cur % pas; o = cur; assert o+len(d) <= fin, 'plus de place'; b[o:o+len(d)] = d; cur += len(d); return o
    for v, t in enumerate(tables):
        crc, lon, C, T, rel, L, S, D = lire(t); assert crc == zlib.crc32(stock) and lon == len(stock); base = len(blocs)
        for k, o, vieux, neuf in C:
            p = A.B[k-1][2]+o
            if p in pris: conflits.append((v, k, o)); continue
            assert u('I', b, p) == vieux; struct.pack_into('<I', b, p, neuf); pris[p] = v
        D = bytearray(D)
        for r in rel: struct.pack_into('<Q', D, r, u('Q', D, r)+base)
        q = place(D)
        for k, z, o in T: blocs.append(bytearray(struct.pack('<IIQ', k, z, 0x50000000+q+o)))
        lignes += [x+base for x in L]
        for h, e, m in S:
            if h not in vues: vues.add(h); structs.append((bytearray(e), m))
    st = u('Q', b, 0x28) & 0xfffffff; E = [bytearray(b[st+32*i:st+32*i+32]) for i in range(A.nst)]
    for e, m in structs: struct.pack_into('<Q', e, 16, 0x50000000+place(m)); E.append(e)
    vieux = A.donnees(); D = struct.pack(f'<{len(vieux)}Q', *vieux)+struct.pack(f'<{len(lignes)}Q', *lignes); assert len(D) <= 2**20 and A.B[BLOC_DONNEES-1][0] == 7
    q = place(D); struct.pack_into('<IQ', blocs[BLOC_DONNEES-1], 4, len(D), 0x50000000+q); r = next(p for k, z, p in A.B if k == RACINE)+DONNEES; struct.pack_into('<II', b, r, len(D)//8, len(D)//8)
    struct.pack_into('<Q', b, 0x28, 0x50000000+place(b''.join(E))); struct.pack_into('<H', b, 0x48, len(E)); struct.pack_into('<Q', b, 0x38, 0x50000000+place(b''.join(blocs))); struct.pack_into('<H', b, 0x4c, len(blocs)); return bytes(b), conflits, fin-cur
