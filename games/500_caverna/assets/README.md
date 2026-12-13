# Assets de 500 Caverna

Los `.dat` son blobs big-endian generados desde el arte procedural y registrados por `../src/assets.manifest.json` (`kind:"tilemap"` + paleta). No se editan a mano.

```bash
g++ -std=gnu++23 -I engine/include tools/assets/gen-caverna-assets.cpp \
    games/500_caverna/src/caverna_art.cpp -o out/gen-caverna-assets
./out/gen-caverna-assets
node tools/assets/gen-manifest.mjs games/500_caverna/src/assets.manifest.json
```

El gate `node tools/check/asset-manifests.mjs` comprueba que `assets.manifest.hpp` sigue sincronizado con el JSON; el gate de colisión es `../src/collision-gate.sh`.
