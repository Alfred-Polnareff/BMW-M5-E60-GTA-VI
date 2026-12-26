// Fait apparaitre une voiture devant le joueur : ouverte, sans cle, sans alarme, pas au joueur, sans traceur.
// Suite d'etapes : celle du menu VISE (licence MIT). Tout se passe sur le fil des scripts du jeu.
#include "jeu.hpp"
#include <cmath>
using jeu::Appel;

namespace {
constexpr u64 PED = 0x6471F11FF69D8A77, EXISTE = 0xD1F0E9882BD42914, PLACE = 0x6C660BB25792A0F9, CAP = 0x91D0AAF83DCF226A, DANS = 0xE5D157829F6B52FE, SIEGE = 0x8F49AC9944BF22DD, DEMANDER = 0x9DB903CF05D701C5, CHARGE = 0x622A2E49ED7C4747,
    VALIDE = 0xF848F103C6D37271, EST_VEHICULE = 0xD21824F5CAB09D98, COLLISION = 0x9D5FCC36F5C8DF0E, MODELE = 0x6DEF2C9A2589560C, GARDER = 0xF7D1A79123E63D77, POSER = 0xFE1F80AD8D9CCCDA, RENDRE = 0xBE729DC69D64058B,
    VERROU = 0xF8A2AA2669087595, LIRE_VERROU = 0xB0DB962C379802EB, CLES = 0xE0EF4FFB6A7C23C7, JAMAIS_OUVERTE = 0xEF7185CF3B34C7C6, ALARME = 0xAF1B44ADE11A2AB3, AU_JOUEUR = 0x12C6863A44A5C057, VOLEE = 0x200DA36593CD037E, EST_VOLEE = 0x14E9193CDDCCA2CF, RECHERCHEE = 0x61DEA2C9752A9062,
    PIECE = 0x5F92584040AFFA8B, OTER = 0xBAF45734DD937C4E, PROCHE = 0xC9BAE7E4AD0BA2FC;
constexpr u32 PLACE_TRACEUR = 0x8C570222;
std::atomic<int> demande{0};
struct Suite { int phase = 0, voiture = -1; double total = 0, pause = 0, vieux = 0; Vec3 ou; float cap = 0; jeu::Photo avant; Poignee proche, h; bool essai_proche = false; } s;
Poignee creees[6]; int n_creees = 0;

const Voiture& v() { return *(*voitures)[size_t(s.voiture)]; }
bool traceur(u32 p) { return p == 0x8BC8BE8D || p == 0xBCD8A25F || p == 0x6CFDDD3E; }
bool existe(const Poignee& h) { return h.ok() && Appel().h(h).va(EXISTE).vrai(); }
Poignee la_plus_proche(float rayon) { return Appel().v(s.ou).f(rayon).u(v().modele).i(70).va(PROCHE).poignee(); }

int regler(const Poignee& h)      // rend le nombre de traceurs retires
{
    int n = 0; for (; n < 3; ++n) { const u32 p = u32(Appel().h(h).u(PLACE_TRACEUR).va(PIECE).r[0]); if (!traceur(p)) break; Appel().h(h).u(p).va(OTER); }
    Appel().h(h).u(0).va(AU_JOUEUR); Appel().h(h).u(0).va(VOLEE); Appel().h(h).u(0).va(RECHERCHEE); Appel().h(h).u(0).va(ALARME); Appel().h(h).u(0).va(JAMAIS_OUVERTE); Appel().h(h).u(0).va(CLES); Appel().h(h).i(1).va(VERROU);
    return n;
}
void finir(const char* pourquoi) { journal("apparition de %s : %s", v().nom.c_str(), tr(pourquoi)); dire("%s : %s", v().nom.c_str(), tr(pourquoi)); s = {}; }

void commencer(int i)
{
    s = {}; s.voiture = i; const Poignee p = Appel().va(PED).poignee(); if (!existe(p)) return finir("le joueur n'est pas prêt");
    if (v().etat.load(std::memory_order_acquire) != 1) return finir("la voiture n'est pas prête");
    if (!Appel().u(v().modele).va(VALIDE).vrai() || !Appel().u(v().modele).va(EST_VEHICULE).vrai()) return finir("le jeu ne connaît pas ce modèle");
    const Poignee d = Appel().h(p).u(0).va(DANS).poignee(), a = d.ok() ? d : p; const Vec3 c = Appel().h(a).u(1).va(PLACE).vec(); const Appel k = Appel().h(a).va(CAP); s.cap = k.reel();
    if (!k.fait || !std::isfinite(s.cap) || !std::isfinite(c.x + c.y + c.z)) return finir("position du joueur illisible");
    const float loin = d.ok() ? 9.0f : 6.0f; s.ou = {c.x - std::sin(s.cap) * loin, c.y + std::cos(s.cap) * loin, c.z + 1.0f}; s.phase = 1; Appel().u(v().modele).va(DEMANDER); dire("%s : chargement…", v().nom.c_str());
}
void ranger(const Poignee& h)      // au plus six voitures tenues ; la plus ancienne vide est rendue au jeu
{
    int k = 0; for (int i = 0; i < n_creees; ++i) if (existe(creees[i])) creees[k++] = creees[i]; n_creees = k;
    if (n_creees == 6) { int q = 0; while (q < 5 && Appel().h(creees[q]).i(-1).va(SIEGE).poignee().ok()) ++q; alignas(16) Poignee r = creees[q]; Appel().u(reinterpret_cast<u64>(&r)).va(RENDRE); for (int i = q; i < 5; ++i) creees[i] = creees[i + 1]; --n_creees; }
    creees[n_creees++] = h;
}
void etat(const char* quand, int retires)
{
    const auto lire = [](u64 f) { const Appel a = Appel().h(s.h).va(f); return a.fait ? int(u32(a.r[0])) : -1; }; journal("apparition de %s, %s : verrou %d, volee %d, piece du traceur %08X, traceurs retires %d", v().nom.c_str(), tr(quand), lire(LIRE_VERROU), lire(EST_VOLEE), u32(Appel().h(s.h).u(PLACE_TRACEUR).va(PIECE).r[0]), retires);
}
} // namespace

