# Status: 0.2.0, 11 December 2026

## Tested

| What | Result |
|---|---|
| Engine (`arch_engine_tests`) | 1147 / 1147 |
| Capture (`arch_capture_tests`): alignment to the sample at 44.1, 48, 96 kHz, 24 tracks, pauses, loops, a host that crashes | 132 / 132 |
| App (`arch_ui_tests`): editing by mouse and keys, player, saving, rescue, export, six shapes of window | 71 / 71 |
| djs-listener VST3 in pluginval, level 8 | passed |
| djs-listener AU in auval | passed |
| Timeline drawn while zooming, Retina, 119 clips | 9 ms on average (60 frames a second allow 16.6), M4 Pro, drawn off-screen |

## Not tested yet

- **Listening.** The numbers say the arrangements follow the rules, not that they are good.
- **djs-listener in Ableton Live** or another real DAW: names of the tracks, delay compensation, frozen tracks.
- The frame rate on a real screen, and the app through a real audio device.

## Known limits

- Roles of files without a telling name are often wrong, and shown as unsure.
- The key can be off by a semitone, or be confused with its relative.
- Splitting a finished loop is by frequency and attack, not by instrument.
- 4/4 and a constant tempo only.

## Before it can be sold

JUCE commercial license, signing and notarization, an installer.
