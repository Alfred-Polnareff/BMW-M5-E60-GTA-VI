// Essai hors du jeu. Le vrai executable est place en memoire (lecture seule sur le disque), avec un faux lanceur autour.
//   essai.exe <faux dossier de jeu> <game_scarlett_master.exe> <references> [sans | refus]
#include "../source/fusion.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <random>
#include <set>
#include <sstream>

static int ratees = 0; static u8* J = nullptr; static std::wstring FAUX, REFS; static std::string mode;
static void dire(bool ok, const char* quoi, const std::string& note = {}) { std::printf("%s  %s %s\n", ok ? "ok   " : "RATE ", quoi, note.c_str()); std::fflush(stdout); if (!ok) ++ratees; }
static Octets charger(const std::wstring& c) { std::ifstream f(c, std::ios::binary); Octets o((std::istreambuf_iterator<char>(f)), {}); if (o.empty()) { std::printf("absent : %ls\n", c.c_str()); ++ratees; } return o; }
static void saut(u32 rva, const void* f) { const u8 s[] = {0xFF, 0x25, 0, 0, 0, 0}; std::memcpy(J + rva, s, 6); std::memcpy(J + rva + 6, &f, 8); }
template <typename F> static const void* P(F f) { return reinterpret_cast<const void*>(f); }

// ---------------------------------------------------------------- vrai executable en memoire
static bool placer_jeu(const wchar_t* chemin)
{
    const Octets f = charger(chemin); if (f.size() < 4096) return false; const auto* n = reinterpret_cast<const IMAGE_NT_HEADERS64*>(f.data() + reinterpret_cast<const IMAGE_DOS_HEADER*>(f.data())->e_lfanew);
    J = static_cast<u8*>(VirtualAlloc(nullptr, n->OptionalHeader.SizeOfImage, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)); if (!J) return false;
    std::memcpy(J, f.data(), n->OptionalHeader.SizeOfHeaders); const auto* s = IMAGE_FIRST_SECTION(n); for (int i = 0; i < n->FileHeader.NumberOfSections; ++i) std::memcpy(J + s[i].VirtualAddress, f.data() + s[i].PointerToRawData, std::min(s[i].SizeOfRawData, s[i].Misc.VirtualSize));
    const auto& r = n->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC]; const u64 d = reinterpret_cast<u64>(J) - n->OptionalHeader.ImageBase; size_t k = 0;
    for (u32 o = 0; o < r.Size;) { const u8* b = J + r.VirtualAddress + o; const u32 page = lis<u32>(b), t = lis<u32>(b + 4); if (t < 8) break; for (u32 i = 8; i < t; i += 2) { const u16 e = lis<u16>(b + i); if (e >> 12 == 10) { u8* q = J + page + (e & 0xFFF); pose<u64>(q, lis<u64>(q) + d); ++k; } } o += t; }
    size_t lies = 0, vides = 0;      // relie les fonctions de Windows et de la bibliotheque C ; les autres restent vides
    for (const u8* i = J + n->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress; lis<u32>(i + 12); i += 20) {
        const char* nom = reinterpret_cast<const char*>(J + lis<u32>(i + 12)); const bool su = !_strnicmp(nom, "kernel32", 8) || !_strnicmp(nom, "ntdll", 5) || !_strnicmp(nom, "vcruntime", 9) || !_strnicmp(nom, "msvcp", 5) || !_strnicmp(nom, "ucrtbase", 8) || !_strnicmp(nom, "api-ms-win-crt", 14); const HMODULE m = su ? LoadLibraryA(nom) : nullptr;
        for (u8 *c = J + lis<u32>(i + 16), *o = lis<u32>(i) ? J + lis<u32>(i) : c; lis<u64>(o); c += 8, o += 8) { const u64 e = lis<u64>(o); const FARPROC lie = m && !(e >> 63) ? GetProcAddress(m, reinterpret_cast<const char*>(J + u32(e) + 2)) : nullptr; pose<u64>(c, reinterpret_cast<u64>(lie)); ++(lie ? lies : vides); }
    }
    std::printf("jeu en memoire a %p, %zu adresses deplacees, %zu fonctions reliees, %zu vides\n", static_cast<void*>(J), k, lies, vides); return k > 1000;
}

