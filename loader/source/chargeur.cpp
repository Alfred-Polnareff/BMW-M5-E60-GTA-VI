// Chargeur commun. Il cherche les dossiers de voitures dans mods, prepare leurs donnees, puis les donne au jeu.
// Rien n'est ecrit dans les archives du jeu. Sans ce chargeur, ou sans le dossier d'une voiture, le jeu est celui d'origine.
#include "jeu.hpp"
#include <algorithm>
#include <cstdarg>
#include <map>
#include <set>

Voitures* voitures = nullptr; std::atomic<const char*> panne{nullptr};
namespace {
HMODULE moi = nullptr; HANDLE f_journal = INVALID_HANDLE_VALUE; SRWLOCK v_journal = SRWLOCK_INIT; std::wstring* racine = nullptr;      // racine : dossier du jeu, sans barre finale
struct Zone { int archive; u64 position; u32 range, decode; };
constexpr Zone TABLE{jeu::PACKS, 177422352, 9105758, 26083328}; constexpr u64 CONDUITE = 473280512, TAILLES[3] = {481544304, 28543454672, 4798213264};
const wchar_t* const ARCHIVES[3] = {L"\\data.rpf", L"\\audio.rpf", L"\\packs.rpf"};

bool lire_fichier(const std::wstring& c, Octets& o, size_t max = 64u << 20)
{
    const HANDLE h = CreateFileW(c.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return false; LARGE_INTEGER t{}; DWORD n = 0;
    bool ok = GetFileSizeEx(h, &t) && u64(t.QuadPart) <= max; if (ok) { o.resize(size_t(t.QuadPart)); ok = o.empty() || (ReadFile(h, o.data(), DWORD(o.size()), &n, nullptr) && n == o.size()); }
    CloseHandle(h); return ok;
}
struct Lecture {      // lecture seule des archives du jeu, par nos propres acces
    HANDLE h[3] = {INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE};
    ~Lecture() { for (const HANDLE x : h) if (x != INVALID_HANDLE_VALUE) CloseHandle(x); }
    bool ouvrir(int a) { if (h[a] != INVALID_HANDLE_VALUE) return true; h[a] = CreateFileW((*racine + ARCHIVES[a]).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); LARGE_INTEGER t{}; return h[a] != INVALID_HANDLE_VALUE && GetFileSizeEx(h[a], &t) && u64(t.QuadPart) == TAILLES[a]; }
    bool lire(int a, u64 p, size_t n, Octets& o) { if (!ouvrir(a)) return false; o.resize(n); LARGE_INTEGER q; q.QuadPart = LONGLONG(p); DWORD k = 0; return SetFilePointerEx(h[a], q, nullptr, FILE_BEGIN) && ReadFile(h[a], o.data(), DWORD(n), &k, nullptr) && k == n; }
};
std::vector<std::string> lignes(const Octets& o)
{
    std::vector<std::string> r; std::string t(o.begin(), o.end()); if (t.starts_with("\xEF\xBB\xBF")) t.erase(0, 3);
    for (size_t i = 0; i < t.size();) { size_t j = t.find('\n', i); if (j == std::string::npos) j = t.size(); std::string l = t.substr(i, j - i); while (!l.empty() && u8(l.back()) <= 32) l.pop_back(); size_t k = 0; while (k < l.size() && u8(l[k]) <= 32) ++k; r.push_back(l.substr(k)); i = j + 1; }
    return r;
}
std::string serrer(const std::string& t) { size_t a = 0, b = t.size(); while (a < b && u8(t[a]) <= 32) ++a; while (b > a && u8(t[b - 1]) <= 32) --b; return t.substr(a, b - a); }
std::map<std::string, std::string> fiche(const Octets& o) { std::map<std::string, std::string> m; for (const auto& l : lignes(o)) if (!l.empty() && l[0] != ';' && l[0] != '#' && l[0] != '[') if (const size_t e = l.find('='); e != std::string::npos) m[serrer(l.substr(0, e))] = serrer(l.substr(e + 1)); return m; }
bool hexa(const std::string& t, size_t n, u64& v) { if (t.size() != n || t.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return false; v = std::strtoull(t.c_str(), nullptr, 16); return v != 0; }

// Lit un dossier de voiture. Rend faux si ce n'est pas un dossier de voiture ; une voiture fausse est gardee, mais refusee.
bool lire_voiture(const std::wstring& chemin, Voiture& v)
{
    Octets o; if (!lire_fichier(chemin + L"\\vehicule.ini", o, 65536)) return false;
    v.chemin = chemin; v.dossier = utf8(chemin.substr(chemin.find_last_of(L'\\') + 1)); auto f = fiche(o); v.nom = f["nom"].empty() ? v.dossier : f["nom"]; v.version = f["version"]; v.cle = f["cle"]; u64 x = 0; std::string p;
    if (f["format"] != "1") { v.refuser("ce dossier demande un chargeur plus récent"); return true; }
    if (v.dossier.size() > 60 || v.dossier.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) { v.refuser("renommez le dossier : lettres sans accent, chiffres, - et _ seulement"); return true; }
    if (v.cle.empty() || !hexa(f["modele"], 16, v.modele)) { v.refuser("vehicule.ini est incomplet"); return true; }
    if (hexa(f["son"], 8, x)) v.son = u32(x); if (hexa(f["son_secours"], 8, x)) v.son_secours = u32(x);
    const std::wstring d = chemin + L"\\donnees\\";
    if (!lire_fichier(d + L"table.bin", o) || !lire_ecart(o, v.table, p)) { v.refuser(std::string(tr("donnees\\table.bin : ")) + tr(p.empty() ? "absent" : p.c_str())); return true; }
    if (GetFileAttributesW((d + L"conduite.bin").c_str()) != INVALID_FILE_ATTRIBUTES && (!lire_fichier(d + L"conduite.bin", o) || !lire_ecart(o, v.conduite, p))) { v.refuser(std::string(tr("donnees\\conduite.bin : ")) + tr(p.empty() ? "illisible" : p.c_str())); return true; }
    if (GetFileAttributesW((d + L"audio.bin").c_str()) != INVALID_FILE_ATTRIBUTES && (!lire_fichier(d + L"audio.bin", o) || !lire_son(o, v.zones, p))) { v.refuser(std::string(tr("donnees\\audio.bin : ")) + tr(p.empty() ? "illisible" : p.c_str())); return true; }
    if (!lire_fichier(d + L"ressources.txt", o)) { v.refuser("donnees\\ressources.txt est absent"); return true; }
    std::set<std::string> vus;
    for (const auto& l : lignes(o)) {
        if (l.empty() || l[0] == '#') continue; Voiture::Fichier r{}; const size_t e = l.find(' '); r.nom = l.substr(0, e); const std::string h = e == std::string::npos ? "" : serrer(l.substr(e)); const size_t n = r.nom.size(); const std::string fin = n > 4 ? r.nom.substr(n - 4) : "";
        r.sorte = fin == ".zft" ? 3 : fin == ".zmt" ? 11 : 0; if (n < 5 || n > 80 || r.nom.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_.") != std::string::npos || r.nom.find('.') != n - 4 || (!r.sorte && fin != ".zdr") || !hexa(h, r.sorte == 11 ? 8 : 16, r.cle) || !vus.insert(r.nom).second) { v.refuser(tr("donnees\\ressources.txt : ligne fausse « ") + l.substr(0, 60) + tr(" »")); return true; }
        const DWORD a = GetFileAttributesW((chemin + L"\\modeles\\" + large(r.nom)).c_str()); if (a == INVALID_FILE_ATTRIBUTES || a & FILE_ATTRIBUTE_DIRECTORY) { v.refuser(tr("fichier absent : modeles\\") + r.nom); return true; }
        v.fichiers.push_back(std::move(r));
    }
    if (v.fichiers.empty()) { v.refuser("aucun modèle dans ressources.txt"); return true; }
    if (lire_fichier(chemin + L"\\textes.txt", o)) for (const auto& l : lignes(o)) { if (l.size() < 9 || l[0] == '#' || !hexa(l.substr(0, 8), 8, x)) continue; const size_t a = l.find('|'), b = a == std::string::npos ? a : l.find('|', a + 1); if (b == std::string::npos) continue; v.textes.push_back({u32(x), serrer(l.substr(a + 1, b - a - 1)), serrer(l.substr(b + 1))}); }
    WIN32_FIND_DATAW w; const HANDLE h = FindFirstFileW((chemin + L"\\extension\\*.asi").c_str(), &w); if (h != INVALID_HANDLE_VALUE) { do v.extensions.push_back(chemin + L"\\extension\\" + w.cFileName); while (FindNextFileW(h, &w)); FindClose(h); }
    return true;
}
void chercher_voitures()
{
    WIN32_FIND_DATAW w; const HANDLE h = FindFirstFileW((*racine + L"\\mods\\*").c_str(), &w); if (h == INVALID_HANDLE_VALUE) return; std::vector<std::wstring> d;
    do if (w.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY && w.cFileName[0] != '.' && w.cFileName[0] != '_') d.push_back(w.cFileName); while (FindNextFileW(h, &w)); FindClose(h);
    std::sort(d.begin(), d.end(), [](const auto& a, const auto& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; }); size_t autres = 0;
    for (const auto& n : d) {
        auto v = std::make_unique<Voiture>(); if (!lire_voiture(*racine + L"\\mods\\" + n, *v)) { ++autres; continue; }
        voitures->push_back(std::move(v));
    }
    if (autres) journal("%zu autre(s) dossier(s) sans vehicule.ini : ignores", autres);
}

// Une seule voiture par cle et par fichier. La premiere du dossier mods, dans l'ordre des noms, garde sa place.
void ecarter_doubles()
{
    std::set<std::string> cles; std::set<u64> fichiers;
    for (auto& v : *voitures) {
        if (v->etat.load() < 0) continue;
        if (cles.count(v->cle)) { v->refuser(tr("cette voiture est déjà dans un autre dossier (clé ") + v->cle + ")"); continue; }
        const std::string* deux = nullptr; for (const auto& f : v->fichiers) if (fichiers.count(f.cle)) { deux = &f.nom; break; }
        if (deux) { v->refuser(tr("une autre voiture a déjà le fichier ") + *deux); continue; }
        cles.insert(v->cle); for (const auto& f : v->fichiers) fichiers.insert(f.cle);
        journal("trouvee  %s : %s %s, %zu fichiers, %zu textes, %zu zones de son, %zu extension(s)", v->dossier.c_str(), v->nom.c_str(), v->version.c_str(), v->fichiers.size(), v->textes.size(), v->zones.size(), v->extensions.size());
    }
}

// Une voiture dont le son touche les memes octets qu'une voiture precedente garde le son du jeu.
// "tables" recoit une copie de la table des voitures sans leur propre son.
void preparer_son(Lecture& a, std::vector<jeu::ZoneNeuve>& out, std::map<const Voiture*, Ecart>& tables)
{
    std::map<u64, std::pair<Zone, Octets>> zones; std::map<u64, std::vector<std::pair<u32, u32>>> pris; std::map<u64, Octets> origine;
    for (auto& p : *voitures) {
        Voiture& v = *p; if (v.etat.load() < 0 || v.zones.empty()) continue; bool conflit = false; for (const auto& z : v.zones) for (const auto& [d, o] : z.morceaux) for (const auto& [x, y] : pris[z.position]) conflit |= d < y && x < d + o.size();
        const auto sans_son = [&](const char* t) { journal("%s : %s, le son de secours est utilise", v.dossier.c_str(), tr(t)); u32 n = 0; Ecart e = v.table; if (v.son && v.son_secours) for (size_t i = 0; i + 4 <= e.donnees.size(); i += 4) if (lis<u32>(&e.donnees[i]) == v.son) { pose<u32>(&e.donnees[i], v.son_secours); ++n; } tables[&v] = std::move(e); if (!n) journal("%s : aucun son de secours dans sa table", v.dossier.c_str()); };
        if (conflit) { sans_son("une autre voiture utilise la meme place de son"); continue; }
        bool bon = true;
        for (const auto& z : v.zones) if (!zones.count(z.position)) {
            Octets r; if (!a.lire(jeu::AUDIO, z.position, z.range, r) || crc32(r.data(), r.size()) != z.crc) { bon = false; break; }
            Octets x = r; if (z.decode) { x.assign(z.decode, 0); size_t n = 0, l = 0; if (!decoder_zlib(r.data(), r.size(), x.data(), x.size(), n, l) || n != z.decode) { bon = false; break; } }
            zones[z.position] = {{jeu::AUDIO, z.position, z.range, z.decode}, std::move(x)}; origine[z.position] = std::move(r);
        }
        if (!bon) { sans_son("audio.rpf n'est pas celui attendu"); continue; }
        for (const auto& z : v.zones) for (const auto& [d, o] : z.morceaux) { std::memcpy(zones[z.position].second.data() + d, o.data(), o.size()); pris[z.position].emplace_back(d, u32(d + o.size())); }
    }
    for (auto& [p, z] : zones) if (pris.count(p) && !pris[p].empty()) out.push_back({jeu::AUDIO, p, z.first.decode, std::move(origine[p]), std::move(z.second), "son"});
}

bool preparer(std::vector<jeu::ZoneNeuve>& zones, std::string& pourquoi)
{
    const auto bonnes = [] { std::vector<Voiture*> l; for (auto& p : *voitures) if (p->etat.load() >= 0) l.push_back(p.get()); return l; }; if (bonnes().empty()) return true;
    Lecture a; Octets rt, tj(TABLE_TAILLE); size_t n = 0, l = 0;
    if (!a.lire(TABLE.archive, TABLE.position, TABLE.range, rt) || !decoder_zlib(rt.data(), rt.size(), tj.data(), tj.size(), n, l) || n != TABLE.decode) { pourquoi = "packs.rpf n'est pas celui du jeu 1.0.2.1"; return false; }
    Octets rc, cj(CONDUITE_TAILLE); std::vector<std::pair<u32, u32>> blocs;      // blocs de la conduite : place et taille rangee, dans rc
    std::vector<u32> decodes; if (!a.lire(jeu::DATA, CONDUITE, size_t(std::min<u64>(CONDUITE_TAILLE, TAILLES[jeu::DATA] - CONDUITE)), rc)) { pourquoi = "data.rpf n'est pas celui du jeu 1.0.2.1"; return false; }
    for (size_t p = 0, q = 0; q < cj.size();) { if (p >= rc.size() || !decoder_zlib(rc.data() + p, rc.size() - p, cj.data() + q, cj.size() - q, n, l) || !n) { pourquoi = "catalogue de conduite illisible"; return false; } blocs.emplace_back(u32(p), u32(l)); decodes.push_back(u32(n)); q += n; p = (p + l + 15) & ~size_t(15); }
    // Une voiture faite pour une autre version du jeu ne doit rien prendre aux autres : elle part en premier.
    const u32 ct = crc32(tj.data(), tj.size()), cc = crc32(cj.data(), cj.size()); for (Voiture* v : bonnes()) if (v->table.crc != ct || (v->conduite.crc && v->conduite.crc != cc)) v->refuser("cette voiture est faite pour une autre version du jeu");
    ecarter_doubles(); Octets tn, cn;
    for (;;) {      // une voiture qui ne passe pas est refusee, puis on recommence sans elle
        const auto b = bonnes(); zones.clear(); if (b.empty()) return true;
        std::map<const Voiture*, Ecart> sans; preparer_son(a, zones, sans);
        std::vector<const Ecart*> t, c; std::vector<Voiture*> vc; for (Voiture* v : b) { t.push_back(sans.count(v) ? &sans[v] : &v->table); if (!v->conduite.blocs.empty()) { c.push_back(&v->conduite); vc.push_back(v); } }
        int f = -1; std::string p; cn.clear(); if (!c.empty() && !fusion_conduite(cj, c, cn, f, p)) { if (f < 0) { pourquoi = p; return false; } vc[size_t(f)]->refuser(p); continue; }
        std::vector<std::pair<int, u32>> k; size_t libre = 0; if (!fusion_table(tj, t, tn, k, libre, f, p)) { if (f < 0) { pourquoi = p; return false; } b[size_t(f)]->refuser(p); continue; }
        std::map<int, int> par; for (const auto& x : k) ++par[x.first]; for (const auto& [v, m] : par) journal("%s : %d reglage(s) du jeu deja change(s) par une voiture precedente ; la premiere garde la main", b[size_t(v)]->dossier.c_str(), m);
        journal("donnees pretes : %zu voiture(s), %zu avec leur conduite, place libre dans la table %zu Ko", b.size(), c.size(), libre / 1024); break;
    }
    zones.push_back({TABLE.archive, TABLE.position, TABLE.decode, std::move(rt), std::move(tn), "table"});
    if (!cn.empty()) { size_t q = 0; for (size_t i = 0; i < blocs.size(); ++i) { const auto [p, t] = blocs[i]; if (std::memcmp(&cn[q], &cj[q], decodes[i])) zones.push_back({jeu::DATA, CONDUITE + p, decodes[i], Octets(rc.begin() + p, rc.begin() + p + t), Octets(cn.begin() + q, cn.begin() + q + decodes[i]), "conduite"}); q += decodes[i]; } }
    return true;
}
void demarrage(uintptr_t image)
{
    std::string p; if (!jeu::reconnaitre(image, p)) { panne.store(_strdup(tr(p.c_str()))); journal("ARRET : %s", tr(p.c_str())); return; }
    chercher_voitures(); std::vector<jeu::ZoneNeuve> zones; if (!preparer(zones, p)) { for (auto& v : *voitures) if (v->etat.load() >= 0) v->refuser(p); panne.store(_strdup(tr(p.c_str()))); journal("ARRET : %s", tr(p.c_str())); return; }
    std::vector<std::pair<u32, std::string>> textes; for (const auto& v : *voitures) if (v->etat.load() >= 0) for (const auto& t : v->textes) textes.emplace_back(t.cle, francais ? t.fr : t.en);
    const size_t nz = zones.size(), nt = textes.size(); if (!jeu::installer(std::move(zones), std::move(textes), p)) { for (auto& v : *voitures) if (v->etat.load() >= 0) v->refuser(p); panne.store(_strdup(tr(p.c_str()))); journal("ARRET : %s", tr(p.c_str())); return; }
    journal("en place : %zu zones, %zu textes", nz, nt);
}
} // namespace

std::string utf8(const std::wstring& t) { std::string r(size_t(WideCharToMultiByte(CP_UTF8, 0, t.data(), int(t.size()), nullptr, 0, nullptr, nullptr)), 0); WideCharToMultiByte(CP_UTF8, 0, t.data(), int(t.size()), r.data(), int(r.size()), nullptr, nullptr); return r; }
std::wstring large(const std::string& t) { std::wstring r(size_t(MultiByteToWideChar(CP_UTF8, 0, t.data(), int(t.size()), nullptr, 0)), 0); MultiByteToWideChar(CP_UTF8, 0, t.data(), int(t.size()), r.data(), int(r.size())); return r; }
void journal(const char* format, ...) noexcept
{
    char t[1200]; SYSTEMTIME h; GetLocalTime(&h); const int d = std::snprintf(t, sizeof t, "%02d:%02d:%02d.%03d  ", h.wHour, h.wMinute, h.wSecond, h.wMilliseconds); va_list a; va_start(a, format); int n = std::vsnprintf(t + d, sizeof t - size_t(d) - 3, tr(format), a); va_end(a);
    n = d + std::clamp(n, 0, int(sizeof t) - d - 4); t[n++] = '\r'; t[n++] = '\n'; if (f_journal == INVALID_HANDLE_VALUE) return;
    AcquireSRWLockExclusive(&v_journal); DWORD k; (void)WriteFile(f_journal, t, DWORD(n), &k, nullptr); ReleaseSRWLockExclusive(&v_journal);
}

void au_demarrage() noexcept
{
    try {
        std::string p; bool une = false; for (const auto& v : *voitures) une |= v->etat.load() == 0; if (!une) return;
        // Le jeu ne doit jamais lire la table d'une voiture dont il n'a pas les fichiers : il s'arreterait pendant le chargement.
        const auto retirer = [] { const bool ok = jeu::retirer(); journal(ok ? "donnees de voiture retirees : le jeu garde ses propres donnees" : "ATTENTION : le jeu a deja lu la table des voitures ; il peut s'arreter"); return ok; };
        if (!jeu::monter(p)) { for (auto& v : *voitures) if (!v->etat.load()) v->refuser(tr("dossier mods refusé par le jeu : ") + std::string(tr(p.c_str()))); retirer(); return; }
        std::string faute; for (auto& v : *voitures) if (!v->etat.load() && !jeu::enregistrer(*v, p)) { v->refuser(p); faute += (faute.empty() ? "" : ", ") + v->dossier; }
        if (!faute.empty() && retirer()) { for (auto& v : *voitures) if (!v->etat.load()) v->refuser(tr("arrêtée, car une autre voiture est refusée : ") + faute); return; }
        for (auto& v : *voitures) if (!v->etat.load()) { v->etat.store(1, std::memory_order_release); journal("PRETE    %s : %zu fichiers donnes au jeu", v->dossier.c_str(), v->fichiers.size()); for (const auto& e : v->extensions) charger_extension(*v, e); }
        journal("zones servies : %s", jeu::bilan_zones().c_str());
    } catch (...) { journal("erreur au demarrage"); }
}
void au_battement(double dt) noexcept
{
    static bool premier; static double suivi; static int bilans; dernier_battement.store(GetTickCount64()); if (!premier) { premier = true; journal("premier battement"); }
    try { battre_apparition(dt); } catch (...) { }
    battre_extensions(dt);
    suivi += dt; if (suivi > 20 && bilans < 6) { suivi = 0; ++bilans; try { journal("zones servies : %s", jeu::bilan_zones().c_str()); } catch (...) { } }
}

// Pour l'essai hors du jeu et pour les extensions : meme demande que le menu.
extern "C" __declspec(dllexport) int demander_voiture(int numero) { if (!voitures || numero < 0 || size_t(numero) >= voitures->size()) return 0; demander_apparition(numero); return 1; }

extern "C" __declspec(dllexport) void demarrer(const void* image)
{
    static bool deja; if (deja) return; deja = true; const u64 debut = GetTickCount64();
    try {
        wchar_t c[1024]; const DWORD n = GetModuleFileNameW(moi, c, 1024); if (!n || n >= 1024) return; std::wstring d(c, n); const auto parent = [](std::wstring t) { t.resize(t.find_last_of(L'\\')); return t; }; const std::wstring ici = parent(d); racine = new std::wstring(parent(parent(ici)));
        f_journal = CreateFileW((ici + L"\\chargeur.log").c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr); voitures = new Voitures;
        Octets o; std::string l = "auto"; if (lire_fichier(ici + L"\\chargeur.ini", o, 65536)) if (auto f = fiche(o); !f["langue"].empty()) l = f["langue"]; francais = l == "fr" || (l != "en" && PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH); journal("chargeur de voitures %s, jeu : %s", VERSION_CHARGEUR, utf8(*racine).c_str());
        demarrage(reinterpret_cast<uintptr_t>(image)); ouvrir_menu(moi); journal("demarrage du chargeur : %llu ms", GetTickCount64() - debut);
    } catch (...) { panne.store(tr("mémoire insuffisante")); journal("ARRET : memoire"); }
}
BOOL WINAPI DllMain(HINSTANCE m, DWORD raison, void*) { if (raison == DLL_PROCESS_ATTACH) { moi = m; DisableThreadLibraryCalls(m); } return TRUE; }
