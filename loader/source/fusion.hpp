// Donnees des voitures : lecture des fichiers de "donnees", puis fusion avec les donnees du jeu.
// Meme resultat, octet pour octet, que outils\table.py, outils\conduite.py et outils\son.py.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t;
using Octets = std::vector<u8>;

template <typename T> T lis(const void* p) noexcept { T v; std::memcpy(&v, p, sizeof v); return v; }
template <typename T> void pose(void* p, T v) noexcept { std::memcpy(p, &v, sizeof v); }

u32 crc32(const void* d, size_t n, u32 avant = 0) noexcept;
// Decode un flux zlib. "lus" : octets consommes. Faux si le flux est mauvais ou plus grand que "cap".
bool decoder_zlib(const u8* d, size_t n, u8* out, size_t cap, size_t& produits, size_t& lus) noexcept;

struct Ecart {                       // table.bin et conduite.bin
    struct Cle { u32 bloc, place, vieux, neuf; };
    struct Bloc { u32 sorte, taille, place; };
    struct Structure { u32 cle; u8 tete[32]; Octets membres; };
    u32 crc = 0, longueur = 0;
    std::vector<Cle> cles; std::vector<Bloc> blocs; std::vector<u32> liens; std::vector<u64> lignes; std::vector<Structure> structures; Octets donnees;
};
bool lire_ecart(const Octets& d, Ecart& e, std::string& pourquoi);

struct ZoneSon { u64 position; u32 range, decode, crc; std::vector<std::pair<u32, Octets>> morceaux; };      // decode = 0 : zone brute
bool lire_son(const Octets& d, std::vector<ZoneSon>& z, std::string& pourquoi);

constexpr size_t TABLE_TAILLE = 26083328, CONDUITE_TAILLE = 3811200;
// "fautif" : numero de la voiture qui ne passe pas (-1 : la donnee du jeu elle-meme n'est pas celle attendue).
bool fusion_table(const Octets& jeu, const std::vector<const Ecart*>& voitures, Octets& out, std::vector<std::pair<int, u32>>& conflits, size_t& libre, int& fautif, std::string& pourquoi);
bool fusion_conduite(const Octets& jeu, const std::vector<const Ecart*>& voitures, Octets& out, int& fautif, std::string& pourquoi);