// ---------------------------------------------------------------- faux lanceur : fichiers et DirectStorage
static std::wstring traduire(const wchar_t* c) { std::wstring t(c); for (auto& x : t) if (x == '/') x = '\\'; return t.size() > 2 && (t[0] == 'G' || t[0] == 'g') && t[1] == ':' ? FAUX + t.substr(2) : t; }
static HANDLE WINAPI l_createfile(LPCWSTR c, DWORD a, DWORD b, LPSECURITY_ATTRIBUTES s, DWORD d, DWORD e, HANDLE m) { return CreateFileW(traduire(c).c_str(), a, b | FILE_SHARE_READ, s, d, e, m); }
struct Requete { u64 options; u8* but; u64 page; u32 but_taille, r0; const void* source; u64 offset; u32 taille, milieu; u64 marque; const char* nom; };
struct Objet { const void* const* m; HANDLE h; }; static int n_fichier = 0, n_memoire = 0, n_zlib = 0; static bool faute_ds = false;
static void f_enfiler(Objet*, const Requete* r)
{
    if (r->options == 0x400001) { faute_ds = true; return; }      // une zone changee ne doit pas arriver ici
    if (r->options & 0x400000) { ++n_memoire; if (r->options != 0x400000 || r->taille > r->but_taille || r->milieu) { faute_ds = true; return; } std::memcpy(r->but, r->source, r->taille); return; }
    const auto* f = static_cast<const Objet*>(r->source); Octets b(r->taille); LARGE_INTEGER p; p.QuadPart = LONGLONG(r->offset); DWORD k = 0; OVERLAPPED o{}; o.Offset = p.LowPart; o.OffsetHigh = DWORD(p.HighPart); if (!ReadFile(f->h, b.data(), r->taille, &k, &o) || k != r->taille) { faute_ds = true; return; }
    if (r->options & 1) { ++n_zlib; size_t n = 0, l = 0; if (!decoder_zlib(b.data(), b.size(), r->but, r->but_taille, n, l) || n != r->but_taille) faute_ds = true; } else { ++n_fichier; if (r->taille > r->but_taille) faute_ds = true; else std::memcpy(r->but, b.data(), b.size()); }
}
static long f_rien(Objet*) { return 0; }
static const void* const M_FILE[12] = {P(&f_rien), P(&f_rien), P(&f_rien), P(&f_enfiler), P(&f_rien), P(&f_rien), P(&f_rien), P(&f_rien), P(&f_rien), P(&f_rien), P(&f_rien), P(&f_rien)}, * const M_FICHIER[4] = {P(&f_rien), P(&f_rien), P(&f_rien), P(&f_rien)};
static long f_ouvrir(Objet*, const wchar_t* c, const GUID*, void** out) { const HANDLE h = CreateFileW(traduire(c).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED * 0, nullptr); if (h == INVALID_HANDLE_VALUE) return -1; *out = new Objet{M_FICHIER, h}; return 0; }
static long f_file(Objet*, const void*, const GUID*, void** out) { *out = new Objet{M_FILE, nullptr}; return 0; }
static const void* const M_USINE[16] = {P(&f_rien), P(&f_rien), P(&f_rien), P(&f_rien), P(&f_ouvrir), P(&f_rien), P(&f_rien), P(&f_rien), P(&f_rien), P(&f_rien), P(&f_file), P(&f_rien), P(&f_rien), P(&f_rien), P(&f_rien), P(&f_rien)};
extern const Objet USINE; const Objet USINE{M_USINE, nullptr};      // en lecture seule, comme dans un lanceur
static long l_dstorage(const GUID*, void** out) { *out = const_cast<Objet*>(&USINE); return 0; }
template <typename F> static F imp(u32 rva) { return reinterpret_cast<F>(lis<u64>(J + rva)); }
static u64 cible(u32 rva) { return reinterpret_cast<u64>(J) + rva + 5 + u64(int64_t(lis<int32_t>(J + rva + 1))); }      // cible reelle d'un appel relatif

// Prepare la porte comme le lanceur : sans point d'entree, chargee par Windows, puis entree appelee.
static HMODULE porte()
{
    Octets b = charger(FAUX + L"\\rpcrt4.dll"); auto* n = reinterpret_cast<IMAGE_NT_HEADERS64*>(b.data() + reinterpret_cast<IMAGE_DOS_HEADER*>(b.data())->e_lfanew); const u32 e = n->OptionalHeader.AddressOfEntryPoint; n->OptionalHeader.AddressOfEntryPoint = 0; n->OptionalHeader.CheckSum = 0;
    dire(!n->OptionalHeader.DataDirectory[1].VirtualAddress && n->OptionalHeader.DataDirectory[5].Size, "porte : aucun import, table de deplacement presente"); const std::wstring c = FAUX + L"\\copie_porte.dll"; { std::ofstream f(c, std::ios::binary); f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size())); }
    const HMODULE m = LoadLibraryExW(c.c_str(), nullptr, 0); if (!m) return nullptr; const ULONGLONG t = GetTickCount64(); const BOOL r = reinterpret_cast<BOOL (*)(HMODULE, DWORD, void*)>(reinterpret_cast<u8*>(m) + e)(m, DLL_PROCESS_ATTACH, nullptr); dire(r == TRUE, "porte : demarrage", std::to_string(GetTickCount64() - t) + " ms"); return m;
}

// ---------------------------------------------------------------- fausses fonctions du jeu
static const char TEMOIN[] = "common:/changesets/ccs_core_vehicle.meta"; static void* monte = nullptr; static int n_montages = 0, verrous = 0; static char* prepare = nullptr;
struct F_Fichier { u64 cle; u32 sorte; }; static std::map<std::string, u16> entrees; static std::vector<F_Fichier> fichiers; static std::map<u32, std::map<u64, u32>> donnes; static std::set<u64> deja;
static void* g_chercher(const char* c, u8) { if (!std::strcmp(c, TEMOIN)) return reinterpret_cast<void*>(0x4242); std::string t(c); if (monte && t.starts_with("common:/") && GetFileAttributesW((FAUX + L"\\mods\\" + std::wstring(t.begin() + 8, t.end())).c_str()) != INVALID_FILE_ATTRIBUTES) return monte; return nullptr; }
static void g_naitre(char*) {}
static void g_regler(char* s, const char* racine, bool, void* lecteur) { pose<u64>(s, reinterpret_cast<u64>(J) + 0x62FC810); pose<u64>(s + 8, lecteur ? reinterpret_cast<u64>(lecteur) : 0x9999); std::memcpy(s + 16, racine, std::strlen(racine) + 1); if (mode == "sans" || mode.empty()) s[16] = 'g'; s[0x114] = 1; prepare = s; }
static void g_verrou(u8* v) { ++verrous; pose<u64>(v, u64(GetCurrentThreadId()) << 32); pose<u32>(v + 0x10, 1); }
static void g_libre(u8* v) { --verrous; pose<u64>(v, 0); pose<u32>(v + 0x10, 0); }
static bool refuser_montage = false; static bool g_monter(char* s, const char* p) { ++n_montages; if (refuser_montage) return false; pose<u32>(s + 0x110, u32(std::strlen(p) - 1)); monte = s; return s == prepare && !std::strcmp(s + 16, "G:/mods") && !std::strcmp(p, "common:/"); }
static u16 g_entree(void*, const char* c) { const auto p = entrees.find(c); return p == entrees.end() ? u16(0xFFFF) : p->second; }
static u32 g_h32(void*, u32 h) { return u32(fichiers[h].cle); }
static u64 g_h64(void*, u32 h) { return fichiers[h].cle; }
static u32 g_sorte(void*, u32 h) { return fichiers[h].sorte; }
static u8 g_ressource(void*, u32) { return 1; }
struct Module { const void* const* m; u32 premier, sorte; };
static void g_place(Module* m, u32* out, const u32* k) { const u64 c = lis<u64>(k + 2); if (k[0] != (m->sorte == 11 ? 3u : 4u)) ++ratees; const auto p = donnes[m->sorte].find(c); const u32 haut = (m->sorte & 0x3F) << 22; *out = p != donnes[m->sorte].end() ? haut | p->second : deja.count(c) ? haut | 7u : 0x3FFFFF; }      // comme 2226C20
static u8 g_long(Module* m) { return m->sorte != 11; }
static const void* m_module[26]; static std::map<u32, Module> modules;
static Module* g_module(u32 s) { return &modules.try_emplace(s, Module{m_module, s * 10000, s}).first->second; }
static u32* g_indice(u32 premier, u32* out, u32 local) { local &= 0x3FFFFF; *out = local == 0x3FFFFF ? 0xFFFFFFFF : premier + local; return out; }
static u32* g_donner(u32* out, u32 h) { auto& d = donnes[fichiers[h].sorte]; const u32 n = u32(d.size()) + 100; d[fichiers[h].cle] = n; *out = fichiers[h].sorte * 10000 + n; return out; }
static u64 g_temps() { return 1234; }
static void* g_texte(u64*, u32, u8, u64*) { return reinterpret_cast<void*>(0x7777); }
static int n_scripts = 0; static u64 g_script(void*) { return u64(++n_scripts); }
static void* sans_conteneur = reinterpret_cast<void*>(1); static void* g_conteneur() { return sans_conteneur; }
static void* g_alloc(void*, u32 n, u32 t) { return std::calloc(n, t); } static void g_rendre(void*, void* p) { std::free(p); }

