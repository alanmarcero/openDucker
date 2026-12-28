# openDucker

Volume ducking and sidechain effects plugin for making rhythmic space around kicks and percussion. Supports host-synced, MIDI, and filtered audio sidechain triggering with 16 editable curves, optional low-band ducking, lookahead, and a built-in duckable effects rack.

[Download latest release](https://github.com/alanmarcero/openDucker/releases/latest) | [Install with OpenVST Manager](https://github.com/alanmarcero/alan-m-OpenVSTManager-releases/releases/latest) | [All plugins](https://alanmarcero.com/plugins)

![openDucker](docs/screenshots/preview.png)

## Features and controls

openDucker supports mono and stereo main audio with an optional mono or stereo sidechain input bus and 64-bit double-precision processing. With Lookahead set to Off, the plugin adds zero latency; Lookahead up to 5.0 ms reports its exact delay to the host.

| Section | Controls and behavior |
| --- | --- |
| Triggers | Sync follows host transport; MIDI restarts the curve on note-on events; Audio triggers when the detector crosses Threshold using the sidechain bus (or main input when no sidechain is connected). Includes Retrigger on/off and a Test Impact audition button |
| Curve and timing | 16 curve shapes, cycle length (1/8, 1/4, 1/2, 1/1), Mix (0% to 100%), Slope length (5% to 100%, also draggable on the curve view), Shift (0% to 100%), Tension (-100% to +100%), Floor (0% to 100%), Smoothing (Off, Low 1 ms, Medium 3 ms, High 8 ms), and Lookahead (Off to 5.0 ms) |
| Audio detector | Threshold (-60.0 to 0.0 dB), 24 dB/oct Detector HPF and LPF (Off or 1 Hz to 20 kHz), Listen Detector monitor, trigger status light, and a threshold level meter in Audio mode |
| Low-band ducking | Linkwitz-Riley crossover from 30 Hz to 1 kHz with selectable 12 dB/oct, 24 dB/oct, or 48 dB/oct slope and a solo headphone toggle |
| Delay | Tempo-synced Mono or Ping-pong delay (1/32, 1/16, 1/8, 1/8 dotted, 1/4, 1/4 dotted, 1/2, 1 bar) with feedback (0% to 95%) and +/-12 dB bass and treble shelves |
| Reverb | Modulated Room, Hall, or Plate reverb with decay length (0.2 to 25 s), stereo width (0% to 100%), and +/-12 dB bass and treble shelves |
| Sustain and Destroy | Sustain (0% to 100%) raises quiet passages and controls peaks; Destroy (0% to 100%) operates in Tail or Always mode with anti-aliased bitcrush, stutter, and drive |
| Effects routing and output | Duck target (Dry, Wet, Both), Ducking position (Before FX, After FX), FX flow (Serial, Parallel), FX Mix (0% to 100%), Output trim (-24.0 to +12.0 dB) with peak meter, collapsible FX panel, and host Bypass |

Additional editor and session features:

- Beat-locked waveform display plots the incoming sidechain (or main input) and ducked output behind the active curve.
- 16 read-only factory presets (Classic Pump, Low-Only Pump, Trance Gate, Ducked Reverb, Ducked Delay, Soft Sidechain, Hard 1/4, 1/8 Pump, Destroy Pump, Offbeat Pump, Deep Floor, MIDI Gate, Wide Hall Duck, Kick Trigger, Serial Wash, Pump Room) appear in both the editor browser and the DAW program list.
- User presets save, rename, delete, search, and favorite under `~/Documents/Alan Marcero/openDucker/Presets`.
- Undo and redo (Cmd/Ctrl+Z, Shift+Cmd/Ctrl+Z) plus A/B compare slots with independent undo histories and copy actions.
- Right-click (or Alt-click) any parameter control to assign MIDI CC 0-127, open the Value submenu, or toggle Lock Param across preset loads. Right-click Options to access every parameter including host bypass.

## Screenshots

Sync mode with effects rack active:

![openDucker Sync mode with effects active](docs/screenshots/openDucker-sync.png)

Audio trigger mode:

![openDucker Audio trigger mode](docs/screenshots/openDucker-audio.png)

MIDI trigger mode with low-band ducking:

![openDucker MIDI trigger with low-band ducking](docs/screenshots/openDucker-band-midi.png)

## Installation

Recommended: install and keep the plugin updated with [OpenVST Manager](https://github.com/alanmarcero/alan-m-OpenVSTManager-releases/releases/latest).

Manual install (Windows x64):

1. Download `openDucker-Windows-x64.zip` (and optionally `SHA256SUMS.txt`) from the [latest release](https://github.com/alanmarcero/openDucker/releases/latest).
2. Extract `openDucker.vst3` from the archive (`package/VST3/openDucker.vst3`) into `C:\Program Files\Common Files\VST3`.
3. Rescan plugins in your DAW.

Standard plugin folders on other platforms (when using custom builds):

- macOS VST3: `~/Library/Audio/Plug-Ins/VST3` or `/Library/Audio/Plug-Ins/VST3`
- macOS AU: `~/Library/Audio/Plug-Ins/Components` or `/Library/Audio/Plug-Ins/Components`
- Linux VST3: `~/.vst3`

## Formats and platforms

`CMakeLists.txt` defines the following JUCE plugin targets:

| Platform | Target formats |
| --- | --- |
| macOS | VST3, AU, Standalone |
| Windows | VST3, Standalone |
| Linux | VST3, Standalone |

Beta status: all plugins in this collection are in beta and may change substantially between releases. Prebuilt GitHub releases currently ship Windows x64 VST3 binaries (`openDucker-Windows-x64.zip`). Prebuilt macOS and Linux packages are not kept up to date yet; build from source on those platforms if needed.

## Build from source

Requirements: CMake 3.22 or newer, a C++20 compiler, and Git (CMake fetches JUCE 8.0.9 automatically via `FetchContent`). On Linux, install the standard JUCE X11, ALSA, and FreeType development libraries.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build --output-on-failure
```

On Windows or other multi-config generators, pass `-C Release` to `ctest`:

```bash
ctest --test-dir build -C Release --output-on-failure
```

CMake options: `-DOD_BUILD_PLUGIN=OFF` builds only the core DSP library and core/effects tests; `-DBUILD_TESTING=OFF` disables test targets.

## License

GNU Affero General Public License v3.0 (AGPL-3.0). See [LICENSE](LICENSE) and [THIRD_PARTY.md](THIRD_PARTY.md). JUCE remains under its own license.
