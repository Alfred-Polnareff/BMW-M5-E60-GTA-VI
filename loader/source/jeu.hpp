// Coeur du chargeur : tout ce qui touche au jeu 1.0.2.1.
#pragma once
#include "commun.hpp"

namespace jeu {
extern uintptr_t base;
enum Archive { DATA, AUDIO, PACKS };
struct ZoneNeuve { int archive; u64 position; u32 decode; Octets origine, contenu; const char* nom; };      // decode = 0 : zone brute ; origine : octets ranges dans l'archive

bool reconnaitre(uintptr_t image, std::string& pourquoi);              // date, taille et octets de chaque endroit utilise
bool installer(std::vector<ZoneNeuve>&& zones, std::vector<std::pair<u32, std::string>>&& textes, std::string& pourquoi);
bool retirer() noexcept;                                               // rend au jeu ses propres donnees ; faux si la table est deja lue
std::string bilan_zones();                                             // zones deja servies, et par quel chemin

bool monter(std::string& pourquoi);                                    // ajoute G:/mods derriere common:/
bool enregistrer(const Voiture& v, std::string& pourquoi);             // donne les fichiers de la voiture au jeu

bool commande(u64 cle, const u64* a, int n, u64* r) noexcept;          // commande du jeu, seulement pendant un battement ; r : 16 cases
bool sur_le_battement() noexcept;

struct Appel {
    u64 a[32]{}, r[16]{}; int n = 0; bool fait = false;
    Appel& h(const Poignee& p) { a[n++] = p.lo; a[n++] = p.hi; return *this; }
    Appel& u(u64 v) { a[n++] = v; return *this; }
    Appel& i(int v) { a[n++] = static_cast<u32>(v); return *this; }
    Appel& f(float v) { a[n++] = lis<u32>(&v); return *this; }
    Appel& v(const Vec3& p) { a[n++] = lis<u64>(&p); a[n++] = lis<u32>(&p.z); return *this; }
    Appel& va(u64 cle) { fait = commande(cle, a, n, r); return *this; }
    bool vrai() const { return fait && static_cast<u32>(r[0]); }
    Poignee poignee() const { return fait ? Poignee{r[0], r[1]} : Poignee{}; }
    float reel() const { return lis<float>(r); }
    Vec3 vec() const { return {lis<float>(r), lis<float>(reinterpret_cast<const u8*>(r) + 4), lis<float>(r + 1)}; }
};

struct Photo { uintptr_t stock = 0, places = 0; std::vector<u32> etats; };
bool photographier(Photo& p);                                          // etat de la liste des vehicules
int trouver(const Photo& avant, u64 modele, const Vec3& ou, Poignee& h);      // vehicules apparus depuis la photo : nombre, ou -1
u32 creer(u64 modele, const Vec3& ou, float cap, int& etat) noexcept;
}
