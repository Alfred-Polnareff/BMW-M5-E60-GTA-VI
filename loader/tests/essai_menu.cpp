// Dessine le menu dans une image, sans fenetre. essai_menu.exe <image.bmp> [en]
#include "../source/menu.cpp"
#include <cstdio>
#include <fstream>
Voitures* voitures = nullptr; std::atomic<const char*> panne{nullptr}; static int demandee = -1;
void journal(const char*, ...) noexcept {}
void demander_apparition(int i) noexcept { demandee = i; }
std::wstring large(const std::string& t) { std::wstring r(size_t(MultiByteToWideChar(CP_UTF8, 0, t.data(), int(t.size()), nullptr, 0)), 0); MultiByteToWideChar(CP_UTF8, 0, t.data(), int(t.size()), r.data(), int(r.size())); return r; }
int main(int n_a, char** a)
{
    francais = n_a < 3;
    voitures = new Voitures; for (const char* n : {"BMW M5 E60", "Voiture d’essai", "Voiture abîmée", "Autre voiture"}) { voitures->push_back(std::make_unique<Voiture>()); voitures->back()->nom = n; }
    (*voitures)[0]->etat = 1; (*voitures)[1]->etat = 1; (*voitures)[2]->etat = -1; (*voitures)[2]->raison = "renommez le dossier"; int faux = 0; const auto v = [&](bool ok, const char* t) { std::printf("%s  %s\n", ok ? "ok   " : "RATE ", t); faux += !ok; };
    ouvert = true; touche(VK_DOWN); v(choix == 1, "bas"); touche(VK_UP); touche(VK_UP); v(choix == 3, "haut, retour a la fin"); touche(VK_RETURN); v(demandee == -1 && ouvert, "voiture en attente : pas de demande"); touche(VK_UP); touche(VK_RETURN); v(demandee == -1 && ouvert, "voiture refusee : pas de demande"); choix = 0; touche(VK_RETURN); v(demandee == -1, "jeu pas pret : pas de demande"); dernier_battement = GetTickCount64();
    dire("Le jeu n'est pas prêt. Entrez d'abord dans une partie."); echelle = 1; police = CreateFontW(-19, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); gras = CreateFontW(-19, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    const int l = 620, h = 30 * int(lignes().size()) + 16; BITMAPINFO b{}; b.bmiHeader = {sizeof(BITMAPINFOHEADER), l, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0}; void* p = nullptr; const HDC dc = CreateCompatibleDC(nullptr); const HBITMAP m = CreateDIBSection(dc, &b, DIB_RGB_COLORS, &p, nullptr, 0); SelectObject(dc, m); dessiner(dc, {0, 0, l, h}); GdiFlush();
    BITMAPFILEHEADER f{0x4D42, DWORD(54 + l * h * 4), 0, 0, 54}; std::ofstream o(a[1], std::ios::binary); o.write(reinterpret_cast<char*>(&f), 14); o.write(reinterpret_cast<char*>(&b.bmiHeader), 40); o.write(static_cast<char*>(p), l * h * 4);
    choix = 0; touche(VK_RETURN); v(demandee == 0 && !ouvert, "entree : demande envoyee, menu ferme"); return faux;
}
