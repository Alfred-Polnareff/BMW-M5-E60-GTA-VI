#include "fusion.hpp"
#include <algorithm>
#include <memory>
#include <set>
#include <unordered_map>

// ---------------------------------------------------------------- crc32 et zlib
namespace {
struct Tables {
    u32 c[8][256];
    Tables() noexcept
    {
        for (u32 i = 0; i < 256; ++i) { u32 x = i; for (int k = 0; k < 8; ++k) x = x & 1 ? 0xEDB88320u ^ x >> 1 : x >> 1; c[0][i] = x; }
        for (u32 i = 0; i < 256; ++i) for (int k = 1; k < 8; ++k) c[k][i] = c[0][c[k - 1][i] & 255] ^ c[k - 1][i] >> 8;
    }
};
const Tables T;

struct Lecteur {
    const u8 *p, *fin; u64 b = 0; int n = 0; bool faute = false;
    void remplir() noexcept { while (n <= 56) { if (p < fin) { b |= u64(*p++) << n; n += 8; } else break; } }
    u32 prendre(int k) noexcept { if (n < k) remplir(); if (n < k) { faute = true; return 0; } const u32 v = u32(b & ((u64(1) << k) - 1)); b >>= k; n -= k; return v; }
};
// Table a deux etages : 10 bits, puis lecture canonique pour les codes plus longs.
struct Huffman {
    u16 vite[1024]; u16 compte[16]; u16 symboles[288];
    bool faire(const u8* l, int n) noexcept
    {
        std::memset(vite, 0, sizeof vite); std::memset(compte, 0, sizeof compte); for (int i = 0; i < n; ++i) ++compte[l[i]];
        compte[0] = 0; int reste = 1; for (int k = 1; k < 16; ++k) { reste = reste * 2 - compte[k]; if (reste < 0) return false; }
        u16 ou[16]; ou[1] = 0; for (int k = 1; k < 15; ++k) ou[k + 1] = u16(ou[k] + compte[k]);
        for (int i = 0; i < n; ++i) if (l[i]) symboles[ou[l[i]]++] = u16(i);
        u32 code = 0; int s = 0;
        for (int k = 1; k <= 10; ++k, code <<= 1) for (int j = 0; j < compte[k]; ++j, ++code, ++s) {
            u32 r = 0; for (int q = 0; q < k; ++q) r |= (code >> q & 1) << (k - 1 - q);
            for (u32 x = r; x < 1024; x += 1u << k) vite[x] = u16(symboles[s] << 4 | k);
        }
        return true;
    }
    int lire(Lecteur& r) const noexcept
    {
        if (r.n < 15) r.remplir();
        if (const u16 v = vite[r.b & 1023]; v && (v & 15) <= r.n) { r.b >>= v & 15; r.n -= v & 15; return v >> 4; }
        int code = 0, premier = 0, i = 0; u64 b = r.b;
        for (int k = 1; k < 16; ++k) {
            if (k > r.n) break;
            code |= int(b & 1); b >>= 1; const int c = compte[k]; if (code - c < premier) { r.b = b; r.n -= k; return symboles[i + (code - premier)]; }
            i += c; premier = (premier + c) << 1; code <<= 1;
        }
        r.faute = true; return -1;
    }
};
u32 adler(const u8* d, size_t n) noexcept { u32 a = 1, b = 0; while (n) { size_t k = std::min<size_t>(n, 5552); n -= k; while (k--) { a += *d++; b += a; } a %= 65521; b %= 65521; } return b << 16 | a; }
} // namespace

