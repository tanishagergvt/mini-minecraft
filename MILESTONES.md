# Mini Minecraft

## Milestone 1:
### Rania Souissi
### Implemented Features

- Mouse-look camera: I used yaw and pitch values from mouse movement, then converted them into forward, right, and up vectors to keep the camera aligned with the player.
- Flight / walk toggle: Pressing `F` switches between free-fly movement and grounded movement. In flight mode I allow vertical movement with `Q` and `E`; in walk mode I only move along the ground plane.
- Gravity, jumping, and damping: In walk mode I apply gravity every frame, allow jumping only when the player is on the ground, and damp velocity so movement feels more controlled.
- Collision detection: I treated the player like a bounding box and checked movement one axis at a time. I cast rays from the box corners to find the nearest blocking voxel, because this was simpler for me to manage than full overlap resolution.
- Block placement and removal: I used grid marching from the camera along the look vector to find the targeted block within a short range. Left click removes the first solid block hit, and right click places a block in the previous empty cell.

### Difficulties

The hardest part was collision handling. The main issue was preventing the player from clipping into blocks while still moving smoothly, especially when separating motion by axis and keeping jumping and gravity working correctly.

### Tanisha Gerg
### Implemented Features

- Procedural grassland terrain: I wrote a separate grassland height function using mostly low-frequency Perlin noise with a smaller amount of higher-frequency detail so the terrain formed rolling hills instead of sharp peaks.
- Procedural mountain terrain: I wrote a separate mountain height function using ridged noise and additional detail layers so the mountains would be steeper, rougher, and visually distinct from the grassland biome.
- Biome blending: I used a third low-frequency noise function as the interpolation value between the grassland and mountain height functions, which let the terrain transition gradually between the two biome types.
- Block-based terrain generation: In the main project, I generated terrain one (x, z) column at a time, filled STONE from y = 0 to 128, and then filled the upper blocks according to the biome and final blended terrain height.
- Snow and water: I added snowy mountain tops using a noisy snowline threshold so the snow boundary would not be perfectly flat, and I filled low empty areas up to the water level with WATER blocks.

### Difficulties

The hardest part was moving from the terrain visualizer into the real Mini Minecraft codebase. The main issue was that the visualizer only previewed terrain shape, while the real project needed that same shape converted into actual block columns, biome materials, snow placement, and water fill rules without breaking the terrain system.

### Tung Nguyen

### Implemented Features
- Chunk-based terrain rendering: I changed the terrain so it renders one Chunk at a time instead of drawing a separate cube for every single block. This reduced the number of draw calls a lot and made rendering much more efficient.
- Chunk inherits from Drawable: I made Chunk inherit from Drawable and implemented the required functions so each Chunk could store and render its own VBO and index data.
- Face culling for hidden block sides: In Chunk’s create() function, I only generated faces where a solid block touches an empty block. This means interior faces between two solid blocks are skipped, which cuts down the amount of vertex data significantly.
- Interleaved vertex data: I stored the per-vertex attributes in one interleaved VBO instead of keeping them in separate buffers. I also wrote a helper function that takes interleaved vertex data and index data and uploads them into the Chunk’s buffers.
- New ShaderProgram draw function: I added another draw function in ShaderProgram to support rendering Drawables that use interleaved VBO data. This let me correctly set up the vertex attribute pointers for the combined buffer layout.
- Dynamic chunk expansion: I implemented a terrain expansion check in Terrain that looks at the player’s position each frame. When the player gets close to the edge of a Chunk that has no neighbor, a new Chunk is created, added to the map, and its VBO data is generated so the world can expand as the player moves.

Difficulties
The hardest part was getting the face generation logic correct, especially when checking neighboring blocks across Chunk boundaries. The other main issue was setting up the interleaved VBO format correctly in both the Chunk and the shader draw code, since even a small mistake in the stride or offset caused rendering bugs.


## Milestone 2:
### Tanisha Gerg

