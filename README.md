<p align="center">
  <img src="game/icon/opendash-icon.svg" alt="OpenDash icon" width="160">
</p>

<h1 align="center">OpenDash</h1>

<p align="center">
  <b><a href="https://opendashweb.com">Play in your browser at opendashweb.com</a></b>
</p>

<p align="center">
  <a href="https://axmol.dev/"><img src=".github/badges/engine-axmol.svg" alt="Engine: axmol"></a>
  <img src="https://img.shields.io/badge/platforms-Linux%20%7C%20Windows%20%7C%20Android%20%7C%20Web-lightgrey" alt="Platforms">
  <img src="https://img.shields.io/badge/rendering-Vulkan%20%7C%20WebGPU%20%7C%20WebGL-orange" alt="Rendering">
</p>

An open-source client for Geometry Dash 2.2091, on the [axmol](https://github.com/axmolengine/axmol)
engine, a fork of cocos2d-x.
Originally based on OpenGD.

> [!IMPORTANT]
> OpenDash is an unofficial fan project. It is not affiliated with, endorsed by or supported by RobTop Games.
> Geometry Dash is a trademark of RobTop Games AB.
> You must own your own copy of the game to use it.

## Building

One script fetches the engine and the shader compiler on the first run, then builds.

```sh
./build.sh --platform linux
```

```powershell
.\build.ps1 -Platform windows
```

| Flag | Effect |
|---|---|
| `--platform` / `-Platform` | `linux`, `windows`, `android` or `web` |
| `--debug` / `-Debug` | debug build |
| `--gl` / `-GL` | OpenGL instead of Vulkan (web: WebGL only) |
| `--clean` / `-Clean` | clean |

| Platform | Requirements | Output dir |
|---|---|---|
| Linux | clang 21 or newer with the GCC 14 (or newer) C++ library, CMake, Ninja, X11, Wayland and VLC development packages | `game/build_linux/bin/OpenDash/` |
| Windows | Visual Studio 2022, CMake | `game\build_windows\bin\OpenDash\` |
| Android (arm64) | Android SDK with NDK 27 and JDK 21 in path | `game/proj.android/app/build/outputs/apk/` |
| Web | Emscripten (emcmake on the path) | `game/build_web/bin/OpenDash/` |

## Licence

OpenDash is released under the GNU General Public License v3.0: see [`LICENSE`](LICENSE). Code from other
projects and its licences are listed in [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).

## Credits

- [axmol](https://github.com/axmolengine/axmol), the engine
- [OpenGD](https://github.com/Open-GD/OpenGD), where OpenDash first started
- [Jukebox](https://github.com/Fleeym/jukebox) and [Geode](https://github.com/geode-sdk/geode) for the parts listed in the notices
- [IDA](https://hex-rays.com/ida-pro) and [Ghidra](https://github.com/NationalSecurityAgency/ghidra) for decompilation
