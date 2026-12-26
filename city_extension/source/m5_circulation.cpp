// M5 circulation : le jeu choisit la BMW M5 E60 a la place d'un autre vehicule.
// Trois crochets changent le choix du modele, avant que le jeu prepare la couleur, le conducteur et la place.
// Deux crochets comptent seulement. Rien n'est touche si la version du jeu ou les octets attendus different.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>
#include <vise.hpp>
#include "crochet.hpp"

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>

namespace {

bool francais = true;
constexpr const char* TEXTES[][2] = {
#include "textes.inc"
};
const char* tr(const char* t) noexcept { if (!francais) for (const auto& x : TEXTES) if (!std::strcmp(x[0], t)) return x[1]; return t; }

using Poignee = uint64_t;
using ActionFn = void(VISE_CALL*)(void*);
using BasculeFn = void(VISE_CALL*)(void*, int32_t);
struct Menu {
    uint32_t taille; uint16_t majeur, mineur;
    vise_status_t(VISE_CALL* page)(const char*, const char*, const char*, Poignee*);
    vise_status_t(VISE_CALL* retirer_page)(Poignee);
    vise_status_t(VISE_CALL* action)(const char*, const char*, const char*, ActionFn, void*, Poignee*);
    vise_status_t(VISE_CALL* bascule)(const char*, const char*, const char*, int32_t, BasculeFn, void*, Poignee*);
    vise_status_t(VISE_CALL* retirer_ligne)(Poignee);
    vise_status_t(VISE_CALL* etat)(Poignee, int32_t);
};

// Jeu 1.0.2.1
constexpr uint32_t TAILLE = 0x0B06D000u, HORODATAGE = 0x6AF783D4u, SANS = 0x3FFFFFu;
constexpr uint64_t M5 = 0x6205A908D7E7DC84ULL;
constexpr uint64_t N_DEMANDER = 0x9DB903CF05D701C5ULL, N_CHARGE = 0x622A2E49ED7C4747ULL, N_VIDER = 0xDDC1721536129101ULL;
constexpr uint32_t R_FICHE = 0x4E929D0u, R_CHERCHER = 0xBF810u;
constexpr uint64_t N_PED = 0x6471F11FF69D8A77ULL, N_POSITION = 0x6C660BB25792A0F9ULL, N_PROCHE = 0xC9BAE7E4AD0BA2FCULL, N_DERNIER = 0xF4F4E615D069188DULL, N_EXISTE = 0xD1F0E9882BD42914ULL;
constexpr uint64_t N_VERROU = 0xF8A2AA2669087595ULL, N_CLES = 0xE0EF4FFB6A7C23C7ULL, N_ALARME = 0xAF1B44ADE11A2AB3ULL;      // portes, besoin d'une cle, alarme
constexpr uint64_t N_LIRE_VERROU = 0xB0DB962C379802EBULL, N_SOUS_CLE = 0x4ED3FB8C7EAA94AFULL, N_CLES_POSSIBLES = 0xD7975CEE62DF45D9ULL, N_MODELE = 0x6DEF2C9A2589560CULL, N_DANS = 0xE2DA35F466854298ULL;
constexpr uint64_t N_DESCENDRE = 0x295C2A6C00FD3840ULL, N_MONTER = 0xDA11EA31D6B94BA3ULL;      // une vitre, numero 0 a 3
constexpr uint32_t R_SIEGES = 0x4EB3780u, R_SIEGE_EXISTE = 0x92E5C0u, R_SIEGE = 0xEA58B0u, R_COMMANDER = 0x5AAC780u;      // table de sieges d'une voiture ; siege ; commande d'une vitre
constexpr int32_t VERROU_GARE = 7;            // etat que le jeu donne a ses voitures garees a forcer (fonction 0x9F0A80)
constexpr uint32_t R_VOITURE = 0xD35050u, R_VITRES = 0x4F1BF10u, R_OS_VITRE = 0x31E9D0u, R_ARTICULATION = 0x11756D0u, R_ANIMATION = 0x66F0D0u;      // sonde des vitres, lecture seule
constexpr uint32_t R_ACTION = 0x31C0A0u, R_FILTRE = 0x5650E0u, R_VERRE = 0x1DCF450u;      // menu du jeu : bouger une vitre, dire si une vitre peut bouger ; reparation des verres
constexpr uint32_t R_BOUGER = 0x9013E0u, R_MONTRER = 0x19B86A0u, R_CASSEE = 0x507CCA0u, R_NUMERO = 0x5652E0u, R_BRIS = 0x50BB780u, V_VITESSE = 0xABBE100u, CLE_ARTICULATION = 0xD7E01A31u;
constexpr uint32_t OS_VITRES[4] = {0xFF523403u, 0x1DBBDCCEu, 0x9D597007u, 0x8C673A77u};      // vitres 0x53 a 0x56
constexpr uint32_t R_CREER = 0x4ABE250u, SOURCE_A = 0x4A6AF64u, SOURCE_B = 0x572888u;   // creation (celle du menu VISE) ; les deux demandes de la circulation
constexpr uint32_t RETOUR_FIXE = 0x4515B7u, RETOUR_GROUPE = 0x31018B1u;   // les deux choix d'une place garee par modele impose
// Ile du debut (Key Lento, maison de Jason en -2351 ; -5522)
constexpr float ILE_X0 = -3500.f, ILE_X1 = -1700.f, ILE_Y0 = -7000.f, ILE_Y1 = -4900.f;

enum Mode { CIRCULATION, GAREES, ILE, VILLE, MODES };
const char* const CLE[MODES] = {"circulation", "garees", "ile", "ville"};
#include "carte_m5.inc"

std::atomic<bool> actif[MODES]{};
std::atomic<uint32_t> indice{SANS};           // numero de la M5 dans le jeu, SANS quand elle n'est pas chargee
std::atomic<bool> vider{false}, sauver{false};
std::atomic<int> vitres{0};                    // demande du menu : 1 descendre, 2 monter, 3 reparer
uintptr_t base = 0;

// Compteurs
std::atomic<uint32_t> c_vus[2]{}, c_mis[2]{}, c_autre[2]{};      // [0] circulation, [1] garees ; autre = genre non remplace
std::atomic<uint32_t> d_total[16]{}, d_m5[16]{};                  // demandes par genre de population
struct Source { std::atomic<uint32_t> rva{0}, n{0}, m5{0}; };
Source sources[24];

using Choix2 = uint64_t (*)(uint32_t*, uint8_t*);
using Choix3 = uint64_t (*)(uint32_t*, void*, uint8_t*);
using Poser = uint64_t (*)(uint8_t*, uint32_t);
using Demande4 = uint64_t (*)(void*, void*, uint8_t*, void*);
using Demande2 = uint64_t (*)(void*, uint8_t*);
std::atomic<void*> t_circulation{}, t_hasard{}, t_poser{}, t_demande{}, t_groupe{};

int genre(uint32_t cle)                       // 0 voiture, 2 quad, 7 moto, 8 velo ; -1 autre chose
{
    if ((cle & SANS) == SANS) return -1;
    const auto* f = reinterpret_cast<const uint8_t* (*)(uint32_t)>(base + R_FICHE)(cle);
    return f && (f[0x99] & 7) == 5 ? *reinterpret_cast<const int32_t*>(f + 0x1DC) : -1;
}
bool dans_ile(const float* p) { return p[0] >= ILE_X0 && p[0] <= ILE_X1 && p[1] >= ILE_Y0 && p[1] <= ILE_Y1; }

// Version finale : une part de M5 par zone, tenue par un credit. Chaque voiture demandee par la circulation ajoute la part
// de sa zone ; chaque M5 demandee coute 5000. Le seuil change au hasard : les M5 n'arrivent donc pas a intervalle fixe.
constexpr size_t NV = sizeof VOISINES / sizeof *VOISINES, NP = sizeof PLACES / sizeof *PLACES;
std::atomic<uint32_t> voisines[NV]{};         // numeros des berlines et coupes comparables ; 0 = pas encore connu
std::atomic<int32_t> credit{2500}, seuil{3000};
std::atomic<uint32_t> v_total{0}, v_m5{0}, hasard{0x9E3779B9u}, p_vues[(NP + 31) / 32]{}, p_neuves[(NP + 31) / 32]{};      // places servies ; places servies dont la voiture attend son verrou
std::atomic<float> p_z[NP]{};
int part(const float* p)
{
    const float x = (p[0] - G_X0) / G_PAS, y = (p[1] - G_Y0) / G_PAS;
    return x >= 0 && y >= 0 && x < G_NX && y < G_NY ? GRILLE[static_cast<int>(y) * G_NX + static_cast<int>(x)] : 0;
}
bool voisine(uint32_t cle)
{
    for (const auto& v : voisines) if (const uint32_t n = v.load(std::memory_order_relaxed); n && (n & SANS) == (cle & SANS)) return true;
    return false;
}
int place(const float* p)
{
    for (size_t i = 0; i < NP; ++i) if (const float a = p[0] - PLACES[i].x, b = p[1] - PLACES[i].y; a * a + b * b < 1.2f) return static_cast<int>(i);
    return -1;
}
void suivre_part(const float* p, bool m)
{
    v_total.fetch_add(1, std::memory_order_relaxed); int32_t c = credit.load(std::memory_order_relaxed), n;
    do { n = c + part(p) - (m ? 5000 : 0); n = n > 9000 ? 9000 : n < -20000 ? -20000 : n; } while (!credit.compare_exchange_weak(c, n, std::memory_order_relaxed));
    if (!m) return;
    v_m5.fetch_add(1, std::memory_order_relaxed);
    const uint32_t h = hasard.fetch_add(0x9E3779B9u, std::memory_order_relaxed) * 0x2545F491u;
    seuil.store(1000 + static_cast<int32_t>((h >> 8) % 6000u), std::memory_order_relaxed);
}
uint32_t remplacer_ville(uint32_t cle, uint32_t m, const float* pos, int garee)
{
    if (garee) {
        const int i = place(pos); if (i < 0 || genre(cle) != 0) return cle;
        p_z[i].store(pos[2], std::memory_order_relaxed); p_vues[i / 32].fetch_or(1u << (i % 32), std::memory_order_relaxed); p_neuves[i / 32].fetch_or(1u << (i % 32), std::memory_order_release); return m;
    }
    return voisine(cle) && part(pos) > 0 && credit.load(std::memory_order_relaxed) >= seuil.load(std::memory_order_relaxed) ? m : cle;
}

// Rend la M5 si ce choix doit changer, sinon le modele recu.
uint32_t remplacer(uint32_t cle, const float* pos, int garee)
{
    if ((cle & SANS) == SANS) return cle;                      // le jeu n'a rien choisi : on ne force rien
    const uint32_t m = indice.load(std::memory_order_acquire);
    if (m == SANS || cle == m) return cle;
    if (!actif[garee ? GAREES : CIRCULATION].load(std::memory_order_relaxed) && !(actif[ILE].load(std::memory_order_relaxed) && dans_ile(pos))) return actif[VILLE].load(std::memory_order_relaxed) ? remplacer_ville(cle, m, pos, garee) : cle;
    c_vus[garee].fetch_add(1, std::memory_order_relaxed);
    const int g = genre(cle);
    if (g == 0 || (!garee && (g == 2 || g == 7))) { c_mis[garee].fetch_add(1, std::memory_order_relaxed); return m; }
    c_autre[garee].fetch_add(1, std::memory_order_relaxed);
    return cle;
}

uint64_t choix_circulation(uint32_t* sortie, uint8_t* p)
{
    float pos[2]{*reinterpret_cast<float*>(p), *reinterpret_cast<float*>(p + 4)};
    const uint64_t r = reinterpret_cast<Choix2>(t_circulation.load(std::memory_order_acquire))(sortie, p);
    *sortie = remplacer(*sortie, pos, 0);
    return r;
}
uint64_t choix_hasard(uint32_t* sortie, void* exclus, uint8_t* p)
{
    float pos[3]{*reinterpret_cast<float*>(p), *reinterpret_cast<float*>(p + 4), *reinterpret_cast<float*>(p + 8)};
    const bool garee = *reinterpret_cast<uint32_t*>(p + 0x1310) == 2;       // 2 = vehicule gare
    const uint64_t r = reinterpret_cast<Choix3>(t_hasard.load(std::memory_order_acquire))(sortie, exclus, p);
    if (garee) *sortie = remplacer(*sortie, pos, 1);
    return r;
}
__declspec(noinline) uint64_t choix_impose(uint8_t* selection, uint32_t cle)
{
    const uintptr_t r = reinterpret_cast<uintptr_t>(_ReturnAddress()) - base;
    if (r == RETOUR_FIXE || r == RETOUR_GROUPE) cle = remplacer(cle, reinterpret_cast<const float*>(selection - 0x148 + 0x590), 1);
    return reinterpret_cast<Poser>(t_poser.load(std::memory_order_acquire))(selection, cle);
}

void compter(const uint8_t* q, uintptr_t retour)
{
    const uint32_t cle = *reinterpret_cast<const uint32_t*>(q + 0x630), pop = *reinterpret_cast<const uint32_t*>(q + 0x638) & 15u;
    const bool m = cle == indice.load(std::memory_order_relaxed) && cle != SANS; const auto r = static_cast<uint32_t>(retour - base);
    d_total[pop].fetch_add(1, std::memory_order_relaxed); if (m) d_m5[pop].fetch_add(1, std::memory_order_relaxed);
    if (r == SOURCE_A || r == SOURCE_B) suivre_part(reinterpret_cast<const float*>(q + 0x680), m);
    for (auto& s : sources) {
        uint32_t la = s.rva.load(std::memory_order_relaxed);
        if (la == 0 && s.rva.compare_exchange_strong(la, r)) la = r;
        if (la == r) { s.n.fetch_add(1, std::memory_order_relaxed); if (m) s.m5.fetch_add(1, std::memory_order_relaxed); return; }
    }
}
__declspec(noinline) uint64_t vue_demande(void* a, void* b, uint8_t* q, void* d)
{
    compter(q, reinterpret_cast<uintptr_t>(_ReturnAddress()));
    return reinterpret_cast<Demande4>(t_demande.load(std::memory_order_acquire))(a, b, q, d);
}
__declspec(noinline) uint64_t vue_groupe(void* a, uint8_t* q)
{
    compter(q, reinterpret_cast<uintptr_t>(_ReturnAddress()));
    return reinterpret_cast<Demande2>(t_groupe.load(std::memory_order_acquire))(a, q);
}

// La recherche de vehicule du jeu (commande 0xC9BAE7E4AD0BA2FC, fonction 0x4AAD3A0) lit la table de sieges sans verifier qu'elle existe.
// Une voiture lointaine, simplifiee, n'en a pas : plantage +4aad563 des deux sessions du 26/12/2026 (12:34 et 12:41). Le crochet repond
// « cette voiture ne convient pas » dans ce seul cas. Le menu VISE et les scripts du jeu sont proteges aussi.
using Convient = uint64_t (*)(uint8_t*, uint32_t, uint32_t);
using Toutes = uint64_t (*)(uint8_t*, uint32_t, uint32_t);
using Baisser = uint64_t (*)(uint8_t*, uint32_t, uint32_t, float);
std::atomic<void*> t_convient{}, t_toutes{}, t_baisser{};
std::atomic<uint32_t> m5_simples{0};         // M5 sans table de sieges vues par la recherche
const DWORD fente = TlsAlloc();      // vitres commandees par ce fil ; pas de thread_local, pour marcher avec tous les lanceurs
uint32_t c_baisser() { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(TlsGetValue(fente))); }
uint32_t modele_de(const uint8_t* v) { const auto* f = *reinterpret_cast<const uint8_t* const*>(v + 0x20); return f ? *reinterpret_cast<const uint32_t*>(f + 0x5C) & SANS : SANS; }
bool est_m5(const uint8_t* v) { const uint32_t m = indice.load(std::memory_order_acquire); return m != SANS && modele_de(v) == (m & SANS); }
uint64_t voiture_convient(uint8_t* v, uint32_t modele, uint32_t drapeaux)
{
    if (v && !reinterpret_cast<const void* (*)(uint32_t)>(base + R_SIEGES)(*reinterpret_cast<const uint32_t*>(v + 0x9C))) { if (est_m5(v)) m5_simples.fetch_add(1, std::memory_order_relaxed); return 0; }
    return reinterpret_cast<Convient>(t_convient.load(std::memory_order_acquire))(v, modele, drapeaux);
}
// Suivi des demandes de vitres de la voiture du joueur : qui demande, et quoi. Le journal s'ecrit plus tard, dans le battement.
struct Trace { uint32_t quoi, a, b; uintptr_t pile[7]; };
constexpr uint32_t NT = 128; Trace traces[NT]; std::atomic<bool> t_ecrite[NT]{}; std::atomic<uint32_t> n_traces{0}; std::atomic<const void*> v_joueur{}, c_joueur{}; std::atomic<bool> commander{false};
__declspec(noinline) void tracer(uint32_t quoi, uint32_t a, uint32_t b)
{
    const uint32_t i = n_traces.fetch_add(1, std::memory_order_relaxed); if (i >= NT) { n_traces.store(NT, std::memory_order_relaxed); return; }
    Trace x{quoi, a, b, {}}; void* p[7]{}; __try { (void)RtlCaptureStackBackTrace(2, 7, p, nullptr); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    for (int k = 0; k < 7; ++k) { const auto r = reinterpret_cast<uintptr_t>(p[k]) - base; x.pile[k] = r < TAILLE ? r : 0; } traces[i] = x; t_ecrite[i].store(true, std::memory_order_release);
}
__declspec(noinline) uint64_t vitre_baisser(uint8_t* c, uint32_t fenetre, uint32_t x, float vitesse)
{
    TlsSetValue(fente, reinterpret_cast<void*>(static_cast<uintptr_t>(c_baisser() + 1u))); if (c && c == c_joueur.load(std::memory_order_relaxed)) tracer(0, fenetre, 0);
    return reinterpret_cast<Baisser>(t_baisser.load(std::memory_order_acquire))(c, fenetre, x, vitesse);
}
// Demande « toutes les vitres ». Le jeu passe par la table des sieges. Si aucune vitre de la M5 n'a bouge, l'extension commande les quatre vitres une par une.
__declspec(noinline) uint64_t vitres_toutes(uint8_t* v, uint32_t haut, uint32_t direct)
{
    if (v && v == v_joueur.load(std::memory_order_relaxed)) tracer(1, haut & 1, direct & 1);
    const uint32_t avant = c_baisser(); const uint64_t r = reinterpret_cast<Toutes>(t_toutes.load(std::memory_order_acquire))(v, haut, direct);
    if (!v || !commander.load(std::memory_order_relaxed) || !est_m5(v) || (!(haut & 1) && c_baisser() != avant)) return r;
    for (int i = 0; i < 4; ++i) reinterpret_cast<void (*)(uint8_t*, uint32_t, int, uint32_t)>(base + R_COMMANDER)(v, haut, i, direct);
    return r;
}

// Menu du jeu (commande d'une piece : cle = os + 0xD7E01A31). Le jeu demande d'abord si la vitre peut bouger, puis il la bouge. Quand une personne est
// assise a cette place, il attend un geste de cette personne et la vitre de la M5 ne part jamais. L'extension bouge la vitre elle-meme, avec la fonction et la
// vitesse du jeu. Une vitre cassee ne bouge pas.
using Action = uint64_t (*)(uint8_t*, uint64_t, const float*);
using Filtre = uint64_t (*)(uint8_t*, uint64_t);
using Verre = uint64_t (*)(uint8_t*);
std::atomic<void*> t_action{}, t_filtre{}, t_verre{};
int vitre_de(uint64_t cle) { if (cle >> 32 == CLE_ARTICULATION) for (int i = 0; i < 4; ++i) if (static_cast<uint32_t>(cle) == OS_VITRES[i]) return i; return -1; }
uint8_t* voiture_de(const uint8_t* c) { return reinterpret_cast<uint8_t*>(*reinterpret_cast<const uintptr_t*>(c + 8) & ~uintptr_t{15}); }
uint32_t id_de(const uint8_t* v) { return *reinterpret_cast<const uint32_t*>(v + 0x9C); }
uint8_t* articulation(uint32_t id, int i) { return reinterpret_cast<uint8_t* (*)(uint32_t, uint32_t)>(base + R_ARTICULATION)(id, OS_VITRES[i]); }
bool cassee(uint32_t id, int i) { return reinterpret_cast<uint8_t (*)(uint32_t, uint32_t)>(base + R_CASSEE)(id, reinterpret_cast<uint32_t (*)(uint32_t)>(base + R_NUMERO)(OS_VITRES[i])) & 1; }
float vitesse_du_jeu() { const float v = *reinterpret_cast<const float*>(base + V_VITESSE); return v > .05f && v < 20.f ? v : .8f; }
// Rend la vitre visible : le jeu cache l'os d'une vitre descendue ou brisee. Meme numero d'os et meme temoin que sa fonction 0x16319E0.
void montrer(uint8_t* v, uint8_t* c, int i)
{
    const auto* f = *reinterpret_cast<const uint8_t* const*>(v + 0x20); const auto* m = f ? *reinterpret_cast<const uint8_t* const*>(f + 0xF8) : nullptr; const auto* n = m ? *reinterpret_cast<const int16_t* const*>(m) : nullptr;
    const int16_t os = n ? n[0x53 + i] : static_cast<int16_t>(-1); if (os < 0) return;
    void* s = (*reinterpret_cast<void* (***)(void*)>(v))[0xA0 / 8](v); if (!s) return;
    reinterpret_cast<void (*)(void*, int)>(base + R_MONTRER)(s, os); c[0x542 - 0x53 - i] = 0;
}
__declspec(noinline) uint64_t action_vitre(uint8_t* c, uint64_t cle, const float* valeur)
{
    const int i = vitre_de(cle); float v = 0; if (i >= 0) v = reinterpret_cast<const uint32_t*>(valeur)[1] ? 0.f : valeur[0];      // autre genre de valeur : zero, comme le jeu
    const uint64_t r = reinterpret_cast<Action>(t_action.load(std::memory_order_acquire))(c, cle, valeur);
    if (i < 0) return r;
    uint8_t* a = voiture_de(c); if (!a || !est_m5(a)) return r;
    v = v >= 0.f ? v > 1.f ? 1.f : v : 0.f; const uint32_t id = id_de(a); uint8_t* j = articulation(id, i); const bool k = cassee(id, i); const float but = j ? *reinterpret_cast<const float*>(j + 0xF4) : -1.f; const bool reste = j && !k && std::fabs(but - v) > .01f;
    if (reste) reinterpret_cast<void (*)(void*, float, float)>(base + R_BOUGER)(j, v, vitesse_du_jeu());
    tracer(2, 0x53u + i, static_cast<uint32_t>(v * 100.f + .5f) | (j ? 0x100u : 0u) | (k ? 0x200u : 0u) | (reste ? 0x400u : 0u)); return r;
}
__declspec(noinline) uint64_t filtre_vitre(uint8_t* c, uint64_t cle)
{
    const uint64_t r = reinterpret_cast<Filtre>(t_filtre.load(std::memory_order_acquire))(c, cle); const int i = vitre_de(cle); if (i < 0) return r;
    uint8_t* a = voiture_de(c); if (!a || !est_m5(a)) return r;
    const uint32_t id = id_de(a); const bool oui = articulation(id, i) && !cassee(id, i); static std::atomic<uint32_t> dit{0}; const uint32_t bit = 1u << (i * 4 + (r & 1) * 2 + (oui ? 1 : 0));
    if (!(dit.fetch_or(bit, std::memory_order_relaxed) & bit)) tracer(3, 0x53u + i, static_cast<uint32_t>(r & 1) | (oui ? 2u : 0u));
    return oui ? 1 : r;
}
// Reparation : le jeu rend visibles seulement les verres qu'il compte comme brises. L'extension rend visibles les quatre vitres et les remonte.
__declspec(noinline) uint64_t verres_repares(uint8_t* v)
{
    const uint64_t r = reinterpret_cast<Verre>(t_verre.load(std::memory_order_acquire))(v); if (!v || !est_m5(v)) return r;
    const uint32_t id = id_de(v); auto* c = reinterpret_cast<uint8_t* (*)(uint32_t)>(base + R_VITRES)(id); if (!c) return r;
    uint32_t etat = 0; for (int i = 0; i < 4; ++i) {
        uint8_t* j = articulation(id, i); const bool k = cassee(id, i); etat |= (c[0x542 - 0x53 - i] ? 1u : 0u) << i | (k ? 0x10u : 0u) << i | (j && *reinterpret_cast<const float*>(j + 0xF4) > .01f ? 0x100u : 0u) << i;
        if (k) continue;
        montrer(v, c, i); if (j) reinterpret_cast<void (*)(void*, float, float)>(base + R_BOUGER)(j, 0.f, vitesse_du_jeu());
    }
    tracer(4, id, etat); return r;
}

struct Crochet { const char* nom; uint32_t rva; void* detour; std::atomic<void*>* suite; uint8_t deplace; std::array<uint8_t, 20> octets; };
const Crochet CROCHETS[] = {
    {"choix de la circulation", 0x950480u, reinterpret_cast<void*>(&choix_circulation), &t_circulation, 8, {0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x58,0x48,0x89,0xD7,0x48,0x8D,0xB2,0x30,0x13,0x00,0x00,0x8B,0x05}},
    {"choix au hasard", 0x52AF620u, reinterpret_cast<void*>(&choix_hasard), &t_hasard, 6, {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0xB8,0xC8,0x23,0x00,0x00,0xE8,0x0A,0x7B}},
    {"choix impose", 0x52AEEF0u, reinterpret_cast<void*>(&choix_impose), &t_poser, 6, {0x8B,0x81,0x68,0x01,0x00,0x00,0xF7,0xD0,0xA9,0xFF,0xFF,0x3F,0x00,0x75,0x20,0x89,0x91,0x68,0x01,0x00}},
    {"compteur des demandes", 0x7920B0u, reinterpret_cast<void*>(&vue_demande), &t_demande, 7, {0x48,0x81,0xEC,0x88,0x00,0x00,0x00,0xC4,0xC1,0x7C,0x10,0x01,0x4C,0x8D,0x4C,0x24,0x60,0xC4,0xC1,0x7C}},
    {"compteur des demandes groupees", 0x12B9DE0u, reinterpret_cast<void*>(&vue_groupe), &t_groupe, 6, {0x56,0x57,0x48,0x83,0xEC,0x28,0x48,0x89,0xCF,0x0F,0xB7,0x09,0x48,0x89,0xD6,0x48,0x8B,0x57,0x08,0xE8}},
    {"recherche d'une voiture", 0x4AAD3A0u, reinterpret_cast<void*>(&voiture_convient), &t_convient, 6, {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x78,0x0F,0xB6,0x81,0xFA}},
    {"toutes les vitres", 0x576A6C0u, reinterpret_cast<void*>(&vitres_toutes), &t_toutes, 6, {0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x30,0xC5,0xF8,0x29,0x74,0x24,0x20}},
    {"une vitre", 0x4579F0u, reinterpret_cast<void*>(&vitre_baisser), &t_baisser, 5, {0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x68,0xC5,0xF8,0x29,0x74,0x24,0x50,0x48,0x8B}},
    {"menu : bouger une vitre", R_ACTION, reinterpret_cast<void*>(&action_vitre), &t_action, 6, {0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x53,0x48,0x83,0xEC,0x48,0xC5,0xF8,0x29,0x74,0x24,0x30,0x48}},
    {"menu : vitre permise", R_FILTRE, reinterpret_cast<void*>(&filtre_vitre), &t_filtre, 5, {0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xEC,0x28,0x48,0x89,0xD6,0x48,0x89,0xCF,0x89,0xF1,0xE8,0xEA,0x01}},
    {"reparation des verres", R_VERRE, reinterpret_cast<void*>(&verres_repares), &t_verre, 6, {0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x30,0xC5,0xF8,0x29,0x74,0x24,0x20}},
};
constexpr size_t NB = sizeof CROCHETS / sizeof *CROCHETS;
vise::core::NearHook poses[NB];

struct Visite { bool presente = false, creee = false; int attente = 0; };
struct Ligne { int quoi; Poignee h; int32_t etat; };
struct Etat {
    vise::Host hote{nullptr}; vise_handle_t battement{};
    bool essaye = false, pret = false, demande = false, gardee = false, charge = false, page = false;
    double attente = 0, relance = 0, bilan = 0; uint32_t dernier = 0; Poignee h_page = 0; double seconde = 0; Visite visite; bool creation = false, sonde = false; vise::NativeHandle gardees[NP]{}, proche{}; uint8_t essais[NP]{}; double lecture = 0; int lignes_vitres = 0, lignes_verrous = 0;
    Ligne lignes[MODES + 4]{{VILLE, 0, 0}, {CIRCULATION, 0, 0}, {GAREES, 0, 0}, {ILE, 0, 0}, {MODES, 0, 0}, {MODES + 1, 0, 0}, {MODES + 2, 0, 0}, {MODES + 3, 0, 0}}; uint32_t lus = 0; vise::NativeHandle miennes[8]{}; uint32_t n_miennes = 0;
};
Etat g;

std::wstring a_cote(const wchar_t* nom)
{
    HMODULE m = nullptr; wchar_t p[1024]{};
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&a_cote), &m);
    GetModuleFileNameW(m, p, 1023); const std::wstring s(p); return s.substr(0, s.find_last_of(L"\\/") + 1) + nom;
}
void journal(const std::string& t, vise_log_level_t n = VISE_LOG_INFO)
{
    g.hote.log(n, "[m5-circulation] " + t);
    SYSTEMTIME h; GetLocalTime(&h); char d[16]; std::snprintf(d, sizeof d, "%02u:%02u:%02u ", h.wHour, h.wMinute, h.wSecond);
    std::ofstream f(a_cote(L"m5_circulation.log"), std::ios::binary | std::ios::app); f << d << t << "\r\n";
}
// Le journal garde les sessions precedentes : apres un plantage, un nouveau lancement ne doit pas effacer la preuve.
void ouvrir_journal()
{
    const std::wstring f = a_cote(L"m5_circulation.log"); WIN32_FILE_ATTRIBUTE_DATA d{};
    if (GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &d) && (d.nFileSizeHigh || d.nFileSizeLow > 400000)) MoveFileExW(f.c_str(), a_cote(L"m5_circulation_ancien.log").c_str(), MOVEFILE_REPLACE_EXISTING);
    SYSTEMTIME h; GetLocalTime(&h); char t[64]; std::snprintf(t, sizeof t, tr("===== %04u-%02u-%02u, processus %lu"), h.wYear, h.wMonth, h.wDay, GetCurrentProcessId());
    std::ofstream o(f, std::ios::binary | std::ios::app); o << t << "\r\n";
}
// Langue : celle du chargeur (mods\_chargeur\chargeur.ini), sinon celle de Windows.
void choisir_langue()
{
    std::ifstream f(a_cote(L"..\\..\\_chargeur\\chargeur.ini"), std::ios::binary); std::string l, v;
    while (std::getline(f, l)) { while (!l.empty() && static_cast<unsigned char>(l.back()) <= 32) l.pop_back(); if (l.rfind("langue", 0) == 0) if (const size_t e = l.find('='); e != std::string::npos) { v = l.substr(e + 1); while (!v.empty() && static_cast<unsigned char>(v[0]) <= 32) v.erase(0, 1); } }
    francais = v == "fr" || (v != "en" && PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH);
}
void lire_reglages()
{
    actif[VILLE] = true;                                        // version finale par defaut
    std::ifstream f(a_cote(L"m5_circulation.ini"), std::ios::binary); std::string l;
    while (std::getline(f, l)) for (int i = 0; i < MODES; ++i) if (l.rfind(std::string(CLE[i]) + "=", 0) == 0) actif[i] = l[std::string(CLE[i]).size() + 1] == '1';
}
void ecrire_reglages()
{
    std::ofstream f(a_cote(L"m5_circulation.ini"), std::ios::binary | std::ios::trunc);
    for (int i = 0; i < MODES; ++i) f << CLE[i] << '=' << (actif[i] ? 1 : 0) << "\r\n";
}

