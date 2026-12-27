# cia.resource

AmigaOS CIA interrupt resources for Emu68 on PCs. The extension ROM loads
`cia.resource`, which registers `ciaa.resource` and `ciab.resource`. Each
provides AddICRVector, RemICRVector, AbleICR and SetICR. Interrupt delivery
uses the PC notification API in `apic.intc`.

## Building

Use the `m68k-amigaos` cross-toolchain with the AmigaOS SDK, CMake, Git, sfdc and xxd.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$PWD/install" \
    -DM68K_CPU=custom -DM68K_FPU=custom -DM68K_CRT=custom
cmake --build build --parallel
cmake --build build --target install
```

The build produces `build/cia.resource` and its ROM embedding header,
`build/cia.resource.h`.

## License

MPL-2.0.