### Implemented Features
- Texture atlas support: Added support for loading the Minecraft texture atlas into OpenGL and binding it to a `sampler2D` so terrain blocks could use image-based textures instead of flat colors.
- UV support in chunk data: Updated the Chunk VBO format to include UV coordinates per vertex, and mapped each block face to the correct texture atlas coordinates based on block type.
- Shader texture sampling: Modified the Lambert shader pipeline so terrain fragments sample from the texture atlas using interpolated UVs rather than relying only on vertex color.
- Interleaved VBO / shader updates: Extended the interleaved terrain vertex format and updated the shader attribute bindings so the new UV data and animation-related data could be passed correctly to the GPU.
- Transparent water: Enabled alpha blending and updated terrain rendering so water appears transparent instead of fully opaque. Plan to make reflective water for the third milestone.
- Opaque vs. transparent terrain passes: Split terrain rendering into opaque and transparent geometry so solid terrain is drawn first and water is drawn afterward, which improves transparency behavior.
- Surface visibility under water: Adjusted chunk face generation so terrain faces adjacent to transparent water are still included, allowing the riverbed and underwater terrain to remain visible.

### Difficulties

The hardest part was keeping the rendering pipeline consistent after adding textures and transparency. Once the chunk vertex layout was changed to include UVs, the shader inputs, attribute strides, and draw logic all had to match exactly. Another challenge was transparent water rendering, since simply enabling blending was not enough; opaque and transparent terrain had to be separated into different rendering passes for the result to look correct.

### Rania Souissi

### Implemented Features
- Cave systems with 3D Perlin noise: I used GLM's 3D Perlin noise function to carve caves into terrain below y = 60. Any block where the noise value is negative gets hollowed out, creating connected underground chambers and tunnels.
- Lava pools: Inside carved caves, any block below y = 25 is filled with LAVA instead of being left empty, so the deepest caves have lava pools at the bottom.
- Bedrock layer: I placed BEDROCK at y = 0 across the entire world after cave carving, so caves never punch through the bottom of the map. Bedrock is also set as unbreakable in the block removal logic.
- Fluid physics for water and lava: Water and lava blocks are non-solid, so the player passes through them. Movement speed and gravity are reduced to two-thirds while submerged, and pressing Space lets the player swim upward.
- Post-process rendering pipeline: I set up a FrameBuffer so the scene renders to an off-screen texture first, then a fullscreen quad draws that texture back to the screen through a post-process fragment shader.
- Water and lava screen overlay: The post-process shader checks whether the camera is inside a water or lava block. If the camera is in water, the screen gets a blue tint. If in lava, it gets a red tint.

### Difficulties

The hardest part was getting the custom 3D Perlin noise implementation to produce smooth, natural-looking caves. My initial hash function used signed integer arithmetic, which caused undefined behavior from overflow and produced a repeating checkerboard pattern instead of smooth noise. After switching to unsigned arithmetic the results improved but still had artifacts at certain coordinates, so I ended up using GLM's built-in Perlin noise for the final version. Another challenge was the post-process pipeline, where the framebuffer's depth attachment was not being scaled by the device pixel ratio, which caused depth testing to fail on high-DPI displays until I corrected the buffer dimensions.

### Tung Nguyen

### Implemented Features
- Multithreaded terrain generation: I changed terrain expansion so that every tick the program checks the 5x5 area of terrain generation zones around the player. If a zone has not been generated yet, I spawn a BlockTypeWorker thread to fill all of that zone’s Chunks with procedural block data. This keeps terrain generation from freezing the game when the player moves into new areas.
- Multithreaded chunk meshing: For zones that already exist, I check each Chunk to see if it already has VBO data. If it does not, I spawn a VBOWorker thread to build that Chunk’s vertex and index data in the background. This helps reduce lag from mesh generation, since building VBO data can also be expensive.
- Main-thread GPU updates: I made sure that worker threads only prepare CPU-side data and do not try to send anything to OpenGL. Once a VBOWorker finishes, it puts its generated mesh data into a shared container, and then the main thread uploads that data to the GPU during the update step.
- Shared result containers: I added shared collections in Terrain so BlockTypeWorkers can return completed Chunks and VBOWorkers can return completed VBO data. This made it easier for the main thread to pick up finished work each frame and continue the generation pipeline.
- Mutex protection for shared memory: I used mutexes to protect the shared containers that store generated Chunks and finished VBO results. Whenever either the main thread or a worker thread accesses one of these collections, I lock the corresponding mutex first so I do not get race conditions or corrupted data.
- Dynamic world expansion: Instead of generating everything ahead of time, my terrain now expands outward based on where the player is. This makes the world feel continuous while also keeping performance much smoother than doing all generation on the main thread.

