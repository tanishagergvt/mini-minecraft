# Mini Minecraft

A Minecraft-style voxel game with an endless, procedurally generated world, written in C++, OpenGL, and GLSL. Built by a team of three for CIS 4600 (Computer Graphics) at the University of Pennsylvania, Spring 2026.

![A snowy peak, a mushroom gorge, and grassland meeting in one place](images/biomes.png)

| | |
|---|---|
| ![Mushroom gorges cutting through a green valley ringed by mountains](images/valley.png) | ![Rivers winding through grassland with mountains behind](images/rivers.png) |
| ![Giant red and brown mushrooms in a deep gorge](images/mushroom-gorge.png) | ![Mushrooms with glowing spots over a shaded river](images/glowing-mushrooms.png) |

![Clusters of blue, orange, and white flowers on grassland](images/flowers.png)

*These show the generated world with the sky, weather, and fog turned off.*

## Features

- Grassland, mountain, and mushroom gorge biomes that blend into each other
- Rivers, lakes, caves, and lava pools
- Flowers, grass, algae, and giant glowing mushrooms
- Day and night cycle, moving rain and snow, fog, and shadows
- Walking, flying, swimming, and placing or breaking blocks
- Terrain that loads in the background as you explore

## Who built what

**Tanisha Gerg: world generation and textures**
- Biome terrain from layered Perlin and ridged noise, blended with a low-frequency noise mask
- Rivers, lakes, and flooded mushroom gorges, placed with a jittered cell grid
- Procedural plants, algae, and giant mushrooms, including glowing blocks
- Slope-based grass and snow on mountains
- Texture atlas mapping, and transparent water drawn in a separate pass

**Rania Souissi: player, caves, weather, and sky**
- Movement, collision, and block placement
- 3D noise caves with lava and bedrock
- Rain, snow, and the day and night sky
- Post-processing for underwater, lava, and weather effects

**Tung Nguyen: rendering and performance**
- Chunk-based rendering with hidden faces removed
- Multithreaded terrain and mesh generation
- Distance fog and shadow mapping

[MILESTONES.md](MILESTONES.md) has our full notes on each feature and what was hard about it.

## Controls

| Input | Action |
|---|---|
| W, A, S, D | Move |
| Mouse | Look around |
| Space | Jump, or swim up in water and lava |
| F | Switch between walking and flying |
| E / Q | Move up / down while flying |
| Left click | Break a block |
| Right click | Place a grass block |
| Esc | Quit |

## Build and run

You need Qt 6 and a graphics card that supports OpenGL 4.0.

1. Download [GLM](https://github.com/g-truc/glm), a math library, and copy its inner `glm` folder to `assignment_package/include/glm`.
2. Open `assignment_package/miniMinecraft.pro` in Qt Creator.
3. Choose a Qt 6 desktop kit.
4. Build and run.

## Credits

This project was built on starter code from CIS 4600. Block textures come from Minecraft and belong to Mojang. This is a student project and is not affiliated with Mojang or Microsoft.