// Vehicules et commandes
struct Ctx { u64 *a, *r; int n, z; }; static alignas(16) u8 liste[0x38], stock[0x100 * 64], fiche[0x100]; static u32 places[64]; static u8 programme[0x200], module_s[0x40], fiches_s[136 * 4], pile[0x100]; static u64 plage[3];
struct Etat { int verrou = 9, cles = 9, jamais = 9, alarme = 9, joueur = 9, volee = 9, recherchee = 9, garde = 0, pose_sol = 0, traceurs = 2; }; static Etat voiture; static int attente_modele = 3, attente_creation = 2, file_pleine = 2, demandes = 0, creations = 0; static float creee[4]; static bool existe_v = false, mauvaise = false;
static void n_ped(Ctx* c) { c->r[0] = 0x11; c->r[1] = 0x12; }
static bool est_v(Ctx* c) { return c->a[0] == 0x21 && c->a[1] == 0x22; }
static void n_existe(Ctx* c) { c->r[0] = (c->a[0] == 0x11 && c->a[1] == 0x12) || (existe_v && est_v(c)); }
static void vec(u64* r, float x, float y, float z) { std::memcpy(r, &x, 4); std::memcpy(reinterpret_cast<u8*>(r) + 4, &y, 4); std::memcpy(r + 1, &z, 4); }
static void n_place(Ctx* c) { if (est_v(c)) vec(c->r, creee[0], creee[1], creee[2]); else vec(c->r, 100, 200, 30); }
static void n_cap(Ctx* c) { const float f = 1.5707964f; std::memcpy(c->r, &f, 4); }
static void n_oui(Ctx* c) { c->r[0] = 1; }
static void n_demander(Ctx* c) { if (c->a[0] != 0x6205a908d7e7dc84) mauvaise = true; ++demandes; }
static void n_charge(Ctx* c) { c->r[0] = --attente_modele <= 0; }
static void n_modele(Ctx* c) { c->r[0] = 0x6205a908d7e7dc84; }
template <int Etat::*Q> static void n_mettre(Ctx* c) { if (c->n != 3 || !est_v(c)) mauvaise = true; voiture.*Q = int(c->a[2]); }
static void n_garder(Ctx* c) { if (c->n != 4 || !est_v(c)) mauvaise = true; voiture.garde = 1; }
static void n_sol(Ctx* c) { if (c->n != 5 || !est_v(c)) mauvaise = true; voiture.pose_sol = 1; }
static void n_piece(Ctx* c) { if (u32(c->a[2]) != 0x8C570222) mauvaise = true; c->r[0] = voiture.traceurs ? 0x8BC8BE8D : 0x1234; }
static void n_oter(Ctx* c) { if (u32(c->a[2]) != 0x8BC8BE8D) mauvaise = true; if (voiture.traceurs) --voiture.traceurs; }
static u32 g_creer(const u8* d, const void*, int* e)
{
    if (file_pleine-- > 0) { *e = 1; return 0xFFFFFFFF; } ++creations; std::memcpy(creee, d + 0x20, 16); u32* mods; std::memcpy(&mods, d + 0x68, 8); if (lis<u64>(d) != 0x6205a908d7e7dc84 || d[0x3A] != 1 || d[0x45] != 1 || mods != reinterpret_cast<const u32*>(d + 0x70) || lis<int32_t>(d + 0x1C) != -1 || lis<float>(d + 0x54) != 3.0f) mauvaise = true;
    *e = 5; places[9] = 0x20009; return 12;
}
static void g_poignee(u8* e, u64* h, int k) { if (k != 2 || e != stock + 9 * 0x100) mauvaise = true; h[0] = existe_v ? 0x21 : ~0ull; h[1] = existe_v ? 0x22 : ~0ull; }

