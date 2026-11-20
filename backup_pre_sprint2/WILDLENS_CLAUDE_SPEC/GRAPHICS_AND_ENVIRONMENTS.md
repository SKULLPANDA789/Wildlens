# WILDLENS — Rendering, Biomes, and Environmental Systems

## 1. Visual target

Aim for a convincing photographic environment, not a pile of expensive effects. The viewer should believe in the scale, lighting, materials, weather, and relationship between wildlife and habitat. Prioritize silhouette, composition, lighting, ground contact, vegetation density, and atmospheric depth before adding advanced post-processing.

## 2. Core rendering

Implement a stable PBR workflow with physically sensible material parameters, consistent units, image-based lighting where practical, HDR rendering, correct sRGB handling, and a controlled tone mapper (ACES or another justified filmic curve). Avoid arbitrary per-material brightness hacks.

Use a sky and sun model appropriate to the selected environment. Time-of-day changes should affect sun direction, colour, intensity, sky, shadows, and exposure coherently. A static sky texture with an unrelated moving light is not a complete day cycle.

## 3. Terrain and environment

Select the terrain method based on the chosen biome and available assets:
- Heightmap terrain with chunking and distance-based LOD for broad natural landscapes.
- Mesh-based terrain for compact authored areas or distinctive rock formations.
- Procedural terrain only where it produces controlled, repeatable results.

Vegetation should be distributed using biome-aware rules, slope/height masks, clustering, and deterministic seeds. Avoid uniform random scatter. Use GPU instancing for repeated plants, grass, rocks, and distant trees. Use multiple meshes/material variations and scale/rotation ranges to reduce visible repetition.

Use LODs and culling for trees, shrubs, rocks, and grass. Alpha-tested foliage needs careful sorting/shadow treatment. Wind animation should be subtle and coherent, not a uniform sine-wave wobble across every plant.

## 4. Lighting and shadows

Use shadow mapping with cascaded shadow maps for a large outdoor scene if needed. Tune cascade splits, bias, resolution, and filtering to avoid acne, peter-panning, and unstable edges. Add contact cues through geometry, ambient occlusion, or a restrained contact-shadow method. Do not stack expensive shadow techniques without measuring their benefit.

## 5. Atmosphere and weather

Potential systems include:
- Height/distance fog and atmospheric perspective.
- Volumetric fog or light shafts only if performance and visual testing justify them.
- Dust, rain, snow, insects, pollen, and wind-driven particles.
- Cloud layers or a procedural sky.
- Wet surfaces and puddles.
- Water with reflection/refraction approximations suited to the camera distance.

Weather must affect the scene consistently: visibility, lighting, ground appearance, vegetation response, and optionally animal activity. Avoid adding a weather menu whose settings change only particle colour.

## 6. Water

If the selected biome needs water, implement a credible water surface with Fresnel response, roughness variation, depth colour, and appropriate reflection/refraction approximations. Use planar reflections or screen-space methods only when their cost and artefacts are acceptable. A simple well-lit water surface is preferable to a broken, expensive reflection system.

## 7. Animal materials

Animal materials are species-specific. Fur, feathers, scales, skin, beaks, eyes, and wet surfaces require different treatment. Use the asset's available maps and topology as the baseline. Consider subsurface approximation for skin, layered feather shading, or shell/strand fur only where the mesh and performance budget support it.

Eyes deserve special attention: correct placement, scale, corneal highlight, iris/pupil contrast, and gaze direction contribute disproportionately to perceived life. Do not add a costly universal fur shader if the chosen models are not designed for it.

## 8. Post-processing

Use a restrained pipeline: exposure/tone mapping, optional bloom, anti-aliasing, and subtle colour grading. Vignette, chromatic aberration, lens dirt, film grain, and depth of field should be optional and understated. Do not make every frame look like a heavily processed trailer. In the photography view, separate the simulated camera image from the game's presentation where practical.

## 9. Resolution and VRAM policy

Do not use 4K textures as a blanket requirement. Choose resolution based on projected pixel coverage and viewing distance. Use mipmaps and GPU compression (BC formats where supported), texture atlases or arrays where sensible, and streaming/unloading for assets outside the active area. Track memory. Keep hero close-up assets detailed while background assets remain economical.

The known reference GPU has 6 GB VRAM. Establish practical quality presets and measure them. Use LOD, frustum/occlusion culling, instancing, and reduced shadow/foliage distance before sacrificing the visual identity of the main subject.

## 10. Biome selection

Do not implement every candidate biome. Select the environment that offers the strongest combination of:
- Available licensed environment assets.
- High-quality animal models and animation.
- A distinctive photographic experience.
- Feasible terrain and vegetation complexity.
- Manageable performance and integration effort.

The selected environment should feel authored and coherent. A small, carefully composed reserve is acceptable; an enormous empty landscape is not.

## 11. Visual verification

Capture repeatable screenshots of:
- Wide establishing view.
- Mid-distance animal in habitat.
- Close-up animal material and eyes.
- Camera/viewfinder view.
- Dawn or dusk lighting.
- Any implemented weather state.
- Water/vegetation/vehicle only if included.

Inspect for texture repetition, floating objects, clipping, shadow artefacts, unrealistic scale, excessive fog, harsh tone mapping, and obvious LOD popping. Fix the most visible defects before adding new effects.