u32 crc32(const void* d, size_t n, u32 avant) noexcept
{
    const u8* p = static_cast<const u8*>(d); u32 x = ~avant;
    for (; n >= 8; n -= 8, p += 8) {
        const u32 a = lis<u32>(p) ^ x, b = lis<u32>(p + 4);
        x = T.c[7][a & 255] ^ T.c[6][a >> 8 & 255] ^ T.c[5][a >> 16 & 255] ^ T.c[4][a >> 24] ^ T.c[3][b & 255] ^ T.c[2][b >> 8 & 255] ^ T.c[1][b >> 16 & 255] ^ T.c[0][b >> 24];
    }
    while (n--) x = T.c[0][(x ^ *p++) & 255] ^ x >> 8;
    return ~x;
}

bool decoder_zlib(const u8* d, size_t n, u8* out, size_t cap, size_t& produits, size_t& lus) noexcept
{
    static const u16 LB[] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258}, DB[] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const u8 LX[] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0}, DX[] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13}, ORDRE[] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    produits = lus = 0; if (n < 6 || (d[0] & 15) != 8 || (d[0] << 8 | d[1]) % 31 || d[1] & 32) return false;
    const std::unique_ptr<Huffman[]> h(new (std::nothrow) Huffman[2]); if (!h) return false;
    Lecteur r{d + 2, d + n}; size_t o = 0; bool dernier = false;
    while (!dernier) {
        dernier = r.prendre(1); const u32 genre = r.prendre(2); if (r.faute) return false;
        if (genre == 0) {
            r.prendre(r.n & 7); const u32 z = r.prendre(16), c = r.prendre(16); if (r.faute || (z ^ c) != 0xFFFF) return false;
            r.p -= r.n / 8; r.b = 0; r.n = 0; if (size_t(r.fin - r.p) < z || cap - o < z) return false;
            std::memcpy(out + o, r.p, z); r.p += z; o += z; continue;
        }
        if (genre == 3) return false;
        u8 l[320]{}; int nl = 288, nd = 30;
        if (genre == 1) { for (int i = 0; i < 288; ++i) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; for (int i = 0; i < 30; ++i) l[288 + i] = 5; }
        else {
            nl = r.prendre(5) + 257; nd = r.prendre(5) + 1; const int nc = r.prendre(4) + 4; if (r.faute || nl > 286 || nd > 30) return false;
            u8 c[19]{}; for (int i = 0; i < nc; ++i) c[ORDRE[i]] = u8(r.prendre(3)); if (!h[0].faire(c, 19)) return false;
            for (int i = 0; i < nl + nd;) {
                const int s = h[0].lire(r); if (r.faute) return false;
                if (s < 16) { l[i++] = u8(s); continue; }
                u8 v = 0; int k; if (s == 16) { if (!i) return false; v = l[i - 1]; k = 3 + r.prendre(2); } else k = s == 17 ? 3 + r.prendre(3) : 11 + r.prendre(7);
                if (r.faute || i + k > nl + nd) return false;
                while (k--) l[i++] = v;
            }
        }
        if (!h[0].faire(l, nl) || !h[1].faire(l + nl, nd)) return false;
        for (;;) {
            int s = h[0].lire(r); if (r.faute) return false;
            if (s < 256) { if (o >= cap) return false; out[o++] = u8(s); continue; }
            if (s == 256) break;
            s -= 257; if (s >= 29) return false;
            size_t z = LB[s] + r.prendre(LX[s]); const int q = h[1].lire(r); if (r.faute || q >= 30) return false;
            const size_t e = DB[q] + size_t(r.prendre(DX[q])); if (r.faute || e > o || cap - o < z) return false;
            const u8* a = out + o - e; u8* b = out + o; o += z; if (e >= z) std::memcpy(b, a, z); else while (z--) *b++ = *a++;
        }
    }
    r.prendre(r.n & 7); r.p -= r.n / 8; if (r.fin - r.p < 4) return false;
    const u32 a = u32(r.p[0]) << 24 | u32(r.p[1]) << 16 | u32(r.p[2]) << 8 | r.p[3]; produits = o; lus = size_t(r.p + 4 - d); return a == adler(out, o);
}

