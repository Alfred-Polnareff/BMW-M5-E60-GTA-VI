"""Fabrique le dossier d'une voiture pour le chargeur commun, depuis un mod de l'ancien format (« gta6mod/1 »).

fabriquer.py <livraison de l'Atelier Véhicules> <dossier à créer>
fabriquer.py <ancien mod> <data.rpf de la voiture> <audio.rpf de la voiture, audio.bin ou -> <dossier à créer> [extension.asi]
Les archives du jeu sont lues, jamais écrites. Le dossier fait contient seulement ce que la voiture ajoute.
"""
import json, os, pathlib, re, shutil, struct, sys, zlib
import table as T, conduite as C, son as S
JEU = pathlib.Path(os.environ.get('GTA6_DIR', '.'))      # your own game folder
SON_DU_JEU = 0x68a5d1ef                                  # son déjà présent dans le jeu, pris quand le son de la voiture n'est pas possible
TEXTES_M5 = {                                            # textes du jeu que la M5 remplace : clé, français, anglais
    0x91b9973f: ('OEM', 'OEM'), 0x8a1084d3: ('Jante BMW M5 d’origine', 'BMW M5 OEM Rim'), 0x185f1b62: ('Jante BMW 2', 'BMW Rim 2'), 0xbb3e5008: ('Jante BMW 3', 'BMW Rim 3'),
    0x1803271a: ('Jante BMW 4', 'BMW Rim 4'), 0x4cf59227: ('Jante BMW 5', 'BMW Rim 5'), 0xc4a08296: ('Jante BMW 6', 'BMW Rim 6'), 0x6e37fc90: ('Jante BMW 7', 'BMW Rim 7'),
    0x01e2ada1: ('Phares chromés', 'Chrome Headlights'), 0x0f944904: ('Phares noirs', 'Black Headlights'), 0xf60d197a: ('Feux arrière à lamelles', 'Louvered Taillights'),
    0x26b0fac1: ('Phares noirs et lamelles', 'Black Lights + Louvers'), 0x7cbd17e0: ('Rétroviseurs chromés', 'Chrome Mirrors'), 0x67ecf184: ('Rétroviseurs noirs', 'Black Mirrors')}

ANGLAIS_M5 = {                                           # noms des pièces de la M5 en anglais
    'Étrier avant Brembo': 'Brembo Front Caliper', 'Étrier arrière Brembo': 'Brembo Rear Caliper', 'Disque avant Brembo': 'Brembo Front Disc', 'Disque arrière Brembo': 'Brembo Rear Disc', 'Freins Brembo': 'Brembo Brakes',
    'Jante BMW M5 d’origine': 'BMW M5 OEM Rim', 'Jante BMW 2': 'BMW Rim 2', 'Jante BMW 3': 'BMW Rim 3', 'Jante BMW 4': 'BMW Rim 4', 'Jante BMW 5': 'BMW Rim 5', 'Jante BMW 6': 'BMW Rim 6', 'Jante BMW 7': 'BMW Rim 7',
    'Pare-chocs Série 5': '5 Series Bumper', 'Pare-chocs M5 antibrouillards': 'M5 Bumper with Fog Lights', 'Pare-chocs M5 US': 'US M5 Bumper', 'Pare-chocs M Sport': 'M Sport Bumper',
    'Barre de protection simple': 'Single Bash Bar', 'Barres de protection doubles': 'Double Bash Bar', 'Phares chromés': 'Chrome Headlights', 'Phares noirs': 'Black Headlights',
    'Phares noirs et lamelles': 'Black Lights + Louvers', 'Feux arrière à lamelles': 'Louvered Taillights', 'Éléments de séparateur vissés': 'Bolt-On Splitter Elements',
    'Séparateur agressif avec ailettes': 'Aggressive Splitter with Fins', 'Séparateur recourbé': 'Curved Splitter', 'Moustaches hautes coudées': 'High Angled Canards', 'Moustaches classiques': 'Classic Canards',
    'Moustaches carrées': 'Square Canards', 'Sorties roulées': 'Rolled Tips', 'Sorties fines': 'Slim Tips', 'Deux grandes sorties': 'Two Large Tips', 'Sorties ovales doubles': 'Dual Oval Tips',
    'Quatre grandes sorties': 'Four Large Tips', 'Sorties ovales noires': 'Black Oval Tips', 'Sorties roulées noires': 'Black Rolled Tips', 'Rétroviseurs noirs': 'Black Mirrors', 'Rétroviseurs chromés': 'Chrome Mirrors',
    'Crochet de remorquage vissé': 'Screw-In Tow Hook', 'Attelage à boule': 'Ball Hitch', 'Prise d’air de toit 1': 'Roof Scoop 1', 'Prise d’air de toit 2': 'Roof Scoop 2', 'Prise d’air de toit 3': 'Roof Scoop 3',
    'Coffre de toit': 'Roof Box', 'Rails de toit': 'Roof Rails', 'Barres de toit sur rail': 'Rail-Mounted Roof Bars', 'Barres de toit à ventouses': 'Suction Cup Roof Bars', 'Galerie': 'Roof Rack',
    'Barres de toit rétro avec planches': 'Retro Roof Bars with Boards', 'Barres de toit rétro vissées avec planches': 'Bolt-On Retro Roof Bars with Boards', 'Bas de caisse custom': 'Custom Side Skirts',
    'Bas de caisse de rue': 'Street Side Skirts', 'Bas de caisse effilé carré': 'Square Tapered Side Skirts', 'Bas de caisse avec ailettes vissées': 'Side Skirts with Bolt-On Fins', 'Bas de caisse aileron avant': 'Front Fin Side Skirts'}


