# DJS Arrangement Architect: user manual

Version 0.2.0 · [Italiano](manuale-utente.md)

You bring a loop, or the tracks of one. The app builds a whole arrangement out of it, which you can hear, change, export, and rebuild in your DAW. Your audio stays on your Mac, and your files are never changed.

![The first page](img/welcome.png)

## 1. In five minutes

1. Drop your audio files on the window. The best result comes from one file for each instrument, all the same length, all starting together.
2. On **Material**, check the tempo and what each track is.
3. Press **Generate the arrangement**.
4. Press **Play**. Click on anything you do not like and change it.
5. **Export** writes the audio. **Rebuild** tells you how to make the same thing in your DAW.

## 2. Material

![Material](img/material.png)

Each row is a track.

| Column | What it means |
|---|---|
| **>** | Hear the track alone |
| **What it is** | Kick, bass, chords, voice and so on. The app uses each one differently, so this matters: if it guessed wrong, choose the right one |
| **Sure** | How sure the app is. Orange means it is a guess: check it |
| **Use** | *Featured* comes in more, *Seldom* less, *Left out* never |
| **...** | Rename, split, find a lost file, remove |

**Tempo.** If it is wrong, type the right one and press **Set**. Files whose name contains the tempo ("Kick 122 BPM.wav") are believed.

**Key and chords** are there to help you; they can be wrong, especially between a key and its neighbours.

**A single loop.** If you only have the finished loop, the app splits it in three layers: low end, hits, and music. It is a split by frequency and attack, so it cannot take a voice or a piano out on its own. Separate tracks always give more.

### Recording from your DAW

![The djs-listener plugin](img/listener.png)

Instead of exporting tracks from the DAW, you can record them all at once.

1. Put the **djs-listener** plugin on every track you want, after its other effects. Give it a name if you like. It changes nothing in the sound.
2. In the app, on Material, the tracks appear by themselves.
3. Press **Import from the DAW**. Nothing is recorded yet.
4. Press **Play** in the DAW. The recording begins by itself, all tracks together.
5. Stop the DAW. The tracks appear in the app, all aligned from the same point.

A pause shorter than about a second does not end the recording. If the DAW plays in a loop, each bar is recorded once. The plugin hears each track **before its fader**: volume and panning of the mixer are not included.

## 3. Arrange

![Arrange](img/arrange.png)

On the left what to generate, in the middle the timeline, on the right the details of what you select. The buttons *Settings* and *Details* hide the two sides.

### Generating

| Setting | What it does |
|---|---|
| **Character** | *Safe*: the loop nearly as it is, tracks enter and leave. *Progressive*: it grows, with filters, fills and echoes. *Creative*: it takes liberties |
| **Shape** | Club track, song, short edit, or one of the songs you opened as a reference |
| **Length, tempo** | If you change the tempo, the audio is stretched to it |
| **How full** | How many tracks play together |
| **How much it changes** | How much a part differs when it comes back |
| **Faithful to the material** | High: few transformations |

*Advanced* has one control for each family of sounds, the breaks and the build-ups.

**Generate** makes a new version: the one you had is kept. **Regenerate** does this version again, leaving alone the sections you locked and the clips you changed.

The bars on the right ("What the engine checked") compare the arrangement with written rules. They are not a judgement on the music: your ears decide.

### The timeline

At the top the sections and the energy: the blue line is what is heard, the dashes are what was planned. Under them the **bars** and the **time** in minutes and seconds. Below, one row for each track. *Transitions* and *Impacts* hold the risers, rolls, swells and impacts. They are always **filtered white noise**, never a piece of your material, so they fit any track. The fills at the end of a section are noise rolls too. Sounds of your own marked as FX are still used as accents at the start of a section.

| To do this | Do this |
|---|---|
| Zoom | Mouse wheel. **Z** shows all of it |
| Scroll | Drag on an empty place. Shift and wheel scrolls the tracks |
| Move the playhead | Click on the energy or the bars |
| Choose a loop | Drag along the bars. **L** switches it on and off |
| Move a clip | Drag it. Hold Alt to copy it, Cmd to ignore the snap |
| Make it longer or shorter | Drag an edge |
| Fade in or out | Drag an upper corner |
| Split at the playhead | **S** |
| Select more than one | Shift-click, or Cmd A for all |
| New clip | Double-click an empty place |
| Everything else | Right click |