// ---------------------------------------------------------------- fichiers de "donnees"
namespace {
struct Suite {            // lecture bornee
    const Octets& d; size_t o = 0; bool ok = true;
    const u8* prendre(size_t n) noexcept { if (!ok || n > d.size() - o) { ok = false; return nullptr; } const u8* p = d.data() + o; o += n; return p; }
    template <typename T> T un() noexcept { const u8* p = prendre(sizeof(T)); return p ? lis<T>(p) : T{}; }
    template <typename T> bool liste(std::vector<T>& v, size_t n) { if (!ok || n > (d.size() - o) / sizeof(T)) return ok = false; v.resize(n); if (n) std::memcpy(v.data(), d.data() + o, n * sizeof(T)); o += n * sizeof(T); return true; }
    void aligner(size_t a) noexcept { const size_t r = (a - o % a) % a; (void)prendre(r); }
};
constexpr u64 ADRESSE = 0x50000000, MASQUE = 0xFFFFFFF;
constexpr size_t MIO = size_t(1) << 20;
bool non(std::string& p, const char* t) { p = t; return false; }
} // namespace

bool lire_ecart(const Octets& d, Ecart& e, std::string& pourquoi)
{
    Suite s{d}; const u8* m = s.prendre(8); if (!m || std::memcmp(m, "CVTAB01", 8)) return non(pourquoi, "format inconnu");
    e.crc = s.un<u32>(); e.longueur = s.un<u32>(); const u32 nc = s.un<u32>(), nb = s.un<u32>(), nr = s.un<u32>(), nl = s.un<u32>(), ns = s.un<u32>(), nd = s.un<u32>();
    if (!s.liste(e.cles, nc) || !s.liste(e.blocs, nb) || !s.liste(e.liens, nr)) return non(pourquoi, "fichier coupe");
    s.aligner(8); if (!s.liste(e.lignes, nl)) return non(pourquoi, "fichier coupe");
    if (ns > 4096) return non(pourquoi, "trop de structures");
    for (u32 i = 0; i < ns; ++i) { const u8* t = s.prendre(32); if (!t) return non(pourquoi, "fichier coupe"); Ecart::Structure x; x.cle = lis<u32>(t); std::memcpy(x.tete, t, 32); if (!s.liste(x.membres, size_t(16) * lis<u16>(t + 0x1E))) return non(pourquoi, "fichier coupe"); e.structures.push_back(std::move(x)); }
    s.aligner(16); if (!s.liste(e.donnees, nd) || s.o != d.size()) return non(pourquoi, "longueur fausse");
    for (const auto& b : e.blocs) if (b.taille > MIO || b.place > nd || b.taille > nd - b.place || b.place % 16) return non(pourquoi, "bloc hors du fichier");
    for (const u32 r : e.liens) if (nd < 8 || r > nd - 8) return non(pourquoi, "lien hors du fichier"); else if (const u64 v = lis<u64>(&e.donnees[r]); !(v & 0xFFF) || (v & 0xFFF) > nb || v >> 20 > e.blocs[(v & 0xFFF) - 1].taille) return non(pourquoi, "lien faux");
    for (const u64 v : e.lignes) if (!(v & 0xFFF) || (v & 0xFFF) > nb || v >> 20 >= e.blocs[(v & 0xFFF) - 1].taille) return non(pourquoi, "ligne fausse");
    return true;
}

