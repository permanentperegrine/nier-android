# Nier Duo

An **unofficial fan project**: NieR:Automata on Android handhelds with two screens, with a live companion screen in the style of the game's own menu.

It runs **your own copy** of NieR:Automata The End of YoRHa Edition (Nintendo Switch, update 1.0.3) natively: no emulator,
and no game files in this repository or in the APK.

This is a fork of [nier-android](https://github.com/Brandon04Gonzalez/nier-android) by Brandon04Gonzalez, who made the
port itself and has stopped maintaining it. The hard part, getting the game to run on Android at all, is their work, on top
of BelmanteGu's runtime ([credits](#credits-and-license)). The fork adds the companion screen, fixes and a lot of speed.

> [!IMPORTANT]
> **No game files are included, here or in the APK.** You need your own legally dumped copy of the game, with update 1.0.3,
> and your own keys. How to dump them is **not** covered here. Please do not ask for game files or keys.

NieR:Automata is © SQUARE ENIX. This is an unofficial fan project, not affiliated with or endorsed by SQUARE ENIX,
PlatinumGames, Virtuos or Nintendo.

<p align="center"><img src="docs/images/amusement-park.jpg" width="640" alt="The amusement park on the main screen; the live map with buttons for pod, weapon set and item on the second screen"></p>

| City Ruins | Desert | Items |
|---|---|---|
| ![City Ruins with the live map and its objective areas](docs/images/city-ruins.jpg) | ![Desert with the live map](docs/images/desert.jpg) | ![Fishing, with the list of items on the second screen](docs/images/items.jpg) |

## The companion screen

- **Map:** the game's own map, live, and it stays when the game's minimap fades. Pinch to zoom, drag to look around, double
  tap to come back to yourself. Tap an objective to see its quest (from 1.2 on). Hold a finger on a spot to set the game's own map marker there, the same as on the pause menu's map, and on the marker to remove it. The minimap on the main screen is hidden meanwhile (from 1.1 on); **Second screen → Main screen minimap** shows it again.
- **Next to the map:** three buttons for your pod, your weapon set and a consumable. Tap to use or switch, hold to choose from a list, swipe the
  pod to change pods.
- **Quests:** active, cleared and all.
- **Items:** in the game's categories. Tap one that can be used to use it.
- **Weapons:** switch between your two sets and change what is in them.
- **Skills:** choose pod programs and your chip sets.
- Its tabs and buttons have the sounds of the game's own menu.

It dims while the game is paused, in a menu or in a cutscene. The changes go through the game's own functions, but
**export your saves** (in the launcher) before you rely on it.

## What else is different from the original port

- **Faster.** See [Speed](#speed).
- **The ambient light is right.** Shaded places were far too dark, and some flickered.
- **3D upscaling** with FSR 1 or Snapdragon GSR 1.
- **Compressed dumps** (`.nsz`, `.xcz`) work directly, and the app shows what is inside your files.
- **Item pickup messages** show their text again.
- **Achievements** (from 1.2 on): the game's own, which its Switch version neither shows nor keeps. A popup when you earn one, and a
  list during play. Those that tell the story are in a closed part of it until you earn them. What you had earned before is taken from your save, as far as it tells.
- **Frame generation** (experimental, from 1.2 on), for a screen with 120 Hz. See [Options](#options).
- **Settings during play:** swipe in from the right edge of the screen, or press Back. Also on devices with one screen.

## Install

1. Copy to the phone (the Download folder is fine): your **base game** (`.xci`, `.nsp` or a compressed `.nsz` / `.xcz`, US `010056B015FE8000`),
   **update 1.0.3** (`.nsp` or `.nsz`, `010056B015FE8800`, v131072, about 24 MB; not needed if the base game's file has it inside; another region's copy needs its own region's update, e.g. `0100B8E016F76800` for the Asian `0100B8E016F76000`) and your `prod.keys` (and `title.keys` if your
   dump needs it).
2. Install **Nier Duo** (up to 1.0.1: Nier Automata Duo) from the [Releases](../../releases) page and open it; allow "All files access".
3. In **Game setup**, choose your **Base game**, your **Keys** and **Update 1.0.3** (or just press the big button: it asks for what
   is missing, in that order).
4. Press **Prepare the game** and keep the app open: it writes the game with its update to
   `Internal storage/NieR Automata` (about 12 GB; you need that much free space, plus the size of the largest game
   file, about 2.4 GB, while it writes; a `.nsz` / `.xcz` can need about 12 GB more until it ends, to unpack it) and translates its shaders for your GPU. Once.
5. On an AYN Thor with the Snapdragon 8 Gen 2, the right performance mode is turned on by itself (from 1.0.1 on). On a similar device, set **Performance → Performance mode** to "Balanced" and the **Frame rate** to 60 (up to 1.1: **Speed settings** to "AYN Thor and similar").
6. Optional, on an Adreno or Mali GPU: **Game setup → GPU driver → Import driver** takes a custom GPU driver (a `.zip`). On a Snapdragon device (Adreno 6xx, 7xx or
   8xx but the 710 and 720, Android 11 or newer) the app offers to download and install [PurpleVK](https://github.com/MrPurple666/purple-turnip/releases) itself, at each start until you have a
   driver or choose **Don't show again**. This fork was tested with it most, on an Adreno 740; other GPUs are untested with it. The system's driver works there too. That
   download is the only thing that the app uses the internet for.
   On a Mali GPU it takes [MaliSX2](https://github.com/bmdhacks/malisx2/releases) (experimental: the game ran with it in a short try on a Pixel 9a, and was not shown to be faster). On a Pixel use 0.7.3 or newer: older ones make the phone restart.
7. Press **Play**. After that, the base game and update files can be deleted from the phone if you need the space.

**Coming from the original port?** Both apps can be installed side by side and use the same `NieR Automata` folder, so the
prepared game, your settings and your saves are there at once. Give the new app the file access, and choose your GPU driver again if you use one.
Export your saves first, and do not run both at the same time.

## The game on an SD card (experimental, from 1.1 on)

The big part of the game, about 11 of its 12 GB, can be on an SD card. Saves, settings and shaders stay on internal storage.

- **Game setup → Game's location → Change.** A prepared game is copied to the card and checked; the files on internal
  storage stay until you delete them there. A game that is not prepared yet can be prepared directly on the card.
- **The card:** a known brand with at least 12 GB free that reads at about 100 MB/s. One marked U1 / V10 is enough to play,
  one marked U3 / V30 should copy faster. At 23 MB/s, the copy and the check of it take ten minutes or more.
- **Do not take the card out while you play:** the game closes, and what was not saved is lost. If the card is missing, the app says so.
- On Android 10, uninstalling the app deletes the files on the card.

It was played for a few minutes, on one AYN Thor Max with one card: loading and transports felt normal, no objects appeared late,
and the reads from the card, mostly 90 to 170 MB/s, did not slow the game down. Please report how yours does in [Issues](../../issues).

## Preparing the data on a PC (optional)

The phone does all of this by itself now. If you prefer to prepare the data folder on a PC, you need Windows, [Python 3](https://www.python.org/), the [.NET 10 SDK](https://dotnet.microsoft.com/), CMake and
Ninja (`pip install cmake ninja`), a C++ compiler (Visual Studio Build Tools, run the commands from a *Developer
PowerShell*), your dumps of the **base game** (`.xci` or `.nsp`, `010056B015FE8000`) and **update 1.0.3**
(`010056B015FE8800`, v131072), and your `prod.keys` and `title.keys`. From a clone of this repository:
```powershell
# 1. the importer, then the game's files with the update applied (about 12 GB, a few minutes)
cmake -S android/wonder/importer -B private/build/importer -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build private/build/importer
private\build\importer\nximport.exe --exefs --title 010056B015FE8000 --out private\nier prod.keys title.keys `
  "NieR base game.xci" "NieR update 1.0.3.nsp"
# 2. the shaders: out of the game's CPK, then to SPIR-V with Ryujinx's translator (Ryubing's source first)
python games/p5r/tools/cpk.py private/nier/extract/romfs/data000.cpk --extract private/nier/extract/cpk --grep shader
python games/nier/tools/nier_shaders.py private/nier/extract/cpk private/nier/shaders_extracted/nier
mkdir private\third_party\ryubing
curl.exe -L -o private\third_party\ryubing.tar.gz https://codeberg.org/Software_arch/Ryubing/archive/a82350bb77.tar.gz
tar -xzf private\third_party\ryubing.tar.gz -C private\third_party\ryubing --strip-components=1
dotnet build tools/maxwell/spirv_harness -c Release -p:NxBuildDir=spirv_harness_nier
dotnet private/build/spirv_harness_nier/bin/Release/net10.0/spirv_harness.dll --batch private/nier/shaders_extracted `
  --out private/nier/spirv --jobs 8 --no-val
```
Then copy `private\nier\exefs`, `private\nier\extract\romfs` and `private\nier\spirv` to the phone, into
`Internal storage/NieR Automata/` (so that `NieR Automata/exefs/main`, `NieR Automata/extract/romfs/data000.cpk` and
`NieR Automata/spirv/results.tsv` exist). Keep that data to yourself: it is made from your copy of the game.


### Options

Resolution (360p to 1080p), fullscreen (stretch), graphics (texture detail; starts at medium on a Snapdragon 8 Gen 2, 8s Gen 4, 8 Gen 3 or newer 8-series chip, else at low), 30 or 60 fps, shadows, minimum dynamic
resolution, bloom, FPS counter, touch controls (size, opacity, a layout editor with L3/R3), touch stick
and camera sensitivity, gamepad layout (Nintendo or Xbox; an AYN Thor starts with the one that its buttons show), text and subtitle language, mods (install a `.zip` with a
`romfs` folder, or a `.cpk`, and turn them on or off), custom GPU drivers (Turnip for Adreno, MaliSX2 for Mali), save import/export, log export, and
a home screen shortcut with a picture of your own. Settings that your device has no use for are not shown, such as those of the second screen on a phone with one.

**Automatic backups** (in **Saves and mods**): each time you save in the game, the app makes a copy of your saves, and keeps the last 10. Choose
one there to restore it. They are ZIP files in `Internal storage/NieR Automata/user/save_backups`, which **Import** takes too.

**Skip this launcher** starts the game as soon as the app is opened. From 1.1 on it turns itself on once the game has run, unless you
chose a value yourself. The launcher still shows after a crash or a start that did not get into the game. To get back to it for saves,
mods, the GPU driver or the game's files, press **Open the launcher** in the menu below, which has this setting too.

During play, press **Back** or **swipe down from the top edge of the screen** for a strip with two tabs, **Achievements** and **Settings**. When Back
opened it, the controller works the menu instead of the game until it closes: the d-pad or left stick moves, A chooses, B goes back,
L and R change the tab, and ZL and ZR change the page of the settings.
A **swipe in from the right edge** goes straight to the settings. They open in a panel at the side of the game's screen, while the game goes on. It has the launcher's tabs, and a first one, **Quick**, with the performance mode, the frame rate and frame generation; **Performance** has these too, and upscaling, shadows and the fps counter. Touch a setting to see its choices. In each tab, those that change at once come first,
the others are below "From the next start of the game". The logs can be exported to Download from **Game and app**. If your
controller has no minus button, set **Back button in the game** to **Minus button**: Back then opens the game's shortcut menu, and the
two swipes still work.

**D-pad while you play** (in **Controls**, off by default) gives the d-pad other uses, for those who have its shortcuts on the second screen:
up and down switch the camera between three distances, near, normal and far, and right keeps the pod firing until you press it again. The distance stays as it is where the game shows the action from the side or from above. In menus the d-pad works as always.

**Performance mode** sets the resolution and what makes the port faster together:

| Mode | 3D picture |
|---|---|
| Standard (from the start; the safest on any device) | 720p, lowered to 60% when the GPU is behind |
| Battery saver | always 70% of 1080p, for less power |
| Battery saver with frame generation | the same at 40 fps with frame generation: on an AYN Thor about a quarter less power than 60 fps |
| Balanced (from the start on an AYN Thor) | 70 to 100% of 1080p, as high as the GPU can hold |
| Smoothest | always 50% of 1080p |
| Full 1080p | 1080p, never lowered |
| Balanced at 720p (not in 1.2.0 yet) | 60 to 100% of 720p, as high as the GPU can hold: for devices too slow for 1080p |

**Frame rate**, right below it, is a choice of its own that only **Battery saver with frame generation** changes, and it changes at once during play: 30 (from the start), 40, or 60 (from the start on an AYN Thor). On a Thor 40 fps takes nearly a third less power than 60.

**Frame generation** (experimental, off by default), below that, makes motion look smoother: it draws an extra picture between every two of the game's, so that 60 fps looks like 120, and 30 like 60. It needs the screen at 120 Hz and uses more battery, controls react slightly later, and it pauses by itself in the most demanding places. Only the mode **Battery saver with frame generation** turns it on. When you leave that mode, your own frame rate and frame generation setting come back. Where the screen stays at 60 Hz, it runs at 40 fps alone.

What a mode sets is also there by itself, under **Performance → Advanced performance**, and the resolution under **Picture**. With another mixture the mode says "Your own settings".

The performance tests and the settings that are not needed to play are hidden. **Developer options**, under **Game and app** in the launcher and in the settings during play, shows them; during play the tests and **Export logs** are then in the tab **Quick**. Hidden again, all of them go back to normal. With a second screen, while **Performance test** is on: hold a finger still on it for a second and a half, on any tab,
when something looks wrong. That marks the moment in the log, with the camera's place, the settings in use and the
device's own performance mode where it can be read. The test **General** is there only for this: it changes and measures nothing.

## Requirements

- An arm64 Android phone or tablet with **Android 10 or newer** and **Vulkan 1.1**, 8 GB of RAM recommended.
- About 13 GB of storage for the prepared game, plus room for your base game file while it is prepared. About 11 GB of it can be on an [SD card](#the-game-on-an-sd-card-experimental-from-11-on).

### Which devices

| GPU and driver | |
|---|---|
| Adreno 740 (Snapdragon 8 Gen 2) with PurpleVK, a Turnip driver | **Tested**: what this fork was made and played with |
| Adreno 740 with the system's driver | **Tested briefly**: the prologue, and a few minutes in the City Ruins, 60 fps there, picture right. New graphics can stutter the first time they show (up to 1.7 s) |
| Adreno 710 (Snapdragon 7s Gen 2, Poco X6 5G) with Turnip-8Gen3-Peanuts-27.0.0 | **Reported by a player** with 1.1.1, in the City Ruins at a cap of 30 fps: 29.7 fps on average at 720p with low graphics and nearby shadows only, 28.9 with high graphics and all shadows, 28.1 at 1080p with the 3D at 50%. It did need a custom driver |
| Other Adreno 7xx and 8xx | Likely to run, untested with this fork. If the picture looks wrong, try a Turnip driver for your GPU (**Game setup → GPU driver → Import driver**) |
| Adreno 6xx | The original port was made on an Adreno 610: it runs, slowly |
| Mali-G715 (Tensor G4, Pixel 9a) with the system's driver | **Tried briefly** with 1.1: 15 to 22 fps in the City Ruins at 720p |
| Other Mali and Immortalis (Dimensity, Tensor, Exynos) | **Unknown.** The original port has fixes for them. A custom driver, MaliSX2, can be imported (experimental) |
| Xclipse (Exynos) | **Unknown.** The original port has fixes for it, this fork was never tried there. There are no custom drivers for it |

## Speed

Measured on **one device**, an AYN Thor Max (Snapdragon 8 Gen 2), with "AYN Thor and similar" (now "Balanced") but for the GPU hang diagnosis, which was reduced, and a custom GPU driver (PurpleVK):

| | busy places |
|---|---|
| This fork before the work on speed | 20 to 36 fps at 720p |
| Now | 60 fps, short dips to 53 to 58 in heavy fights |

"Now" drew the interface at 1080p and the 3D always at 70% of it (since 1.2 "Balanced" goes higher where the GPU has time, which takes more power), enlarged by GSR 1. The whole device took 8.6 to 11.6 W in play,
less in empty places. The original port was not measured. With the system's own GPU driver a short run in the City Ruins held 60 fps too, at 8 to 10.6 W. Other devices may do much worse.
How it was done: [THOR-2612.md](docs/nvn/android-perf/THOR-2612.md).

## What to expect

One person has played this at length, on one AYN Thor Max, from the prologue to the first ending. Later parts of the
game and other versions of the game are untested. Of other devices there is one short report so far, from a player ([Which devices](#which-devices)).

- **Versions:** update 1.0.3 of the US and the Asian release. They have the same program; it was played with the Asian one.
  With another region's the game may run, but the companion screen may not be able to change anything.
- **Every performance mode but "Standard"** includes experimental settings. If something looks wrong or the game hangs, go back to "Standard".
- The companion screen's own words are in the language of the game's texts (from 1.2 on), as the names of items, quests and weapons are.
  The translations of the app were not checked by native speakers.

Reports are welcome in [Issues](../../issues): your device, Android version, GPU driver, what happened, and the log
(**Export logs**, in the launcher under **Game and app** or in the settings during play). A log holds your device's model, settings and what the port did, but no keys and none of
the game's files. Please do not take problems with this fork to the original author.

## How it works

- **Native execution (the loader).** The APK reads `main` and `sdk` from the data folder's ExeFS, maps and links them as
  the Switch's loader would, and runs them on the phone's CPU (`runtime/src/nce/`). System calls and the few
  instructions that cannot run on Android as they are get patched into small stubs.
- **The runtime** is the Switch runtime of
  [Super Mario Bros. Wonder Recomp](https://github.com/BelmanteGu/SuperMarioWonderRecomp) (SwitchGamesRecomp, MIT,
  by BelmanteGu / Projeto Belmante), shared with the [Persona 5 Royal port](https://github.com/Brandon04Gonzalez/p5r-android).
  This port adds NieR's needs (`games/nier/`): separate textures and samplers in NVN, several mixed audio outputs
  (Wwise and films), Opus, the system keyboard, and more.
- **The import on the phone** (`games/nier/import/`): the importer writes the base game with update 1.0.3 applied
  (`extract/romfs`, `exefs`) and checks `main`'s build ID; the shaders are taken out of `data000.cpk`'s DAT archives
  and translated once to SPIR-V with [Ryujinx](https://github.com/Ryubing/Ryujinx)'s shader translator (MIT), built
  for Android with .NET NativeAOT (`libspirvharness.so`, `games/nier/tools/build_harness_android.sh`).

## Building the APK

The same toolchain as the [P5R port](https://github.com/Brandon04Gonzalez/p5r-android#building-the-apk) (with the
Ryubing source in `private\third_party\ryubing`), then NieR's own shader translator for Android, once (Docker
Desktop running), and the APK:
```powershell
docker run --rm -v "${PWD}:/src" -w /src mcr.microsoft.com/dotnet/sdk:10.0 sh games/nier/tools/build_harness_android.sh
games\nier\tools\build_android.cmd -Nce           # -> private\nier\apk_nce\nier.apk; -Install installs it with adb
```

On Linux, `android/build_nier_apk.sh` makes the same APK, and with `--public` the one on the Releases page (its header says
what it needs). [RELEASING.md](docs/RELEASING.md) has the steps for a release.

## En español

NieR:Automata en consolas Android de dos pantallas, con una pantalla auxiliar en directo: mapa, misiones, objetos, armas y
habilidades. Ejecuta de forma nativa **tu propia copia** de NieR:Automata The End of YoRHa Edition (Switch, actualización
1.0.3). El APK no lleva nada del juego.

Es un proyecto de fans no oficial, sin relación con SQUARE ENIX, PlatinumGames, Virtuos ni Nintendo, ni respaldado por ellos.

Es un fork de [nier-android](https://github.com/Brandon04Gonzalez/nier-android), de Brandon04Gonzalez, que hizo el port y ya
no lo mantiene. Solo se ha probado a fondo en una AYN Thor Max; un jugador informa de que también funciona en un Poco X6 5G (Adreno 710).

**No hace falta PC.**

1. Copia al móvil (por ejemplo a Descargas) tu **juego base** (`.xci` o `.nsp`, EE. UU. `010056B015FE8000`), la
   **actualización 1.0.3** (`.nsp`, v131072, unos 24 MB) y tu `prod.keys` (y `title.keys` si tu volcado lo necesita).
2. Instala **Nier Duo** desde [Releases](../../releases), ábrelo y permite el acceso a todos los archivos.
3. **Juego base → Elegir**, **Actualización 1.0.3 → Elegir**, **Claves → Elegir** (o pulsa el botón grande: te pide lo
   que falta, en ese orden).
4. Pulsa **Preparar el juego** y deja la app abierta: copia el juego con su actualización a
   `Almacenamiento interno/NieR Automata` (unos 12 GB; necesitas ese espacio libre más unos 2,4 GB mientras escribe) y
   traduce sus shaders para tu GPU. Una sola vez.
5. Pulsa **Jugar**. Después puedes borrar del móvil los archivos del juego base y la actualización si te falta espacio.

Si algo falla, cuéntalo en [Issues](../../issues) con tu modelo de móvil y el registro (**Exportar
registros**). No se proporcionan juegos ni claves.

## Credits and license

- The Android port of NieR:Automata: [nier-android](https://github.com/Brandon04Gonzalez/nier-android) by Brandon04Gonzalez, MIT.
- Runtime: [SwitchGamesRecomp / Super Mario Bros. Wonder Recomp](https://github.com/BelmanteGu/SuperMarioWonderRecomp)
  by BelmanteGu (Projeto Belmante), MIT.
- Shader translation: Ryujinx's shader translator (Ryubing), MIT.
- The native-execution idea is the one Switch emulators call NCE; this implementation is written for this runtime.
- Like the projects it builds on, this fork was written with a lot of AI assistance (Claude), directed and tested by a human.

MIT License, see [LICENSE](LICENSE). Third-party notices: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
