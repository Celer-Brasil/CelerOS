// Perfil SNES. O builder inclui common/s31_ui.js antes desta chamada.
runS31(System, {
    console: "SNES", title: "SNES", folder: "/snes", extension: /\.(sfc|smc)$/i,
    blob: "snes_core_s31.bin", fixedKB: 824, nativeWidth: 686, slotExt: ".ss"
});