def joaat(s):
    h = 0
    for c in s.lower().encode(): h = (h+c) & 0xffffffff; h = (h+(h << 10)) & 0xffffffff; h ^= h >> 6
    h = (h+(h << 3)) & 0xffffffff; h ^= h >> 11; return (h+(h << 15)) & 0xffffffff


def table_du_jeu(): b = zlib.decompress((JEU/'ModLoader/sauvegarde/packs_entry_origine.bin').read_bytes()); assert len(b) == T.TAILLE_JEU; return b


def conduite_du_jeu(): return b''.join(x for *_, x in C.lire_archive(JEU/'data.rpf'))


def sans_tls(chemin):
    """Une extension avec une section .tls n'a pas sa place dans ce chargeur (option /Zc:threadSafeInit-, pas de thread_local)."""
    b = pathlib.Path(chemin).read_bytes(); p = T.u('I', b, 0x3c); n, o = T.u('H', b, p+6), p+24+T.u('H', b, p+20); assert b[:2] == b'MZ' and b[p:p+4] == b'PE\0\0'
    return b'.tls' not in {b[o+40*i:o+40*i+8].rstrip(b'\0') for i in range(n)}


def fiche_voiture(D, L, cle):
    """Mot +252 de la fiche ajoutée (clé du son écrite par la voiture), sinon 0."""
    B = T.R(D); a, = [B.ref(v)[1] for v in B.donnees()[-L:] if B.ref(v)[0] == 0xe59aa857 and T.u('I', D, B.ref(v)[1]+172) == cle]; return T.u('I', D, a+252)


def son_de(mod, audio):
    """-> contenu de audio.bin, ou None si la voiture n'apporte aucun son."""
    if str(audio) == '-': return None
    if pathlib.Path(audio).suffix == '.bin':
        d = pathlib.Path(audio).read_bytes(); Z, refus = S.appliquer(JEU/'audio.rpf', [d]); assert not refus and Z; print('son', len(Z), 'zones, relues sur audio.rpf du jeu'); return d
    plages = [(p['position'], p['taille']) for p in mod['son']['plages']]; d, bilan = S.ecart(JEU/'audio.rpf', audio, plages); Z, refus = S.appliquer(JEU/'audio.rpf', [d]); assert not refus
    for p, t in plages: r = S.lire_zone(audio, p, t); assert bytes(Z[p]) == (S.decoder(r) or r)
    print('son', bilan, ': contenu identique'); return d


def atelier(livraison):
    """Fichiers d'une livraison de l'Atelier Véhicules : mod, conduite, son, extension."""
    L = pathlib.Path(livraison); m, = (L/'mods').glob('*/mod.json'); mod = json.loads(m.read_text('utf-8')); s, x = L/'complements/audio.bin', sorted((L/'ModLoader/runner/plugins').glob('*.asi')); assert len(x) < 2, 'une seule extension par voiture'
    return m.parent, L/'ModLoader'/mod['conduite']['dossier']/'m5.data', s if s.exists() else '-', x[0] if x else None