bool lire_son(const Octets& d, std::vector<ZoneSon>& z, std::string& pourquoi)
{
    Suite s{d}; const u8* m = s.prendre(8); if (!m || std::memcmp(m, "CVAUD01", 8)) return non(pourquoi, "format inconnu");
    const u32 n = s.un<u32>(); (void)s.un<u32>(); if (n > 256) return non(pourquoi, "trop de zones");
    for (u32 i = 0; i < n; ++i) {
        ZoneSon x; x.position = s.un<u64>(); x.range = s.un<u32>(); x.decode = s.un<u32>(); x.crc = s.un<u32>(); const u32 k = s.un<u32>(); const u32 taille = x.decode ? x.decode : x.range;
        if (!s.ok || !taille || taille > 64 * MIO || x.range > 64 * MIO || k > 65536) return non(pourquoi, "zone fausse");
        for (u32 j = 0; j < k; ++j) { const u32 a = s.un<u32>(), l = s.un<u32>(); Octets o; if (!s.liste(o, l) || a > taille || l > taille - a) return non(pourquoi, "morceau hors de la zone"); (void)s.prendre((4 - l % 4) % 4); x.morceaux.emplace_back(a, std::move(o)); }
        z.push_back(std::move(x));
    }
    return s.ok && s.o == d.size() ? true : non(pourquoi, "longueur fausse");
}