bool lire(uintptr_t a, void* vers, size_t n) { SIZE_T lu = 0; return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(a), vers, n, &lu) && lu == n; }
bool est_le_jeu(uintptr_t a)
{
    IMAGE_DOS_HEADER d{}; IMAGE_NT_HEADERS64 n{};
    return lire(a, &d, sizeof d) && d.e_magic == IMAGE_DOS_SIGNATURE && d.e_lfanew > 0 && d.e_lfanew <= 0x1000 && lire(a + static_cast<uintptr_t>(d.e_lfanew), &n, sizeof n)
        && n.Signature == IMAGE_NT_SIGNATURE && n.OptionalHeader.SizeOfImage == TAILLE && n.FileHeader.TimeDateStamp == HORODATAGE;
}
uintptr_t trouver_le_jeu()
{
    uintptr_t c = 0x10000; MEMORY_BASIC_INFORMATION m{};
    while (VirtualQuery(reinterpret_cast<const void*>(c), &m, sizeof m)) {
        const auto b = reinterpret_cast<uintptr_t>(m.BaseAddress), s = b + m.RegionSize;
        if (m.State == MEM_COMMIT && m.AllocationBase == m.BaseAddress && !(m.Protect & (PAGE_GUARD | PAGE_NOACCESS)) && est_le_jeu(b)) return b;
        if (s <= c) break;
        c = s;
    }
    return 0;
}
// Controle les onze fonctions, et celles qu'elles appellent, avant de poser le premier crochet : tout ou rien.
bool installer()
{
    base = trouver_le_jeu();
    if (!base) { journal(tr("version du jeu non reconnue : rien n'est change"), VISE_LOG_ERROR); return false; }
    for (const auto& c : CROCHETS) {
        std::array<uint8_t, 20> la{};
        if (!lire(base + c.rva, la.data(), la.size()) || la != c.octets) { journal(std::string(tr("code different (")) + tr(c.nom) + tr(") : rien n'est change"), VISE_LOG_ERROR); return false; }
    }
    { static constexpr std::array<uint8_t, 16> sieges = {0xB8,0x11,0x05,0x00,0x00,0x48,0x8D,0x15,0x24,0xBC,0xD0,0x05,0xC4,0xE2,0x78,0xF7}; std::array<uint8_t, 16> o{};
      if (!lire(base + R_SIEGES, o.data(), o.size()) || o != sieges) { journal(tr("code different (table de sieges) : rien n'est change"), VISE_LOG_ERROR); return false; } }
    static constexpr struct { uint32_t rva; std::array<uint8_t, 16> octets; } APPELEES[] = {      // fonctions du jeu que les crochets des vitres appellent
        {R_ARTICULATION, {0x56,0x48,0x83,0xEC,0x20,0xE8,0x36,0x00,0x00,0x00,0x48,0x85,0xC0,0x74,0x22,0x4C}},
        {R_VITRES, {0x89,0xC8,0x25,0x00,0x00,0x3E,0x00,0x3D,0x00,0x00,0x04,0x00,0x75,0x23,0x81,0xE1}},
        {R_BOUGER, {0x56,0x48,0x83,0xEC,0x20,0xC5,0xFA,0x10,0x81,0xF4,0x00,0x00,0x00,0xC5,0xF8,0x2E}},
        {R_MONTRER, {0x56,0x57,0x53,0x48,0x83,0xEC,0x30,0x48,0x63,0x81,0xD8,0x01,0x00,0x00,0x48,0x89}},
        {R_CASSEE, {0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x89,0xD6,0x89,0xCB,0xE8,0xE0,0x8C,0xDA,0xFF}},
        {R_NUMERO, {0xB8,0xFF,0xFF,0xFF,0xFF,0x81,0xF9,0x02,0x34,0x52,0xFF,0x7E,0x17,0x81,0xF9,0x03}},
        {R_BRIS, {0xB8,0x11,0x05,0x00,0x00,0x48,0x8D,0x15,0x24,0x3C,0xB0,0x05,0xC4,0xE2,0x78,0xF7}}};
    for (const auto& x : APPELEES) { std::array<uint8_t, 16> o{}; if (!lire(base + x.rva, o.data(), o.size()) || o != x.octets) { char t[80]; std::snprintf(t, sizeof t, tr("code different (fonction %x) : rien n'est change"), x.rva); journal(t, VISE_LOG_ERROR); return false; } }
    for (size_t i = 0; i < NB; ++i) {
        const auto& c = CROCHETS[i]; std::string e;
        if (!poses[i].install(reinterpret_cast<void*>(base + c.rva), c.detour, nullptr, c.octets, c.deplace, &e, c.suite)) {
            journal(std::string(tr("crochet refuse (")) + tr(c.nom) + ") : " + e, VISE_LOG_ERROR);
            for (size_t k = i; k-- > 0;) (void)poses[k].uninstall();
            return false;
        }
    }
    static constexpr std::array<uint8_t, 20> creer = {0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xEC,0x68,0x08,0x00,0x00,0xC5,0x78,0x29,0xBC,0x24,0x50,0x08,0x00};
    std::array<uint8_t, 20> la{}; g.creation = lire(base + R_CREER, la.data(), la.size()) && la == creer;
    static constexpr struct { uint32_t rva; std::array<uint8_t, 16> octets; } LUES[] = {
        {R_VOITURE, {0x56,0x48,0x83,0xEC,0x20,0xE8,0x76,0x22,0x70,0xFF,0x48,0x85,0xC0,0x74,0x1E,0x48}}, {R_VITRES, {0x89,0xC8,0x25,0x00,0x00,0x3E,0x00,0x3D,0x00,0x00,0x04,0x00,0x75,0x23,0x81,0xE1}},
        {R_OS_VITRE, {0x83,0xC1,0xAD,0x31,0xC0,0x83,0xF9,0x03,0x77,0x0C,0x89,0xC8,0x48,0x8D,0x15,0x0D}}, {R_ARTICULATION, {0x56,0x48,0x83,0xEC,0x20,0xE8,0x36,0x00,0x00,0x00,0x48,0x85,0xC0,0x74,0x22,0x4C}},
        {R_ANIMATION, {0x89,0xC8,0x25,0x00,0x00,0x3E,0x00,0x3D,0x00,0x00,0x04,0x00,0x75,0x3A,0x81,0xE1}}, {R_SIEGE_EXISTE, {0x48,0x83,0xE1,0xF0,0xE9,0x07,0x00,0x00,0x00,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC}},
        {R_SIEGE, {0x48,0x83,0xEC,0x28,0xE8,0xA7,0x02,0x03,0x04,0x48,0x85,0xC0,0x74,0x09,0x48,0x8B}}, {R_COMMANDER, {0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x48,0x85,0xC9,0x74,0x4C,0x8B,0x89,0x9C,0x00}}};
    g.sonde = true; for (const auto& x : LUES) { std::array<uint8_t, 16> o{}; if (!lire(base + x.rva, o.data(), o.size()) || o != x.octets) g.sonde = false; }
    commander = g.sonde;
    journal(g.creation ? tr("onze crochets poses") : tr("onze crochets poses, creation de secours absente")); if (!g.sonde) journal(tr("sonde des vitres absente"), VISE_LOG_WARN); return true;
}

