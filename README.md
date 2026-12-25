# LlamaCrusher

A colour multi-effect for macOS. It has two distortion flavours (Mech and Tube), a resonant low-pass filter, a one-knob soft-knee compressor with a Phat mode, and a master section with mix and volume. It comes with 20 factory presets, MIDI Learn, and `.fxp`/`.fxb` preset files.

Formats are AU, VST3 and a standalone app. It builds for Apple Silicon (arm64) only. Intel Macs and hosts running under Rosetta are not supported. The minimum system is macOS 11.

In Logic Pro, LlamaCrusher is a MIDI-controlled effect: load it in the instrument slot of a software instrument track, under AU MIDI-controlled Effects, and pick the audio to process from the plug-in window's Side Chain menu.

![LlamaCrusher](docs/screenshot.png)

## Where things are kept

- **Settings:** `~/Library/Application Support/LlamaCrusher/LlamaCrusher.settings` holds the machine-wide Linear/Circular knob mode.
- **Presets:** the Load and Save dialogs start in `~/Library/Application Support/LlamaCrusher/Presets`. Builds up to 0.1.0 used `~/Library/LlamaCrusher/Presets`; if that folder exists and the new one doesn't, its files are moved across the first time a dialog opens. Nothing else in the old folder is touched.
- **MIDI mappings** belong to each plug-in instance. They're saved with the session (the plug-in state), and a new instance starts with none. A `MidiMap.txt` left by version 0.1.0 is no longer read or written; you can delete it.

## Building

You need Xcode, CMake 3.22+ and Ninja, plus a JUCE checkout next to the parent folder (`../../JUCE`), or point `-DLLAMA_JUCE_DIR=...` at one.

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build
```

Debug and Release builds copy the plug-ins into `~/Library/Audio/Plug-Ins` (turn that off with `-DLLAMA_COPY_AFTER_BUILD=OFF`).

## Testing

```bash
ctest --test-dir build --output-on-failure
```

That runs `LlamaCrusherTests`, which covers the DSP, parameters, presets, the program bank, the editor, MIDI learn and robustness.

Other tools:

| Tool | What it does |
|---|---|
| `build/LlamaCrusherRender` | Offline engine renderer (raw float32 in and out, or `factory:N`). Used for A/B and level checks. |
| `build/LlamaCrusherSnapshot_artefacts/Release/LlamaCrusherSnapshot out.png [scale] [program]` | Renders the editor to a PNG. |
| `tools/level_match.py` | Suggests level-matched factory volumes. |
| `scripts/compliance_check.sh [artefacts]` | Release checks: no Camel Audio files or product names in the source or the built bundles. |

Validation run at release 0.1.0: `auval` passes, and [pluginval](https://github.com/Tracktion/pluginval) at strictness 10 passes for AU and VST3, natively on arm64. pluginval reports one AU warning ("Current program is -1") that comes from the AU SDK's preset bookkeeping after a state restore. It doesn't affect behaviour.

## Packaging

```bash
scripts/package.sh
```

This builds a clean arm64 Release in `build-release/`, runs the tests, checks that every bundle is arm64 only, and runs the compliance checks. It then signs and writes `dist/LlamaCrusher-<version>-macOS.pkg` along with a SHA-256 file. The installer lets you choose AU (`/Library/Audio/Plug-Ins/Components`), VST3 (`/Library/Audio/Plug-Ins/VST3`) and the standalone app (`/Applications`).

Without extra setup, the bundles are ad-hoc signed and the installer is unsigned. That's fine on your own Mac, but Gatekeeper will block it elsewhere. To make a distributable build:

1. Create Developer ID Application and Developer ID Installer certificates in your Apple Developer account.
2. Store notarisation credentials once; this prompts for your app-specific password:

   ```bash
   xcrun notarytool store-credentials llamacrusher-notary --apple-id YOU@EXAMPLE.COM --team-id TEAMID
   ```

3. Build, sign, notarise and staple:

   ```bash
   LLAMA_SIGN_IDENTITY="Developer ID Application: Your Name (TEAMID)" LLAMA_INSTALLER_IDENTITY="Developer ID Installer: Your Name (TEAMID)" LLAMA_NOTARY_PROFILE=llamacrusher-notary scripts/package.sh
   ```

Before a release, also run through the [checks in real hosts](docs/RELEASING.md).

## Origins

LlamaCrusher is an independent project inspired by CamelCrusher, a discontinued plug-in by Camel Audio, and is designed to sound like it.

Its signal processing was worked out by analysing the original plug-in, including decompiling its binary, and by comparing audio renders of the two. The behaviour, formulas and constants found that way were then implemented in new source code. The interface and factory presets were made for this project. No Camel Audio binaries, artwork, manuals or preset banks are included. LlamaCrusher can import CamelCrusher preset files that you supply yourself.

LlamaCrusher is not affiliated with, endorsed by or supported by Camel Audio or its successors. CamelCrusher and Camel Audio are names belonging to their respective owners and are used here only to describe the project's origins and preset compatibility.

## Licence

Copyright (C) 2026 StevenH34

LlamaCrusher is free software, licensed under the [GNU Affero General Public License, version 3](LICENSE) only (`AGPL-3.0-only`). It comes with no warranty.

It is built with [JUCE](https://juce.com), which is not included in this repository and is used under the AGPLv3.

The licence covers the plug-in and its source code. It places no conditions on music you make with it.