// ---------------------------------------------------------------- table de demarrage
bool fusion_table(const Octets& jeu, const std::vector<const Ecart*>& voitures, Octets& out, std::vector<std::pair<int, u32>>& conflits, size_t& libre, int& fautif, std::string& pourquoi)
{
    constexpr u32 RACINE = 0xD25FFB01; constexpr size_t LISTE = 40, BLOC_LISTE = 6;
    fautif = -1; conflits.clear(); if (jeu.size() != TABLE_TAILLE) return non(pourquoi, "table du jeu : taille inattendue");
    out = jeu; u8* b = out.data(); const size_t n = out.size(); const u32 crc = crc32(jeu.data(), n);
    const auto adresse = [&](size_t o) { return size_t(lis<u64>(b + o) & MASQUE); };
    const size_t st = adresse(0x28), rep = adresse(0x38), zone = adresse(0x40); const u32 nst = lis<u16>(b + 0x48), nbl = lis<u16>(b + 0x4C);
    if (st + 32 * size_t(nst) > n || rep + 16 * size_t(nbl) > n || zone + 4 > n || nbl < BLOC_LISTE) return non(pourquoi, "table du jeu : en-tete inattendu");
    struct Entree { u32 sorte, taille; u64 ou; }; static_assert(sizeof(Entree) == 16);
    std::vector<Entree> blocs(nbl); std::memcpy(blocs.data(), b + rep, 16 * size_t(nbl)); const std::vector<Entree> origine = blocs;
    std::set<u32> vues; std::unordered_map<u32, u32> tailles; for (u32 i = 0; i < nst; ++i) { const u8* t = b + st + 32 * size_t(i); vues.insert(lis<u32>(t)); tailles[lis<u32>(t)] = lis<u32>(t + 0x18); }
    size_t cur = zone + 4 + 8 * size_t(lis<u32>(b + zone)); cur = (cur + 15) & ~size_t(15); const size_t fin = st; if (!(zone < cur && cur < fin)) return non(pourquoi, "table du jeu : zone libre absente");
    size_t racine = 0; for (const auto& e : origine) if (e.sorte == RACINE) { racine = size_t(e.ou & MASQUE) + LISTE; break; }
    if (!racine || racine + 16 > n || origine[BLOC_LISTE - 1].sorte != 7) return non(pourquoi, "table du jeu : liste absente");
    const u32 anciennes = lis<u32>(b + racine); const u64 lien = lis<u64>(b + racine + 8); if ((lien & 0xFFF) != BLOC_LISTE) return non(pourquoi, "table du jeu : liste inattendue");
    const size_t debut = size_t(origine[BLOC_LISTE - 1].ou & MASQUE) + size_t(lien >> 20); if (debut + 8 * size_t(anciennes) > n) return non(pourquoi, "table du jeu : liste inattendue");
    Octets liste(b + debut, b + debut + 8 * size_t(anciennes));
    const auto placer = [&](const void* d, size_t z, size_t& o) { cur = (cur + 15) & ~size_t(15); if (z > fin - std::min(cur, fin)) return false; o = cur; std::memcpy(b + cur, d, z); cur += z; return true; };
    std::set<size_t> pris; std::vector<const Ecart::Structure*> neuves; size_t o = 0;
    for (size_t v = 0; v < voitures.size(); ++v) {
        const Ecart& e = *voitures[v]; fautif = int(v);
        if (e.crc != crc || e.longueur != n) return non(pourquoi, "cette voiture est faite pour une autre version du jeu");
        // Le jeu lit un bloc de structures avec un pas fixe. Une case decalee donne un objet sans methodes, et le jeu s'arrete (5457E97).
        for (const auto& s : e.structures) tailles.try_emplace(s.cle, lis<u32>(s.tete + 0x18));
        const auto au_pas = [&](u64 l, bool juste) { const auto& t = e.blocs[(l & 0xFFF) - 1]; const auto k = tailles.find(t.sorte); return k == tailles.end() || !k->second || (juste ? t.taille : u32(l >> 20)) % k->second == 0; };
        for (size_t i = 0; i < e.blocs.size(); ++i) if (!au_pas(i + 1, true)) return non(pourquoi, "table de la voiture mal rangee : dossier fait avec un ancien outil");
        for (const u64 l : e.lignes) if (!au_pas(l, false)) return non(pourquoi, "table de la voiture mal rangee : dossier fait avec un ancien outil");
        const size_t base = blocs.size(); if (base + e.blocs.size() > 4095) return non(pourquoi, "trop de voitures : plus de numero libre dans la table du jeu");
        for (const auto& c : e.cles) {
            if (!c.bloc || c.bloc > nbl || c.place > origine[c.bloc - 1].taille || origine[c.bloc - 1].taille - c.place < 4) return non(pourquoi, "cle hors de la table");
            const size_t p = size_t(origine[c.bloc - 1].ou & MASQUE) + c.place; if (p + 4 > n) return non(pourquoi, "cle hors de la table");
            if (!pris.insert(p).second) { conflits.emplace_back(int(v), c.vieux); continue; }
            if (lis<u32>(b + p) != c.vieux) return non(pourquoi, "cle du jeu inattendue");
            pose<u32>(b + p, c.neuf);
        }
        Octets d = e.donnees; for (const u32 r : e.liens) pose<u64>(&d[r], lis<u64>(&d[r]) + base);
        if (!placer(d.data(), d.size(), o)) return non(pourquoi, "trop de voitures : plus de place dans la table du jeu");
        for (const auto& t : e.blocs) blocs.push_back({t.sorte, t.taille, ADRESSE + o + t.place});
        for (const u64 l : e.lignes) { const u64 x = l + base; const u8* q = reinterpret_cast<const u8*>(&x); liste.insert(liste.end(), q, q + 8); }
        if (liste.size() > MIO) return non(pourquoi, "trop de voitures : la liste du jeu est pleine");
        for (const auto& s : e.structures) if (vues.insert(s.cle).second) neuves.push_back(&s);
    }
    Octets structures(b + st, b + st + 32 * size_t(nst));
    for (const auto* s : neuves) { u8 t[32]; std::memcpy(t, s->tete, 32); if (!placer(s->membres.data(), s->membres.size(), o)) return non(pourquoi, "plus de place dans la table du jeu"); pose<u64>(t + 16, ADRESSE + o); structures.insert(structures.end(), t, t + 32); }
    if (!placer(liste.data(), liste.size(), o)) return non(pourquoi, "plus de place dans la table du jeu");
    blocs[BLOC_LISTE - 1].taille = u32(liste.size()); blocs[BLOC_LISTE - 1].ou = ADRESSE + o; pose<u32>(b + racine, u32(liste.size() / 8)); pose<u32>(b + racine + 4, u32(liste.size() / 8));
    if (!placer(structures.data(), structures.size(), o)) return non(pourquoi, "plus de place dans la table du jeu");
    pose<u64>(b + 0x28, ADRESSE + o); pose<u16>(b + 0x48, u16(structures.size() / 32));
    if (!placer(blocs.data(), blocs.size() * 16, o)) return non(pourquoi, "plus de place dans la table du jeu");
    pose<u64>(b + 0x38, ADRESSE + o); pose<u16>(b + 0x4C, u16(blocs.size())); libre = fin - cur; fautif = -1; return true;
}

