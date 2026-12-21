# Deusva

A mono LV2 noise reducer for guitar and bass on MOD Dwarf and Linux. It learns the noise of your rig in two seconds. As a note decays, it can reduce hiss above the note while its fundamental still rings. There is no lookahead or added buffer delay.

![Deusva controls](lv2/modgui/screenshot.png)

## Disclaimer & Safety Notice

These plug-ins are provided free of charge as personal, experimental open-source projects. Testing is limited, and compatibility, stability and correct operation cannot be guaranteed.

Unexpected behaviour may include application crashes, loss or corruption of data, sudden increases in audio levels, hearing damage, equipment damage or other unintended consequences.

Always back up important projects, start with monitoring levels turned down and test the software in a non-critical environment before use.

This software is provided “AS IS”, without warranty of any kind. Use it at your own risk. To the fullest extent permitted by applicable law, the author accepts no liability for any damage or loss arising from its use.

## Install

- [Desktop LV2, VST3 and AU with source and checksums](https://github.com/awkinnunen/Deusva/releases/tag/v1.1.0-ui.1)
- [MOD Dwarf LV2](downloads/Deusva-dwarf.tar.gz) · Install the intact archive through MOD SDK. For a first installation from Linux over USB, download the [Python 3 installer](downloads/Deusva-Dwarf.pyz) and run `python3 Deusva-Dwarf.pyz --install`. Use `--check` to validate the embedded package offline.
- [Linux x86-64 LV2](downloads/Deusva-native.tar.gz) · Extract the bundle into `~/.lv2/` and rescan.
- [Source](downloads/Deusva-1.1.0-source.zip) · [SHA-256 checksums](downloads/SHA256SUMS)

**Upgrading from Usva 0.4** · Save your board and back up your previous bundle. Switch to a board without Usva before updating via MOD SDK. The first-install helper refuses to replace an installed plugin. Keep only one copy. Deusva retains the original bundle directory `Usva.lv2`, URI `urn:plugarikehitys:usva`, port layout and calibration keys. This keeps existing pedalboards compatible.

## Play

1. Start before compression and distortion. If a preamp creates the noise, place Deusva after it and before delay or reverb. Turn down the monitoring volume while keeping your normal instrument input level.
2. Mute the strings, press **Learn** once and keep quiet for two seconds. Wait for **Ready**, then save the board to retain the profile.
3. Start with **Default**. Press **Listen** to hear what is being removed and press it again to return. If you hear note tails, lower Sensitivity or Reduction, or lengthen Release.

Reduction limits attenuation. Sensitivity moves the detection threshold. Release controls how quickly attenuation returns (10–500 ms, default 120 ms). Shorter values can cut into sustained notes. Hum targets detected 50 or 60 Hz mains noise and its next two harmonics. Start with Hum off, especially on bass. A new gain setting or pickup selection may need another calibration. Bypass fades to dry over 8 ms and suspends the processing.

## Build and test

Use Bash, GCC, Python 3 and an AArch64 GNU/Linux cross-compiler. The LV2 headers are included. Run `CC_ARM=/path/to/aarch64-linux-gcc bash build.sh`. The Dwarf release uses Bootlin AArch64 glibc stable 2018.02-2 targeting Cortex-A35. A newer sysroot may require a newer libc than the device provides.

Run `build/native-host build/native/Usva.lv2/usva.so` and `python3 tests/install.py` for offline checks. The full `bash tests/check.sh` also needs lv2info, QEMU user mode, sanitizer support and Lilv development headers. Set CC_ARM, ARM_SYSROOT, QEMU, LV2INFO and LV2_SDK as needed. LV2_SDK contains lv2 and lilv include directories. To regenerate previews, use Firefox and Pillow with `MOD_UI_HTML=/path/to/mod-ui/html python3 tests/gui.py` before building.

## Release 1.1.0

The UI revision adds the wave logo to the panel. Audio processing and automation remain unchanged.

Deusva now opens smoothly when a quiet note crosses the peak threshold and when the frequency bands open between detector updates. Strong, sharp attacks can still pass from the first sample. The processor adds no lookahead or latency. Release now goes down to 10 ms. Existing LV2 port symbols, saved calibration and the default settings are unchanged.

The Dwarf download uses the standalone build script (LV2 2.4). The [MOD Plugin Builder recipe](mod-plugin-builder/) targets the same source tag.

## Release 1.0.0

First stable Deusva release. The [MOD Plugin Builder recipe](mod-plugin-builder/) produces the Dwarf bundle with LV2 version 2.2. The homepage, maintainer and license metadata have been validated. The DSP source, calibration keys and URI are unchanged. The 1.0.0 Dwarf download used the Builder output. The standalone build script uses the compiler you provide and may produce a different binary.

The Dwarf build passed emulated ARM64 audio, state and variable block tests. Native tests include sanitizers and a persisted state round trip. The previous 0.4.1 package was loaded on a physical Dwarf.

## License

Deusva is distributed under [GPL-3.0-or-later](COPYING). The bundled LV2 headers in src/lv2.h, src/state.h and src/urid.h retain their original permissive notices.
