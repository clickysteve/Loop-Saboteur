# Loop Saboteur

A glitch / chop / beat-slicer audio effect in the µ-Ziq / Aphex / OctaMed
tradition. Captures the last ~4 bars of incoming audio into a rolling
buffer and uses a host-synced step sequencer to sabotage it with
retriggered, pitched, reversed, and crushed slices.

AU / VST3 / CLAP on macOS. VST3 / CLAP on Windows and Linux.

**[Read the manual](https://clickysteve.github.io/Loop-Saboteur/)**

## Dependencies

- [JUCE 8](https://github.com/juce-framework/JUCE)
- CMake 3.22+
- C++17 compiler

## Tests

```
cmake -B build-tests -DLOOPSAB_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-tests --target LoopSaboteurTests
ctest --test-dir build-tests --output-on-failure
```

## License

Copyright 2025–2026 Stephen McLeod Blythe / AMFAS

Licensed under the GNU General Public License v3.0. See [LICENSE](LICENSE) for the full text.

The interface uses [Anton](https://github.com/googlefonts/AntonFont), licensed under the
[SIL Open Font License 1.1](Resources/fonts/OFL.txt).