uint64_t natif(uint64_t f, bool avec_modele, bool& ok)
{
    vise::NativeCall c; if (avec_modele) c.push_u64(M5);
    ok = g.hote.invoke_native(f, c) == VISE_OK; return c.return_u64();
}

const Menu* menu()
{
    const HMODULE m = GetModuleHandleW(L"vise-menu.asi"); if (!m) return nullptr;
    const auto f = reinterpret_cast<const Menu*(VISE_CALL*)()>(reinterpret_cast<void*>(GetProcAddress(m, "vise_menu_get_ext_v1")));
    const Menu* t = f ? f() : nullptr;
    return t && t->taille >= sizeof(Menu) && t->majeur == 1 ? t : nullptr;
}
void VISE_CALL sur_bascule(void* u, int32_t e) { actif[static_cast<Ligne*>(u)->quoi] = e != 0; sauver = true; }
void VISE_CALL sur_vider(void*) { vider = true; }
void VISE_CALL sur_vitres(void* u) { vitres = static_cast<Ligne*>(u)->quoi - MODES; }
void afficher(const Menu& m)
{
    const char* p = "m5_circulation"; g.page = true;
    if (m.page(p, tr("M5 dans la ville"), tr("Le jeu prend la BMW M5 à la place des autres voitures."), &g.h_page) != VISE_OK) { journal(tr("le menu a refuse la page"), VISE_LOG_WARN); return; }
    static const char* const NOMS[MODES] = {"Version finale : M5 rares et bien placées", "Test 1 : circulation", "Test 2 : voitures garées", "Test 3 : île du début seulement"};
    static const char* const AIDES[MODES] = {"Des M5 dans les quartiers qui conviennent, quelques M5 garées, et une M5 toujours présente chez Southside Ubermacht. Désactivez les trois tests.", "Toutes les voitures conduites par les passants deviennent des M5.", "Toutes les voitures garées deviennent des M5.", "Sur Key Lento : circulation et voitures garées. Désactivez les tests 1 et 2 pour le voir seul."};
    for (int i = 0; i < MODES; ++i) { g.lignes[i].etat = actif[g.lignes[i].quoi]; m.bascule(p, tr(NOMS[i]), tr(AIDES[i]), g.lignes[i].etat, &sur_bascule, &g.lignes[i], &g.lignes[i].h); }
    m.action(p, tr("Renouveler les voitures autour de moi"), tr("Retire les voitures présentes. Le jeu en crée de nouvelles."), &sur_vider, &g.lignes[MODES], &g.lignes[MODES].h);
    m.action(p, tr("Descendre les vitres de ma voiture"), tr("Les quatre vitres. Il faut être dans la voiture."), &sur_vitres, &g.lignes[MODES + 1], &g.lignes[MODES + 1].h);
    m.action(p, tr("Monter les vitres de ma voiture"), tr("Les quatre vitres. Il faut être dans la voiture."), &sur_vitres, &g.lignes[MODES + 2], &g.lignes[MODES + 2].h);
    m.action(p, tr("Réparer les vitres de ma M5"), tr("Remet et remonte les quatre vitres. Il faut être dans la M5."), &sur_vitres, &g.lignes[MODES + 3], &g.lignes[MODES + 3].h);
}

