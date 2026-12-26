// Menu simple : Maj+F12 l'ouvre et le ferme. Fenetre Windows posee sur le jeu, sans prendre la main sur la souris ni sur le clavier.
#include "commun.hpp"
#include <algorithm>
#include <cstdarg>

std::atomic<u64> dernier_battement{0};
namespace {
constexpr UINT WM_TOUCHE = WM_APP + 1, WM_MESSAGE = WM_APP + 2; constexpr UINT_PTR MINUTERIE = 1;
HWND fenetre = nullptr; HHOOK crochet = nullptr; HMODULE moi = nullptr; bool ouvert = false, avant = false; int choix = 0; float echelle = 1; HFONT police = nullptr, gras = nullptr; int taille_police = 0;
SRWLOCK v_message = SRWLOCK_INIT; char message[240]; std::atomic<u64> message_fin{0};

HWND jeu_devant() { const HWND f = GetForegroundWindow(); DWORD p = 0; if (!f || f == fenetre) return nullptr; GetWindowThreadProcessId(f, &p); return p == GetCurrentProcessId() ? f : nullptr; }
LRESULT CALLBACK clavier(int code, WPARAM w, LPARAM l)      // seulement pendant que le menu est ouvert : le jeu ne recoit pas ces touches
{
    if (code == HC_ACTION && ouvert && jeu_devant()) {
        const auto& k = *reinterpret_cast<const KBDLLHOOKSTRUCT*>(l); const DWORD t = k.vkCode;
        if (t == VK_UP || t == VK_DOWN || t == VK_RETURN || t == VK_ESCAPE) { if (w == WM_KEYDOWN || w == WM_SYSKEYDOWN) PostMessageW(fenetre, WM_TOUCHE, t, 0); return 1; }
    }
    return CallNextHookEx(crochet, code, w, l);
}
void basculer(bool oui)
{
    if (oui == ouvert) return; ouvert = oui; message_fin.store(0);
    if (oui) { const int n = int(voitures->size()); choix = std::clamp(choix, 0, std::max(0, n - 1)); crochet = SetWindowsHookExW(WH_KEYBOARD_LL, &clavier, moi, 0); } else if (crochet) { UnhookWindowsHookEx(crochet); crochet = nullptr; }
    journal(oui ? "menu ouvert" : "menu ferme");
}
bool jeu_pret() { const u64 d = dernier_battement.load(); return d && GetTickCount64() - d < 3000; }
void touche(WPARAM t)
{
    if (!ouvert) return; const int n = int(voitures->size());
    if (t == VK_ESCAPE) return basculer(false);
    if (!n) return;
    if (t == VK_UP) choix = (choix + n - 1) % n; else if (t == VK_DOWN) choix = (choix + 1) % n;
    else if (t == VK_RETURN) {
        const Voiture& v = *(*voitures)[size_t(choix)]; const int e = v.etat.load(std::memory_order_acquire);
        if (panne.load()) return;
        if (e < 0) dire("%s : %s", v.nom.c_str(), v.raison.c_str()); else if (!e || !jeu_pret()) dire("Le jeu n'est pas prêt. Entrez d'abord dans une partie."); else { basculer(false); dire("%s : demande envoyée…", v.nom.c_str()); demander_apparition(choix); }
    }
}

struct Ligne { std::wstring t; COLORREF c; bool grasse, choisie; };
std::vector<Ligne> lignes()
{
    constexpr COLORREF BLANC = RGB(240, 240, 240), GRIS = RGB(160, 165, 172), ORANGE = RGB(255, 170, 60), ROUGE = RGB(255, 110, 100); std::vector<Ligne> l; const u64 fin = message_fin.load(), t = GetTickCount64(); std::string m;
    if (t < fin) { AcquireSRWLockShared(&v_message); m = message; ReleaseSRWLockShared(&v_message); }
    if (ouvert) {
        l.push_back({large(tr("Voitures ajoutées")), ORANGE, true, false}); int i = 0;
        for (const auto& v : *voitures) { const int e = v->etat.load(std::memory_order_acquire); l.push_back({large(v->nom.empty() ? v->dossier : v->nom) + large(e < 0 ? tr("  (refusée)") : e ? "" : tr("  (en attente du jeu)")), e > 0 ? BLANC : GRIS, false, i++ == choix}); }
        if (voitures->empty()) l.push_back({large(tr("Aucune voiture dans le dossier mods")), GRIS, false, false});
        if (const char* p = panne.load()) l.push_back({large(tr("Chargeur arrêté : ")) + large(p), ROUGE, false, false});
        l.push_back({large(tr("Haut / Bas : choisir     Entrée : faire apparaître     Échap : fermer")), GRIS, false, false});
    }
    if (!m.empty()) l.push_back({large(m), ORANGE, false, false});
    return l;
}
void dessiner(HDC dc, const RECT& r)
{
    const HDC m = CreateCompatibleDC(dc); const HBITMAP b = CreateCompatibleBitmap(dc, r.right, r.bottom); const HGDIOBJ a = SelectObject(m, b); const HBRUSH fond = CreateSolidBrush(RGB(18, 20, 24)), clair = CreateSolidBrush(RGB(58, 66, 80)); FillRect(m, &r, fond); SetBkMode(m, TRANSPARENT);
    const int h = int(30 * echelle), marge = int(16 * echelle); int y = marge / 2;
    for (const auto& l : lignes()) { RECT q{marge, y, r.right - marge, y + h}; if (l.choisie) { RECT f{marge / 2, y, r.right - marge / 2, y + h}; FillRect(m, &f, clair); } SelectObject(m, l.grasse ? gras : police); SetTextColor(m, l.c); DrawTextW(m, l.t.c_str(), int(l.t.size()), &q, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX); y += h; }
    BitBlt(dc, 0, 0, r.right, r.bottom, m, 0, 0, SRCCOPY); SelectObject(m, a); DeleteObject(fond); DeleteObject(clair); DeleteObject(b); DeleteDC(m);
}
void placer()
{
    const HWND j = jeu_devant(); const auto l = j ? lignes() : std::vector<Ligne>{}; if (l.empty()) { if (IsWindowVisible(fenetre)) ShowWindow(fenetre, SW_HIDE); return; }
    RECT c{}; GetClientRect(j, &c); POINT o{0, 0}; ClientToScreen(j, &o); echelle = std::clamp(float(c.bottom) / 1080.0f, 0.7f, 3.0f); const int t = int(19 * echelle);
    if (t != taille_police) { if (police) { DeleteObject(police); DeleteObject(gras); } taille_police = t; police = CreateFontW(-t, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); gras = CreateFontW(-t, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); }
    const int large_ = std::min(int(620 * echelle), std::max(int(c.right) - 20, 200)), haut = int(30 * echelle) * int(l.size()) + int(16 * echelle);
    SetWindowPos(fenetre, HWND_TOPMOST, o.x + int(40 * echelle), o.y + int(40 * echelle), large_, haut, SWP_NOACTIVATE | SWP_SHOWWINDOW); InvalidateRect(fenetre, nullptr, FALSE);
}
LRESULT CALLBACK procedure(HWND w, UINT m, WPARAM a, LPARAM b)
{
    switch (m) {
    case WM_TIMER: {
        const bool bas = (GetAsyncKeyState(VK_SHIFT) & 0x8000) && (GetAsyncKeyState(VK_F12) & 0x8000); const bool devant = jeu_devant() != nullptr;
        if (bas && !avant && devant) basculer(!ouvert); avant = bas; if (ouvert && !devant && GetForegroundWindow()) basculer(false);
        static int n; if (++n % 4 == 0 || (bas && devant)) placer(); return 0; }
    case WM_TOUCHE: touche(a); placer(); return 0;
    case WM_MESSAGE: placer(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_PAINT: { PAINTSTRUCT p; const HDC d = BeginPaint(w, &p); RECT r; GetClientRect(w, &r); dessiner(d, r); EndPaint(w, &p); return 0; }
    default: return DefWindowProcW(w, m, a, b);
    }
}
DWORD WINAPI fil(void*)
{
    if (const auto f = reinterpret_cast<HANDLE (WINAPI*)(HANDLE)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext")))) f(reinterpret_cast<HANDLE>(-4));      // vraies positions d'ecran
    WNDCLASSW c{}; c.lpfnWndProc = &procedure; c.hInstance = moi; c.lpszClassName = L"ChargeurDeVoitures"; RegisterClassW(&c);
    fenetre = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW, c.lpszClassName, L"Voitures / Cars", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, moi, nullptr);
    if (!fenetre) { journal("menu : fenetre refusee (%lu)", GetLastError()); return 0; }
    SetLayeredWindowAttributes(fenetre, 0, 235, LWA_ALPHA); SetTimer(fenetre, MINUTERIE, 25, nullptr); journal("menu pret : Maj+F12");
    MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
} // namespace

void dire(const char* format, ...) noexcept
{
    va_list a; va_start(a, format); AcquireSRWLockExclusive(&v_message); std::vsnprintf(message, sizeof message, tr(format), a); ReleaseSRWLockExclusive(&v_message); va_end(a);
    message_fin.store(GetTickCount64() + 6000); if (fenetre) PostMessageW(fenetre, WM_MESSAGE, 0, 0);
}
void ouvrir_menu(HMODULE module) noexcept { moi = module; if (const HANDLE h = CreateThread(nullptr, 0, &fil, nullptr, 0, nullptr)) CloseHandle(h); else journal("menu : fil refuse"); }
