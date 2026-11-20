# WILDLENS — Product Vision and Scope

## 1. Product identity

**WILDLENS** is a wildlife-photography simulation in which the player behaves like a field photographer rather than a hunter or an unrestricted spectator. The core satisfaction comes from reading an animal's behaviour, choosing a position and lens, managing exposure and focus, and capturing a meaningful moment.

The project should feel like a coherent field experience. A beautiful landscape with static animals is not enough; a sophisticated camera UI attached to lifeless wildlife is not enough either. Environment, animal behaviour, camera operation, and photographic review must work together.

## 2. Core player loop

1. Choose an expedition, location, time, and available equipment.
2. Enter the environment and learn its terrain, light, weather, and wildlife activity.
3. Travel on foot or in a suitable vehicle if one is justified by available assets and implementation time.
4. Detect wildlife through observation, sound, tracks, binoculars, or visible movement.
5. Read behaviour and approach without causing unreasonable disturbance.
6. Select a lens and camera settings.
7. Compose, focus, expose, and capture the moment.
8. Review the image with the settings used and receive useful photographic feedback.
9. Add the photograph and species observation to a journal or portfolio.

The loop must be playable from beginning to end. A collection of disconnected demos does not count as a vertical slice.

## 3. Scope: decide from evidence

The concept has potential environments including savanna, tropical rainforest, arctic tundra, desert, temperate forest, wetlands, alpine/mountain, tropical coast/islands, boreal forest, and woodland. These are candidate biomes, not a first-release checklist.

After research, choose the smallest scope that can demonstrate the full loop at high quality. A strong first slice may contain:
- One carefully selected environment with a distinct visual identity.
- A small number of high-quality, correctly licensed animal assets.
- At least one convincing animal behaviour sequence, not just idle animation.
- A functional camera with multiple focal lengths and meaningful exposure/focus controls.
- A complete photo capture and review loop.
- A time-of-day and/or weather variation if it can be completed without undermining the core.
- One traversal method. Add a vehicle only if a suitable asset and believable interaction can be delivered.

Do not force a fixed number of species, biomes, missions, or vehicles. The agent must justify its selection based on asset availability, animation quality, implementation cost, visual variety, and performance.

## 4. Experience priorities

Prioritize in this order:
1. The camera feels understandable and rewarding to operate.
2. Animals move and behave believably at normal viewing distances.
3. The chosen environment has convincing scale, lighting, terrain, and vegetation.
4. The player can complete a satisfying expedition and review photographs.
5. Performance and interaction are stable.
6. Additional content expands variety without degrading quality.

A small number of excellent, integrated systems is better than a large menu of shallow features.

## 5. Photography quality

A good photograph should not simply mean “the animal is close and centred.” Assessment may consider:
- Focus accuracy and subject sharpness.
- Exposure and highlight/shadow detail.
- Composition, framing, visual balance, and background separation.
- Behavioural timing and whether the image captures a meaningful action.
- Visibility, obstruction, and species identification.
- Motion handling: frozen action or intentional motion blur.
- Context: habitat and environmental storytelling.
- Ethical distance and whether the photographer caused disturbance.

The scoring system should explain feedback and reward learning. Avoid arbitrary score multipliers that contradict photographic practice.

## 6. Modes and progression

Possible modes:
- **Photography Expedition:** curated objectives, limited equipment, and a clear session goal.
- **Free Exploration:** low-pressure discovery and photography.
- **Wildlife Observation:** emphasis on observing, identifying, and learning animal behaviour.

Implement only the modes that naturally emerge from the vertical slice. A single polished expedition mode is preferable to three incomplete modes.

Progression can unlock equipment, field notes, locations, or photographic challenges. Do not add grind, currencies, or complex progression merely to imitate commercial games.

## 7. Wildlife ethics and educational integrity

The player should be encouraged to maintain respectful distances and avoid disturbing animals. Do not reward harassment, baiting, chasing, or manipulating wildlife into dangerous situations. If disturbance is simulated, communicate it clearly and keep the model simple and defensible.

Species descriptions, habitat labels, and behaviour notes must be sourced. Clearly distinguish known facts from simplified gameplay behaviour. Do not imply that the simulation reproduces an entire ecosystem or scientifically validated animal cognition.

## 8. Visual and interaction identity

Aim for cinematic but credible field photography. Avoid excessive bloom, oversaturated grading, implausible animal proportions, repetitive vegetation, obvious animation loops, and a generic game HUD. Interface elements should support fieldwork: camera settings, focus state, exposure meter, lens, map/compass, journal, and photo review.

Do not reproduce protected camera branding, logos, or exact industrial designs. Create an original camera body inspired by common photographic ergonomics.

## 9. Explicit non-goals for the first slice

Unless research demonstrates an unusually low-cost path, defer:
- Ten complete biomes.
- Dozens or hundreds of species.
- Full migration and population ecology.
- Fully simulated predator-prey ecosystems.
- Multiplayer, online accounts, cloud saves, or live services.
- A huge seamless open world.
- Deep vehicle simulation across multiple vehicle types.
- Photorealistic simulation of every optical imperfection.
- A custom game editor or general-purpose engine.

These may be future directions. They are not prerequisites for a credible first release.
