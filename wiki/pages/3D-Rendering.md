# 3D rendering on the Guition S31

**English** | [Português (BR)](/Celer-Brasil/CelerOS/wiki/Renderizacao-3D)

What fits into **21.55 ms** on an ESP32-S31? In Venturi, the chip can project the valley, draw the ship and gates, and deliver the frame in time for the next refresh. Salmoura and Visor 3D use the same display space in different ways. All four screenshots preserve the full **1024 × 600 pixels** of the Guition JC1060F570C panel.

Source code and build instructions for [Venturi](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/projects/Venturi), [Salmoura](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/projects/Salmoura) and [Visor 3D](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/projects/Visor3D).

> **Bench prototypes.** These tests use the [experimental CLRN native profile](../../boards/guition-s31/README.md#experimental-clrn-loader-from-microsd-or-littlefs) with synchronized buffer swaps (SWP1). Standard firmware disables the loader. The experimental profile allows privileged code execution. Use only trusted apps and microSD cards.

## Venturi · flight at 46.4 FPS

![Venturi paused with the ship banking through a gate and the counter showing 46.4 FPS](../../Documentation/assets/imgs/s31-venturi.png)

The camera follows the ship. As it banks, the two cores project different parts of the valley. The renderer draws nearby surfaces first and marks the pixels they cover. By the time it reaches the distant mountains, it can skip the hidden spans. At the largest viewport size, comparing the frame with the previous contents of the same buffer reduced writes to about **65,800 of 475,136 pixels** per frame.

### On-device measurements

CelerOS 1.22.0, 320 MHz CPU, 200 MHz PSRAM and `rgb_hz=46`. Venturi 0.5.0 ran in SIMD mode for roughly two seconds per sample after switching resolutions. The screenshot shows a paused flight. The table reports measurements taken in motion.

| Flight viewport | Mean draw time | Peak draw time | Frames per second |
| --- | ---: | ---: | ---: |
| 512 × 288 | 7.3–7.7 ms | 9.1 ms | 46.4 |
| 704 × 396 | 10.0–11.3 ms | 12.5 ms | 46.4 |
| 1024 × 464 | 14.5–15.7 ms | 17.2 ms | 46.4 |

Draw time excludes the wait for the buffer swap. Smaller viewports freed up CPU time while the frame rate stayed at the panel limit. At 1024 × 464, two runs of 1,000 panel refreshes recorded 997 and 1,000 swaps. Switching resolutions took up to 43 ms.

## Try C3D

All three projects now use [C3D](https://github.com/Celer-Brasil/C3D). Venturi uses [ordered rendering](https://github.com/Celer-Brasil/C3D/blob/main/ordered.h) because the flight route determines the drawing order. Salmoura combines animated characters with baked backgrounds. Visor 3D uses a depth buffer so you can rotate a model freely. The figures above describe the earlier Venturi 0.5.0 benchmark. Follow the C3D repository guide to try the engine on Linux. The Orbit scene generates its own models and compares 400 frames.

If you already cloned CelerOS, run the following command to check out the engine version pinned to this revision.

```sh
git submodule update --init tools/native/c3d
```

## Salmoura · depth in the engine room

![Dalva between the spiral staircase and the generator, flanked by the map and touch controls](../../Documentation/assets/imgs/s31-salmoura.png)

Look at Dalva’s legs behind the generator. Blender prepares an image and a depth map for each fixed camera. Celer 3D animates and draws Dalva on the board, testing each pixel against the depth of the room. The generator hides part of her as she walks behind it.

The game uses 27 cameras across 12 rooms. The **704 × 528** scene leaves room for touch controls on both sides. The minimap rotates with the camera. The renderer redraws only the 16 × 8 pixel blocks affected by movement.

## Visor 3D · from microSD to full screen

![Águia do cume with 7,660 triangles and a Visor 3D readout of 15.0 FPS](../../Documentation/assets/imgs/s31-aguia.png)

Visor 3D reads GLB models from `/sd/modelos`. Drag to rotate or pinch to zoom. **Águia do cume** has 7,660 triangles. At this angle the panel reports 3,404 faces and 15.0 FPS in a 736 × 600 viewport. This is a single reading for this model. Geometry, resolution and rendering methods vary across the three examples.

![Caravela do poente with red and white sails in full screen](../../Documentation/assets/imgs/s31-caravela.png)

Full-screen mode hides the side panel and gives **Caravela do poente** the entire 1024 × 600 drawing area.

To capture a scene on your own board, look up `screencap` in the [celerctl guide](/Celer-Brasil/CelerOS/wiki/celerctl-USB).