static u64 garde_pile; static void* demarrage_factice()      // reproduit la pile du jeu au moment du demarrage
{
    u8* c = static_cast<u8*>(VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)); u8* p = c; const auto o = [&](std::initializer_list<int> l) { for (const int x : l) *p++ = u8(x); }; const auto q = [&](u64 v) { pose<u64>(p, v); p += 8; }; const u64 b = reinterpret_cast<u64>(J);
    o({0x53, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0xB8}); q(reinterpret_cast<u64>(&garde_pile)); o({0x48, 0x89, 0x20, 0x48, 0x81, 0xEC, 0, 4, 0, 0, 0x48, 0x83, 0xE4, 0xF0});
    o({0x48, 0xB8}); q(b + 0x53EBFF6); o({0x48, 0x89, 0x44, 0x24, 0x28, 0x48, 0xB8}); q(b + 0x53EBF66); o({0x48, 0x89, 0x44, 0x24, 0x68, 0x48, 0xB8}); q(b + 0x661F0); o({0x48, 0x89, 0x84, 0x24, 0xB8, 0, 0, 0, 0x48, 0xB8}); q(b + 0x53EC0D5); o({0xFF, 0xE0});
    u8* s = p; o({0x48, 0xB8}); q(reinterpret_cast<u64>(&garde_pile)); o({0x48, 0x8B, 0x20, 0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5F, 0x5E, 0x5D, 0x5B, 0xC3}); saut(0x53EBFF6, s); return c;
}
static std::string journal_chargeur() { std::ifstream f(FAUX + L"\\mods\\_chargeur\\chargeur.log", std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }
static std::string mot(const std::string& t, const char* m)      // le meme texte, dans la langue du journal
{
    std::string r = m; if (t.find("car loader ") == std::string::npos) return r;
    static const char* const M[][2] = {{"trouvee  ", "found    "}, {"2 voiture(s), 2 avec leur conduite", "2 car(s), 2 with their own handling"}, {"REFUSEE  ", "REFUSED  "}, {"2 autre(s) dossier(s)", "2 other folder(s)"}, {"PRETE    ", "READY    "}, {"extension m5_circulation.asi de BMW_M5_E60 : prete", "extension m5_circulation.asi of BMW_M5_E60: ready"},
        {"extension 1.4.2 lue", "extension 1.4.2 read"}, {"premier battement", "first tick"}, {"en place", "in place"}, {" : 0 zones, 0 textes", ": 0 zones, 0 texts"}, {"donnees de voiture retirees", "car data withdrawn"}, {"le jeu a deja lu", "the game has already read"}};
    for (const auto& x : M) if (const size_t p = r.find(x[0]); p != std::string::npos) r.replace(p, std::strlen(x[0]), x[1]);
    return r;
}
static bool contient(const std::string& t, const char* m) { return t.find(mot(t, m)) != std::string::npos; }

static LONG CALLBACK releve(EXCEPTION_POINTERS* e)      // dit ou une erreur arrive, puis laisse Windows continuer
{
    static int k = 0; const auto* x = e->ExceptionRecord; if (k++ > 6 || x->ExceptionCode < 0x80000000) return EXCEPTION_CONTINUE_SEARCH; const u64 a = reinterpret_cast<u64>(x->ExceptionAddress), j = reinterpret_cast<u64>(J); HMODULE m = nullptr; wchar_t c[300] = L"?"; const bool jeu = a >= j && a < j + 0xB06D000;
    if (!jeu && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(x->ExceptionAddress), &m)) GetModuleFileNameW(m, c, 300);
    std::printf("   erreur %08lX en %s+%llX (%ls), acces %llX\n", x->ExceptionCode, jeu ? "jeu" : "module", jeu ? a - j : a - reinterpret_cast<u64>(m), c, x->NumberParameters > 1 ? u64(x->ExceptionInformation[1]) : 0); std::fflush(stdout); return EXCEPTION_CONTINUE_SEARCH;
}

