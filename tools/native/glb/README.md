# Visor 3D

O [projeto no OpenApps](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/projects/Visor3D) reúne o importador GLB, o núcleo nativo e os testes. Os comandos de compatibilidade abaixo mantêm a saída em `build-visor3d/` na raiz do CelerOS.

Com o toolchain RISC-V do ESP-IDF no ambiente, execute na raiz do CelerOS.

```sh
git submodule update --init open_apps tools/native/c3d
bash tools/native/glb/build.sh
```

Para testar o importador com os modelos locais listados em [samples.json](https://github.com/Celer-Brasil/CelerOS-OpenApps/blob/main/projects/Visor3D/samples.json), use `bash tools/native/glb/samples.sh /caminho/dos/modelos`. Os GLBs precisam ser fornecidos à parte.

O pacote em `build-visor3d/Visor3D` exige o [perfil experimental CLRN](../../../boards/guition-s31/README.md#experimental-clrn-loader-from-microsd-or-littlefs) na Guition S31. Use apenas código e cartões confiáveis.