// ---------------------------------------------------------------- catalogue de conduite
bool fusion_conduite(const Octets& jeu, const std::vector<const Ecart*>& voitures, Octets& out, int& fautif, std::string& pourquoi)
{
    constexpr size_t RACINE = 62; constexpr u32 REPERTOIRE = 7; constexpr u64 VIDE = 0xAAAAAAAAAAAAAAAA;
    const auto gros = [](const u8* p) { return u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | p[3]; };
    const auto ecrire_gros = [](u8* p, u32 v) { p[0] = u8(v >> 24); p[1] = u8(v >> 16); p[2] = u8(v >> 8); p[3] = u8(v); };
    fautif = -1; const char* mauvais = "catalogue de conduite du jeu inattendu"; const size_t n = jeu.size(); const u8* s = jeu.data(); if (n != CONDUITE_TAILLE) return non(pourquoi, mauvais);
    std::unordered_map<std::string, std::pair<size_t, size_t>> sec;
    for (size_t q = 0; q < n;) { if (n - q < 8) return non(pourquoi, mauvais); const u32 z = gros(s + q + 4); if (z < 8 || z > n - q) return non(pourquoi, mauvais); sec[std::string(reinterpret_cast<const char*>(s + q), 4)] = {q, z}; q += z; }
    for (const char* k : {"PSIN", "LSCH", "LENM", "LSNS", "LGID", "LRSC", "CHKS"}) if (!sec.count(k)) return non(pourquoi, mauvais);
    const u32 crc = crc32(s, n), nbl = lis<u16>(s + sec["LRSC"].first + 8 + 0x4C - 0x10); struct Bloc { u32 sorte; Octets d; }; std::vector<Bloc> blocs; size_t a = 8 + 16 * size_t(nbl); if (nbl < RACINE) return non(pourquoi, mauvais);
    for (u32 i = 0; i < nbl; ++i) { const u8* t = s + 8 + 16 * size_t(i); const u32 z = lis<u32>(t + 4); a = (a + 15) & ~size_t(15); if (lis<u64>(t + 8) != VIDE || a > n || z > n - a) return non(pourquoi, mauvais); blocs.push_back({lis<u32>(t), Octets(s + a, s + a + z)}); a += z; }
    const Octets& r0 = blocs[RACINE - 1].d; if (r0.size() < 12) return non(pourquoi, mauvais);
    const u64 v0 = lis<u64>(r0.data()); const u16 n0 = lis<u16>(r0.data() + 8); if (!(v0 & 0xFFF) || (v0 & 0xFFF) > nbl) return non(pourquoi, mauvais);
    const Octets& l0 = blocs[(v0 & 0xFFF) - 1].d; const size_t o0 = size_t(v0 >> 20); if (o0 + 8 * size_t(n0) > l0.size()) return non(pourquoi, mauvais);
    std::vector<u64> refs(n0); std::memcpy(refs.data(), l0.data() + o0, 8 * size_t(n0));
    for (size_t v = 0; v < voitures.size(); ++v) {
        const Ecart& e = *voitures[v]; fautif = int(v); if (e.crc != crc || e.longueur != n) return non(pourquoi, "cette voiture est faite pour une autre version du jeu");
        if (!e.cles.empty() || !e.structures.empty()) return non(pourquoi, "fichier de conduite inattendu");
        const size_t base = blocs.size(); Octets d = e.donnees; for (const u32 x : e.liens) pose<u64>(&d[x], lis<u64>(&d[x]) + base);
        for (const auto& t : e.blocs) blocs.push_back({t.sorte, Octets(d.begin() + t.place, d.begin() + t.place + t.taille)});
        for (const u64 l : e.lignes) refs.push_back(l + base);
    }
    Octets liste(refs.size() * 8); std::memcpy(liste.data(), refs.data(), liste.size()); blocs.push_back({REPERTOIRE, std::move(liste)}); if (blocs.size() > 4095 || refs.size() > 65535) return non(pourquoi, "trop de voitures dans le catalogue de conduite");
    { u8* t = blocs[RACINE - 1].d.data(); pose<u64>(t, u64(blocs.size())); pose<u16>(t + 8, u16(refs.size())); pose<u16>(t + 10, u16(refs.size())); }
    out.clear(); out.reserve(n + 65536); const auto mettre = [&](const void* p, size_t z) { const u8* q = static_cast<const u8*>(p); out.insert(out.end(), q, q + z); };
    const auto un = [&](auto v) { mettre(&v, sizeof v); }; const auto pas = [&] { while (out.size() % 16) out.push_back(0x70); };
    mettre("PSIN\0\0\0\0", 8); for (const auto& b : blocs) { un(b.sorte); un(u32(b.d.size())); un(VIDE); }
    for (const auto& b : blocs) { pas(); mettre(b.d.data(), b.d.size()); }
    pas(); ecrire_gros(&out[4], u32(out.size())); size_t plus = out.size() - sec["PSIN"].second;
    const auto [ls, lz] = sec["LSNS"]; const u32 nb = lis<u32>(s + ls + 8); if (12 + 8 * size_t(nb) > lz) return non(pourquoi, mauvais);
    std::vector<u32> h(2 * size_t(nb)); std::memcpy(h.data(), s + ls + 12, 8 * size_t(nb)); size_t q = ls + 12 + 8 * size_t(nb); Octets noms;
    for (u32 i = 0; i < nb; ++i) { const u32 t = h[2 * i], z = h[2 * i + 1]; if (z > n - q) return non(pourquoi, mauvais); const size_t ote = t == 0x101 || t == 0x10F ? std::min<size_t>(plus, z) : 0; h[2 * i + 1] = u32(z - ote); noms.insert(noms.end(), s + q, s + q + z - ote); q += z; plus -= ote; }
    fautif = int(voitures.size()) - 1; if (plus) return non(pourquoi, "trop de voitures : plus de place dans le catalogue de conduite");
    if (q != ls + lz) return non(pourquoi, mauvais);
    for (const char* k : {"LSCH", "LENM"}) mettre(s + sec[k].first, sec[k].second);
    { u8 t[8]; std::memcpy(t, "LSNS", 4); ecrire_gros(t + 4, u32(12 + 4 * h.size() + noms.size())); mettre(t, 8); un(nb); mettre(h.data(), 4 * h.size()); mettre(noms.data(), noms.size()); }
    for (const char* k : {"LGID", "LRSC", "CHKS"}) { const size_t ou = out.size(); mettre(s + sec[k].first, sec[k].second); if (!std::strcmp(k, "LRSC")) pose<u16>(&out[ou + 8 + 0x4C - 0x10], u16(blocs.size())); }
    if (out.size() != n) return non(pourquoi, "catalogue de conduite : longueur fausse");
    u8* f = out.data() + n - 20; if (std::memcmp(f, "CHKS\0\0\0\x14", 8)) return non(pourquoi, mauvais);
    std::memset(f + 8, 0, 8); u32 c = 0x3FAC7125; for (const u8 x : out) { c = (c + u32(int(int8_t(x)))) * 0x401u; c ^= c >> 6; }
    c *= 9; c = (c ^ c >> 11) * 0x8001u; ecrire_gros(f + 8, u32(n)); ecrire_gros(f + 12, c); fautif = -1; return true;
}