void bilan()
{
    uint32_t somme = 0; for (const auto& x : d_total) somme += x.load(); for (const auto& x : c_vus) somme += x.load();
    if (somme == g.dernier) return;
    g.dernier = somme; char t[200];
    std::snprintf(t, sizeof t, tr("circulation : %u choix, %u M5, %u laisses | garees : %u choix, %u M5, %u laisses"), c_vus[0].load(), c_mis[0].load(), c_autre[0].load(), c_vus[1].load(), c_mis[1].load(), c_autre[1].load());
    journal(t); std::string l = tr("demandes par genre :");
    for (int i = 0; i < 16; ++i) if (const auto n = d_total[i].load()) l += " " + std::to_string(i) + "=" + std::to_string(d_m5[i].load()) + "/" + std::to_string(n);
    l += tr(" | par source :");
    for (const auto& s : sources) if (const auto r = s.rva.load()) { std::snprintf(t, sizeof t, " %x=%u/%u", r, s.m5.load(), s.n.load()); l += t; }
    journal(l);
    if (actif[VILLE]) {
        int n = 0; for (const auto& x : p_vues) n += static_cast<int>(__popcnt(x.load()));
        std::snprintf(t, sizeof t, tr("ville : %u M5 sur %u voitures de circulation, credit %d, seuil %d, places garees servies %d sur %d"), v_m5.load(), v_total.load(), credit.load(), seuil.load(), n, static_cast<int>(NP)); journal(t);
    }
}

