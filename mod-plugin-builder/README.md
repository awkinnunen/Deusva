# Deusva 1.1.0 · MOD Dwarf

Copy `deusva.mk` into `plugins/package/deusva/` of [MOD Plugin Builder](https://github.com/mod-audio/mod-plugin-builder). The recipe references the release tag. After bootstrapping your builder, run

```sh
./build moddwarf deusva
./validate moddwarf deusva
```

The bundle is `Usva.lv2`. Install the Dwarf archive intact using MOD SDK. Back up your boards and switch to a board without this plugin before updating. Keep a single copy of the bundle.

The 1.1.0 download uses the standalone build script and Bootlin AArch64 GCC 6.4. The 1.0.0 recipe was tested with MOD Plugin Builder 46fa9fd, its patched Buildroot 2016.02, and an external Bootlin AArch64 GCC 6.4 / glibc 2.26 toolchain targeting Cortex-A35. Validation used host LV2 and Sord tools with MOD and KXStudio schemas. This is a local build and has not been submitted to the store.
