# gothic-union-visuals

A Union plugin with new light, weather, water and plants for *The Chronicles of Myrtana: Archolos*, *Gothic II: Night of the Raven* and *Gothic I*. No texture of the game is replaced.

[![Archolos without the plugin (left) and with it (right)](docs/demo.webp)](docs/demo.mp4)

**F8** switches everything off and on.

- Shadows of the sun, of people and of the three nearest fires
- Nights in which you can see something
- Clouds with volume, a sea with waves, wet ground after rain
- Grass, ferns and fallen leaves. Trees and bushes move in gusts
- Cliffs, walls, roofs and ground with real depth

![A bridge, without and with the plugin](docs/bridge.jpg)
![A campfire at midnight, without and with the plugin](docs/night.jpg)

## Install

You need the renderer **Vulkan DXVK 1.10.3** of GLegacyAltRenderer (`Renderer = 5` in `legacyaltrenderer.ini`). With GD3D11 you only get brighter nights, wind and the colors. Other renderers were not tested.

Close the game and unpack the package from the [latest release](https://github.com/Mimikkk/gothic-union-visuals/releases/latest) into its folder. The file ends up at `System\Autorun\zVisuals.dll`. Delete it to uninstall. Saves do not change.

| Game | Package | |
|---|---|---|
| Archolos | `-Gothic2-Archolos.zip` | Union is already part of the game |
| Gothic II: Night of the Raven 2.6 | `-Gothic2-Archolos.zip` | needs [Union](https://worldofplayers.ru/threads/40376/) |
| Gothic I 1.08k_mod | `-Gothic1.zip` | needs Union |

The first start takes some seconds longer, because the shaders are built. Also on [Nexus Mods](https://www.nexusmods.com/gothic2/mods/194).

## What it costs

About 2 ms of each picture at a river and under a cliff in Archolos, and up to 4 ms in other places with version 0.9.0 (RTX 3060 Laptop, 1920 x 1080, MSAA x2). With MSAA x4 and more that PC did not always reach 60 pictures per second. Gothic I and II were not measured.

Nobody has played through a game with it yet. It was tested on one PC with loads, saves, level changes and pictures of some places, mostly in Archolos. If something looks wrong, open an issue with `System\zVisuals.log`.

## Settings

`System\Gothic.ini`, section `[VISUALS]`, after the first start. 0 = off, 100 = normal, up to 200.

| Entry | |
|---|---|
| `NightLight` | Cool moonlight outdoors. In the original night red and green are almost gone and shadows are black |
| `Shadows` | Lifts dark areas as a whole, so that the contrast inside of them stays |
| `Clarity`, `Sharpness` | Things stand out more from what is around them |
| `Colors` | Stronger pale colors, warm lights and cool shadows by day |
| `Glow` | A soft shine around lights |
| `SmoothEdges` | Mixes the steps of edges |
| `AmbientOcclusion` | Contact shadows where things stand on the ground, and soft shade in corners |
| `LampLight` | Lamps, torches and fires light everything around them, pixel by pixel. Fires reach further than in the original |
| `GlowingAir` | The air around torches, fires and spells glows, with smoke and dust in it (volumetric light) |
| `Sparks` | Sparks rise from fires and torches, spells have glitter around them |
| `Dust` | Dust in the light of lamps and in the sun |
| `Fireflies` | At night in forests, when it does not rain. They stay close to the ground and light it |
| `HeatHaze` | The air above fires shimmers |
| `FireShadows` | The three nearest fires throw shadows that dance with the flames |
| `InsideLight` | Caves and houses are a little brighter |
| `ReflectedLight` | Surfaces throw their color on what is next to them (global illumination, as far as the picture shows it) |
| `Water` | The sea has waves with crests, surf and foam. Lakes and rivers are a mirror that never stands quite still. Soft reflections, a color that depends on the depth |
| `WetGround` | Rain makes the ground dark and leaves puddles that reflect. They dry in a few minutes |
| `MorningMist` | Low mist from four to nine in the morning, and a little after rain |
| `SoftTalks` | The background gets soft during a talk |
| `Wind` | Gusts run over the land. Branches sway, leaves tremble, bushes and ferns give way to people |
| `Clouds` | Clouds with volume, lit by the sun, instead of the flat ones of the game. Rain covers the sky |
| `Relief` | Stones, planks and ground get depth (parallax occlusion), bumps and small shadows. The heights are made from each texture while playing, so texture mods work as well |
| `SunShadows` | Real shadows of trees, houses and people |
| `Gloss` | Metal and wet stone shine a little |
| `SoftSky` | A sky without hard patches, and brighter stars |
| `SunRays` | Rays of the sun, and faint ones of the moon |
| `SunnyAir` | The air takes the color of the sun: gold in the evening |
| `SunBeams` | Beams of light between trees and houses, where their shadows cross the haze |
| `Exposure` | The eye gets used to dark and bright places |
| `SmoothOverTime` | Smooths edges with the pictures before (temporal anti-aliasing). Fine lines stop flickering |
| `SurfaceDetail` | Fine grain of stone, wood, soil and sand, seen from close by |
| `RockShape` | Cliffs, walls, roofs and planks are not flat any more. Their surface follows their texture by a few centimeters |
| `Grass` | Grass on the ground, in the color of the ground. It moves with the wind, and bends away from feet and from items that lie there. Ferns, flowers, broad leaves and nettles stand between it |
| `GroundCover` | Small stones and leaves on the ground, rubble at the foot of rocks, and leaves that fall in forests |
| `Shader` | 0 = only the light of the night |

`System\zVisuals.hlsl`, if you put one there, replaces the built-in shader `src/Shader.hlsl`.

## Build

`. tools\common.ps1; Invoke-Build` for Archolos and Gothic II. For Gothic I run CMake with `-DENGINE=G1` and `-B build-g1` in a Visual Studio prompt for x86.

`tools/shots.sh <hour> <waypoint>...` takes pictures without and with the plugin in the running game. It needs [gothic-union-fastsave](https://github.com/Mimikkk/gothic-union-fastsave) next to this folder.
