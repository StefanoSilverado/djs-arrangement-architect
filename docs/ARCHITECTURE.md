# Architecture

| Folder | What |
|---|---|
| `engine/` | Model, analysis, arranger, rendering, guide. No interface code; everything can be tested alone |
| `capture/` | The link between the plugin and the app, and the Local Bridge |
| `plugin/` | djs-listener: listens to a track, passes the sound through untouched |
| `app/` | The app |
| `tools/` | `archcli`: the engine from the command line |
| `tests/` | Engine and capture. The interface test is `app/Source/Snapshot.cpp` |

## From a loop to an arrangement

1. **Analysis.** Tempo from onsets on a constant grid, bars, level, density, key and chords, role of each track.
2. **Plan.** Sections with a length and an energy, from the shape and the length asked, or from the reference.
3. **Fill.** For each section, which tracks play and how they are treated. Sixteen attempts, the best one by `judge()` kept.
4. **Render.** A clip is a piece of a source and a chain of transformations: same chain, same audio. Rendered clips are cached.
5. **Mix.** The audio thread adds the clips up. Export uses the same code, so what is heard is what is written.

An arrangement depends only on material, settings and seed.

## Decisions

- **The Local Bridge is a thread of the app**, not a separate program: nothing to install, start or keep in step. If the
  app closes during a recording, what had not been finished is lost.
- **Plugin to app: POSIX shared memory**, one ring per plugin. The audio thread never waits, allocates or opens files.
- **Alignment by the DAW's own sample position.** Initial silence is kept; a loop in the DAW is recorded once.
- **Undo keeps whole projects** (without the audio): simple, and nothing can be forgotten.
- **The level of the mix** is lowered by one fixed amount so that its peak stays under -0.5 dB; the tracks share it.