def main(ancien, data, audio, sortie, extension=None):
    ancien, sortie = pathlib.Path(ancien), pathlib.Path(sortie); mod = json.loads((ancien/'mod.json').read_text('utf-8')); assert mod['format'] == 'gta6mod/1' and mod['jeu'] == '1.0.2.1' and not sortie.exists(), 'le dossier existe déjà, ou le mod est d’un autre format'
    assert re.fullmatch('[A-Za-z0-9_-]{1,60}', sortie.name), 'nom du dossier : lettres sans accent, chiffres, - et _ seulement'; assert not extension or sans_tls(extension), 'extension avec une section .tls'
    m5 = mod['modele'] == 'm5e60'; nom, version = ('BMW M5 E60', 'T51') if m5 else (mod['menu'], str(mod['version']))
    stock = table_du_jeu(); voiture = zlib.decompress((ancien/mod['demarrage']['fichier']).read_bytes()); tab, bt = T.ecart(stock, voiture); print('table', {k: v for k, v in bt.items() if k != 'oublis'}, 'mots à vérifier', bt['oublis'])
    f, conflits, libre = T.fusion(stock, [tab]); B, X = T.R(voiture), T.R(f); P, Q = T.Contenu(B), T.Contenu(X); assert not conflits and [P.pointe(v) for v in B.donnees()] == [Q.pointe(v) for v in X.donnees()]; assert not T.rangement(f), 'table mal rangée'; print('table refaite : contenu identique,', len(X.donnees()), 'lignes, place libre', libre)
    cj = conduite_du_jeu(); cv = b''.join(x for *_, x in C.lire_archive(data)); con, bc = C.ecart(cj, cv, joaat(mod['modele'])); m = C.fusion(cj, [con]); B, X = C.P(cv), C.P(m); P, Q = T.Contenu(B), T.Contenu(X); assert [P.pointe(v) for v in B.donnees()] == [Q.pointe(v) for v in X.donnees()]; print('conduite', bc, ': contenu identique')
    aud = son_de(mod, audio); objet = fiche_voiture(voiture, bt['lignes'], joaat(mod['modele'])); *_, D = T.lire(tab); n = sum(T.u('I', D, o) == objet for o in range(0, len(D)-3, 4)) if objet else 0
    if 'objet' in mod['son']: assert objet == int(mod['son']['objet'], 16) and n == 1, 'la clé du son doit être citée une fois'
    (sortie/'modeles').mkdir(parents=True); (sortie/'donnees').mkdir()
    for r in mod['ressources']: shutil.copyfile(ancien/'modeles'/r['fichier'], sortie/'modeles'/r['fichier'])
    assert len(list((sortie/'modeles').iterdir())) == len(mod['ressources']); w = lambda n, t: (sortie/n).write_bytes(t.replace('\n', '\r\n').encode('utf-8'))
    (sortie/'donnees/table.bin').write_bytes(tab); (sortie/'donnees/conduite.bin').write_bytes(con); w('donnees/ressources.txt', ''.join(f"{r['fichier']} {r['cle']}\n" for r in mod['ressources']))
    if aud: (sortie/'donnees/audio.bin').write_bytes(aud)
    L = [(joaat(k), v, ANGLAIS_M5.get(v, v) if m5 else v) for k, v in mod['libelles'].items()]+[(k, *v) for k, v in (TEXTES_M5 if m5 else {}).items()]; assert len({x[0] for x in L}) == len(L) and all('|' not in y for x in L for y in x[1:]); w('textes.txt', '# clé | français | anglais  /  key | French | English\n'+''.join(f'{k:08x} | {a} | {b}\n' for k, a, b in L))
    w('vehicule.ini', f"""; Fiche lue par le chargeur commun. Ce fichier dit au chargeur que ce dossier est une voiture.
; Card read by the shared loader. This file tells the loader that this folder is a car.
[vehicule]
format=1
nom={nom}
version={version}
cle={mod['modele']}
modele={mod['cle_modele']}
son={objet if n == 1 else 0:08x}
son_secours={SON_DU_JEU:08x}
""")
    if extension: (sortie/'extension').mkdir(); shutil.copyfile(extension, sortie/'extension'/pathlib.Path(extension).name)
    print('dossier', sortie, sum(x.stat().st_size for x in sortie.rglob('*') if x.is_file()), 'octets')


if __name__ == '__main__':
    A = sys.argv[1:]
    if len(A) == 2: a, d, s, x = atelier(A[0]); main(a, d, s, A[1], x)
    else: main(*A)
