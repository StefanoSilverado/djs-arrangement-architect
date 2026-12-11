# djs-arrangement-architect

**DJS Arrangement Architect** by **DJ Silverado Music**: a macOS app that turns a loop, or its tracks, into a whole
arrangement you can hear, edit, export and rebuild in a DAW. Everything runs on the Mac: no network, no cloud, no AI
models. The arrangements come from written rules and a seed.

![The timeline](docs/manual/img/arrange.png)

**User manual:** [English](docs/manual/user-manual.md) ([PDF](docs/manual/user-manual.pdf)) · [Italiano](docs/manual/manuale-utente.md) ([PDF](docs/manual/manuale-utente.pdf))

## What it does (0.2.0)

- **Material:** audio files, or all the tracks of a DAW at once through the **djs-listener** plugin (VST3, AU). Tempo,
  key, chords and the role of each track are read and can be corrected.
- **Arranging:** three characters, four shapes, ten kinds of section. Real audio clips, fifteen transformations.
- **Editing:** a timeline in bars and in minutes and seconds; move, copy, split, stretch, fade, transform, replace; lock, duplicate or redo a section or a track; undo.
- **Reference:** follows the structure of a finished song, never its sound. Several songs stay open, to try one after another.
- **Versions:** kept side by side, A/B while playing.
- **Rebuild:** a guide to make it again in a DAW, from what each clip really is, also as PDF.
- **Export:** mix and separate tracks, WAV 16, 24 or 32-bit float.

## Build

macOS 12 or later, Xcode command line tools, CMake 3.22+, Ninja. JUCE 8.0.15 is downloaded by CMake. The DJS design
system (`shared-ui` 0.2.9) is taken from `../shared-ui` if it is there, otherwise from its repository.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release     # -DLISTENER_INSTALL=OFF: do not install the plugin
cmake --build build
ctest --test-dir build --output-on-failure
open build/app/DjsArrangementArchitect_artefacts/Release/djs-arrangement-architect.app
```

Unless turned off, the build installs djs-listener in your plug-in folders. Close the DAW first.

## Documents

[Architecture](docs/ARCHITECTURE.md) · [Status](docs/STATUS.md) · [Licenses](docs/LICENSES.md) · [Specification](DJS_Arrangement_Architect_Specifications.md)
