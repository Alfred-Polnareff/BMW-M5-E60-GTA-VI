// Porte du chargeur. Le jeu demande rpcrt4.dll au debut, avant d'ouvrir ses archives. Le lanceur prend ce fichier dans le dossier du jeu.
// La porte ouvre mods\_chargeur\chargeur.dll et l'appelle. Sans ce fichier, elle ne fait rien.
// Aucun import, aucune bibliotheque C : le lanceur remplit les imports a sa maniere. Les fonctions de Windows sont lues dans kernel32.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winternl.h>
#include <intrin.h>
using u8 = unsigned char; using u32 = unsigned; using u64 = unsigned long long;

#pragma function(memset)
extern "C" void* __cdecl memset(void* d, int v, size_t n) { __stosb(static_cast<u8*>(d), static_cast<u8>(v), n); return d; }

namespace {
constexpr u32 DATE = 0x6AF783D4, TAILLE = 0x0B06D000, IAT_CREATEFILEW = 0x6793900;
const wchar_t* const volatile CHEMINS[2] = {L"G:\\mods\\_chargeur\\chargeur.dll", L"mods\\_chargeur\\chargeur.dll"};      // adresses absolues : le fichier garde une table de deplacement

void* module_kernel32()
{
    const auto* peb = reinterpret_cast<const PEB*>(__readgsqword(0x60)); const LIST_ENTRY* tete = &peb->Ldr->InMemoryOrderModuleList;
    for (const LIST_ENTRY* e = tete->Flink; e != tete; e = e->Flink) {
        const auto* m = CONTAINING_RECORD(e, LDR_DATA_TABLE_ENTRY, InMemoryOrderLinks); const UNICODE_STRING& n = m->FullDllName; const int l = n.Length / 2;
        static const char NOM[] = "\\kernel32.dll"; const int k = int(sizeof NOM) - 1; if (l < k || !m->DllBase) continue;
        bool ok = true; for (int i = 0; i < k && ok; ++i) { wchar_t c = n.Buffer[l - k + i]; if (c >= 'A' && c <= 'Z') c += 32; ok = c == static_cast<wchar_t>(NOM[i]); }
        if (ok) return m->DllBase;
    }
    return nullptr;
}
void* fonction(void* module, const char* nom)
{
    const auto* b = static_cast<const u8*>(module); const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(b + reinterpret_cast<const IMAGE_DOS_HEADER*>(b)->e_lfanew);
    const auto& r = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT]; if (!r.VirtualAddress) return nullptr;
    const auto* x = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(b + r.VirtualAddress); const auto* noms = reinterpret_cast<const u32*>(b + x->AddressOfNames);
    for (u32 i = 0; i < x->NumberOfNames; ++i) {
        const char* n = reinterpret_cast<const char*>(b + noms[i]); int k = 0; while (n[k] && n[k] == nom[k]) ++k; if (n[k] || nom[k]) continue;
        const u32 f = reinterpret_cast<const u32*>(b + x->AddressOfFunctions)[reinterpret_cast<const unsigned short*>(b + x->AddressOfNameOrdinals)[i]];
        return f >= r.VirtualAddress && f < r.VirtualAddress + r.Size ? nullptr : const_cast<u8*>(b + f);
    }
    return nullptr;
}
bool est_le_jeu(const u8* b)
{
    const auto* d = reinterpret_cast<const IMAGE_DOS_HEADER*>(b); if (d->e_magic != IMAGE_DOS_SIGNATURE || d->e_lfanew < 64 || d->e_lfanew > 3000) return false;
    const auto* n = reinterpret_cast<const IMAGE_NT_HEADERS64*>(b + d->e_lfanew); return n->Signature == IMAGE_NT_SIGNATURE && n->FileHeader.TimeDateStamp == DATE && n->OptionalHeader.SizeOfImage == TAILLE;
}
wchar_t reel[1024];
void ouvrir()
{
    void* k = module_kernel32(); if (!k) return;
    const auto question = reinterpret_cast<decltype(&VirtualQuery)>(fonction(k, "VirtualQuery")); const auto fermer = reinterpret_cast<decltype(&CloseHandle)>(fonction(k, "CloseHandle"));
    const auto vrai = reinterpret_cast<decltype(&GetFinalPathNameByHandleW)>(fonction(k, "GetFinalPathNameByHandleW")); const auto charger = reinterpret_cast<decltype(&LoadLibraryW)>(fonction(k, "LoadLibraryW"));
    const auto adresse = reinterpret_cast<decltype(&GetProcAddress)>(fonction(k, "GetProcAddress")); if (!question || !fermer || !vrai || !charger || !adresse) return;
    const u8* jeu = nullptr; MEMORY_BASIC_INFORMATION m;
    for (const u8* p = nullptr; question(p, &m, sizeof m); p = static_cast<const u8*>(m.BaseAddress) + m.RegionSize) {
        if (m.State != MEM_COMMIT || m.BaseAddress != m.AllocationBase || m.RegionSize < 4096 || m.Protect & (PAGE_NOACCESS | PAGE_GUARD) || m.Protect == PAGE_EXECUTE) continue;
        const auto* b = static_cast<const u8*>(m.BaseAddress); if (!est_le_jeu(b)) continue;
        // Une simple copie du fichier en memoire a la meme tete. Dans le vrai jeu, la place de CreateFileW appartient au meme bloc et mene a du code.
        MEMORY_BASIC_INFORMATION q; const auto* place = reinterpret_cast<void* const*>(b + IAT_CREATEFILEW);
        if (!question(place, &q, sizeof q) || q.State != MEM_COMMIT || q.AllocationBase != m.AllocationBase || q.Protect & (PAGE_NOACCESS | PAGE_GUARD) || !*place) continue;
        if (!question(*place, &q, sizeof q) || q.State != MEM_COMMIT || !(q.Protect & 0xF0)) continue;
        jeu = b; break;
    }
    if (!jeu) return;
    const auto ouvre = *reinterpret_cast<decltype(&CreateFileW) const*>(jeu + IAT_CREATEFILEW); if (!ouvre) return;
    for (int i = 0; i < 2; ++i) {
        const HANDLE h = ouvre(CHEMINS[i], GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr); if (h == INVALID_HANDLE_VALUE || !h) continue;
        const DWORD n = vrai(h, reel, 1023, 0); fermer(h); if (!n || n >= 1023) return;
        const wchar_t* c = reel; if (c[0] == '\\' && c[1] == '\\' && c[2] == '?' && c[3] == '\\' && c[5] == ':') c += 4;      // sans le prefixe \\?\ pour un disque simple
        if (const HMODULE d = charger(c)) if (const auto f = reinterpret_cast<void (*)(const void*)>(reinterpret_cast<void*>(adresse(d, "demarrer")))) f(jeu);
        return;
    }
}
} // namespace

// Le jeu lit cette fonction dans rpcrt4.dll : un identifiant de 16 octets au hasard (version 4).
extern "C" long __stdcall UuidCreate(u8* id)
{
    static volatile long long suite; u64 a = __rdtsc() ^ reinterpret_cast<u64>(&a), g = 0x9E3779B97F4A7C15ull;
    a += g * static_cast<u64>(_InterlockedIncrement64(&suite));
    for (int k = 0; k < 2; ++k) { a += g; u64 z = a ^ __rdtsc(); z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull; z = (z ^ z >> 27) * 0x94D049BB133111EBull; z ^= z >> 31; for (int i = 0; i < 8; ++i) id[8 * k + i] = static_cast<u8>(z >> 8 * i); }
    id[7] = (id[7] & 0x0F) | 0x40; id[8] = (id[8] & 0x3F) | 0x80; return 0;
}

extern "C" BOOL __stdcall entree(HINSTANCE, DWORD raison, void*)
{
    if (raison == DLL_PROCESS_ATTACH) ouvrir();
    return TRUE;
}
