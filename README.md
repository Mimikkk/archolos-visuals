# gothic-union-visuals

Also on [Nexus Mods](https://www.nexusmods.com/gothic2/mods/194).

Union plugin for *The Chronicles of Myrtana: Archolos*, *Gothic II: Night of the Raven* and *Gothic I*: nights in which something can be seen, shadows of the sun,
better water and clouds, grass, wind, and ground and walls with depth.

**F8 switches everything off and on**, to compare.

## Install

| Game | File |
|---|---|
| *The Chronicles of Myrtana: Archolos*, *Gothic II: Night of the Raven* (2.6) | `zVisuals-<version>-Gothic2-Archolos.zip` |
| *Gothic I* (1.08k_mod) | `zVisuals-<version>-Gothic1.zip` |

Download the package for your game from the [latest release](https://github.com/Mimikkk/gothic-union-visuals/releases/latest), close the game and unpack it into the
folder of the game. The file ends up at `System\Autorun\zVisuals.dll`. Archolos already
has [Union](https://worldofplayers.ru/threads/40376/), which loads the plugin; Gothic I and II need it installed first. A file for the
wrong engine does nothing.

To uninstall, delete the file. Saves do not change.

The first start takes some seconds longer: the shaders are built once and kept in `System\zVisuals.cache`.

## Not released yet

The code here is newer than version 0.9.0. The next version brings:
- Cliffs, walls and roofs whose surface is no longer flat (`RockShape`)
- Wind that moves branches and leaves one by one. Bushes give way to people
- Ferns, flowers, broad leaves and nettles in the grass, rubble at the foot of rocks
- Waterfalls with streaks and foam
- Mountains that can still be seen in the haze, and haze that is less blue

## Settings

`System\Gothic.ini`, section `[VISUALS]`. The entries appear after the first start. 0 = off, 100 = as intended, up to 200.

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
| `RockShape` | (not in 0.9.0) Cliffs keep the look of the game, but their surface is no longer flat: it follows their picture by a few centimeters. Walls, roofs and planks stand out as well |
| `Grass` | Grass on the ground, in the color of the ground. It moves with the wind, and bends away from feet and from items that lie there. Ferns, flowers, broad leaves and nettles stand between it |
| `GroundCover` | Small stones and leaves on the ground, rubble at the foot of rocks, and leaves that fall in forests |
| `Shader` | 0 = only the light of the night |

The file `System\zVisuals.hlsl`, if there is one, replaces the shader of `src/Shader.hlsl`.

## What it needs

| Renderer | |
|---|---|
| **Vulkan DXVK 1.10.3** (GLegacyAltRenderer, `Renderer = 5` in `legacyaltrenderer.ini`) | everything. The effects were made and tested with this one |
| other Direct3D 9 modes of GLegacyAltRenderer, like DXVK 2 | should be the same, not tested |
| GD3D11 | light of the night, wind, shadows, clarity, sharpness, colors and glow. It has ambient occlusion, smooth edges and sun rays of its own (F11) |
| the original renderer | only the light of the night, not tested |

MSAA can be off, x2, x4 or x8. With x4 and more the test PC did not always reach 60 pictures per second.

Tested on one PC only (RTX 3060 Laptop, 1920 x 1080, GLegacyAltRenderer with DXVK 1.10.3, MSAA x2). In Archolos, without a limit for the
frame rate, the effects of 0.9.0 took 0.9 to 4.0 ms of each picture in three places (a bridge, a forest, the harbour). Gothic I and II have not been
measured. In the first seconds after a load the maps for shadows and relief are made, and pictures can take longer.

Most of the work was done with Archolos. In Gothic I and II it was tested with loads, saves, changes of the world and pictures of a few places,
but nobody has played through them with it. GD3D11 was only tested with Archolos.

`System\zVisuals.log` tells what was found.

## Development

Build: `. tools\common.ps1; Invoke-Build` for Archolos and Gothic II. For Gothic I run CMake with `-DENGINE=G1` and a folder of its own
(`-B build-g1`), in a Visual Studio prompt for x86.

`tools/shots.sh <hour> <waypoint>...` changes between off and on in the real game; it needs
[gothic-union-fastsave](https://github.com/Mimikkk/gothic-union-fastsave) next to this folder.
