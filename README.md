# DeHarsh

A dynamic resonance suppressor (VST3). It finds frequencies that stick out above
their neighbours and turns only those down, moment by moment.

## Get the VST3 without installing anything (GitHub)
1. Make a new repository on github.com.
2. Upload the *contents* of this folder, keeping the structure. Check that
   `.github/workflows/build.yml` is there: it is a hidden folder and is easy to miss.
   If it is, use "Add file > Create new file", type that path and paste the content.
3. Open the Actions tab and wait for the build to finish.
4. Download the artifact for your system and unzip it.

## Or build on your own computer
Needs CMake, Git, and Visual Studio 2022 (C++) on Windows or Xcode on Mac.

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

## Install
- Windows: copy `DeHarsh.vst3` to `C:\Program Files\Common Files\VST3`
- Mac: copy it to `~/Library/Audio/Plug-Ins/VST3`. The build is not signed, so if
  the DAW will not load it, run `xattr -dr com.apple.quarantine <path to DeHarsh.vst3>`

In FL Studio: Options > Manage plugins > Find installed plugins. Then add DeHarsh
to a slot on the Master mixer track, before your limiter.

## Mastering starting point (the defaults)
Depth 30, Sharpness 40, Threshold 6, Attack 10 ms, Release 120 ms, Max Cut 4 dB, Ear 70.

## Controls
- Depth: how hard to cut
- Sharpness: higher means narrower, more surgical cuts
- Threshold: how far a peak must stick out before it is cut
- Attack / Release: how fast cuts appear and recover
- Low / High: frequency range it works in
- Max Cut: the most it may remove at any frequency
- Ear: cut more around 2-5 kHz, where hearing is most sensitive, and less far from it
- Mix, Output
- Delta: hear only what is being removed

Note: JUCE has its own license terms. Read them before selling or sharing the plugin.