**M** and **S** beside each name mute a track or play it alone; the slider is its level, and a double click puts it back.

### A clip

![A clip](img/clip.png)

Level, fades, transformations, and the steps to make it in your DAW. *Variant* puts another treatment of the same sound in its place. Turn a transformation off with its switch, or add one: time-stretch, pitch, reverse, rearrange, stutter, repeat, resample, low-pass, high-pass, gate, delay, reverb, transient, level, beat mute, white noise.

### A section

![A section](img/section.png)

Click on its name above the timeline. *Generate again* does only that section. **Lock** keeps it as it is whatever you regenerate. *Duplicate* and *Remove* move what comes after.

## 4. Reference

![Reference](img/reference.png)

Choose one or more songs whose structure you like. The app reads where its sections begin, how long they are and how the energy moves. Correct the names that are wrong, press **Use this structure**, then **Generate**. Only the structure is followed: none of that song's sound ends up in yours.

**Trying one song after another.** The songs you opened stay in the project. On *Arrange*, the **Shape** list has them all: choose one and press **Generate**. The length follows that song. Each try is a version, with the name of its song in the list of versions. (*Regenerate* keeps the sections there are: to follow another song, use *Generate*.)

On this page, **Song** goes from one to another, **Add songs** opens more, and **Remove** takes away the one you see.

## 5. Versions

![Versions](img/versions.png)

Every *Generate* adds a version. Select one and press **Compare**: it becomes B, and the one open is A. The A and B buttons beside the volume switch between them while the music plays, at the same point. The keys A and B do the same.

## 6. Rebuild

![Rebuild](img/rebuild.png)

How to make the arrangement again in your DAW, step by step, by track or by section. Each step comes from a clip that is really there.

- **Green, exact:** copy, move, cut. It sounds the same.
- **Blue, rebuild:** an effect of your DAW, with the values given. Close, not identical.
- **Orange, by hand:** difficult to redo; use the audio exported from here.

*Show it in the timeline* opens the clip, *Hear it* plays it, *Save as PDF* gives you a list to keep beside you.

## 7. Export

![Export](img/export.png)

Choose what you want and a folder. The tracks all start at bar 1, so in the DAW you drop them at the beginning and they line up. Added together they give the whole mix. Nothing is mastered: it is made so that its loudest moment stays below 0 dB.

## 8. Projects

**Save** writes a `.djsarch` file, which points to your audio files. *File > Copy the audio beside the project* puts everything in one place, to move it or keep it. *Check the project* looks for lost files.

Every few seconds the unsaved work is kept aside: if the app closes by accident, the first page offers to restore it.

## 9. Keys

| Key | What it does |
|---|---|
| Space | Play, pause |
| Return | Back to the beginning |
| Left, right | Four bars back, forward |
| S, M, Delete | Split, mute, delete the selected clip |
| Cmd D, Cmd A | Duplicate, select all |
| L, Z | Loop, see it all |
| A, B | Hear one version or the other |
| 1 to 6 | The pages |
| Cmd Z, Shift Cmd Z | Undo, redo |
| Cmd S, Shift Cmd S | Save, save as |
| Cmd O, Cmd N, Cmd I, Cmd E | Open, new, add audio, export |

## 10. If something is wrong

| What happens | What to do |
|---|---|
| The arrangement is off the beat | The tempo is wrong: correct it on Material and generate again. Check that all files start together |
| A sound is used strangely | Look at *What it is* on Material |
| The DAW's tracks do not appear | Is the plugin on the track, and the track not frozen? App and DAW must be on the same Mac |
| It says *Armed* and stays there | Press Play in the DAW: the recording starts there |
| A track says *Missing* | Its file was moved: click **?** and show the app where it is |
| No sound | **Audio**, at the top right: choose the output and press *Test tone* |
