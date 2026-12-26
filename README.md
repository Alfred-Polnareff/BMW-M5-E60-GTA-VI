# BMW M5 E60 add-on for GTA VI (PC)

![BMW M5 E60](images/bmw_m5_e60.png)

A car loader and the code of an added car: the BMW M5 E60 (2005) with its V10.
The car replaces nothing. All the original cars stay in the game. No game file is changed on the disk.

*Version française plus bas.*

## What is in this repository

| Folder | Content |
|---|---|
| `loader/source` | The shared car loader (C++): reads each car folder in `mods`, adds it to the game data in memory, opens the Shift+F12 menu |
| `loader/tests` | Offline tests of the loader. They need files made from your own copy of the game |
| `city_extension/source` | The M5 in the traffic, 169 possible parked places, locks and alarm, window control (C++) |
| `tools` | Python tools that build a car folder: car table, handling, engine sound |
| `mods` | Settings and texts of the loader and of the car, in English and in French |
| `third_party/vise` | VISE plugin headers (MIT) |

The comments in the code are mostly in French.

## What is NOT in this repository

- No file of the game.
- No 3D model, texture, sound or data table of the car. They are not covered by the licence of this repository.

So, this code alone does not give a playable car. You need a car folder in `mods`.

## Features

- One folder per car. Delete the folder, and the car is gone.
- Up to 7 cars at the same time.
- Spawn menu: Shift+F12. The car is unlocked, not owned, and has no tracker.
- Menus, part names and logs in English and in French.
- If a car is refused, the game keeps its own data. `mods/_chargeur/chargeur.log` gives the reason.

## Build

1. Install Visual Studio 2022 Build Tools with the C++ tools.
2. Run:

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

The files are in `build`: `rpcrt4.dll`, `mods/_chargeur/chargeur.dll` and `mods/BMW_M5_E60/extension/m5_circulation.asi`.

The Python tools read your own game folder. Write its path in the variable `GTA6_DIR`.

## Compatibility

- Game version 1.0.2.1 only.
- The launcher must start the original game file from the game folder.

## Licence

- The code is open source, under the [MIT licence](LICENSE). It will stay open source.
- Parts come from VISE (zexrox, letilav0) and ViceHook (Ethan Aldrich), also MIT. See [THIRD_PARTY_LICENSES.txt](THIRD_PARTY_LICENSES.txt).

Free fan project. It is not linked to Rockstar Games, Take-Two or BMW. The names and logos belong to their owners.

---

## Français

Ce dépôt contient le code d'un chargeur de voitures et d'une voiture ajoutée : la BMW M5 E60 (2005) avec son V10.
La voiture ne remplace rien. Aucun fichier du jeu n'est changé sur le disque.

**Contenu :** le chargeur (`loader`), l'extension de la ville (`city_extension`), les outils Python (`tools`), les réglages et les textes (`mods`).

**Absent du dépôt :** les fichiers du jeu, ainsi que les modèles 3D, les textures, les sons et les tables de la voiture. La licence de ce dépôt ne les couvre pas. Ce code seul ne donne donc pas une voiture jouable.

**Construire :** installez les outils C++ de Visual Studio 2022, puis lancez `build.ps1`.

**Licence :** MIT. Le code est ouvert et restera ouvert.

Projet de fan gratuit, sans lien avec Rockstar Games, Take-Two ou BMW.
