// Compare la fusion C++ avec celle des outils Python. essai_fusion.exe <dossier des references>
#include "../source/fusion.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
static std::filesystem::path D; static int ratees = 0;
static Octets charger(const char* n) { std::ifstream f(D / n, std::ios::binary); if (!f) { std::printf("absent : %s\n", n); ++ratees; } return Octets(std::istreambuf_iterator<char>(f), {}); }
static void dire(const char* quoi, bool ok, const std::string& note = {}) { std::printf("%s  %s %s\n", ok ? "ok   " : "RATE ", quoi, note.c_str()); if (!ok) ++ratees; }
static double ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
int main(int, char** a)
{
    D = a[1]; const Octets z = charger("table_jeu.zlib"), tj = charger("table_jeu.body"), cj = charger("conduite_jeu.body"), t1 = charger("m5_table.bin"), t2 = charger("deux_table.bin"), c1 = charger("m5_conduite.bin"), c2 = charger("deux_conduite.bin");
    Octets o(TABLE_TAILLE); size_t p = 0, l = 0; double t = ms(); bool ok = decoder_zlib(z.data(), z.size(), o.data(), o.size(), p, l); dire("zlib : table du jeu", ok && p == tj.size() && o == tj, std::to_string(ms() - t) + " ms");
    std::mt19937 g(5); int refus = 0; for (int i = 0; i < 400; ++i) { Octets y(z.begin(), z.begin() + 60000); y[2 + g() % 59998] ^= u8(1 + g() % 255); if (!decoder_zlib(y.data(), y.size(), o.data(), 300000, p, l)) ++refus; } dire("zlib : flux abimes refuses sans plantage", refus == 400);
    Ecart e1, e2, f1, f2; std::string w; dire("lecture table 1", lire_ecart(t1, e1, w), w); dire("lecture table 2", lire_ecart(t2, e2, w), w); dire("lecture conduite 1", lire_ecart(c1, f1, w), w); dire("lecture conduite 2", lire_ecart(c2, f2, w), w);
    std::vector<std::pair<int, u32>> k; size_t libre = 0; int faute = 0; Octets r; t = ms();
    dire("table, une voiture", fusion_table(tj, {&e1}, r, k, libre, faute, w) && r == charger("m5_fusion.body"), w + " libre " + std::to_string(libre) + ", " + std::to_string(ms() - t) + " ms"); dire("aucun conflit", k.empty());
    std::string w0; Ecart e0; Octets r0; std::vector<std::pair<int, u32>> k0; dire("ancienne table mal rangee : refus", lire_ecart(charger("ancienne_table.bin"), e0, w0) && !fusion_table(tj, {&e0}, r0, k0, libre, faute, w0) && faute == 0, w0);
    dire("table, deux voitures", fusion_table(tj, {&e1, &e2}, r, k, libre, faute, w) && r == charger("deux_fusion.body"), w + " libre " + std::to_string(libre) + ", conflits " + std::to_string(k.size()));
    dire("conduite, une voiture", fusion_conduite(cj, {&f1}, r, faute, w) && r == charger("m5_conduite.body"), w); dire("conduite, deux voitures", fusion_conduite(cj, {&f1, &f2}, r, faute, w) && r == charger("deux_conduite.body"), w);
    dire("conduite, sept voitures", fusion_conduite(cj, std::vector<const Ecart*>(7, &f1), r, faute, w), w); dire("conduite, vingt voitures : refus", !fusion_conduite(cj, std::vector<const Ecart*>(20, &f1), r, faute, w), w);
    dire("table, quarante voitures : refus", !fusion_table(tj, std::vector<const Ecart*>(60, &e1), r, k, libre, faute, w), w + ", voiture " + std::to_string(faute));
    Octets x = tj; x[100] ^= 1; dire("autre version du jeu : refus", !fusion_table(x, {&e1}, r, k, libre, faute, w), w);
    int plantages = 0; for (int i = 0; i < 3000; ++i) { Octets y = t1; y[g() % 4000] ^= u8(1 + g() % 255); Ecart q; if (!lire_ecart(y, q, w)) ++plantages; if (i % 100 == 0) { y.resize(g() % y.size()); Ecart s; if (lire_ecart(y, s, w)) dire("fichier coupe accepte", false); } } dire("fichiers abimes : aucun plantage", true, std::to_string(plantages) + " refuses sur 3000");
    std::vector<ZoneSon> s; dire("lecture du son", lire_son(charger("m5_audio.bin"), s, w) && s.size() == 7, w); std::printf("%s\n", ratees ? "ECHEC" : "TOUT EST BON"); return ratees;
}
