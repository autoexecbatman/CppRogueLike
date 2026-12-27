# C++ RogueLike

A fantasy roguelike dungeon crawler with classic old-school RPG mechanics.

Inspired by classics: Rogue, ADOM, Baldur's Gate 2.

Play in browser: https://autoexecbatman.github.io/CppRogueLike/

---

## Features

- Classic d20 combat, spells, and character progression
- Raylib renderer, drawing the project's own sheets and the Dawnlike tileset
- JSON-driven content pipeline: monsters, items, spells, and tiles are all data
- In-game editors for monsters, items, spells, rooms, and map decoration
- Emscripten web build

## Dependencies

| Library | Purpose |
|---|---|
| [Raylib](https://github.com/raysan5/raylib) | Rendering and input |
| [nlohmann/json](https://github.com/nlohmann/json) | JSON data pipeline |
| [GoogleTest](https://github.com/google/googletest) | Unit tests |

You do not install these yourself. vcpkg builds them for Windows, and CMake
downloads the first two for the web.

## Build on Windows

You need Visual Studio 2022 with the C++ workload, and CMake 3.21 or newer.
The code is C++23.

Get [vcpkg](https://github.com/microsoft/vcpkg) once, in a folder of its own:

```
git clone https://github.com/microsoft/vcpkg.git
cd vcpkg
.\bootstrap-vcpkg.bat
```

Then, in this project's folder, with your own path to vcpkg:

```
cmake -S . -B build -G "Visual Studio 17 2022" -DCMAKE_TOOLCHAIN_FILE=C:/path/to/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
```

The first command takes a while the first time, because vcpkg builds the
libraries.

Start the game:

```
cd build\bin\Release
.\C++RogueLike.exe
```

To work in Visual Studio, open `build\C++RogueLike.sln`.

### Run the tests

```
cmake --build build --config Debug --target test_exe
cd build\bin\Debug
.\test_exe.exe
```

## Build for the web

You need the [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html)
and Ninja. The published game is built with the version that
`.github/workflows/web-build.yaml` names.

```
emcmake cmake -S . -B build-web -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-web
```

A browser will not load the game from a file, so serve the folder:

```
cd build-web/bin
python -m http.server 8080
```

Then open http://localhost:8080/.

## License and credits

Copyright (c) 2026 Autoexecbatman. All rights reserved.

The source code is published to be read. No permission is given to use, copy,
change, or distribute any of it. You are welcome to play the game in the
browser.

The third-party art, font, and libraries keep their own licenses, listed in
[CREDITS.md](CREDITS.md).

## Resources

- [C++ Core Guidelines](https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines)
