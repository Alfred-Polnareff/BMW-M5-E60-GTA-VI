// Accueille les extensions .asi du dossier d'une voiture. Interface VISE 1.1 (licence MIT), reduite au battement et aux commandes du jeu.
#include "jeu.hpp"
#include "vise.h"

namespace {
struct Extension {
    std::string nom; HMODULE module = nullptr; vise_host_api_v1 hote{}; vise_plugin_info_v1 fiche{};
    struct Tic { vise_tick_fn f; void* a; u32 id; }; Tic tics[8]{}; u32 suivant = 1; std::atomic<bool> arretee{false};
};
std::vector<Extension*>* extensions = nullptr; std::atomic<size_t> n_extensions{0};

void VISE_CALL ecrire(void* c, vise_log_level_t n, vise_str_view_t t) { if (t.data) journal("%s[%s] %.*s", n >= VISE_LOG_WARN ? tr("ATTENTION ") : "", static_cast<Extension*>(c)->nom.c_str(), int(std::min<size_t>(t.len, 900)), t.data); }
vise_status_t VISE_CALL ajouter(void* c, vise_tick_fn f, void* a, vise_handle_t* h)
{
    auto& e = *static_cast<Extension*>(c); if (!f || !h) return VISE_ERR_INVALID_ARG;
    for (u32 i = 0; i < 8; ++i) if (!e.tics[i].f) { e.tics[i] = {f, a, e.suivant}; *h = {i + 1, e.suivant++}; return VISE_OK; }
    return VISE_ERR_OUT_OF_MEMORY;
}
vise_status_t VISE_CALL oter(void* c, vise_handle_t h) { auto& e = *static_cast<Extension*>(c); if (!h.id || h.id > 8 || !e.tics[h.id - 1].f || e.tics[h.id - 1].id != h.generation) return VISE_ERR_NOT_FOUND; e.tics[h.id - 1] = {}; return VISE_OK; }
vise_status_t VISE_CALL capacite(void*, vise_str_view_t n, int32_t* oui) { if (!oui || !n.data) return VISE_ERR_INVALID_ARG; const std::string_view t(n.data, n.len); *oui = t == "script_tick" || t == "natives"; return VISE_OK; }
vise_status_t VISE_CALL page(void*, vise_str_view_t, vise_ui_fn, void*, vise_handle_t*) { return VISE_ERR_NOT_SUPPORTED; }
vise_status_t VISE_CALL oter_page(void*, vise_handle_t) { return VISE_ERR_NOT_SUPPORTED; }
vise_status_t VISE_CALL appeler(void*, u64 cle, vise_native_ctx_v1* c)
{
    if (!c || c->size < sizeof *c || c->arg_count > VISE_NATIVE_MAX_ARGS) return VISE_ERR_INVALID_ARG; if (!jeu::sur_le_battement()) return VISE_ERR_UNAVAILABLE;
    u64 r[16]{}; if (!jeu::commande(cle, c->args, int(c->arg_count), r)) return VISE_ERR_NOT_FOUND; c->return_count = VISE_NATIVE_MAX_RETURNS; std::memcpy(c->returns, r, sizeof c->returns); return VISE_OK;
}
vise_status_t VISE_CALL interface_(void*, u32, u32, vise_native_ctx_v1*) { return VISE_ERR_NOT_SUPPORTED; }
vise_status_t VISE_CALL nom_de(void*, vise_str_view_t, u64*) { return VISE_ERR_NOT_FOUND; }

int commencer(vise_plugin_entry_fn f, Extension* e) noexcept { __try { return f(&e->hote, &e->fiche); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
bool tic(const Extension::Tic& t, double dt) noexcept { __try { t.f(t.a, dt); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
} // namespace

void charger_extension(Voiture& v, const std::wstring& chemin) noexcept
{
    try {
        auto* e = new Extension; e->nom = v.dossier; const std::string court = utf8(chemin.substr(chemin.find_last_of(L'\\') + 1));
        e->hote = {sizeof(vise_host_api_v1), VISE_ABI_MAJOR, VISE_ABI_MINOR, e, &ecrire, &ajouter, &oter, &capacite, &page, &oter_page, &appeler, &interface_, &nom_de};
        e->module = LoadLibraryW(chemin.c_str()); const auto f = e->module ? reinterpret_cast<vise_plugin_entry_fn>(reinterpret_cast<void*>(GetProcAddress(e->module, "vise_plugin_init"))) : nullptr;
        if (!f) { journal("extension %s de %s : fichier refuse (erreur %lu)", court.c_str(), v.dossier.c_str(), GetLastError()); return; }
        if (!extensions) { extensions = new std::vector<Extension*>; extensions->reserve(64); }
        if (extensions->size() >= 64) return;
        const int r = commencer(f, e); if (r != VISE_OK) { journal("extension %s de %s : demarrage refuse (%d)", court.c_str(), v.dossier.c_str(), r); return; }
        extensions->push_back(e); n_extensions.store(extensions->size(), std::memory_order_release); journal("extension %s de %s : prete", court.c_str(), v.dossier.c_str());
    } catch (...) { journal("extension de %s : memoire", v.dossier.c_str()); }
}

void battre_extensions(double dt) noexcept
{
    const size_t n = n_extensions.load(std::memory_order_acquire);
    for (size_t i = 0; i < n; ++i) { Extension& e = *(*extensions)[i]; if (e.arretee.load(std::memory_order_relaxed)) continue; for (const auto& t : e.tics) if (const auto k = t; k.f && !tic(k, dt)) { e.arretee.store(true); journal("extension de %s : erreur, elle est arretee", e.nom.c_str()); break; } }
}