void demander_apparition(int voiture) noexcept { demande.store(voiture + 1); }

void battre_apparition(double dt)
{
    if (!s.phase) { if (const int q = demande.exchange(0); q > 0 && size_t(q) <= voitures->size()) commencer(q - 1); return; }
    s.total += dt; s.pause += dt; if (s.pause < 0.1) return;
    s.pause = 0;
    if (s.phase < 3 && s.total > 20) return finir(s.phase == 1 ? "le modèle ne se charge pas" : "la voiture n'est pas apparue");
    if (s.phase == 1) {
        Appel().v(s.ou).va(COLLISION); if (!Appel().u(v().modele).va(CHARGE).vrai()) return;
        if (!jeu::photographier(s.avant)) return finir("liste des véhicules illisible");
        s.proche = la_plus_proche(12); int e = -1; const u32 n = jeu::creer(v().modele, s.ou, s.cap, e);
        if (e == 1 && n == 0xFFFFFFFF) { s.pause = -0.15; return; }      // file du jeu occupee
        if (e != 5 || n == 0xFFFFFFFF) { char t[80]; std::snprintf(t, sizeof t, tr("le jeu refuse la création (état %d)"), e); return finir(t); }
        s.phase = 2; s.vieux = s.total; return;
    }
    if (s.phase == 2) {
        int n = jeu::trouver(s.avant, v().modele, s.ou, s.h);
        if (n <= 0 && s.total - s.vieux > 2) {      // seconde methode : le vehicule du bon modele le plus proche, s'il est nouveau
            const Poignee h = la_plus_proche(12); if (existe(h) && !(h == s.proche) && Appel().h(h).va(MODELE).r[0] == v().modele) { const Vec3 c = Appel().h(h).u(1).va(PLACE).vec(); if (std::hypot(c.x - s.ou.x, c.y - s.ou.y, c.z - s.ou.z) < 6 && !Appel().h(h).i(-1).va(SIEGE).poignee().ok()) { s.h = h; n = 1; } }
        }
        if (n <= 0) return;
        Appel().h(s.h).u(1).u(1).va(GARDER); Appel().h(s.h).u(0).i(0).u(0).va(POSER); const int r = regler(s.h); etat("creee", r); ranger(s.h);
        dire("%s est devant vous. Elle est ouverte.", v().nom.c_str()); s.phase = 3; s.vieux = s.total; return;
    }
    // Pendant cinq secondes, le jeu peut encore poser un verrou ou un traceur sur la voiture neuve.
    if (!existe(s.h)) { journal("apparition de %s : la voiture a disparu", v().nom.c_str()); s = {}; return; }
    if (s.total - s.vieux < 1) return;
    s.vieux = s.total; const int r = regler(s.h); if (++s.phase < 8) { if (r) etat("traceur ajoute apres coup", r); return; }
    etat("cinq secondes apres", r); s = {};
}
