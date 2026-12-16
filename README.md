# Deusva

A mono LV2 noise reducer for guitar and bass on MOD Dwarf and Linux. It learns the noise of your rig in two seconds. As a note decays, it can reduce hiss above the note while its fundamental still rings. There is no lookahead or added buffer delay.

![Deusva controls](lv2/modgui/screenshot.png)

## Install

- [MOD Dwarf LV2](downloads/Deusva-dwarf.tar.gz) · Install the intact archive through MOD SDK. For a first installation from Linux over USB, download the [Python 3 installer](downloads/Deusva-Dwarf.pyz) and run `python3 Deusva-Dwarf.pyz --install`. Use `--check` to validate the embedded package offline.
- [Linux x86-64 LV2](downloads/Deusva-native.tar.gz) · Extract the bundle into `~/.lv2/` and rescan.
- [Source](downloads/Deusva-0.4.1-source.zip) · [SHA-256 checksums](downloads/SHA256SUMS)

**Upgrading from Usva 0.4** · Save your board and back up your previous bundle. Switch to a board without Usva before updating via MOD SDK. The first-install helper refuses to replace an installed plugin. Keep only one copy. Deusva retains the original bundle directory `Usva.lv2`, URI `urn:plugarikehitys:usva`, port layout and calibration keys. This keeps existing pedalboards compatible.

## Play

1. Start before compression and distortion. If a preamp creates the noise, place Deusva after it and before delay or reverb. Set your normal playing volume.
2. Mute the strings, press **Learn** once and keep quiet for two seconds. Wait for **Ready**, then save the board to retain the profile.
3. Start with **Default**. Press **Listen** to hear what is being removed and press it again to return. If you hear note tails, lower Sensitivity or Reduction, or lengthen Release.

Reduction limits attenuation. Sensitivity moves the detection threshold. Release controls how quickly attenuation returns. Hum targets detected 50 or 60 Hz mains noise and its next two harmonics. Start with Hum off, especially on bass. A new gain setting or pickup selection may need another calibration. Bypass fades to dry over 8 ms and suspends the processing.

## Build and test

Use Bash, GCC, Python 3 and an AArch64 GNU/Linux cross-compiler. The LV2 headers are included. Run `CC_ARM=/path/to/aarch64-linux-gcc bash build.sh`. The Dwarf release uses Bootlin AArch64 glibc stable 2018.02-2 targeting Cortex-A35. A newer sysroot may require a newer libc than the device provides.

Run `build/native-host build/native/Usva.lv2/usva.so` and `python3 tests/install.py` for offline checks. The full `bash tests/check.sh` also needs lv2info, QEMU user mode, sanitizer support and Lilv development headers. Set CC_ARM, ARM_SYSROOT, QEMU, LV2INFO and LV2_SDK as needed. LV2_SDK contains lv2 and lilv include directories. To regenerate previews, use Firefox and Pillow with `MOD_UI_HTML=/path/to/mod-ui/html python3 tests/gui.py` before building.

## Release 0.4.1

First public release as Deusva. The LV2 metadata now reports stable version 2.0 and includes a Default preset. The Dwarf DSP binary is identical to Usva 0.4. Native and emulated AArch64 tests cover noise and hum attenuation, state restoration, bypass and variable block sizes. The renamed package has not been tested on physical hardware.

## License

Deusva is distributed under [GPL-3.0-or-later](COPYING). The bundled LV2 headers in src/lv2.h, src/state.h and src/urid.h retain their original permissive notices.