### Difficulties
The hardest part was managing the order of operations between terrain generation, VBO generation, and GPU upload. The main issue was making sure multiple threads were not trying to access the same shared data at once, while also avoiding duplicate generation of the same zone or Chunk. I also had to be careful to keep all OpenGL calls on the main thread, because trying to upload VBOs from worker threads would not work without the graphics context.

## Milestone 3:

### Tung Nguyen

### Implemented Features

- Distance fog: I added fog in the fragment shader by blending each block’s final color with a constant fog color based on fragment distance from the camera. Nearby terrain keeps its normal color, while distant terrain gradually fades into fog. This improves depth and makes chunk pop-in less noticeable.
- Configurable fog range: I set the fog to use adjustable start and end distances so I could control how strong the effect looks. This made it easier to balance visibility and atmosphere.
- Shadow mapping: I implemented shadow mapping with a second render pass from the light’s point of view. I rendered the world using an orthographic light camera and stored depth values in a depth texture.
- Shadow lookup in main pass: In the normal render pass, I transformed each fragment into light space and compared its depth against the shadow map. If the fragment was farther than the stored depth, it was treated as being in shadow.
- Dynamic real-time shadows: Because the shadow map is updated every frame, the terrain receives dynamic shadows based on the current light direction and visible world.

### Difficulties

For distance fog, the hardest part was tuning the distance range so the effect looked noticeable without making the scene too washed out.

For shadow mapping, the hardest part was setting up the light-space matrices and depth framebuffer correctly, then fixing artifacts like shadow acne using a depth bias.

### Rania Souissi

### Implemented Features

- Procedural moving weather patches: I implemented weather as procedural rain and snow intensity fields based on the player's world position and elapsed time. The fields move over time, so the player can walk into and out of active weather patches instead of the whole world always having the same weather.
- Rain weather: I added rain as vertical transparent billboard streaks that are generated around the camera each frame. I chose camera-local billboards so the player always sees nearby rain without needing to simulate precipitation across the entire infinite world.
- Snow weather: I added snow as small drifting billboard flakes using a slower fall speed and horizontal sway. Snow uses the same procedural patch system as rain, but with a different movement pattern and visual style.
- Sunny / clear weather: When the procedural weather intensity is low, the sky returns to the normal day-cycle sky, so the world transitions back to clear sunny weather instead of staying grey.
- Weather-responsive sky: I extended the sky shader so rain fades the sky toward a grey storm gradient and snow fades it toward a pale snowy gradient. This makes the weather visible in the background, not just as particles in front of the camera.
- Screen weather overlay: I extended the post-process shader to draw subtle rain streaks and tiny snow marks over the player's view while weather is active. I first tried larger circular splats, but they looked too distracting, so I replaced them with thinner marks that still communicate weather hitting the player's eyes without covering the scene.
- Weather rendering shader: I added a separate weather vertex and fragment shader for rain and snow billboards. The shader uses the billboard's animation type to render rain as narrow streaks and snow as softer flakes.
- Weather billboard drawable: I added a `WeatherBillboards` drawable that rebuilds a small set of billboard quads around the player. This keeps the feature lightweight because it only renders nearby weather particles instead of storing thousands of world-space particles.
- Integration with the existing render pipeline: I rendered weather after terrain and before the final post-process overlay, so precipitation appears in the 3D scene and the screen overlay appears on top of everything.
- Resource and project integration: I added the new weather shaders and weather billboard source files to the Qt resource file and project file so they are compiled and loaded with the rest of the project.
- Procedural day and night sky: I implemented a procedural sky background in the sky fragment shader using the raycast method from class. The shader reconstructs a world-space ray direction from each screen UV using the inverse view-projection matrix, then colors the sky based on that ray direction.
- Moving sun position: I compute the sun direction from elapsed time so the sun moves across the sky over a full day cycle. This lets the world transition from sunrise to afternoon to sunset to night instead of using a fixed light direction.
- Smooth sky color interpolation: I hard-coded several day-cycle keyframes with different zenith, horizon, sun, and ambient colors, then interpolated between them over time. This makes the sky shift smoothly through morning, daytime, sunset, and night.
- Sunrise and sunset glow: In the sky shader, I compare the view ray to the sun direction so the sky becomes warmer and brighter near the sun when it is close to the horizon. Areas farther from the sun become more dusky, which makes sunrise and sunset look different from a flat color gradient.
- Night sky: At night, the sky darkens and procedural stars appear when the ray points upward, so nighttime is visually distinct from daytime.
- Sun-aware terrain lighting: I computed day-cycle sun color and ambient color on the CPU so the terrain lighting can be adjusted to match the current sky state and sun position.