// Endroit fixe. Le jeu y pose la M5 lui-meme (premiere place de la liste). S'il ne le fait pas en dix secondes, l'extension la cree,
// une fois par visite, quand le joueur est entre 35 et 120 m. Demande et drapeaux : ceux du menu VISE (scarlett_runtime.cpp, MIT).
struct alignas(16) Demande {
    uint64_t modele; uint32_t hasard, r0; void* variation; uint32_t variation_nom; int32_t region; float position[4]; float cap, sol; uint8_t drapeaux[0x18];
    float reglage, rayon; uint64_t r1; uint32_t mods_max, mods_n; uint32_t* mods; uint32_t mods_ici[9], r2[3]; float rotation[4]; uint32_t script; int32_t source; float autre; uint32_t r3;
};
static_assert(sizeof(Demande) == 0xC0 && offsetof(Demande, position) == 0x20 && offsetof(Demande, mods) == 0x68 && offsetof(Demande, autre) == 0xB8);
uint32_t creer_protege(Demande* d, int* etat) noexcept
{
    alignas(16) uintptr_t vide[12]{};
    __try { return reinterpret_cast<uint32_t (*)(Demande*, const void*, int*)>(base + R_CREER)(d, vide, etat); }
    __except (EXCEPTION_EXECUTE_HANDLER) { *etat = -1; return 0xFFFFFFFFu; }
}
bool position(uint64_t qui, vise::Vec3& v)      // place d'un personnage ou d'un vehicule rendu par une commande du jeu
{
    vise::NativeCall a; if (g.hote.invoke_native(qui, a) != VISE_OK) return false;
    const auto h = a.return_handle(); if (!h.valid()) return false;
    vise::NativeCall e; e.push_handle(h); if (g.hote.invoke_native(N_EXISTE, e) != VISE_OK || !e.return_bool()) return false;
    vise::NativeCall b; b.push_handle(h); b.push_bool(true); if (g.hote.invoke_native(N_POSITION, b) != VISE_OK) return false;
    v = b.return_vec3(); return true;
}
bool meme(const vise::NativeHandle& a, const vise::NativeHandle& b) { return a.lo == b.lo && a.hi == b.hi; }
vise::NativeHandle demander(uint64_t f) { vise::NativeCall c; return g.hote.invoke_native(f, c) == VISE_OK ? c.return_handle() : vise::NativeHandle{}; }
int32_t interroger(uint64_t f, const vise::NativeHandle& h) { vise::NativeCall c; c.push_handle(h); return g.hote.invoke_native(f, c) == VISE_OK ? c.return_i32() : -1; }
vise::NativeHandle m5_proche(const vise::Vec3& ou, float rayon, uint64_t modele = M5)
{
    vise::NativeCall c; c.push_vec3(ou); c.push_f32(rayon); c.push_u64(modele); c.push_i32(70); return g.hote.invoke_native(N_PROCHE, c) == VISE_OK ? c.return_handle() : vise::NativeHandle{};
}
// Les huit dernieres voitures du joueur. Une M5 deja prise ne se referme pas.
bool mienne(const vise::NativeHandle& h) { for (const auto& x : g.miennes) if (x.valid() && meme(x, h)) return true; return false; }
void retenir_mienne() { const auto h = demander(N_DERNIER); if (h.valid() && !mienne(h)) g.miennes[g.n_miennes++ % std::size(g.miennes)] = h; }
// Meme recherche, qui dit aussi si une M5 simplifiee est la : presente, mais sans table de sieges, donc sans verrou possible pour l'instant.
vise::NativeHandle m5_ou_simple(const vise::Vec3& ou, float rayon, bool& simple)
{
    const uint32_t avant = m5_simples.load(); const auto h = m5_proche(ou, rayon); simple = !h.valid() && m5_simples.load() != avant; return h;
}
// Une M5 posee sur la carte est fermee, avec alarme, et elle demande une cle. Le jeu fait la meme chose sur ses voitures garees, apres leur creation :
// aucune fiche de voiture ne porte ces reglages. Une seule fois par voiture ; jamais sur la derniere voiture du joueur.
void proteger(const vise::NativeHandle& h, size_t i)
{
    if (meme(g.gardees[i], h)) return;
    g.gardees[i] = h; char t[200];
    if (mienne(h)) { std::snprintf(t, sizeof t, tr("place %u : la M5 est celle du joueur, aucun verrou"), static_cast<unsigned>(i)); journal(t); return; }
    const int32_t avant = interroger(N_LIRE_VERROU, h);
    vise::NativeCall a; a.push_handle(h); a.push_i32(VERROU_GARE); const bool x = g.hote.invoke_native(N_VERROU, a) == VISE_OK;
    vise::NativeCall b; b.push_handle(h); b.push_bool(true); const bool y = g.hote.invoke_native(N_CLES, b) == VISE_OK;
    vise::NativeCall c; c.push_handle(h); c.push_bool(true); const bool z = g.hote.invoke_native(N_ALARME, c) == VISE_OK;
    std::snprintf(t, sizeof t, tr("place %u : M5 fermee, verrou %d -> %d, sous cle %d, cles possibles %d, commandes %d%d%d"), static_cast<unsigned>(i), avant, interroger(N_LIRE_VERROU, h), interroger(N_SOUS_CLE, h), interroger(N_CLES_POSSIBLES, h), x, y, z); journal(t);
}
// Une place servie attend sa voiture seulement quand le joueur est a moins de 100 m, trois minutes au plus. Au-dela de 150 m, le jeu peut
// simplifier la voiture et perdre son verrou : la place est alors a refaire.
void fermer_garees(const vise::Vec3& j)
{
    for (size_t i = 0; i < NP; ++i) {
        const float d = std::hypot(j.x - PLACES[i].x, j.y - PLACES[i].y); const uint32_t bit = 1u << (i % 32); auto& mot = p_neuves[i / 32];
        if (d > 150) { if (g.gardees[i].valid()) { g.gardees[i] = {}; mot.fetch_or(bit, std::memory_order_relaxed); } g.essais[i] = 0; continue; }
        if (d > 100 || !(mot.load(std::memory_order_acquire) & bit)) continue;
        vise::Vec3 ou{}; ou.x = PLACES[i].x; ou.y = PLACES[i].y; ou.z = i ? p_z[i].load(std::memory_order_relaxed) : FIXE_Z;
        bool simple = false; const auto h = std::isfinite(ou.z) && std::fabs(ou.z) < 3000 ? m5_ou_simple(ou, 3.5f, simple) : vise::NativeHandle{};
        if (simple) continue;
        if (h.valid()) proteger(h, i); else if (++g.essais[i] < 180) continue;
        g.essais[i] = 0; mot.fetch_and(~bit, std::memory_order_relaxed);
    }
}
// Sonde, lecture seule. Elle ecrit ou s'arrete la descente d'une vitre : la commande, l'articulation, ou l'image.
struct Vitre { uint8_t mobile, ouverte, cachee, cassee; bool articulation; float but, place, mini, maxi, vitesse; };
struct Vitres { int etat; bool animation; Vitre v[4]; uint8_t commande; uint32_t rappel; int sieges, fenetres[8]; uint32_t bris[2]; };      // etat : 0 rien lu, 1 voiture sans composant, 2 lu, -1 erreur
void lire_vitres(const void* poignee, Vitres* r) noexcept
{
    __try {
        const auto* v = reinterpret_cast<const uint8_t* (*)(const void*)>(base + R_VOITURE)(poignee); if (!v) return;
        const uint32_t id = *reinterpret_cast<const uint32_t*>(v + 0x9C); const auto* a = reinterpret_cast<const uint8_t* (*)(uint32_t)>(base + R_VITRES)(id); r->etat = 1; v_joueur.store(v, std::memory_order_relaxed); c_joueur.store(a, std::memory_order_relaxed); if (!a) return;
        r->commande = a[0x554]; r->rappel = *reinterpret_cast<const uint32_t*>(a + 0x53C);
        const auto* n = reinterpret_cast<const uint8_t* (*)(uint32_t)>(base + R_ANIMATION)(id); r->animation = n && *reinterpret_cast<const void* const*>(n + 0x30);
        for (int i = 0; i < 4; ++i) {
            const int f = 0x53 + i; Vitre& w = r->v[i]; w.mobile = a[0x52A - f]; w.ouverte = a[0x51E - f]; w.cachee = a[0x542 - f]; w.cassee = cassee(id, i);
            const auto* j = reinterpret_cast<const uint8_t* (*)(uint32_t, uint32_t)>(base + R_ARTICULATION)(id, reinterpret_cast<uint32_t (*)(int)>(base + R_OS_VITRE)(f));
            w.articulation = j != nullptr; if (!j) continue;
            const auto* m = *reinterpret_cast<const uint8_t* const*>(j + 0x10); w.but = *reinterpret_cast<const float*>(j + 0xF4); w.place = *reinterpret_cast<const float*>(j + 0xFC); w.vitesse = *reinterpret_cast<const float*>(j + 0x100);
            if (m) { w.mini = *reinterpret_cast<const float*>(m + 0x28); w.maxi = *reinterpret_cast<const float*>(m + 0x2C); }
        }
        if (const auto* b = reinterpret_cast<const uint8_t* (*)(uint32_t)>(base + R_BRIS)(id)) for (int k = 0; k < 2; ++k) if (const auto* m = *reinterpret_cast<const uint32_t* const*>(b + 0x128 + 0x10 * k); m && *reinterpret_cast<const uint16_t*>(b + 0x130 + 0x10 * k)) r->bris[k] = *m;
        r->sieges = -1; const auto* f = *reinterpret_cast<const uint8_t* const*>(v + 0x20); const auto* s = f ? *reinterpret_cast<const uint8_t* const*>(f + 0xF8) : nullptr;
        const auto* t = reinterpret_cast<const uint8_t* (*)(uint32_t)>(base + R_SIEGES)(id); if (s) r->sieges = s[0x844];
        for (int i = 0; i < 8; ++i) {
            r->fenetres[i] = -2; if (!t || i >= r->sieges) continue;
            void* p = *reinterpret_cast<void* const*>(t + 8); if (!(reinterpret_cast<uint64_t (*)(void*, int)>(base + R_SIEGE_EXISTE)(p, i) & 1)) continue;
            const auto* e = reinterpret_cast<const uint8_t* (*)(void*, uint32_t, int)>(base + R_SIEGE)(p, *reinterpret_cast<const uint32_t*>(t + 0xF40), i); r->fenetres[i] = e ? *reinterpret_cast<const int*>(e + 0x20) : -1;
        }
        r->etat = 2;
    } __except (EXCEPTION_EXECUTE_HANDLER) { r->etat = -1; }
}
std::string nom_modele(const vise::NativeHandle& h)
{
    vise::NativeCall c; c.push_handle(h); if (g.hote.invoke_native(N_MODELE, c) != VISE_OK) return tr("modele inconnu");
    if (c.return_u64() == M5) return "M5";
    char t[40]; std::snprintf(t, sizeof t, tr("modele %016llx"), static_cast<unsigned long long>(c.return_u64())); return t;
}
void sonder_vitres()
{
    static Vitres vu{}; static vise::NativeHandle voiture{}; static float avant[4]{};
    if (!g.sonde || g.lignes_vitres >= 200) return;
    const auto p = demander(N_PED); if (!p.valid()) return;
    vise::NativeCall c; c.push_handle(p); c.push_bool(false); if (g.hote.invoke_native(N_DANS, c) != VISE_OK || !c.return_bool()) { voiture = {}; v_joueur = nullptr; c_joueur = nullptr; return; }
    const auto h = demander(N_DERNIER); if (!h.valid()) return;
    alignas(16) const uint64_t poignee[2]{h.lo, h.hi}; Vitres n{}; lire_vitres(poignee, &n); if (n.etat < 0) { g.sonde = false; journal(tr("sonde des vitres arretee : lecture refusee"), VISE_LOG_WARN); return; }
    const bool neuve = !meme(voiture, h); bool ecrire = neuve || n.etat != vu.etat || n.commande != vu.commande || n.rappel != vu.rappel || n.bris[0] != vu.bris[0] || n.bris[1] != vu.bris[1];
    for (int i = 0; i < 4; ++i) {
        const Vitre &a = vu.v[i], &b = n.v[i]; ecrire |= a.mobile != b.mobile || a.ouverte != b.ouverte || a.cachee != b.cachee || a.cassee != b.cassee || a.articulation != b.articulation || a.vitesse != b.vitesse || std::fabs(a.but - b.but) > .001f || (std::fabs(a.place - b.place) > .01f && std::fabs(avant[i] - b.place) < .001f);
        avant[i] = b.place;
    }
    if (!ecrire) return;
    voiture = h; vu = n; ++g.lignes_vitres; static const char* const NOMS[] = {"AVG", "AVD", "ARG", "ARD"}; std::string l = tr("vitres de la ") + nom_modele(h) + (n.etat == 2 ? n.animation ? tr(" : animation oui") : tr(" : animation NON") : tr(" : aucun composant"));
    if (n.etat == 2) for (int i = 0; i < 4; ++i) { const Vitre& b = n.v[i]; char t[120]; std::snprintf(t, sizeof t, tr(" | %s mobile %d ouverte %d cachee %d cassee %d "), tr(NOMS[i]), b.mobile, b.ouverte, b.cachee, b.cassee); l += t; if (b.articulation) std::snprintf(t, sizeof t, tr("but %.3f place %.3f course %.3f a %.3f vitesse %.2f"), b.but, b.place, b.mini, b.maxi, b.vitesse); else std::snprintf(t, sizeof t, tr("sans articulation")); l += t; }
    if (n.etat == 2) { char q[48]; std::snprintf(q, sizeof q, tr(" | verres brises %x %x"), n.bris[0], n.bris[1]); l += tr(" | commande ") + std::to_string(n.commande) + tr(" rappel ") + std::to_string(n.rappel) + q; if (neuve) { l += tr(" | sieges ") + std::to_string(n.sieges) + tr(", fenetres"); for (int i = 0; i < 8 && i < n.sieges; ++i) l += " " + std::to_string(n.fenetres[i]); } }
    journal(l);
}
void ecrire_traces()
{
    for (; g.lus < NT && t_ecrite[g.lus].load(std::memory_order_acquire); ++g.lus) {
        const Trace& x = traces[g.lus]; char t[200];
        if (x.quoi == 2) std::snprintf(t, sizeof t, tr("menu du jeu : vitre %x a %u %%, articulation %d, cassee %d, %s ; appels"), x.a, x.b & 0xFF, static_cast<int>(x.b >> 8 & 1), static_cast<int>(x.b >> 9 & 1), x.b & 0x400 ? tr("bougee par l'extension") : tr("rien a ajouter"));
        else if (x.quoi == 3) std::snprintf(t, sizeof t, tr("menu du jeu : vitre %x, permise par le jeu %d, par l'extension %d ; appels"), x.a, static_cast<int>(x.b & 1), static_cast<int>(x.b >> 1 & 1));
        else if (x.quoi == 4) std::snprintf(t, sizeof t, tr("reparation de la M5 %x : vitres cachees %x, cassees %x, baissees %x ; les autres sont montrees et remontees ; appels"), x.a, x.b & 15, x.b >> 4 & 15, x.b >> 8 & 15);
        else if (x.quoi) std::snprintf(t, sizeof t, tr("demande du jeu : toutes les vitres, %s%s ; appels"), x.a ? tr("monter") : tr("descendre"), x.b ? tr(", tout de suite") : ""); else std::snprintf(t, sizeof t, tr("demande du jeu : descendre la vitre %x ; appels"), x.a);
        std::string l = t; for (const auto r : x.pile) { std::snprintf(t, sizeof t, " %x", static_cast<unsigned>(r)); l += t; } journal(l);
    }
}
bool reparer_vitres(const void* poignee) noexcept      // la fonction du jeu, donc aussi le crochet
{
    __try { auto* v = reinterpret_cast<uint8_t* (*)(const void*)>(base + R_VOITURE)(poignee); if (!v || !est_m5(v)) return false; reinterpret_cast<Verre>(base + R_VERRE)(v); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void commander_vitres(int sens)
{
    const auto p = demander(N_PED); vise::NativeCall c; c.push_handle(p); c.push_bool(false);
    if (!p.valid() || g.hote.invoke_native(N_DANS, c) != VISE_OK || !c.return_bool()) { journal(tr("vitres : le joueur n'est pas dans une voiture")); return; }
    const auto h = demander(N_DERNIER); int ok = 0; if (!h.valid()) return;
    if (sens == 3) {
        alignas(16) const uint64_t poignee[2]{h.lo, h.hi}; const bool m = nom_modele(h) == "M5" && reparer_vitres(poignee);
        journal(m ? tr("menu : reparer les vitres de la M5") : tr("menu : reparer les vitres, refuse (autre voiture)")); return;
    }
    for (int i = 0; i < 4; ++i) { vise::NativeCall v; v.push_handle(h); v.push_i32(i); ok += g.hote.invoke_native(sens == 1 ? N_DESCENDRE : N_MONTER, v) == VISE_OK; }
    journal(std::string(sens == 1 ? tr("menu : descendre les vitres de la ") : tr("menu : monter les vitres de la ")) + nom_modele(h) + tr(", commandes ") + std::to_string(ok) + tr(" sur 4"));
}
// Verrou de la voiture la plus proche du joueur a pied, pour comparer la M5 aux voitures du jeu.
void sonder_verrou(const vise::Vec3& j)
{
    if (g.lignes_verrous >= 80) return;
    const auto h = m5_proche(j, 3.0f, 0); if (!h.valid() || meme(h, g.proche)) return;
    g.proche = h; ++g.lignes_verrous; char t[120]; std::snprintf(t, sizeof t, tr(" : verrou %d, sous cle %d, cles possibles %d"), interroger(N_LIRE_VERROU, h), interroger(N_SOUS_CLE, h), interroger(N_CLES_POSSIBLES, h)); journal(tr("voiture proche, ") + nom_modele(h) + t);
}
void garder_fixe(const vise::Vec3& j)
{
    sonder_verrou(j);
    const float d = std::hypot(j.x - PLACES[0].x, j.y - PLACES[0].y);
    if (d > 250) { g.visite = {}; return; }
    if (d > 120 || g.visite.presente) return;
    vise::Vec3 ou{}; ou.x = PLACES[0].x; ou.y = PLACES[0].y; ou.z = FIXE_Z;
    bool simple = false; const auto h = m5_ou_simple(ou, 4.0f, simple); if (simple) { g.visite.attente = 0; return; }      // elle est la, pas encore complete
    if (h.valid()) { g.visite.presente = true; proteger(h, 0); journal(g.visite.creee ? tr("endroit fixe : M5 presente (creee par l'extension)") : tr("endroit fixe : M5 presente (posee par le jeu)")); return; }
    if (d < 35) { g.visite.attente = 0; return; }
    if (++g.visite.attente < 10 || g.visite.creee || !g.creation) return;
    if (vise::Vec3 v{}; position(N_DERNIER, v) && std::hypot(v.x - ou.x, v.y - ou.y) < 7) return;      // la voiture du joueur occupe la place
    Demande q{}; q.modele = M5; q.region = -1; q.position[0] = ou.x; q.position[1] = ou.y; q.position[2] = ou.z; q.cap = FIXE_CAP;
    q.drapeaux[2] = q.drapeaux[0xD] = 1; q.rayon = 3.0f; q.mods_max = 9; q.mods = q.mods_ici; q.source = -1;
    int etat = -1; const uint32_t n = creer_protege(&q, &etat);
    if (etat == 1 && n == 0xFFFFFFFFu) return;                                                         // file occupee : nouvel essai dans une seconde
    g.visite.creee = true; char t[96]; std::snprintf(t, sizeof t, tr("endroit fixe : M5 absente, creation demandee (etat %d)"), etat); journal(t);
}

void suivre_modele(double dt)
{
    bool ok; const bool voulu = actif[CIRCULATION] || actif[GAREES] || actif[ILE] || actif[VILLE];
    if (!voulu) {
        indice.store(SANS, std::memory_order_release);
        // La M5 reste demandee jusqu'a la fermeture du jeu. La rendre ici laissait le jeu retirer ses pieces pendant que des M5
        // etaient encore assemblees (plantage +381414a du 26/12/2026, dix secondes apres l'arret des options).
        if (g.demande && !g.gardee) { g.gardee = true; journal(tr("options eteintes : la M5 reste chargee, aucune nouvelle M5")); }
        return;
    }
    g.gardee = false; g.relance += dt;
    const bool charge = natif(N_CHARGE, true, ok) & 1;
    if (!ok || !charge) {
        indice.store(SANS, std::memory_order_release);
        if (g.charge) { g.charge = false; journal(tr("M5 dechargee : nouvelle demande")); }
        if (!g.demande || g.relance > 2) { (void)natif(N_DEMANDER, true, ok); g.demande = true; g.relance = 0; }
        return;
    }
    uint32_t i = SANS; reinterpret_cast<const uint8_t* (*)(uint64_t, uint32_t*, uint8_t)>(base + R_CHERCHER)(M5, &i, 0);
    if (genre(i) != 0) { indice.store(SANS, std::memory_order_release); if (!g.charge) { g.charge = true; journal(tr("la fiche de la M5 n'est pas celle d'une voiture : rien n'est change"), VISE_LOG_ERROR); } return; }
    for (size_t k = 0; k < NV; ++k) {
        uint32_t n = SANS; reinterpret_cast<const uint8_t* (*)(uint64_t, uint32_t*, uint8_t)>(base + R_CHERCHER)(VOISINES[k], &n, 0);
        voisines[k].store((n & SANS) == SANS ? 0 : n, std::memory_order_relaxed);
    }
    indice.store(i, std::memory_order_release);
    if (!g.charge) { g.charge = true; g.demande = true; char t[64]; std::snprintf(t, sizeof t, tr("M5 chargee, numero %x"), i); journal(t); }
}

void VISE_CALL battement(void*, double dt)
{
    try {
        if (!g.hote || !g.hote.has_natives()) return;
        if (!g.essaye) { g.essaye = true; g.pret = installer(); }
        if (!g.pret) return;
        if (!g.page) if (const Menu* m = menu()) afficher(*m);
        bool ok;
        if (sauver.exchange(false)) { ecrire_reglages(); std::string l = tr("reglages :"); for (int i = 0; i < MODES; ++i) l += std::string(" ") + CLE[i] + (actif[i] ? "=1" : "=0"); journal(l); }
        if (vider.exchange(false)) { (void)natif(N_VIDER, false, ok); journal(ok ? tr("voitures renouvelees") : tr("renouvellement refuse")); }
        g.attente += dt; if (g.attente >= 0.5) { suivre_modele(g.attente); g.attente = 0; }
        g.seconde += dt; if (g.seconde >= 1) { g.seconde = 0; if (actif[VILLE] && indice.load() != SANS) if (vise::Vec3 j{}; position(N_PED, j)) { retenir_mienne(); fermer_garees(j); garder_fixe(j); } }
        g.lecture += dt; if (g.lecture >= 0.2) { g.lecture = 0; sonder_vitres(); ecrire_traces(); }
        if (const int s = vitres.exchange(0)) commander_vitres(s);
        g.bilan += dt; if (g.bilan >= 15) { g.bilan = 0; bilan(); }
    } catch (...) { }
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    try {
        const vise::Host h(host); if (const auto r = h.check(); r != VISE_OK) return r;
        if (g.hote) return VISE_ERR_ALREADY_REGISTERED;
        if (!h.has_capability("script_tick")) return VISE_ERR_NOT_SUPPORTED;
        if (const auto r = vise::fill_info(info, "m5-circulation", "1.4.2", "Studio M5 E60"); r != VISE_OK) return r;
        g.hote = h; choisir_langue(); ouvrir_journal(); lire_reglages();
        if (const auto r = h.register_tick(&battement, nullptr, &g.battement); r != VISE_OK) { g.hote = vise::Host(nullptr); return r; }
        journal(tr("extension 1.4.2 lue")); return VISE_OK;
    } catch (...) { g.hote = vise::Host(nullptr); return VISE_ERR_INTERNAL; }
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    try {
        if (!g.hote || g.hote.get() != host) return;
        indice.store(SANS, std::memory_order_release); (void)g.hote.unregister_tick(g.battement);
        for (auto& p : poses) (void)p.uninstall();
        if (g.h_page) if (const Menu* m = menu()) m->retirer_page(g.h_page);
        if (g.pret) bilan();
        g.hote = vise::Host(nullptr);
    } catch (...) { }
}
