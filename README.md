# Freq_HOASpat

A JUCE VST3 effect that splits a mono/stereo input into multiple frequency bands and encodes those bands into a Higher-Order Ambisonics (HOA) soundfield.

The intent is to turn spectral content into a spatial “constellation”: low/mid/high bands can occupy different directions, optionally with diffuse/decorrelated “clouds”, per-band delay decorrelation, randomized band-to-position assignment, and slow position modulation.

## Audio I/O

- **Input:** mono or stereo
- **Output:** discrete HOA channels (ACN order, SN3D normalization)
  - **1st order:** 4 channels
  - **2nd order:** 9 channels
  - **3rd order:** 16 channels

> Note: The plugin always exposes up to 16 output channels in the bus, but it will only write the number needed by the selected order (and your host’s configured output channel count). If your host track has fewer channels than required by the selected order, the plugin clamps to the highest order that fits.

## Signal Flow (High Level)

1. **Multiband split**
   - The input is split into `Bands` using cascaded 2-pole IIR low/high sections (LR4-style slopes).
   - Crossover frequencies are distributed between **80 Hz** and **16 kHz**.

2. **Inter-band delay decorrelation (optional)**
   - Each band can be delayed by a static per-band delay (deterministic random) to reduce coherence between bands.

3. **Spatial encoding (HOA)**
   - Each band is assigned a direction.
   - The band audio is encoded into HOA via real spherical harmonics (ACN/SN3D).

4. **Decorrelators / diffusion**
   - A decorrelator crossfade is applied per band (and per cloud point when Clouds is enabled).

5. **Output trim**
   - A final post-encode gain is applied via `Output Trim`.

## Controls

### Order
- **Order:** `1st`, `2nd`, `3rd`
  - Selects HOA order (and therefore output channel count: 4/9/16).

### Bands
- **Bands:** integer `4 … 48`
  - Number of frequency bands to split the input into.

### Band Distribution Bias
- **Band Distribution Bias:** `0.0 … 1.0` (default `0.5`)
  - Controls how crossover frequencies are biased across the spectrum.
  - `0.0` → more bands concentrated toward **low** frequencies.
  - `0.5` → neutral (plain log spacing).
  - `1.0` → more bands concentrated toward **high** frequencies (narrower high bands).

### Horizontal Spread
- **Horizontal Spread:** `0.0 … 1.0`
  - Controls how wide the band directions spread around the horizontal plane.
  - At `0`, bands collapse toward the front.
  - At `1`, bands cover the full 360° azimuth.

### Sphere Spread
- **Sphere Spread:** `0.0 … 1.0`
  - Blends between a horizontal ring distribution and a full-sphere distribution.
  - `0.0` → ring on the horizon.
  - `1.0` → full-sphere distribution.

### Position Modulation
- **Position Mod Rate (Hz):** `0.0 … 2.0`
- **Position Mod Depth (deg):** `0.0 … 90.0`
  - When Depth and Rate are > 0, each band’s direction oscillates around its base direction.
  - Each band has a different phase offset (seeded), so they don’t all move together.

### Decorrelation
- **Decorrelation:** `0.0 … 1.0`
  - Crossfades between dry and decorrelated signal.
  - With **Clouds OFF**: decorrelation changes the texture/phase of each band at its (single) band direction.
  - With **Clouds ON**: decorrelation also controls cloud spread (see below).

### Clouds
- **Clouds (on/off)**
  - When enabled, each band has:
    - **1 dry point source** at the band’s center direction, and
    - **6 cloud points** (virtual sources) around it for the decorrelated component.

**Cloud spread distance**
- Cloud points are not placed in meters; they are **directions** on the unit sphere.
- Each cloud point is offset by an angle up to approximately **51°** from the band center when `Decorrelation = 1.0`.
- At smaller decorrelation values, the maximum cloud angle scales down proportionally.

**Important loudness note**
- Clouds are designed to avoid “just getting louder” by:
  - keeping the **dry** signal only at the band center, and
  - distributing **only the decorrelated component** to cloud points,
  - with additional normalization across the 6 cloud points.

### Cloud Trim
- **Cloud Trim (dB):** `-24 … +12`
  - Adjusts the level of the **cloud layer only** (the decorrelated energy distributed to cloud directions).
  - Does not affect the dry anchor at the band center.

### Inter-band Delay Spread
- **Band Delay Spread (ms):** `0 … 2000`
  - Applies static per-band delays (deterministic-random) after the multiband split.
  - This helps separate band envelopes/phase so they don’t feel too locked together.

### Output Trim
- **Output Trim (dB):** `-24 … +24`
  - Final output gain.

### Randomization Buttons
These do not add parameters; they change internal seeds and are saved with the project.

- **Re-randomize delays**
  - Changes the per-band delay random pattern.

- **Re-randomize positions**
  - Changes which frequency band maps to which direction (a deterministic permutation).
  - Also re-randomizes the per-band motion phase offsets and cloud scatter pattern.

## Practical Usage Notes

- **Host channel setup matters:**
  - For **3rd order**, configure the track/bus to **16 channels** (e.g. in REAPER: track channels = 16).
  - For **2nd order**, use **9 channels**.
  - For **1st order**, use **4 channels**.

- **Comparing Clouds ON/OFF:**
  - Set `Decorrelation` around `0.6–1.0` for the most obvious difference.
  - At `Decorrelation = 0`, Clouds should have minimal audible effect (by design).

- **If the UI/parameters look “old” in REAPER:**
  - REAPER can cache plugins; re-scan or restart after installing a new build.

## Build Notes (Windows / Visual Studio)

This project was generated with the Projucer and builds via Visual Studio.

- The processor/editor code is compiled into the **SharedCode** target.
- If you change parameters or DSP and don’t see it reflected in the built VST3, rebuild in this order:
  1. `Freq_HOASpat_SharedCode` (Release x64)
  2. `Freq_HOASpat_VST3` (Release x64)

## License

Internal project (no license specified). Add a license file if you intend to distribute.
