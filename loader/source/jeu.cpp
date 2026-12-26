// Les regles du montage, de l'enregistrement, du battement et de la creation viennent de VISE (licence MIT).
// La regle des textes vient de ViceHook (licence MIT). Les notices sont dans LICENCES.txt.
#include "jeu.hpp"
#include <intrin.h>
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace jeu {
uintptr_t base = 0;
namespace {
struct Commande { u64 cle; u32 ou; };
const Commande COMMANDES[] = {
#include "commandes.inc"
};
template <typename F> F fonction(u32 rva) noexcept { return reinterpret_cast<F>(base + rva); }
template <typename T> T valeur(uintptr_t a) noexcept { return *reinterpret_cast<const volatile T*>(a); }
template <typename F> F methode(void* objet, u32 place) noexcept { return reinterpret_cast<F>(valeur<uintptr_t>(valeur<uintptr_t>(reinterpret_cast<uintptr_t>(objet)) + place)); }

// ---------------------------------------------------------------- endroits du jeu 1.0.2.1
struct Appelant { u32 ou, vers; u8 code; const char* nom; };
constexpr Appelant HORLOGE{0x53EC0D5, 0x4E4BA80, 0xE8, "horloge"}, SCRIPT{0x3DE204F, 0x3DE2540, 0xE8, "scripts"}, TEXTE_A{0xC3F5FB, 0x37580D0, 0xE8, "textes 1"}, TEXTE_B{0x375D28C, 0x37580D0, 0xE8, "textes 2"}, DECODEUR{0x1330AA8, 0x1330CD0, 0xE9, "decodeur"};
struct Debut { u32 ou; const char* octets; int n; };
const Debut DEBUTS[] = {
    {0x165FA50, "\x56\x48\x83\xEC\x20\x48\x89\xCE", 8}, {0x28CB210, "\x41\x56\x56\x57\x53\x48\x81\xEC", 8}, {0x1FB2210, "\x56\x57\x53\x48\x83\xEC\x20\x44", 8}, {0x12C5670, "\x41\x57\x41\x56\x41\x55\x41\x54", 8},
    {0x4B40, "\x41\x57\x41\x56\x56\x57\x55\x53", 8}, {0x4D9DAB0, "\x48\x8B\x01\xFF\x49\x10\x75\x2A", 8}, {0x57F6C30, "\x48\x8D\x05\xD9\x5B\xB0\x00\x48", 8}, {0x258E220, "\x41\x57\x41\x56\x41\x55\x41\x54\x56\x57\x55\x53\x48\x83\xEC\x48", 16},
    {0x4ABE250, "\x41\x56\x56\x57\x53\x48\x81\xEC\x68\x08\x00\x00\xC5\x78\x29\xBC\x24\x50\x08\x00", 20}, {0x550DB40, "\x80\xFA\x02\x75\x3C\x48\x89\xC8", 8},
};
constexpr u32 IAT_CREATEFILEW = 0x6793900, IAT_READFILE = 0x6793970, IAT_SETFILEPOINTEREX = 0x6793990, IAT_DSTORAGE = 0x6793FB8, USINE = 0x78F5E78;

// ---------------------------------------------------------------- zones : octets servis a la place de ceux des archives
struct Zone { int archive; u64 position; u32 range, decode; Octets origine, contenu; const char* nom; std::atomic<int> vues; };      // vues : bit 0 DirectStorage, bit 1 decodeur du jeu, bit 2 lecture simple, bit 3 decodage depuis la memoire
std::unique_ptr<Zone[]> zones; size_t nz = 0; bool brutes = false; std::atomic<bool> servir{true}; std::unordered_multimap<u64, u32>* par_taille = nullptr; std::atomic<int> partielles{0};
u64 tailles(u32 range, u32 decode) noexcept { return u64((range + 15) & ~15u) << 32 | decode; }

int archive_de(const wchar_t* c) noexcept      // seulement une archive a la racine du disque du jeu
{
    if (!c) return -1; if (c[0] == '\\' && c[1] == '\\' && c[2] == '?' && c[3] == '\\') c += 4;
    if (!c[0] || c[1] != ':' || (c[2] != '\\' && c[2] != '/')) return -1;
    static const wchar_t* const NOMS[] = {L"data.rpf", L"audio.rpf", L"packs.rpf"}; for (int i = 0; i < 3; ++i) if (!_wcsicmp(c + 3, NOMS[i])) return i;
    return -1;
}
// Petite table : objet ou fichier ouvert -> archive. Une adresse peut resservir, donc chaque ouverture la met a jour.
struct Suivi {
    std::atomic<const void*> qui[32]{}; std::atomic<int> quoi[32]{}; SRWLOCK v = SRWLOCK_INIT;
    int lire(const void* p) const noexcept { if (p) for (int i = 0; i < 32; ++i) if (qui[i].load(std::memory_order_acquire) == p) return quoi[i].load(std::memory_order_relaxed); return -1; }
    void noter(const void* p, int a) noexcept
    {
        if (a < 0 && lire(p) < 0) return;
        AcquireSRWLockExclusive(&v); int libre = -1; for (int i = 0; i < 32; ++i) { const void* q = qui[i].load(); if (q == p) { if (a < 0) qui[i].store(nullptr); else quoi[i].store(a); libre = -2; break; } if (!q && libre == -1) libre = i; }
        if (libre >= 0 && a >= 0) { quoi[libre].store(a); qui[libre].store(p, std::memory_order_release); }
        ReleaseSRWLockExclusive(&v);
    }
};
Suivi objets, fichiers;

struct Requete { u64 options; u8* but; u64 page; u32 but_taille, r0; const void* source; u64 offset; u32 taille, milieu; u64 marque; const char* nom; };
static_assert(sizeof(Requete) == 0x48 && offsetof(Requete, source) == 0x20 && offsetof(Requete, marque) == 0x38);
constexpr u64 ZLIB = 1, SERRE = 0x1F, MEMOIRE = 1u << 22;
using Enfiler = void (*)(void*, const Requete*); using Ouvrir = long (*)(void*, const wchar_t*, const GUID*, void**); using CreerFile = long (*)(void*, const void*, const GUID*, void**);
// L'objet garde sa liste de methodes d'origine juste avant notre copie.
void* origine_de(void* objet, int place) noexcept { return reinterpret_cast<void* const*>((*reinterpret_cast<void* const* const*>(objet))[-1])[place]; }

void donner(void* file, const Requete& r, int a, size_t depuis) noexcept
{
    const auto suite = reinterpret_cast<Enfiler>(origine_de(file, 3)); const u64 d = r.offset, f = d + r.taille;
    for (size_t i = depuis; i < nz; ++i) {
        Zone& z = zones[i]; if (z.archive != a || d >= z.position + z.range || f <= z.position) continue;
        if (z.decode && (r.options & SERRE) == ZLIB) {
            if (d != z.position || r.but_taille != z.decode || ((r.taille + 15) & ~15u) != ((z.range + 15) & ~15u)) { partielles.fetch_add(1); continue; }
            Requete q = r; q.options = (r.options & ~SERRE) | MEMOIRE; q.source = z.contenu.data(); q.offset = 0; q.taille = z.decode; q.milieu = 0; z.vues.fetch_or(1); suite(file, &q); return;
        }
        if (!z.decode && !(r.options & SERRE)) {      // zone brute : fichier avant, memoire, fichier apres
            const u64 a0 = std::max(d, z.position), a1 = std::min(f, z.position + z.range); Requete q = r; z.vues.fetch_or(1);
            if (a0 > d) { q.taille = q.but_taille = u32(a0 - d); donner(file, q, a, i + 1); }
            q = r; q.options |= MEMOIRE; q.source = z.contenu.data() + (a0 - z.position); q.offset = 0; q.milieu = 0; q.but = r.but + (a0 - d); q.taille = q.but_taille = u32(a1 - a0); suite(file, &q);
            if (f > a1) { q = r; q.offset = a1; q.but = r.but + (a1 - d); q.taille = u32(f - a1); q.but_taille = r.but_taille - u32(a1 - d); donner(file, q, a, i + 1); }
            return;
        }
    }
    suite(file, &r);
}
// Le jeu a deja lu les octets ranges, puis demande leur decodage depuis sa memoire. On reconnait la zone par ces octets.
Zone* zone_en_memoire(const Requete& r) noexcept
{
    if (!par_taille || !r.source || r.taille < 64) return nullptr;
    const auto [a, b] = par_taille->equal_range(tailles(r.taille, r.but_taille));
    for (auto p = a; p != b; ++p) { Zone& z = zones[p->second]; const size_t n = std::min(z.range, r.taille); if (!std::memcmp(z.origine.data(), r.source, 64) && !std::memcmp(z.origine.data(), r.source, n)) return &z; }
    return nullptr;
}
void enfiler(void* file, const Requete* r) noexcept
{
    if (!servir.load(std::memory_order_acquire)) { reinterpret_cast<Enfiler>(origine_de(file, 3))(file, r); return; }
    if (r && (r->options & (SERRE | MEMOIRE)) == (ZLIB | MEMOIRE)) if (Zone* z = zone_en_memoire(*r)) { Requete q = *r; q.options &= ~SERRE; q.source = z->contenu.data(); q.offset = 0; q.taille = z->decode; q.milieu = 0; z->vues.fetch_or(8); reinterpret_cast<Enfiler>(origine_de(file, 3))(file, &q); return; }
    const int a = r && !(r->options & MEMOIRE) ? objets.lire(r->source) : -1;
    if (a < 0) reinterpret_cast<Enfiler>(origine_de(file, 3))(file, r); else donner(file, *r, a, 0);
}
void habiller(void* objet, int n, std::initializer_list<std::pair<int, void*>> neuves) noexcept
{
    void** avant = *static_cast<void***>(objet); if (avant[neuves.begin()->first] == neuves.begin()->second) return;
    static SRWLOCK v = SRWLOCK_INIT; static struct { void** avant; void** neuf; } faites[8]; AcquireSRWLockExclusive(&v); void** t = nullptr; int k = 0;
    for (; k < 8 && faites[k].avant; ++k) if (faites[k].avant == avant) { t = faites[k].neuf; break; }
    if (!t) { t = static_cast<void**>(std::calloc(size_t(n) + 1, sizeof(void*))); if (t) { *t++ = avant; std::memcpy(t, avant, size_t(n) * sizeof(void*)); for (const auto& [i, f] : neuves) t[i] = f; if (k < 8) faites[k] = {avant, t}; } }
    if (t) { DWORD p; if (VirtualProtect(objet, 8, PAGE_READWRITE, &p)) { InterlockedExchangePointer(static_cast<void* volatile*>(objet), t); DWORD q; VirtualProtect(objet, 8, p, &q); } }
    ReleaseSRWLockExclusive(&v);
}
long ouvrir(void* usine, const wchar_t* chemin, const GUID* iid, void** out) noexcept
{
    const long r = reinterpret_cast<Ouvrir>(origine_de(usine, 4))(usine, chemin, iid, out); if (r >= 0 && out && *out) objets.noter(*out, archive_de(chemin)); return r;
}
long creer_file(void* usine, const void* desc, const GUID* iid, void** out) noexcept
{
    const long r = reinterpret_cast<CreerFile>(origine_de(usine, 10))(usine, desc, iid, out); if (r >= 0 && out && *out) habiller(*out, 12, {{3, reinterpret_cast<void*>(&enfiler)}}); return r;
}
void habiller_usine(void* usine) noexcept { habiller(usine, 16, {{4, reinterpret_cast<void*>(&ouvrir)}, {10, reinterpret_cast<void*>(&creer_file)}}); }
std::atomic<void*> vrai_usine, vrai_createfile, vrai_readfile;
long demander_usine(const GUID* iid, void** out) noexcept { const long r = reinterpret_cast<long (*)(const GUID*, void**)>(vrai_usine.load())(iid, out); if (r >= 0 && out && *out) habiller_usine(*out); return r; }

HANDLE WINAPI ouvrir_fichier(LPCWSTR c, DWORD a, DWORD b, LPSECURITY_ATTRIBUTES s, DWORD d, DWORD e, HANDLE m) noexcept
{
    const HANDLE h = reinterpret_cast<decltype(&CreateFileW)>(vrai_createfile.load())(c, a, b, s, d, e, m); const DWORD erreur = GetLastError(); if (h != INVALID_HANDLE_VALUE) fichiers.noter(h, archive_de(c)); SetLastError(erreur); return h;
}
BOOL WINAPI lire_fichier(HANDLE h, LPVOID b, DWORD n, LPDWORD lus, LPOVERLAPPED o) noexcept
{
    const auto suite = reinterpret_cast<decltype(&ReadFile)>(vrai_readfile.load()); const int a = brutes && servir.load(std::memory_order_acquire) ? fichiers.lire(h) : -1; if (a < 0) return suite(h, b, n, lus, o);
    LARGE_INTEGER ou{}; if (o) { ou.LowPart = o->Offset; ou.HighPart = LONG(o->OffsetHigh); } else if (!reinterpret_cast<decltype(&SetFilePointerEx)>(valeur<uintptr_t>(base + IAT_SETFILEPOINTEREX))(h, {}, &ou, FILE_CURRENT)) return suite(h, b, n, lus, o);
    DWORD k = 0; const BOOL r = suite(h, b, n, &k, o); const DWORD erreur = GetLastError(); if (lus) *lus = k;
    if (r) for (size_t i = 0; i < nz; ++i) {
        Zone& z = zones[i]; const u64 d = u64(ou.QuadPart), f = d + k; if (z.decode || z.archive != a || d >= z.position + z.range || f <= z.position) continue;
        const u64 a0 = std::max(d, z.position), a1 = std::min(f, z.position + z.range); std::memcpy(static_cast<u8*>(b) + (a0 - d), z.contenu.data() + (a0 - z.position), size_t(a1 - a0)); z.vues.fetch_or(4);
    }
    SetLastError(erreur); return r;
}

// Le jeu decode aussi des blocs lui-meme (1330CD0). On reconnait un bloc par ses octets ranges, puis on remplace les octets produits.
struct Flux { const u8* src; u64 dispo, pris; u8* dst; u64 place, produit; u8 r0[0x2C]; u32 indice; u64 bloc_pris, bloc_produit; };
static_assert(offsetof(Flux, indice) == 0x5C && offsetof(Flux, bloc_pris) == 0x60 && offsetof(Flux, bloc_produit) == 0x68);
struct Memoire { const Flux* st; const u8* tete; u32 indice; Zone* z; }; Memoire connus[64]; std::atomic<u32> tour{0}; SRWLOCK v_connus = SRWLOCK_INIT;
Zone* reconnaitre_bloc(const Flux* st, const u8* tete, u32 i, u32 range, u32 decode, u64 pris, const u8* s, u64 k) noexcept
{
    const auto [a, b] = par_taille->equal_range(tailles(range, decode)); if (a == b) return nullptr;
    if (k < 8) {
        AcquireSRWLockShared(&v_connus); Zone* z = nullptr; for (const auto& m : connus) if (m.z && m.st == st && m.tete == tete && m.indice == i && m.z->decode == decode) { z = m.z; break; }
        ReleaseSRWLockShared(&v_connus); return z;
    }
    for (auto p = a; p != b; ++p) {
        Zone& z = zones[p->second]; if (pris >= z.range) continue; const u64 n = std::min<u64>(k, z.range - pris); if (std::memcmp(z.origine.data() + pris, s, size_t(n))) continue;
        AcquireSRWLockExclusive(&v_connus); Memoire* ou = nullptr; for (auto& m : connus) if (m.st == st) { ou = &m; break; }
        if (!ou) ou = &connus[tour.fetch_add(1) % 64]; *ou = {st, tete, i, &z}; ReleaseSRWLockExclusive(&v_connus); return &z;
    }
    return nullptr;
}
u64 decoder(const u8* tete, Flux* st) noexcept
{
    const auto suite = fonction<u64 (*)(const u8*, Flux*)>(DECODEUR.vers); struct Note { Zone* z; u8* d; u64 p; } notes[80]; int n = 0;
    if (nz && st->place && servir.load(std::memory_order_acquire)) {
        const u32 nb = lis<u16>(tete + 4); const u8 sorte = tete[7]; const u8* table = tete + lis<u32>(tete); const u8* s = st->src; u64 a = st->dispo, place = st->place, pris = st->bloc_pris, prod = st->bloc_produit; u8* d = st->dst;
        for (u32 i = st->indice; i < nb && place && n < 80; ++i, pris = prod = 0) {
            struct { u32 range, saut, decode, aligne; u8 methode; u8 r[15]; } e{}; fonction<void (*)(u64, u8, void*)>(0x550DB40)(lis<u64>(table + 8 * size_t(i)), sorte, &e);
            if (pris > e.range || prod > e.decode) break;
            const u64 reste = e.range - pris, sortie = e.decode - prod;
            if (e.methode == 3) if (Zone* z = reconnaitre_bloc(st, tete, i, e.range, e.decode, pris, s, std::min(a, reste))) notes[n++] = {z, d, prod};
            if (a < reste || sortie > place) break;
            const u64 saut = std::min(a, reste + e.saut); s += saut; a -= saut; d += sortie; place -= sortie;
        }
    }
    const u64 r = suite(tete, st);
    for (int i = 0; i < n; ++i) if (st->dst > notes[i].d) { const Note& q = notes[i]; const u64 fait = std::min<u64>(u64(st->dst - q.d), q.z->decode - q.p); std::memcpy(q.d, q.z->contenu.data() + q.p, size_t(fait)); q.z->vues.fetch_or(2); }
    return r;
}

// ---------------------------------------------------------------- textes
struct Entree { const void* const* methodes; const char* texte; };
bool texte_non(const Entree*, int, void*) noexcept { return false; }
bool texte_oui(const Entree* e, int, void* fiche) noexcept { *reinterpret_cast<const char**>(static_cast<u8*>(fiche) + 0x18) = e->texte; return true; }
const void* methodes_texte[16]; constexpr u64 TOUTE_TABLE = 0xFFFFFFFEA5B67FD4;
struct Texte { u32 cle; Entree e; }; Texte* textes = nullptr; u32 masque_textes = 0;
const Entree* chercher_texte(u64* table, u32 cle, u8 exact, u64* trouve) noexcept
{
    if (textes && cle && servir.load(std::memory_order_relaxed)) for (u32 i = cle * 0x9E3779B1u >> 7 & masque_textes; textes[i].cle; i = (i + 1) & masque_textes) if (textes[i].cle == cle) { if (table) *table = TOUTE_TABLE; if (trouve) *trouve = TOUTE_TABLE; return &textes[i].e; }
    return fonction<const Entree* (*)(u64*, u32, u8, u64*)>(TEXTE_A.vers)(table, cle, exact, trouve);
}

// ---------------------------------------------------------------- moment du demarrage
DWORD fil_titre = 0; std::atomic<bool> demarre{false};
u64 horloge() noexcept
{
    if (!demarre.load(std::memory_order_relaxed) && GetCurrentThreadId() == fil_titre) {
        const auto* p = static_cast<const uintptr_t*>(_AddressOfReturnAddress()); const auto t = reinterpret_cast<const volatile short*>(base + 0x71273B0);
        if (t[0] == 2 && t[1] == 2 && t[2] == -1 && p[0] == base + HORLOGE.ou + 5 && p[6] == base + 0x53EBFF6 && (p[14] == base + 0x53EBF3A || p[14] == base + 0x53EBF66) && p[24] == base + 0x661F0 && !demarre.exchange(true)) au_demarrage();
    }
    return fonction<u64 (*)()>(HORLOGE.vers)();
}

// ---------------------------------------------------------------- battement sur le fil des scripts (cadence de VISE)
double maintenant() noexcept { static LARGE_INTEGER f; if (!f.QuadPart) QueryPerformanceFrequency(&f); LARGE_INTEGER t; QueryPerformanceCounter(&t); return double(t.QuadPart) / double(f.QuadPart); }
struct Cadence {
    static constexpr double PAS = 1.0 / 60, FENETRE = 0.05; uintptr_t fixe = 0; double vu = 0, bon = 0, dernier = 0, prochain = 0, premier = 0; u32 retards = 0; bool debut = false, retarde = false;
    bool passer(double t, uintptr_t fil, bool du) noexcept
    {
        if (fixe && fil == fixe) { if (!du) { vu = t; if (t >= bon + FENETRE) fixe = 0; } return false; }
        if (!du || !fixe) return false;
        if (t < vu + FENETRE && t < bon + FENETRE) return true;
        fixe = 0; return false;
    }
    int juger(double t, bool vm, int d) noexcept      // d : bit 0 personnage, bit 1 objet, bit 2 vehicule ; rend 3 riche, 2 partiel, 1 secours, 0 attendre
    {
        if (!debut) { dernier = prochain = t; debut = true; }
        if (vm && d == 7) return 3;
        if (!retarde) { retarde = true; premier = t; retards = 1; } else ++retards;
        if (vm && d & 5 && t - premier >= 0.015) return 2;
        return t - premier >= 0.080 || retards >= 256 ? 1 : 0;
    }
    double valider(double t) noexcept { const double dt = t - dernier; dernier = t; prochain = t + PAS; retarde = false; retards = 0; return std::clamp(dt, 0.001, 0.25); }
} cadence;
std::atomic_flag pris_tic = ATOMIC_FLAG_INIT; std::atomic<bool> tic_actif{false}; std::atomic<DWORD> fil_tic{0}; const char* arret_tic = nullptr;
int conteneur() noexcept { __try { return fonction<void* (*)()>(0xA54D90)() ? 1 : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
struct Connu { uintptr_t p, table; u32 n; int d; } programmes[256];
uintptr_t programme(void* fil, u32& n, uintptr_t& table, bool& vm) noexcept
{
    __try {
        const auto f = reinterpret_cast<uintptr_t>(fil); vm = valeur<u32>(f + 0x10) == 1; if (!vm) return 0;
        const auto a = valeur<uintptr_t>(f + 0x40), b = valeur<uintptr_t>(f + 0x48); if (a < 0x10000 || b < a) return 0;
        const auto m = valeur<uintptr_t>(f); if (m < base || m >= base + 0xB06D000) return 0;
        const auto g = valeur<uintptr_t>(m + 0x20); if (g < base || g >= base + 0xB06D000) return 0;
        const auto p = reinterpret_cast<uintptr_t (*)(void*)>(g)(fil); if (p < 0x10000) return 0;
        n = valeur<u32>(p + 0x144); table = valeur<uintptr_t>(p + 0x148); return n && n <= 64 && table >= 0x10000 ? p : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
int droits(uintptr_t table, u32 n) noexcept
{
    int d = 0;
    __try {
        for (u32 i = 0; i < n && d != 7; ++i) {
            const uintptr_t e = table + 24 * uintptr_t(i), m = valeur<uintptr_t>(e); const u32 a = valeur<u32>(e + 16), b = valeur<u32>(e + 20); if (m < 0x10000 || b <= a || b - a > 200000) continue;
            const auto f = valeur<uintptr_t>(m + 0x30); if (f < 0x10000) continue;
            for (u32 k = 0; k < b - a && d != 7; ++k) { const u64 h = valeur<u64>(f + 136 * uintptr_t(k) + 0x10); d |= h == 0x50C400F33D4A0D55 ? 1 : h == 0x5A67CA801EB43EC7 ? 2 : h == 0xB160382E3F59FF92 ? 4 : 0; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return d;
}
void battre(double dt) noexcept { __try { au_battement(dt); } __except (EXCEPTION_EXECUTE_HANDLER) { tic_actif.store(false); arret_tic = "erreur pendant un battement"; } }
u64 script(void* fil, u64 b, u64 c, u64 d) noexcept
{
    if (tic_actif.load(std::memory_order_relaxed) && !pris_tic.test_and_set(std::memory_order_acquire)) {
        const double t = maintenant(); const bool du = !cadence.debut || t >= cadence.prochain; const auto k = reinterpret_cast<uintptr_t>(fil);
        if (!cadence.passer(t, k, du) && du) {
            const int ok = conteneur();
            if (ok < 0) { tic_actif.store(false); arret_tic = "controle du script refuse"; }
            else if (!ok) { if (cadence.fixe == k && t >= cadence.bon + Cadence::FENETRE) cadence.fixe = 0; }
            else {
                u32 n = 0; uintptr_t table = 0; bool vm = false; int q = 0;
                if (const auto p = programme(fil, n, table, vm)) { Connu& x = programmes[(p >> 4 ^ p >> 12) & 255]; if (x.p != p || x.table != table || x.n != n) { const int y = droits(table, n); if (y >= 0) x = {p, table, n, y}; q = std::max(y, 0); } else q = x.d; }
                const int j = cadence.juger(t, vm, q); if (j == 3) { cadence.fixe = k; cadence.vu = cadence.bon = t; } else if (cadence.fixe == k) cadence.fixe = 0;
                if (j) { const double dt = cadence.valider(t); fil_tic.store(GetCurrentThreadId()); battre(dt); fil_tic.store(0); }
            }
        }
        pris_tic.clear(std::memory_order_release);
    }
    return fonction<u64 (*)(void*, u64, u64, u64)>(SCRIPT.vers)(fil, b, c, d);
}

// ---------------------------------------------------------------- pose des detours
u8* bloc_proche(uintptr_t cible) noexcept      // 4 Ko a moins de 2 Go du jeu
{
    SYSTEM_INFO si; GetSystemInfo(&si); const uintptr_t g = std::max<uintptr_t>(si.dwAllocationGranularity, 65536); MEMORY_BASIC_INFORMATION m;
    for (int sens = 0; sens < 2; ++sens)
        for (uintptr_t p = cible & ~(g - 1); sens ? p < cible + 0x70000000 : p > g && p + 0x70000000 > cible;) {
            if (!VirtualQuery(reinterpret_cast<void*>(p), &m, sizeof m)) break;
            if (m.State == MEM_FREE && m.RegionSize - (p - reinterpret_cast<uintptr_t>(m.BaseAddress)) >= 4096) if (void* r = VirtualAlloc(reinterpret_cast<void*>(p), 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) return static_cast<u8*>(r);
            if (sens) p = std::max(p + g, (reinterpret_cast<uintptr_t>(m.BaseAddress) + m.RegionSize + g - 1) & ~(g - 1)); else p = m.State == MEM_FREE ? p - g : std::min(p - g, reinterpret_cast<uintptr_t>(m.AllocationBase) & ~(g - 1));
        }
    return nullptr;
}
bool ecrire(uintptr_t ou, const void* d, size_t n) noexcept { DWORD p, q; if (!VirtualProtect(reinterpret_cast<void*>(ou), n, PAGE_EXECUTE_READWRITE, &p)) return false; std::memcpy(reinterpret_cast<void*>(ou), d, n); VirtualProtect(reinterpret_cast<void*>(ou), n, p, &q); FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(ou), n); return true; }
bool remplacer(u32 rva, void* neuf, std::atomic<void*>& avant) noexcept
{
    auto* c = reinterpret_cast<void**>(base + rva); if (!*c) return false; avant.store(*c); DWORD p, q; if (!VirtualProtect(c, 8, PAGE_READWRITE, &p)) return false;
    InterlockedExchangePointer(c, neuf); VirtualProtect(c, 8, p, &q); return true;
}
bool lire_jeu(uintptr_t a, void* d, size_t n) noexcept { SIZE_T k = 0; return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(a), d, n, &k) && k == n; }
bool appelant_bon(const Appelant& a) noexcept { u8 b[5]; return lire_jeu(base + a.ou, b, 5) && b[0] == a.code && a.ou + 5 + lis<int32_t>(b + 1) == a.vers; }
} // namespace

bool reconnaitre(uintptr_t image, std::string& pourquoi)
{
    base = image; IMAGE_DOS_HEADER d{}; IMAGE_NT_HEADERS64 n{};
    if (!lire_jeu(image, &d, sizeof d) || d.e_magic != IMAGE_DOS_SIGNATURE || !lire_jeu(image + d.e_lfanew, &n, sizeof n) || n.FileHeader.TimeDateStamp != 0x6AF783D4 || n.OptionalHeader.SizeOfImage != 0xB06D000) { pourquoi = "version du jeu inconnue (il faut la 1.0.2.1)"; return false; }
    for (const auto& a : {HORLOGE, SCRIPT, TEXTE_A, TEXTE_B, DECODEUR}) if (!appelant_bon(a)) { pourquoi = std::string(tr("le code du jeu est deja change : ")) + tr(a.nom); return false; }
    for (const auto& x : DEBUTS) { char b[32]; if (!lire_jeu(image + x.ou, b, size_t(x.n)) || std::memcmp(b, x.octets, size_t(x.n))) { char t[80]; std::snprintf(t, sizeof t, tr("le code du jeu est deja change en %X"), x.ou); pourquoi = t; return false; } }
    return true;
}

bool installer(std::vector<ZoneNeuve>&& neuves, std::vector<std::pair<u32, std::string>>&& mots, std::string& pourquoi)
{
    fil_titre = GetCurrentThreadId();
    if (!neuves.empty()) {
        zones.reset(new Zone[neuves.size()]); par_taille = new std::unordered_multimap<u64, u32>; nz = neuves.size();
        for (size_t i = 0; i < nz; ++i) { Zone& z = zones[i]; ZoneNeuve& v = neuves[i]; z.archive = v.archive; z.position = v.position; z.range = u32(v.origine.size()); z.decode = v.decode; z.origine = std::move(v.origine); z.contenu = std::move(v.contenu); z.nom = v.nom; z.vues = 0; if (z.decode) par_taille->emplace(tailles(z.range, z.decode), u32(i)); else brutes = true; }
    }
    if (!mots.empty()) {
        u32 n = 64; while (n < 2 * mots.size()) n *= 2; textes = static_cast<Texte*>(std::calloc(n, sizeof(Texte))); if (!textes) { pourquoi = "memoire"; return false; }
        masque_textes = n - 1; for (auto& m : methodes_texte) m = reinterpret_cast<const void*>(&texte_non); methodes_texte[1] = reinterpret_cast<const void*>(&texte_oui);
        for (auto& [cle, mot] : mots) { if (!cle) continue; u32 i = cle * 0x9E3779B1u >> 7 & masque_textes; while (textes[i].cle && textes[i].cle != cle) i = (i + 1) & masque_textes; if (!textes[i].cle) textes[i] = {cle, {methodes_texte, _strdup(mot.c_str())}}; }
    }
    u8* b = bloc_proche(base); if (!b) { pourquoi = "pas de memoire libre pres du jeu"; return false; }
    const std::pair<Appelant, void*> poses[] = {{HORLOGE, reinterpret_cast<void*>(&horloge)}, {SCRIPT, reinterpret_cast<void*>(&script)}, {TEXTE_A, reinterpret_cast<void*>(&chercher_texte)}, {TEXTE_B, reinterpret_cast<void*>(&chercher_texte)}, {DECODEUR, reinterpret_cast<void*>(&decoder)}};
    int32_t ecarts[5]; size_t k = 0;
    for (const auto& [a, f] : poses) { u8* s = b + 16 * k; const u8 saut[] = {0xFF, 0x25, 0, 0, 0, 0}; std::memcpy(s, saut, 6); pose<u64>(s + 6, reinterpret_cast<u64>(f)); const auto e = int64_t(s) - int64_t(base + a.ou + 5); if (e != int32_t(e)) { pourquoi = "memoire trop loin du jeu"; return false; } ecarts[k++] = int32_t(e); }
    DWORD p; if (!VirtualProtect(b, 4096, PAGE_EXECUTE_READ, &p)) { pourquoi = "memoire du chargeur refusee"; return false; } FlushInstructionCache(GetCurrentProcess(), b, 4096);
    if (nz) {
        if (!remplacer(IAT_CREATEFILEW, reinterpret_cast<void*>(&ouvrir_fichier), vrai_createfile) || !remplacer(IAT_READFILE, reinterpret_cast<void*>(&lire_fichier), vrai_readfile) || !remplacer(IAT_DSTORAGE, reinterpret_cast<void*>(&demander_usine), vrai_usine)) { pourquoi = "imports du jeu refuses"; return false; }
        if (void* u = valeur<void*>(base + USINE)) habiller_usine(u);
    }
    for (k = 0; k < std::size(poses); ++k) if (!ecrire(base + poses[k].first.ou + 1, &ecarts[k], 4)) { pourquoi = std::string(tr("ecriture refusee : ")) + tr(poses[k].first.nom); return false; }
    tic_actif.store(true); return true;
}

bool retirer() noexcept
{
    for (size_t i = 0; i < nz; ++i) if (!std::strcmp(zones[i].nom, "table") && zones[i].vues.load()) return false;
    servir.store(false, std::memory_order_release); return true;
}
std::string bilan_zones()
{
    std::string t; struct Compte { const char* nom; int n, ds, cpu, lu, mem, vues; }; std::vector<Compte> c;
    for (size_t i = 0; i < nz; ++i) { const Zone& z = zones[i]; auto p = std::find_if(c.begin(), c.end(), [&](const Compte& x) { return x.nom == z.nom; }); if (p == c.end()) p = c.insert(c.end(), Compte{z.nom, 0, 0, 0, 0, 0, 0}); const int v = z.vues.load(); ++p->n; p->vues += v != 0; p->ds += v & 1; p->cpu += v >> 1 & 1; p->lu += v >> 2 & 1; p->mem += v >> 3 & 1; }
    for (const auto& x : c) { char b[160]; std::snprintf(b, sizeof b, tr("%s%s %d/%d (DirectStorage %d, memoire %d, decodeur %d, lecture %d)"), t.empty() ? "" : " ; ", tr(x.nom), x.vues, x.n, x.ds, x.mem, x.cpu, x.lu); t += b; }
    if (const int p = partielles.load()) t += tr(" ; lectures partielles non servies : ") + std::to_string(p);
    if (arret_tic) t += std::string(tr(" ; battement arrete : ")) + tr(arret_tic);
    return t;
}

// ---------------------------------------------------------------- dossier G:/mods derriere common:/, puis fichiers
namespace {
void* appareil = nullptr;
bool appareil_bon(uintptr_t objet, uintptr_t table, std::initializer_list<u32> f) noexcept
{
    uintptr_t t = 0; if (!lire_jeu(objet, &t, 8) || t != base + table) return false; static const u32 OU[] = {0x20, 0x50, 0x88, 0x168}; int i = 0;
    for (const u32 x : f) { uintptr_t v = 0; if (!lire_jeu(t + OU[i++], &v, 8) || v != base + x) return false; }
    return true;
}
const char* place_libre() noexcept      // sous le verrou des dossiers du jeu
{
    const uintptr_t verrou = base + 0x78F5ED0; u64 etat = 0; u32 prof = 0, cap = 0, n = 0; uintptr_t liste = 0;
    if (!lire_jeu(verrou, &etat, 8) || u32(etat >> 32) != GetCurrentThreadId() || !lire_jeu(verrou + 0x10, &prof, 4) || prof != 1) return "verrou inattendu";
    if (!lire_jeu(verrou - 16, &cap, 4) || !lire_jeu(verrou - 12, &n, 4) || !lire_jeu(verrou - 8, &liste, 8) || !liste || cap != 256 || !n || n >= cap) return "liste inattendue";
    static const char P[] = "common:/"; bool vu = false;
    for (u32 i = 0; i < n; ++i) {
        const uintptr_t e = liste + 0x20ull * i; uintptr_t nom = 0; u16 l = 0; if (!lire_jeu(e, &nom, 8) || !nom || !lire_jeu(e + 10, &l, 2) || !l) return "ligne inattendue";
        char t[9]{}; const size_t k = std::min<size_t>(l, 8); if (!lire_jeu(nom, t, k)) return "nom illisible";
        for (size_t j = 0; j < k; ++j) { if (!t[j]) return "nom coupe"; if (t[j] >= 'A' && t[j] <= 'Z') t[j] += 32; if (t[j] == '\\') t[j] = '/'; }
        if (std::memcmp(t, P, k)) continue;
        if (vu || l != 8) return "prefixe partage";
        u16 mode = 0; u32 places = 0, prises = 0; uintptr_t q = 0; if (!lire_jeu(e + 8, &mode, 2) || mode != 1 || !lire_jeu(e + 16, &places, 4) || !lire_jeu(e + 20, &prises, 4) || !lire_jeu(e + 24, &q, 8) || !q) return "ligne common inattendue";
        if (places != 2 || prises != 2) return "un autre chargeur a deja ajoute un dossier";
        vu = true;
    }
    return vu ? nullptr : "common absent";
}
const char* monter_protege() noexcept
{
    __try {
        if (!appareil_bon(base + 0x78F5EB0, 0x62FDAE0, {0x588C430, 0x3142E0, 0x28C8400, 0x573D7F0})) return "lecteur de fichiers inattendu";
        auto* s = static_cast<char*>(VirtualAlloc(nullptr, 0x118, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)); if (!s) return "memoire";
        using Op = void (*)(void*); using Chercher = void* (*)(const char*, u8); const auto chercher = fonction<Chercher>(0x968480); const auto jeter = [&] { fonction<Op>(0x57F6C30)(s); VirtualFree(s, 0, MEM_RELEASE); };
        static const char RACINE[] = "G:/mods", TEMOIN[] = "common:/changesets/ccs_core_vehicle.meta";
        fonction<Op>(0x165FA50)(s); void* avant = chercher(TEMOIN, 1); if (!avant) { jeter(); return "temoin absent"; }
        fonction<void (*)(void*, const char*, bool, void*)>(0x28CB210)(s, RACINE, true, reinterpret_cast<void*>(base + 0x78F5EB0));      // lecteur impose : selon le lanceur, la recherche par nom rend un autre objet
        if (void* autre = chercher(RACINE, 1); autre != reinterpret_cast<void*>(base + 0x78F5EB0)) journal("note : pour %s, le jeu donne un autre lecteur (%llX) ; le chargeur impose le lecteur de fichiers", RACINE, reinterpret_cast<u64>(autre));
        if (std::memcmp(s + 16, RACINE, sizeof RACINE)) { s[16 + 0xFF] = 0; journal("note : le jeu a change le chemin %s en %s ; le chargeur le remet", RACINE, s + 16); std::memcpy(s + 16, RACINE, sizeof RACINE); }
        if (lis<u64>(s) != base + 0x62FC810 || lis<u64>(s + 8) != base + 0x78F5EB0 || s[0x114] != 1) { journal("dossier refuse : objet %llX, lecteur %llX, marque %u, jeu %llX", lis<u64>(s), lis<u64>(s + 8), u32(u8(s[0x114])), u64(base)); jeter(); return "dossier refuse"; }
        void* verrou = reinterpret_cast<void*>(base + 0x78F5ED0); fonction<Op>(0x4B40)(verrou);
        const char* non = place_libre(); const bool fait = !non && fonction<bool (*)(void*, const char*)>(0x1FB2210)(s, "common:/"); const u32 saut = lis<u32>(s + 0x110);
        fonction<Op>(0x4D9DAB0)(verrou); if (!fait) { jeter(); return non ? non : "montage refuse"; }
        if (chercher(TEMOIN, 1) != avant) return "le temoin a change"; if (saut != 7) return "prefixe inattendu";
        appareil = s; return nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return "erreur du jeu pendant le montage"; }
}
struct Fiche { u16 entree; u32 sorte, cle32; u64 cle64; bool ressource; };
bool interroger(void* flux, const char* chemin, Fiche* f) noexcept
{
    __try {
        if (fonction<void* (*)(const char*, u8)>(0x968480)(chemin, 1) != appareil) return false;
        f->entree = methode<u16 (*)(void*, const char*)>(flux, 0x2A8)(flux, chemin); if (f->entree == 0xFFFF) return false;
        const u32 h = f->entree; f->sorte = methode<u32 (*)(void*, u32)>(flux, 0x2C0)(flux, h); if (f->sorte >= 0xFF) return false;
        f->cle32 = methode<u32 (*)(void*, u32)>(flux, 0x2B0)(flux, h); f->cle64 = methode<u64 (*)(void*, u32)>(flux, 0x2B8)(flux, h); f->ressource = methode<u8 (*)(void*, u32)>(flux, 0x308)(flux, h) != 0; return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// Le jeu rend 3FFFFF quand il ne trouve pas un fichier (22 bits du bas a 1) ; s'il le trouve, les 6 bits du haut disent le module (258E314, 2226C3D).
bool absent(u32 local) noexcept { return (local & 0x3FFFFF) == 0x3FFFFF; }
bool place_de(const Fiche& f, u32* local, u32* global) noexcept
{
    *local = *global = 0xFFFFFFFF;
    __try {
        void* m = fonction<void* (*)(u32)>(0x55AEC90)(f.sorte); if (!m) return false;
        const bool long_ = methode<u8 (*)(void*)>(m, 0xC8)(m) != 0; struct { u32 genre, r; u64 cle; } k{long_ ? 4u : 3u, 0, long_ ? f.cle64 : f.cle32};
        methode<void (*)(void*, u32*, const void*)>(m, 0x10)(m, local, &k); if (!absent(*local)) (void)fonction<u32* (*)(u32, u32*, u32)>(0x4D9EDB0)(valeur<u32>(reinterpret_cast<uintptr_t>(m) + 8), global, *local);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool donner_au_jeu(u32 entree, u32* donne) noexcept { *donne = 0xFFFFFFFF; __try { (void)fonction<u32* (*)(u32*, u32)>(0x258E220)(donne, entree); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
} // namespace

bool monter(std::string& pourquoi) { if (appareil) return true; const char* p = monter_protege(); if (p) pourquoi = p; return !p; }

bool enregistrer(const Voiture& v, std::string& pourquoi)
{
    uintptr_t flux = 0, t = 0; if (!appareil || !lire_jeu(base + 0x7BC7FC0, &flux, 8) || !flux || !lire_jeu(flux, &t, 8) || t != base + 0x631CDD0) { pourquoi = "le lecteur de ressources du jeu n'est pas pret"; return false; }
    void* f = reinterpret_cast<void*>(flux); std::vector<Fiche> fiches; u32 zdr = 0xFFFFFFFF; char b[200];
    for (const auto& x : v.fichiers) {
        const std::string chemin = "common:/" + v.dossier + "/modeles/" + x.nom; Fiche k{}; u32 l, g; const char* non = nullptr;
        if (!interroger(f, chemin.c_str(), &k)) non = "le jeu ne trouve pas ce fichier"; else if (!k.ressource) non = "ce n'est pas une ressource"; else if ((x.sorte == 11 ? k.cle32 : k.cle64) != x.cle) non = "la cle du fichier est differente";
        else if (x.sorte ? k.sorte != x.sorte : k.sorte == 3 || k.sorte == 11 || (zdr != 0xFFFFFFFF && zdr != k.sorte)) non = "genre de fichier inattendu"; else if (!place_de(k, &l, &g)) non = "le jeu refuse la recherche"; else if (!absent(l)) non = "un fichier de ce nom existe deja dans le jeu";
        if (non) { std::snprintf(b, sizeof b, tr("%s : %s"), x.nom.c_str(), tr(non)); pourquoi = b; return false; }
        if (!x.sorte) zdr = k.sorte; fiches.push_back(k);
    }
    for (size_t i = 0; i < fiches.size(); ++i) { u32 n, l, g; if (!donner_au_jeu(fiches[i].entree, &n) || n == 0xFFFFFFFF || !place_de(fiches[i], &l, &g) || absent(l) || g != n) { pourquoi = v.fichiers[i].nom + tr(" : le jeu a refuse ce fichier"); return false; } }
    return true;
}

// ---------------------------------------------------------------- commandes et vehicules
bool sur_le_battement() noexcept { return fil_tic.load() == GetCurrentThreadId(); }
bool commande(u64 cle, const u64* a, int n, u64* r) noexcept
{
    if (!sur_le_battement() || n < 0 || n > 32) return false; const auto* p = std::lower_bound(std::begin(COMMANDES), std::end(COMMANDES), cle, [](const Commande& c, u64 k) { return c.cle < k; }); if (p == std::end(COMMANDES) || p->cle != cle) return false;
    alignas(32) u64 x[32]{}, y[16]{}; for (int i = 0; i < n; ++i) x[i] = a[i]; struct { u64 *a, *r; int32_t n, z; } c{x, y, n, 0};
    __try { fonction<void (*)(void*)>(p->ou)(&c); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    std::memcpy(r, y, sizeof y); return true;
}
namespace {
struct Liste { uintptr_t stock; u32 pas, cap, prises, r0; uintptr_t pages; u64 libre; uintptr_t places; u32 masque, r1; }; static_assert(sizeof(Liste) == 0x38);
bool lire_liste(Liste& l) noexcept { uintptr_t p = 0; return lire_jeu(base + 0xABBE8C8, &p, 8) && p && lire_jeu(p, &l, sizeof l) && l.stock && l.places && l.pas == 0x100 && l.cap && l.cap <= 16384 && l.masque == 0x1FFFF; }
bool poignee_de(uintptr_t objet, u64* h) noexcept { __try { fonction<void (*)(uintptr_t, void*, int)>(0x2A6520)(objet, h, 2); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
struct alignas(16) Demande {
    u64 modele; u32 hasard, r0; void* variation; u32 variation_nom; int32_t region; float position[4]; float cap, sol; u8 drapeaux[0x18];
    float reglage, rayon; u64 r1; u32 mods_max, mods_n; u32* mods; u32 mods_ici[9], r2[3]; float rotation[4]; u32 script; int32_t source; float autre; u32 r3;
};
static_assert(sizeof(Demande) == 0xC0 && offsetof(Demande, position) == 0x20 && offsetof(Demande, mods) == 0x68 && offsetof(Demande, autre) == 0xB8);
u32 creer_protege(Demande* d, int* etat) noexcept { alignas(16) uintptr_t vide[12]{}; __try { return fonction<u32 (*)(Demande*, const void*, int*)>(0x4ABE250)(d, vide, etat); } __except (EXCEPTION_EXECUTE_HANDLER) { *etat = -1; return 0xFFFFFFFF; } }
} // namespace

bool photographier(Photo& p) { Liste l{}; if (!lire_liste(l)) return false; p.stock = l.stock; p.places = l.places; p.etats.resize(l.cap); return lire_jeu(l.places, p.etats.data(), 4 * size_t(l.cap)); }
int trouver(const Photo& avant, u64 modele, const Vec3& ou, Poignee& h)
{
    Photo p; Liste l{}; if (!lire_liste(l) || !photographier(p) || p.stock != avant.stock || p.places != avant.places || p.etats.size() != avant.etats.size()) return -1; int n = 0;
    for (size_t i = 0; i < p.etats.size(); ++i) {
        if (p.etats[i] == avant.etats[i] || (p.etats[i] & l.masque) == l.masque) continue;
        const uintptr_t e = l.stock + i * l.pas; u8 genre = 0; uintptr_t fiche = 0; u64 m = 0; if (!lire_jeu(e + 0x30, &genre, 1) || genre != 2 || !lire_jeu(e + 0x20, &fiche, 8) || !fiche || !lire_jeu(fiche + 0x60, &m, 8) || m != modele) continue;
        alignas(16) u64 q[2]{}; if (!poignee_de(e, q) || !(q[0] || q[1]) || u32(q[0]) == ~0u || u32(q[0] >> 32) == ~0u || u32(q[1]) == ~0u || u32(q[1] >> 32) == ~0u) continue;      // vehicule encore en construction
        const Poignee k{q[0], q[1]}; Appel x; if (!x.h(k).va(0xD1F0E9882BD42914).vrai()) continue;
        Appel y; const Vec3 c = y.h(k).u(1).va(0x6C660BB25792A0F9).vec(); if (!y.fait || !(std::hypot(c.x - ou.x, c.y - ou.y, c.z - ou.z) < 25)) continue;
        h = k; ++n;
    }
    return n;
}
u32 creer(u64 modele, const Vec3& ou, float cap, int& etat) noexcept
{
    Demande q{}; q.modele = modele; q.region = -1; q.position[0] = ou.x; q.position[1] = ou.y; q.position[2] = ou.z; q.cap = cap; q.drapeaux[2] = q.drapeaux[0xD] = 1; q.rayon = 3.0f; q.mods_max = 9; q.mods = q.mods_ici; q.source = -1; etat = -1; return creer_protege(&q, &etat);
}
} // namespace jeu
