# FlatLine (v0.1 prototype): tilt-target upward + downward compression for bass, below ~500 Hz

Idea: a SPAN-style slope line (default 4.5 dB/oct) is the target. Each of 15 third-octave bands
(20-500 Hz) is measured and compared with that line. Bands under the line are lifted (upward
compression), bands over it are pulled down (downward compression). Zero latency (IIR bells in series).

## Build
Easiest: push this folder to a GitHub repo; .github/workflows/build.yml builds Windows, macOS
(universal) and Linux VST3s. Download them from the Actions run's artifacts.
Local: `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release --parallel 2`
(CMake 3.22+, C++17; JUCE 8.0.6 is fetched automatically). macOS: unsigned, so run
`xattr -dr com.apple.quarantine FlatLine.vst3` after copying.

## Controls
- Analyze (5 s): press, then play. Waits for signal, listens 5 s, sets Ceiling to the 98th percentile of the
  tilted band maximum, then releases the button. Skip it and set Ceiling by hand any time. Ceiling is automatable.
- Ceiling: level of the target line, in tilted dB (sine peak). Not the same scale as SPAN's numbers.
- Range: upward compression stops this far below the line (protects noise). Gate: bands below it are never boosted.
- Slope: tilt of the line. Upper Cutoff: processing fades out over one octave around it.
- Up Amount / Down Amount: scale the applied gain in dB (phase-coherent, not a parallel mix). Ratio, Max Boost,
  Max Cut, Deadband, Speed (band timing is a few cycles of each band's own frequency, so sub bands are slow).
- Follow Fundamental: upward compression only acts from about a quarter octave below the played fundamental.
  Tracker Max Hz is the tracker's low-pass ceiling: ~70 Hz for low E / B strings; raise it for higher-register playing.
- Output Compensation: slowly offsets the net gain (1.5 s energy average of the processed low band).

## Offline tests (same headers as the plugin)
`g++ -O2 -std=c++17 -o test_flat test_flat.cpp && python3 t1_response.py && python3 t2_melody.py && python3 t3c.py`