int wmain(int n, wchar_t** a)
{
    AddVectoredExceptionHandler(1, &releve);
    SetConsoleOutputCP(CP_UTF8); if (n < 4) return 2; FAUX = a[1]; REFS = std::wstring(a[3]) + L"\\"; if (n > 4) for (const wchar_t* p = a[4]; *p; ++p) mode += char(*p);
    if (!placer_jeu(a[2])) { std::puts("jeu illisible"); return 2; }
    pose<u64>(J + 0x6793900, reinterpret_cast<u64>(&l_createfile)); pose<u64>(J + 0x6793970, reinterpret_cast<u64>(&ReadFile)); pose<u64>(J + 0x6793990, reinterpret_cast<u64>(&SetFilePointerEx)); pose<u64>(J + 0x6793958, reinterpret_cast<u64>(&GetFileSizeEx)); pose<u64>(J + 0x6793FB8, reinterpret_cast<u64>(&l_dstorage));
    const Octets avant(J + 0x1000, J + 0x1000 + 99875174); const HMODULE m = porte(); if (!m) { std::puts("porte refusee"); return 2; }
    { u8 x[16]{}, y[16]{}; const auto f = reinterpret_cast<long (*)(u8*)>(reinterpret_cast<void*>(GetProcAddress(m, "UuidCreate"))); dire(f && !f(x) && !f(y) && std::memcmp(x, y, 16) && x[7] >> 4 == 4 && x[8] >> 6 == 2, "UuidCreate"); }
    size_t change = 0; for (size_t i = 0; i < avant.size(); ++i) change += avant[i] != J[0x1000 + i];
    if (mode == "sans") { dire(!change && lis<u64>(J + 0x6793900) == reinterpret_cast<u64>(&l_createfile), "sans chargeur : le jeu est intact"); return ratees; }
    if (mode == "vide") {      // le chargeur est la, mais aucune voiture
        const std::string j = journal_chargeur(); std::printf("%s", j.c_str()); void* u = nullptr; const bool usine = imp<long (*)(const GUID*, void**)>(0x6793FB8)(nullptr, &u) == 0 && u == &USINE && *static_cast<void**>(u) == static_cast<const void*>(M_USINE);
        saut(0x1FB2210, P(&g_monter)); saut(0x4E4BA80, P(&g_temps)); const auto d = reinterpret_cast<u64 (*)()>(demarrage_factice()); pose<short>(J + 0x71273B0, 2); pose<short>(J + 0x71273B2, 2); pose<short>(J + 0x71273B4, -1); d();
        dire(contient(j, "en place : 0 zones, 0 textes") && usine && !n_montages && lis<u64>(J + 0x6793970) == reinterpret_cast<u64>(&ReadFile), "aucune voiture : aucune archive touchee, aucun montage"); return ratees;
    }
    std::string t = journal_chargeur(); std::printf("%s", t.c_str()); dire(change > 0 && change <= 20, "octets de code changes", std::to_string(change));
    dire(contient(t, "trouvee  BMW_M5_E60") && contient(t, "trouvee  Essai_2") && contient(t, "2 voiture(s), 2 avec leur conduite"), "deux voitures acceptees");
    dire(contient(t, "REFUSEE  Copie_M5") && contient(t, "REFUSEE  Autre_version") && contient(t, "REFUSEE  Voiture ab") && contient(t, "REFUSEE  Fichier_absent2") && contient(t, "2 autre(s) dossier(s)"), "quatre dossiers refuses, deux ignores");

    // DirectStorage
    void *u = nullptr, *file = nullptr, *fp = nullptr, *fd = nullptr, *fa = nullptr; imp<long (*)(const GUID*, void**)>(0x6793FB8)(nullptr, &u); const auto meth = [](void* o, int i) { return reinterpret_cast<void*>(lis<u64>(lis<u8*>(o) + 8 * i)); };
    const auto ouvre = [&](const wchar_t* c, void** out) { return reinterpret_cast<long (*)(void*, const wchar_t*, const GUID*, void**)>(meth(u, 4))(u, c, nullptr, out); }; reinterpret_cast<long (*)(void*, const void*, const GUID*, void**)>(meth(u, 10))(u, nullptr, nullptr, &file); ouvre(L"G:\\packs.rpf", &fp); ouvre(L"G:\\data.rpf", &fd); ouvre(L"G:/audio.rpf", &fa);
    const auto demande = [&](void* f, u64 opt, u64 p, u32 r, void* b, u32 d) { const Requete q{opt, static_cast<u8*>(b), 0, d, 0, f, p, r, r * 2, 0, "essai"}; reinterpret_cast<void (*)(void*, const Requete*)>(meth(file, 3))(file, &q); };
    if (mode == "montage") {
        refuser_montage = true; static u64 flux[4];
        static const char COMMUN[] = "Common:\\", AUTRE[] = "platform:/"; static u8 l_dossiers[0x40]; pose(l_dossiers, AUTRE); pose<u16>(l_dossiers + 10, 10); pose(l_dossiers + 0x20, COMMUN); pose<u16>(l_dossiers + 0x28, 1); pose<u16>(l_dossiers + 0x2A, 8); pose<u32>(l_dossiers + 0x30, 2); pose<u32>(l_dossiers + 0x34, 2); pose(l_dossiers + 0x38, &flux);
        pose<u64>(J + 0x78F5EB0, reinterpret_cast<u64>(J) + 0x62FDAE0); pose<u32>(J + 0x78F5EC0, 256); pose<u32>(J + 0x78F5EC4, 2); pose(J + 0x78F5EC8, &l_dossiers); saut(0x968480, P(&g_chercher)); saut(0x165FA50, P(&g_naitre)); saut(0x28CB210, P(&g_regler)); saut(0x4B40, P(&g_verrou)); saut(0x4D9DAB0, P(&g_libre)); saut(0x1FB2210, P(&g_monter)); saut(0x4E4BA80, P(&g_temps));
        const auto d = reinterpret_cast<u64 (*)()>(demarrage_factice()); pose<short>(J + 0x71273B0, 2); pose<short>(J + 0x71273B2, 2); pose<short>(J + 0x71273B4, -1); d(); t = journal_chargeur(); std::printf("%s", t.c_str());
        Octets y(TABLE_TAILLE); const int z0 = n_zlib, m0 = n_memoire; demande(fp, 1, 177422352, 9105758, y.data(), u32(y.size()));
        dire(n_montages == 1 && !verrous && contient(t, "donnees de voiture retirees") && contient(t, "REFUSEE  BMW_M5_E60") && !contient(t, "PRETE    "), "montage refuse : toutes les voitures refusees"); dire(n_zlib == z0 + 1 && n_memoire == m0 && y != charger(REFS + L"essai_fusion.body"), "montage refuse : le jeu recoit sa propre table");
        std::printf("%s\n", ratees ? "ECHEC" : "TOUT EST BON"); std::fflush(stdout); TerminateProcess(GetCurrentProcess(), UINT(ratees));
    }
    Octets o(TABLE_TAILLE); demande(fp, 1, 177422352, 9105758, o.data(), u32(o.size())); dire(o == charger(REFS + L"essai_fusion.body") && !faute_ds, "table servie par DirectStorage");
    const Octets cond = charger(REFS + L"deux_conduite.body"), cj = charger(REFS + L"conduite_jeu.body"); Octets rc(481544304 - 473280512); { std::ifstream f(FAUX + L"\\data.rpf", std::ios::binary); f.seekg(473280512); f.read(reinterpret_cast<char*>(rc.data()), std::streamsize(rc.size())); }
    struct Bloc { u32 p, r, d; }; std::vector<Bloc> blocs; { Octets y(cj.size()); for (size_t p = 0, q = 0; q < y.size();) { size_t k = 0, l = 0; if (!decoder_zlib(&rc[p], rc.size() - p, &y[q], y.size() - q, k, l)) break; blocs.push_back({u32(p), u32(l), u32(k)}); q += k; p = (p + l + 15) & ~size_t(15); } }
    o.assign(cond.size(), 0); { size_t q = 0; for (const auto& b : blocs) { demande(fd, 1, 473280512ull + b.p, b.r, &o[q], b.d); q += b.d; } } dire(o == cond && !faute_ds, "conduite servie par DirectStorage", std::to_string(blocs.size()) + " blocs, " + std::to_string(n_memoire) + " de memoire, " + std::to_string(n_zlib) + " du jeu");
    struct Son { u64 p; u32 r, d; Octets c; }; std::vector<Son> sons; { const Octets z = charger(REFS + L"audio_zones.bin"); size_t q = 4; for (u32 i = 0; i < lis<u32>(z.data()); ++i) { Son s{lis<u64>(&z[q]), lis<u32>(&z[q + 8]), lis<u32>(&z[q + 12]), {}}; const u32 k = lis<u32>(&z[q + 16]); s.c.assign(z.begin() + ptrdiff_t(q + 20), z.begin() + ptrdiff_t(q + 20 + k)); q += 20 + k; sons.push_back(std::move(s)); } }
    // Troisieme chemin : octets lus par le jeu, puis decodage demande depuis la memoire
    { bool juste = true; const int m0 = n_memoire; Octets y; size_t q = 0; const auto demande_memoire = [&](const u8* src, u32 r, u8* b, u32 d) { const Requete k{0x400001, b, 0, d, 0, src, 0, r, r * 2, 0, "essai"}; reinterpret_cast<void (*)(void*, const Requete*)>(meth(file, 3))(file, &k); };
      for (const auto& b : blocs) { y.assign(b.d, 0); demande_memoire(&rc[b.p], (b.r + 15) & ~15u, y.data(), b.d); juste &= !std::memcmp(y.data(), &cond[q], b.d); q += b.d; } juste &= n_memoire - m0 == int(blocs.size()) && !faute_ds; dire(juste, "conduite decodee depuis la memoire"); }
    bool bon = true; const Son* brut = nullptr; for (const auto& s : sons) { if (!s.d) { brut = &s; continue; } o.assign(s.d, 0); demande(fa, 1, s.p, s.r, o.data(), s.d); bon &= o == s.c; } dire(bon && brut, "six zones de son servies par DirectStorage");
    if (brut) {
        Octets entour(brut->r + 8192); { std::ifstream f(FAUX + L"\\audio.rpf", std::ios::binary); f.seekg(std::streamoff(brut->p - 4096)); f.read(reinterpret_cast<char*>(entour.data()), std::streamsize(entour.size())); } std::memcpy(&entour[4096], brut->c.data(), brut->c.size()); const u64 d0 = brut->p - 4096; std::mt19937 g(3);
        const HANDLE h = imp<decltype(&CreateFileW)>(0x6793900)(L"G:\\audio.rpf", GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); bool ds = true, lu = true, ov = true;
        for (int i = 0; i < 300; ++i) {
            u32 p = u32(g() % entour.size()), l = 1 + u32(g() % 70000); if (i == 0) { p = 0; l = u32(entour.size()); } if (i == 1) { p = 4096; l = brut->r; } l = std::min(l, u32(entour.size()) - p); Octets b(l + 8, 0xEE);
            demande(fa, 0, d0 + p, l, b.data(), l); ds &= !std::memcmp(b.data(), &entour[p], l) && b[l] == 0xEE; std::fill(b.begin(), b.end(), u8(0xEE)); LARGE_INTEGER q; q.QuadPart = LONGLONG(d0 + p); SetFilePointerEx(h, q, nullptr, FILE_BEGIN); DWORD k = 0;
            const auto lire = imp<decltype(&ReadFile)>(0x6793970); lu &= lire(h, b.data(), l, i % 2 ? &k : &k, nullptr) && k == l && !std::memcmp(b.data(), &entour[p], l) && b[l] == 0xEE; std::fill(b.begin(), b.end(), u8(0)); OVERLAPPED x{}; x.Offset = q.LowPart; x.OffsetHigh = DWORD(q.HighPart); ov &= lire(h, b.data(), l, &k, &x) && !std::memcmp(b.data(), &entour[p], l);
        }
        dire(ds && !faute_ds, "banque de son brute par DirectStorage, 300 decoupes"); dire(lu, "banque de son brute par lecture simple"); dire(ov, "banque de son brute par lecture a une place donnee"); CloseHandle(h);
    }

    // Vrai decodeur du jeu, avec des morceaux de toutes tailles
    { saut(0xEF0050, P(&g_alloc)); saut(0xEEFDE0, P(&g_rendre)); Octets tete(8 + 8 * blocs.size()); pose<u32>(&tete[0], 8); pose<u16>(&tete[4], u16(blocs.size())); tete[7] = 2; for (size_t i = 0; i < blocs.size(); ++i) { const u32 al = (blocs[i].r + 15) & ~15u; pose<u64>(&tete[8 + 8 * i], 3ull << 62 | u64(al - blocs[i].r) << 58 | u64(al >> 4) << 32 | blocs[i].d >> 4); }
      std::mt19937 g(11); int faux = 0, tours = 0; const u64 f = cible(0x1330AA8); const u32 total = (blocs.back().p + blocs.back().r + 15) & ~15u;
      for (int essai = 0; essai < 12; ++essai) {
          alignas(16) u8 st[0x80]{}; Octets c0(0x400), c1(0x400); pose<u8*>(st + 0x38, c0.data()); pose<u8*>(st + 0x40, c1.data()); o.assign(cond.size(), 0); u64 src = 0, dst = 0; bool ok = true; const u32 ms = essai == 0 ? 65536 : essai == 1 ? 16 : essai < 6 ? 4096 : 300000, md = essai == 0 ? 65536 : essai < 4 ? 70000 : essai < 8 ? 1000 : 400000;
          for (int k = 0; dst < o.size() && k < 2000000; ++k) { u64 fin = std::min<u64>(total, (src + 16 + (essai < 2 ? ms - 16 : g() % ms) + 15) & ~15ull); u64 place = std::min<u64>(o.size() - dst, essai == 0 ? md : 1 + g() % md); pose<u8*>(st, &rc[size_t(src)]); pose<u64>(st + 8, fin - src); pose<u8*>(st + 0x18, &o[size_t(dst)]); pose<u64>(st + 0x20, place); ++tours; if (!(reinterpret_cast<u64 (*)(const u8*, u8*)>(f)(tete.data(), st) & 0xFF)) { ok = false; break; } src = lis<u64>(st + 0x10); dst = lis<u64>(st + 0x28); }
          if (!ok || o != cond) { ++faux; size_t q = 0; while (q < o.size() && o[q] == cond[q]) ++q; std::printf("   essai %d : %s, premier ecart %zu, dst %llu\n", essai, ok ? "contenu faux" : "decodeur refuse", q, dst); }
      } dire(!faux, "vrai decodeur du jeu : conduite remplacee", std::to_string(tours) + " appels"); }

    // Textes
    { u64 table = 1, trouve = 2; saut(0x37580D0, P(&g_texte)); const auto f = reinterpret_cast<u8* (*)(u64*, u32, u8, u64*)>(cible(0xC3F5FB)); const auto texte = [&](u32 k) -> std::string { u8* e = f(&table, k, 0, &trouve); if (e == reinterpret_cast<u8*>(0x7777)) return "(jeu)"; u8 r[0x40]{}; const bool q = reinterpret_cast<bool (*)(void*, int, void*)>(meth(e, 1))(e, 0, r); return q ? lis<const char*>(r + 0x18) : "(rien)"; };
      dire(texte(0x362b2422) == "M5 E60 (2005)" && table == 0xFFFFFFFEA5B67FD4 && trouve == table && texte(0x362b2423) == "M5 E60 (2005)" && (texte(0xa024b866) == "Étrier avant Brembo" || (contient(journal_chargeur(), "car loader ") && texte(0xa024b866) == "Brembo Front Caliper")) && texte(0x12345) == "(jeu)", "textes"); dire(reinterpret_cast<u8* (*)(u64*, u32, u8, u64*)>(cible(0x375D28C))(&table, 0x8a1fd847, 1, nullptr) != reinterpret_cast<u8*>(0x7777), "textes, second appel"); }

    // Demarrage : montage, fichiers, extension
    for (const char* d : {"BMW_M5_E60", "Essai_2"}) { std::ifstream f(FAUX + L"\\mods\\" + std::wstring(d, d + std::strlen(d)) + L"\\donnees\\ressources.txt"); std::string nom, h; while (f >> nom >> h) { const u32 s = nom.ends_with(".zft") ? 3 : nom.ends_with(".zmt") ? 11 : 20; entrees[std::string("common:/") + d + "/modeles/" + nom] = u16(fichiers.size()); fichiers.push_back({std::strtoull(h.c_str(), nullptr, 16), s}); if (mode == "refus" && nom == "essa2_hi.zft") deja.insert(fichiers.back().cle); } }
    m_module[2] = P(&g_place); m_module[25] = P(&g_long); static u64 flux[4]; flux[0] = reinterpret_cast<u64>(J) + 0x631CDD0; pose<u64>(J + 0x7BC7FC0, reinterpret_cast<u64>(flux)); { u8* v = J + 0x631CDD0; pose(v + 0x2A8, P(&g_entree)); pose(v + 0x2B0, P(&g_h32)); pose(v + 0x2B8, P(&g_h64)); pose(v + 0x2C0, P(&g_sorte)); pose(v + 0x308, P(&g_ressource)); }
    static const char COMMUN[] = "Common:\\", AUTRE[] = "platform:/"; static u8 l_dossiers[0x40]; pose(l_dossiers, AUTRE); pose<u16>(l_dossiers + 10, 10); pose(l_dossiers + 0x20, COMMUN); pose<u16>(l_dossiers + 0x28, 1); pose<u16>(l_dossiers + 0x2A, 8); pose<u32>(l_dossiers + 0x30, 2); pose<u32>(l_dossiers + 0x34, 2); pose(l_dossiers + 0x38, &flux);
    pose<u64>(J + 0x78F5EB0, reinterpret_cast<u64>(J) + 0x62FDAE0); pose<u32>(J + 0x78F5EC0, 256); pose<u32>(J + 0x78F5EC4, 2); pose(J + 0x78F5EC8, &l_dossiers); saut(0x968480, P(&g_chercher)); saut(0x165FA50, P(&g_naitre)); saut(0x28CB210, P(&g_regler)); saut(0x4B40, P(&g_verrou)); saut(0x4D9DAB0, P(&g_libre)); saut(0x1FB2210, P(&g_monter)); saut(0x55AEC90, P(&g_module)); saut(0x4D9EDB0, P(&g_indice)); saut(0x258E220, P(&g_donner)); saut(0x4E4BA80, P(&g_temps));
    const auto depart = reinterpret_cast<u64 (*)()>(demarrage_factice()); pose<short>(J + 0x71273B0, 2); pose<short>(J + 0x71273B2, 1); pose<short>(J + 0x71273B4, -1); depart(); dire(!n_montages, "rien avant le bon moment"); pose<short>(J + 0x71273B2, 2); depart(); depart(); t = journal_chargeur(); const size_t neuf = t.find(mot(t, "en place")); std::printf("%s", t.substr(neuf).c_str());
    size_t total = 0; for (const auto& [s, d] : donnes) total += d.size(); dire(n_montages == 1 && !verrous, "un seul montage, verrou rendu");
    if (mode == "refus") dire(total == fichiers.size() / 2 && contient(t, "PRETE    BMW_M5_E60") && contient(t, "REFUSEE  Essai_2"), "seconde voiture refusee, premiere prete"), dire(contient(t, "le jeu a deja lu"), "table deja lue : le journal le dit"); else dire(total == fichiers.size() && contient(t, "PRETE    BMW_M5_E60") && contient(t, "PRETE    Essai_2"), "fichiers donnes au jeu", std::to_string(total));
    dire(contient(t, "extension m5_circulation.asi de BMW_M5_E60 : prete") && contient(t, "extension 1.4.2 lue"), "vraie extension accueillie");

    // Battements et apparition
    { std::ifstream f(std::string(__FILE__).substr(0, std::string(__FILE__).find_last_of("\\/")) + "\\..\\source\\commandes.inc"); std::string mot; size_t k = 0; while (f >> mot) if (const size_t q = mot.find(",0x"); mot[0] == '{' && q != std::string::npos) { J[std::strtoul(mot.c_str() + q + 1, nullptr, 16)] = 0xC3; ++k; } dire(k > 6000, "commandes du jeu neutralisees", std::to_string(k));
      std::map<u64, u32> c; f.clear(); f.seekg(0); while (f >> mot) if (const size_t q = mot.find(",0x"); mot[0] == '{' && q != std::string::npos) c[std::strtoull(mot.c_str() + 1, nullptr, 16)] = std::strtoul(mot.c_str() + q + 1, nullptr, 16);
      const std::pair<u64, const void*> L[] = {{0x6471F11FF69D8A77, P(&n_ped)}, {0xD1F0E9882BD42914, P(&n_existe)}, {0x6C660BB25792A0F9, P(&n_place)}, {0x91D0AAF83DCF226A, P(&n_cap)}, {0xF848F103C6D37271, P(&n_oui)}, {0xD21824F5CAB09D98, P(&n_oui)}, {0x9DB903CF05D701C5, P(&n_demander)}, {0x622A2E49ED7C4747, P(&n_charge)}, {0x6DEF2C9A2589560C, P(&n_modele)}, {0xF7D1A79123E63D77, P(&n_garder)}, {0xFE1F80AD8D9CCCDA, P(&n_sol)},
          {0xF8A2AA2669087595, P(&n_mettre<&Etat::verrou>)}, {0xE0EF4FFB6A7C23C7, P(&n_mettre<&Etat::cles>)}, {0xEF7185CF3B34C7C6, P(&n_mettre<&Etat::jamais>)}, {0xAF1B44ADE11A2AB3, P(&n_mettre<&Etat::alarme>)}, {0x12C6863A44A5C057, P(&n_mettre<&Etat::joueur>)}, {0x200DA36593CD037E, P(&n_mettre<&Etat::volee>)}, {0x61DEA2C9752A9062, P(&n_mettre<&Etat::recherchee>)}, {0x5F92584040AFFA8B, P(&n_piece)}, {0xBAF45734DD937C4E, P(&n_oter)}};
      std::vector<std::pair<u32, int>> pris; for (const auto& [h, g] : L) { const u32 r = c[h]; if (!r) dire(false, "commande inconnue"); saut(r, g); pris.emplace_back(r, 0); } std::sort(pris.begin(), pris.end()); for (size_t q = 1; q < pris.size(); ++q) if (pris[q].first - pris[q - 1].first < 14) dire(false, "deux commandes trop proches"); }
    pose(liste, &stock); pose<u32>(liste + 8, 0x100); pose<u32>(liste + 12, 64); pose(liste + 0x28, &places); pose<u32>(liste + 0x30, 0x1FFFF); for (auto& p : places) p = 0x1FFFF; for (int i = 0; i < 64; ++i) { stock[0x100 * i + 0x30] = 2; pose(stock + 0x100 * i + 0x20, &fiche); } pose<u64>(fiche + 0x60, 0x6205a908d7e7dc84); pose(J + 0xABBE8C8, &liste); saut(0x4ABE250, P(&g_creer)); saut(0x2A6520, P(&g_poignee)); saut(0x3DE2540, P(&g_script)); saut(0xA54D90, P(&g_conteneur));
    static u8 fil[0x100]; u8* v = J + 0xA000000; pose(fil, v); pose<u32>(fil + 0x10, 1); pose(fil + 0x40, &pile); pose(fil + 0x48, &pile); pose(v + 0x20, J + 0xA000100); static const auto g_programme = +[](void*) -> void* { return programme; }; saut(0xA000100, P(g_programme)); pose<u32>(programme + 0x144, 1); pose(programme + 0x148, &plage); pose(&plage[0], &module_s); pose<u32>(&plage[2], 0); pose<u32>(reinterpret_cast<u8*>(plage) + 20, 3); pose(module_s + 0x30, &fiches_s); pose<u64>(fiches_s + 0x10, 0x50C400F33D4A0D55); pose<u64>(fiches_s + 136 + 0x10, 0x5A67CA801EB43EC7); pose<u64>(fiches_s + 272 + 0x10, 0xB160382E3F59FF92);
    const auto script = reinterpret_cast<u64 (*)(void*)>(cible(0x3DE204F)); const auto tourner = [&](int ms) { const ULONGLONG fin = GetTickCount64() + u64(ms); while (GetTickCount64() < fin) { script(fil); Sleep(2); } };
    sans_conteneur = nullptr; tourner(200); dire(n_scripts > 5 && !contient(journal_chargeur(), "premier battement"), "aucun battement sans conteneur"); sans_conteneur = reinterpret_cast<void*>(1); tourner(200); dire(contient(journal_chargeur(), "premier battement"), "battement");
    const auto appel = reinterpret_cast<int (*)(int)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"chargeur.dll"), "demander_voiture"))); int moi = -1; { std::istringstream f(journal_chargeur()); std::string l; std::vector<std::string> noms; for (const auto& e : {"Autre_version", "BMW_M5_E60"}) noms.push_back(e); moi = 1; } dire(appel && appel(moi) && !appel(99), "demande d'apparition"); tourner(1500); dire(creations == 1 && voiture.verrou == 9, "creation demandee une fois, voiture pas encore construite"); existe_v = true; tourner(600);
    dire(!mauvaise && voiture.verrou == 1 && voiture.cles == 0 && voiture.jamais == 0 && voiture.alarme == 0 && voiture.joueur == 0 && voiture.volee == 0 && voiture.recherchee == 0 && voiture.garde && voiture.pose_sol && !voiture.traceurs, "voiture ouverte, sans cle, sans alarme, pas au joueur, sans traceur"); dire(std::fabs(creee[0] - 94) < .01f && std::fabs(creee[1] - 200) < .01f && std::fabs(creee[2] - 31) < .01f, "voiture devant le joueur"); voiture.traceurs = 1; voiture.verrou = 2; tourner(5600); dire(!voiture.traceurs && voiture.verrou == 1, "traceur et verrou poses apres coup : retires");
    t = journal_chargeur(); std::printf("%s", t.substr(t.find(mot(t, "premier battement"))).c_str()); std::printf("%s\n", ratees ? "ECHEC" : "TOUT EST BON"); std::fflush(stdout); TerminateProcess(GetCurrentProcess(), UINT(ratees)); return ratees;
}
