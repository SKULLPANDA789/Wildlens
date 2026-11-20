# WILDLENS — Wildlife, Behaviour, and Animation

## 1. Quality over species count

Choose a small roster of animals for which legally usable, technically sound models and animations are available. A single well-rigged animal with believable movement is more valuable than a dozen static models. Do not commit to a species until its asset, rig, animation clips, scale, and licence have been inspected.

## 2. Animal asset acceptance

Inspect:
- Anatomical proportions and silhouette.
- Mesh topology and deformation around shoulders, hips, neck, jaw, wings, legs, and joints.
- Texture quality and UV layout.
- Eye placement and facial features.
- Skeleton hierarchy and skin weights.
- Available clips, loop quality, transitions, root motion, and foot contact.
- Scale relative to the environment and other animals.
- Licence and redistribution rights for every included component.

Reject assets that are visually weak, unrigged when locomotion is essential, or legally ambiguous. Do not disguise an unsuitable asset with shader effects.

## 3. Animation system

Use skeletal animation for rigged characters. Support clip playback, blending, and controlled transitions. Add blend spaces for speed/direction only if the available clips support them. Decide deliberately between root-motion and in-place animation; do not mix them casually.

Avoid foot sliding, ground penetration, floating, abrupt pose snaps, and visibly synchronized loops. Use terrain-aware placement or modest inverse kinematics only if the rig and implementation justify it. Retargeting should be validated per species; a human-style generic retargeting assumption is not acceptable for quadrupeds, birds, or reptiles.

## 4. Behaviour model

Begin with a finite-state machine or compact behaviour tree. Do not create an elaborate AI framework. A useful initial state set may include:
- Idle/alert.
- Walk, trot, run, or species-appropriate locomotion.
- Feed/forage.
- Drink.
- Rest/sleep.
- Groom.
- Look/listen.
- Flee or retreat.
- Species-specific action such as perch, take-off, land, swim, or climb, where supported by assets.

Transitions should depend on timers, simple needs, nearby stimuli, terrain, and available animation clips. Make behaviour deterministic under a fixed seed where possible so bugs can be reproduced.

## 5. Perception and disturbance

Use a simple, transparent model for player proximity and disturbance. Animals may notice the player based on distance, visibility, noise, and approach direction. Responses can include alert posture, pause, movement away, or return to normal after the player retreats.

Do not imply advanced animal cognition. Keep the model understandable and tune it to produce readable, non-chaotic behaviour. Ethical distance should influence photography evaluation and expedition feedback. Do not reward chasing or cornering animals.

## 6. Habitat and activity

Spawn animals in plausible habitat zones and at sensible times. Avoid random placement in unsuitable terrain or inside obstacles. Time-of-day and weather may influence activity only where the behaviour is supported by reliable references and can be represented simply.

Predator-prey interactions, herd dynamics, flocking, migration, mating, and parent-offspring behaviour are expensive systems. Select at most one or two representative interactions if they materially improve the vertical slice and suitable assets exist. Do not promise a full ecosystem simulation.

## 7. Navigation and ground contact

Use a practical navigation method for the chosen terrain: authored paths, waypoint networks, simple steering, or navmesh/pathfinding as appropriate. Animals must not routinely walk through rocks, trees, water boundaries, or each other. Ensure terrain height and slope are considered. For a compact reserve, authored paths may be more reliable than a complex general solver.

## 8. Audio and life

If licensed audio is available, use species-appropriate calls and environmental sounds sparingly. Avoid looping the same call at obvious intervals. Spatialize sounds where practical and ensure sound events correspond to visible behaviour. Audio is a complement, not a substitute for animation quality.

## 9. Performance

Use distance-based update rates and animation LOD for distant animals. Cull animals outside relevant view/area, but avoid obvious pop-in. Keep a cap on active high-detail characters. Profile skinning, draw calls, shadows, and animation updates. Distant animals can use cheaper animation or impostors if the transition is visually acceptable.

## 10. Behaviour and animation QA

Test each selected species in a repeatable scene:
- Idle and alert transitions.
- Locomotion at multiple speeds.
- Start/stop and direction changes.
- Feeding/resting or one species-specific action.
- Response to player approach and retreat.
- Terrain slopes and obstacles.
- Close-up inspection for deformation, eyes, foot contact, and clipping.
- Distance/LOD transition.

A species is not “implemented” merely because its model appears in the scene. It must exhibit the minimum behaviours promised for the vertical slice and pass these checks.
