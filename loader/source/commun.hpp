// Chargeur de voitures : ce que les fichiers partagent.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "fusion.hpp"
#include <windows.h>
#include <atomic>
#include <memory>

#define VERSION_CHARGEUR "1.0.3"

extern bool francais; const char* tr(const char* fr) noexcept;        // traduction.cpp : texte anglais si la langue n'est pas le francais
void journal(const char* format, ...) noexcept;                       // traduit son format ; mods\_chargeur\chargeur.log
std::string utf8(const std::wstring& t); std::wstring large(const std::string& t);

struct Poignee { u64 lo = 0, hi = 0; bool ok() const noexcept { return lo || hi; } bool operator==(const Poignee&) const = default; };
struct Vec3 { float x = 0, y = 0, z = 0; };

struct Voiture {
    struct Fichier { std::string nom; u64 cle; u32 sorte; };           // sorte : 3 = .zft, 11 = .zmt, 0 = .zdr (le jeu donne le numero)
    struct Texte { u32 cle; std::string fr, en; };
    std::wstring chemin; std::string dossier, nom, version, cle; u64 modele = 0; u32 son = 0, son_secours = 0;
    Ecart table, conduite; std::vector<ZoneSon> zones; std::vector<Fichier> fichiers; std::vector<Texte> textes; std::vector<std::wstring> extensions;
    std::string raison; std::atomic<int> etat{0};                       // 0 en attente, 1 prete, -1 refusee ("raison" est ecrite avant)
    void refuser(const std::string& pourquoi) { raison = tr(pourquoi.c_str()); journal("REFUSEE  %s : %s", dossier.c_str(), raison.c_str()); etat.store(-1, std::memory_order_release); }
};
using Voitures = std::vector<std::unique_ptr<Voiture>>;
extern Voitures* voitures;                                             // creee au demarrage, jamais detruite
extern std::atomic<const char*> panne;                                 // raison d'un arret complet du chargeur

// chargeur.cpp : appels faits par le coeur, sur les fils du jeu
void au_demarrage() noexcept;                                          // une fois, quand le jeu peut recevoir des fichiers
void au_battement(double dt) noexcept;                                 // au plus 60 fois par seconde, sur le fil des scripts

// apparition.cpp
void demander_apparition(int voiture) noexcept;                        // depuis le menu
void battre_apparition(double dt);

// menu.cpp
void ouvrir_menu(HMODULE module) noexcept;                             // lance le fil du menu
void dire(const char* format, ...) noexcept;                           // message dans la fenetre du menu
extern std::atomic<u64> dernier_battement;                             // GetTickCount64 du dernier battement

// hote.cpp : extensions .asi du dossier d'une voiture
void charger_extension(Voiture& v, const std::wstring& chemin) noexcept;
void battre_extensions(double dt) noexcept;
