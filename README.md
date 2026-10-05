# AutoSum

A software instrument: drop in a whole song, play it back as one note.

Modes:

- **Essence**: the song's sound, held as one note. Controls:
  - **Lock to** and **Lock**: pull the sound toward the song's own notes, its main chord, or C.
  - **Focus**: from the overall sound of the mix (0%) to only the notes that keep returning (100%).
  - **Width**: mono (0%), the song's own stereo (100%), or wider (200%).
  - **Motion** and **Motion time**: travel through the song's sections while a key is held, following its chord changes.
  - **Pulse**: the song's groove as a rhythmic swell, at the song's tempo whatever key you play.
- **Time-lapse**: the section squeezed into a shorter time, or played 1:1 when Length matches it. Controls:
  - **Length** and **Grain size**: how long the note lasts, and the size of the pieces it's built from.
  - **Density**: from sparse, choppy grains to many overlapping ones.
  - **Scatter**: grains read from slightly random points, up to a cloud.
  - **Direction**: Forward, Backward, or Ping-pong (seamless when looping).
  - **Width** and **Pulse**: as in Essence.
- **Scan**: slices of the section become waveforms, morphing from start to finish while you hold a key. Controls:
  - **Build on**: the song's key, or a note you choose; that key then plays the original pitch.
  - **Direction**: Forward, Backward, or Ping-pong.
  - **Brightness**, **Scan time** and **Follow the song's volume**.
  - **Glide**: from stepping slice to slice (0%) to blending smoothly (100%).
  - **Width**: as in Essence.

Every mode can use just a section of the song: switch on **Section**, or drag across the waveform.

C3 in Logic (MIDI 60) plays Essence and Time-lapse at the song's original pitch. Scan plays the original pitch on the song's key note, shown in the status bar. Pitch bend is ±2 semitones.

## Build on a Mac

1. Install **Xcode** from the App Store, then run `xcode-select --install` in Terminal.
2. Install **CMake**: `brew install cmake` (or download from cmake.org).
3. In Terminal, from this folder:

   ```
   rm -rf build
   cmake -B build -G Xcode
   cmake --build build --config Release
   ```

   Deleting `build` first matters after any change to `CMakeLists.txt`: old settings are stored there.

   The first run downloads JUCE, so you need an internet connection. The build creates AU, VST3 and a Standalone app, and copies the plugins into `~/Library/Audio/Plug-Ins/`.
4. Check that Logic will accept the AU:

   ```
   auval -v aumu Cnc8 AmbA
   ```

   It should end with `AU VALIDATION SUCCEEDED`.
5. Open Logic, make a Software Instrument track, and choose **AU Instruments > Amberleg Technology Audio > AutoSum**. If it doesn't show up, open Logic's Plug-in Manager and rescan.

To work on the code in Xcode, open `build/AutoSum.xcodeproj`. The Standalone target is the fastest way to test without restarting Logic.

## Engine test

The DSP engine has no JUCE dependency and can be tested on its own:

```
g++ -std=c++17 -O2 -ISource Tests/EngineTest.cpp Source/SumEngine.cpp -o enginetest && ./enginetest
```

## How it's built

- `Source/SumEngine.*`: all the sound processing. Pure C++.
- `Source/PluginProcessor.*`: parameters, the 16-voice instrument, and a background thread that re-renders the note whenever you move a collapse knob. The audio thread never allocates or frees memory.
- `Source/PluginEditor.*`: the interface, drag-and-drop, and the on-screen keyboard.

## Before releasing

- To rename the plugin, change the two lines at the top of `CMakeLists.txt`. Never change `PLUGIN_CODE` or `PLUGIN_MANUFACTURER_CODE` after release, or saved Logic projects won't find the plugin.
- Code-sign and notarize the plugins with an Apple Developer account, or users will get security warnings.
- The song is saved in Logic projects by file path. If the file is moved, the plugin asks you to load it again.