### Difficulties

The hardest part was making the weather feel visible without making it ugly or overwhelming. My first screen overlay used large circular splats, but they looked like blurry spots stuck on the screen and distracted from the terrain, so I changed the overlay to use thin rain streaks and tiny snow marks instead.

Another challenge was making the weather feel like moving world patches rather than a simple global toggle. I handled this by evaluating procedural intensity fields from world position plus time, then smoothing the rain and snow intensities over frames so weather changes fade in and out instead of popping suddenly.

The day and night cycle was difficult because the sky had to look smooth through the entire loop, not just at one time of day. I used hard-coded color keyframes and interpolation because it gave me direct control over sunrise, afternoon, sunset, and night colors while avoiding sudden transitions.

I also had to be careful with shader compatibility. During runtime testing, one GLSL variable name conflicted with a reserved word on the Mac OpenGL driver, so I renamed it and relaunched the app to verify the shader compiled and linked correctly.

### Tanisha Gerg

### Implemented Features

- Continued terrain generation work: I extended my earlier biome terrain with procedural rivers and lakes. These water features carve into the terrain, fill with water, and use custom riverbed / lakebed materials so they integrate with the surrounding grassland, mountain, and mushroom gorge regions.
- Mountain surface variation: I calculated local terrain slope / gradient to identify flatter parts of the mountain biome, then allowed grass to appear on those shelves instead of making every mountain surface rocky or snowy. I also used elevation thresholds so lower mountain areas could transition into greener grass while higher areas stayed more alpine.
- Procedural mushroom gorge biome: I created large carved-out mushroom gorge regions that are procedurally placed throughout the world. I used cell-based candidate generation with noise-jittered centers and radii so the basins appear occasionally without covering the entire terrain.
- Mushroom basin terrain and materials: I customized the block types inside mushroom basins so the floors and walls use a mix of pebble and grass instead of looking like normal terrain. I also adjusted nearby lake and river material logic so the basin generation would not conflict with existing water features.
- Mushroom basin water: I gave each mushroom basin its own water level and filled lower areas with water, separate from the normal lake and river generation. This makes some gorges feel like flooded mushroom groves while still allowing dry shelves and walls.
- Procedural grass, flowers, and small mushrooms: I added several new decorative plant block types, including dandelions, daisies, purple flowers, pink flowers, forget-me-nots, short / medium / tall grass, and tiny red and brown mushrooms. These are placed using procedural noise fields so they appear in clusters rather than uniformly.
- Procedural algae: I added algae as an underwater decorative asset that appears in water columns, especially in deeper or wetter areas such as rivers, lakes, and mushroom basins.
- Procedural giant mushrooms: I implemented large procedural mushrooms, where red variants favor lower and wetter basin areas while brown variants favor higher shelves. I used placement checks so they do not overlap badly with terrain or with each other.
- Glowing mushroom blocks: I made some mushroom blocks emit a glowing effect through the terrain color data and fragment shader. Tiny red mushrooms and pale giant mushroom pieces use higher color / emission values so the mushroom gorges have a more magical visual style.

### Difficulties

One difficulty I faced was making the basin carving interact correctly with the rest of the terrain pipeline. Rivers, lakes, caves, surface materials, water fill, and decorative assets all run as part of the same chunk generation process, so the order mattered a lot. I had to tune when the basin height override happened, when basin water was filled, and when plants / giant mushrooms were placed so that mushrooms would not spawn underwater incorrectly, water would not overwrite the basin floor, and the basin would still blend into the surrounding biome.

The procedural asset placement also took a lot of tuning. If the noise thresholds were too high, the world looked empty, but if they were too low, the terrain became cluttered and messy. I ended up using multiple noise values for broad regions, smaller patches, and per-column randomness so grass, flowers, mushrooms, algae, and giant mushrooms would appear in natural-looking clusters.
