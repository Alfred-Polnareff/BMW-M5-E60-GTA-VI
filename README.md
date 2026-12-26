# BMW M5 E60 (2005) for GTA VI

**A new car, with its own identity. Not a game car with another 3D model.**

![The BMW M5 E60 in Vice City](images/m5_city.jpg)

This mod adds the BMW M5 E60 to GTA VI on PC, with its V10.
The car replaces nothing. All the original cars stay in the game.
You can see it in the traffic, find it parked on the map, open its bonnet and tune it in the garage.

*Version française plus bas.*

## A unique car, not a model swap

A model swap puts a new 3D shape on a car of the game. The old car is lost, and the new one keeps its name, its sound and its handling.
This M5 is a separate car. The game knows it under its own name.

| | Model swap | This M5 |
|---|---|---|
| Place in the game | Replaces a game car | **Added, nothing is lost** |
| Name | Name of the old car | **BMW M5 E60 (2005)** |
| Engine sound | Sound of the old car | **Its own V10 sound** |
| Handling | Handling of the old car | **Its own handling** |
| Lights | Often misplaced | **Every lamp at its real place** |
| Dashboard | Often frozen | **Live speed, revs and gear** |
| Damage | Often wrong or rigid | **The body bends, the windows break** |
| Garage | Parts of the old car | **Parts made or adjusted for the M5** |
| City | Appears as the old car | **Its own traffic share and parked spots** |

## The V10 sound

The M5 has its own V10 engine sound, added to the audio of the game.
It has no turbo noise, like the real car. It idles at 850 rpm and revs to 8,250 rpm.

![The engine bay of the M5](images/m5_engine_bay.jpg)

## Where to find it on the map

- **One fixed place:** an M5 is always planned at Southside Ubermacht Dealers.
- **169 possible parked spots** on the whole map. A spot can be empty.
- **In the traffic:** the M5 stays rare, 2.5% of the cars at most.
- The parked M5s are locked. They have an alarm and need a key.

[![Map of all the places of the M5](images/map_all_locations_en.jpg)](images/map_all_locations_en.jpg)

*Click the map to see it in full size. Red: the fixed place. Black numbers: the parked spots. Pink roads: the traffic.*

## The car

**Driving**
- Rear-wheel drive, 1,755 kg, 520 Nm, 7 gears.
- Top speed set to 305 km/h (190 mph), like an M5 without its limiter.

**Body and interior**
- The four doors, the bonnet and the boot open. The engine is visible.
- The body, the bonnet and the bumpers bend in a crash. The windows break, go up and go down.
- Angel eyes, indicators, brake lights, third brake light and reversing lights, by day and by night.
- Full interior with a first-person view, working mirrors and a live US dashboard.

## The garage

- 44 body parts for the M5: bumpers, splitters, canards, side skirts, exhausts, roof parts, mirrors and light sets.
- 7 BMW rims in their own "OEM" tab.
- 43 window stickers.
- Complete kits at Vice Auto Customs.
- The Brembo brakes, the paints and the other rims come from the game.

![The M5 at Vice Auto Customs](images/m5_garage.jpg)

![The M5 with a street racing kit](images/m5_street_racing_kit.jpg)

## Compatibility and limits

- Game version 1.0.2.1 only.
- The launcher must start the original game file from the game folder.
- Some garage menus are closed for the M5: stripes, liveries, extra diffusers, rear bash bars and four interior menus.
- To spawn the car, press Shift+F12. It is unlocked, not owned, and has no tracker.
- To remove the car, delete its folder.

---

## About this repository

This repository contains the open source code that puts the M5 in the game.
**It does not contain the car files:** the 3D model, the textures, the sounds and the data tables. It does not contain any file of the game.
So, this code alone does not give a playable car.

| Folder | Content |
|---|---|
| `city_extension/source` | The M5 in the traffic, its parked spots, locks, alarm and windows (C++) |
| `tools` | Python tools that build the car folder: car table, handling, engine sound |
| `mods` | Settings and texts of the car, in English and in French |
| `loader` | The program that adds the car folder to the game in memory (C++), and its tests |
| `third_party/vise` | VISE plugin headers (MIT) |

**Build:** install Visual Studio 2022 Build Tools with the C++ tools, then run:

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

The Python tools read your own game folder. Write its path in the variable `GTA6_DIR`.
The comments in the code are mostly in French.

## Licence and credits

- The code is open source, under the [MIT licence](LICENSE). It will stay open source.
- The licence covers the code. It does not cover the pictures.
- Parts of the code come from VISE (zexrox, letilav0) and ViceHook (Ethan Aldrich), also MIT. See [THIRD_PARTY_LICENSES.txt](THIRD_PARTY_LICENSES.txt).
- Map background: [GTAVIMap](https://jeanropke.github.io/GTAVIMap/) by jeanropke.

Free fan project. It is not linked to Rockstar Games, Take-Two or BMW. The names and logos belong to their owners.

---

# Français

**Une nouvelle voiture, avec sa propre identité. Ce n'est pas une voiture du jeu avec un autre modèle 3D.**

Ce mod ajoute la BMW M5 E60 à GTA VI sur PC, avec son V10. Elle ne remplace aucune voiture.

## Une voiture unique

- **Son nom :** le jeu la connaît sous le nom « BMW M5 E60 (2005) ».
- **Son son :** un son de V10 propre à la voiture, ajouté à l'audio du jeu, sans bruit de turbo.
- **Sa conduite :** propulsion, 1 755 kg, 520 Nm, 7 rapports, 8 250 tr/min, 305 km/h.
- **Ses feux et son compteur :** chaque feu est à sa vraie place. La vitesse, le régime et le rapport sont en direct.
- **Ses dégâts :** la carrosserie plie et les vitres cassent.
- **Son garage :** 44 pièces de carrosserie, 7 jantes BMW dans un onglet « OEM » et 43 autocollants. Les freins Brembo, les peintures et les autres jantes viennent du jeu.

## Où la trouver sur la carte

- **Un endroit fixe :** une M5 est toujours prévue chez Southside Ubermacht Dealers.
- **169 places garées possibles** sur toute la carte. Une place peut être vide.
- **Dans la circulation :** la M5 reste rare, 2,5 % des voitures au maximum.
- Les M5 garées sont fermées. Elles ont une alarme et demandent une clé.

[![Carte de toutes les places de la M5](images/carte_toutes_les_places_fr.jpg)](images/carte_toutes_les_places_fr.jpg)

*Cliquez sur la carte pour la voir en grand.*

## Le dépôt

Ce dépôt contient le code ouvert qui met la M5 dans le jeu, sous licence MIT. Le code restera ouvert.
**Il ne contient pas les fichiers de la voiture** (modèle 3D, textures, sons, tables), ni aucun fichier du jeu. Ce code seul ne donne donc pas une voiture jouable.
La licence couvre le code. Elle ne couvre pas les images.

Version du jeu : 1.0.2.1 seulement. Pour construire le code, installez les outils C++ de Visual Studio 2022, puis lancez `build.ps1`.

Projet de fan gratuit, sans lien avec Rockstar Games, Take-Two ou BMW.