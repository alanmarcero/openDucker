# openDucker 2.8.10

- Moved the version label out of the top header into a slim bottom-right footer strip in both FX-expanded and FX-hidden views, clear of controls and the resize grip.

# openDucker 2.8.9

- Wrapped asynchronous popup menu callbacks in `juce::Component::SafePointer`, added bar double-click default reset and formatted direct value entry (`0` on dB controls sets `0.0 dB`), and guarded text-field keyboard shortcuts.

# openDucker 2.8.8

- Bypass passes the input while Listen Detector is on. It played the detector signal.
- The About dialog shows the AGPL-3.0 license and the build version (it said MIT and version 2).
- The mascot art in the editor and in the README screenshots shows no DJ hardware logos (four were readable).
- Switch parameters restore as fully on or off when a session loads.

# openDucker 2.8.7

- Adds a Standalone app build.
- Gives the Standalone app its own icon on Windows and macOS.

# openDucker 2.8.6

- **Unified parameter locking:** Makes every parameter lockable via a single Right/Alt-click `Lock Param` menu item and removes separate lock badges.
- **Right-click Value menu:** Adds a Value submenu alongside MIDI CC in knob right-click menus.

# openDucker 2.8.5

- **MIDI CC mapping:** Adds right-click MIDI CC parameter assignments saved with the session.

# openDucker 2.8.4

- **Buffer safety:** Guards `DuckerProcessor::process` against 0-channel and mismatched bus buffers before reading samples.

# openDucker 2.8.3

- **Editor polish:** Refines lock controls, curve display, preset browsing, and the shared suite layout.
- **Build and licensing:** Aligns JUCE 8 licensing and hardens the CI workflow.

# openDucker 2.8.0

- **Smooth Ballistics & Curves:** Eliminated C0 derivative corners in ducking curves and refined attack/recovery ballistics with click-free legato retriggering.
- **Phase-Coherent Crossover & Detection:** Upgraded to a flat-sum Linkwitz-Riley crossover without zipper noise, and added 24 dB/oct sidechain filtering with improved transient detection on dense bass material.
- **True Lookahead & FX Stabilization:** Added latency-reported 3 ms lookahead delay, frequency-dependent reverb damping, DC-guarded delay feedback, and antialiased Destroy bitcrushing.

![openDucker native editor](https://raw.githubusercontent.com/alanmarcero/openDucker/main/docs/screenshots/preview.png)
