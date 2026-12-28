# RadioGAGA

A lightweight audio recording, playback, and pitch-tracking utility built with C++ and the JUCE framework for Windows and Android.

## Key Features

- **Audio Recording & Playback**: Record live audio input directly to 24-bit WAV files (`RadioGAGA_Recordings`) and load existing audio files for waveform inspection, gain/volume control, and WAV export.
- **Forward & Reverse Playback**: Seamlessly switch between standard forward playback and reversed audio buffers.
- **Non-Blocking Pitch Analysis**: Autocorrelation-based fundamental frequency ($F_0$) and musical note extraction executed on a dedicated background `std::thread`, keeping the UI responsive with a real-time `Progressing...` status indicator and safe UI state locking.
- **Interactive Waveform, Zoom & Pitch Lane**: Displays detected pitch contours mapped to musical notes alongside the waveform, with timeline zoom/pan controls and responsive Portrait/Landscape layout support on mobile.

## Tech Stack

- **Language**: C++17 / C++20
- **Framework**: JUCE
- **IDE / Build**: Visual Studio 2026 (Windows), Android Studio / Gradle (Android)

## Getting Started

### Prerequisites
- [JUCE](https://juce.com/) (Projucer)
- **Windows**: Visual Studio 2026 with C++ Desktop Development workload
- **Android**: Android Studio with NDK / CMake and Gradle

### Build Instructions

#### Windows
1. Clone this repository:
   bash
   git clone [https://github.com/Blueverymuch/RadioGAGA.git](https://github.com/Blueverymuch/RadioGAGA.git)
   cd RadioGAGA

2. Open RadioGAGA.jucer in Projucer and save/export the Visual Studio project if needed.

3. Open the generated .sln file inside Builds/VisualStudio2026/.

4. Select Release (or Debug) configuration and build the solution (Ctrl + Shift + B).

## VST3 Plugin (Beta)
- **Features:** 0.0–4.0s variable reverse buffer (0.0s bypass, 15ms smoothing), real-time pitch detection, 12-note chromatic snap with low-note (Floor) tie-breaking, `Clear` / `All` controls, DAW transport sync, output gain & peak meter.
- **Install (Windows):** Extract the release ZIP and copy `RadioGAGA.vst3` into `C:\Program Files\Common Files\VST3\`, then rescan in your DAW or `AudioPluginHost`.
- **Notes:** Tested in `AudioPluginHost`; DAW integration testing is in beta. Best on monophonic sources; place a limiter downstream when recording with reverse enabled.

### Roadmap
1. [ ] Interactive pitch editing and manual note correction

2. [ ] Real-time live pitch monitoring during recording

3. [ ] Cross-platform build support (macOS / Linux)

### Author
Developed by June Kim (Blue Very Much / 블루베리머치)

### License
This project is licensed under the MIT License 
