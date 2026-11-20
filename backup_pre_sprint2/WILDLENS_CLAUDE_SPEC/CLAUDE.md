# WILDLENS — Agent Operating Contract

## 1. Mission

Build **WILDLENS**, a technically credible, visually distinctive wildlife-photography simulator. The central experience is not simply walking through a pretty landscape or looking at animated animals. The player must locate wildlife, observe its behaviour, make a responsible approach, operate a convincing interchangeable-lens camera, compose a photograph, capture it, and review the result.

The target is a polished, complete vertical slice with the quality discipline of a serious graphics project. Ambition is welcome; uncontrolled scope is not. Do not promise or attempt a giant open world, dozens of regions, hundreds of species, or a complete ecosystem simulation as an overnight deliverable. Make a small amount of content excellent before expanding it.

## 2. Non-negotiable constraints

- **Primary stack:** C++20, OpenGL 4.5 Core, GLSL 4.50, CMake, GLFW, GLAD, GLM, and Dear ImGui where useful.
- **Do not switch to Unity or Unreal.** A change of engine requires explicit user approval. Do not introduce a large framework merely to avoid implementing the graphics work.
- Target Windows first. Detect the actual compiler, GPU, driver, OpenGL version, display resolution, and available memory before making assumptions.
- Known reference hardware is an NVIDIA RTX 4050 Laptop GPU with 6 GB VRAM. Treat this as a budget to measure against, not permission to allocate all VRAM to one feature. The actual machine may differ; inspect it.
- Prefer a small, well-structured application over a generic engine framework. Build the product, not an architecture demonstration.
- Do not assume the user can continuously purchase cloud subscriptions, API credits, or paid assets. **Minimize cloud-token consumption and paid dependencies.** Research efficiently, batch related searches, use local tools, and do not delegate trivial work to expensive agents.
- No runtime dependency on cloud APIs. The finished application must run locally and offline unless a clearly optional feature is approved.
- Do not fabricate research, asset permissions, test results, screenshots, performance numbers, or implementation status.

## 3. Authority and working method

Read all existing project files and inspect the repository before changing anything. Preserve useful work. These eight specification files are the complete project instruction set; update them when necessary rather than creating a forest of additional Markdown files. Do not generate extra planning documents, daily logs, design documents, or duplicate specifications unless the user explicitly asks.

Use this authority order:
1. Explicit user instructions in the current conversation.
2. These project specifications.
3. Verified repository facts and reproducible experiments.
4. External research with recorded sources.
5. Your own assumptions, which must be labelled as assumptions.

If two instructions conflict, record the conflict in the relevant existing specification and follow the higher authority. Do not silently discard requirements.

## 4. Research before commitment

Before selecting regions, species, vehicles, or expensive graphics features:
- Inspect the local environment and repository.
- Research real candidate assets and their actual terms.
- Check whether each candidate has the required model, textures, rig, animation clips, compatible format, and redistribution rights.
- Compare the time and integration cost against visual benefit.
- Select a scope that can be completed and verified.

The initial idea list is a set of possibilities, not a promise to implement all of them. Do not build around an asset merely because its thumbnail looks good.

## 5. Asset and licensing discipline

Publicly viewable does not mean reusable. Verify rights for each asset and each relevant component (model, texture, animation, audio, reference image, dataset). Prefer CC0, public-domain material with verified status, or permissive licences whose conditions can be met. Record attribution and modifications where required. Treat non-commercial licences as unsuitable for a distributable project unless the user's intended use is confirmed and compatible. Do not assume that a website's general policy grants rights to individual uploads.

Do not bypass paywalls, authentication, rate limits, robots rules, or access controls. Do not scrape restricted libraries. If permission is unclear, do not package the asset; keep it out of the build and report the gap.

## 6. Engineering standards

- Keep simulation, rendering, camera/photography, asset management, input, UI, and audio responsibilities separated.
- Use RAII for GPU and system resources. Check shader compilation and program linking; report useful diagnostics.
- Handle missing assets and shader failures gracefully. Never silently substitute unrelated assets.
- Pin dependency versions and make the build reproducible. Avoid fragile runtime downloads.
- Use deterministic seeds for procedural placement and reproducible tests.
- Keep frame time, memory use, and VRAM visible during development.
- Avoid premature ECS, custom scripting languages, complex render graphs, editor frameworks, or networking. Introduce them only when a concrete requirement justifies the cost.
- Use meaningful names, small functions, clear ownership, and comments for non-obvious graphics or simulation logic.
- Do not leave placeholder systems presented as finished features.

## 7. Autonomous execution

You are expected to make sensible decisions without repeatedly asking the user to choose implementation details. Ask only when a decision is genuinely blocking, materially changes cost/licensing, or risks destroying existing work.

Work in gated stages:
1. Repository and machine inspection.
2. Targeted asset and feasibility research.
3. Scope selection and technical proof.
4. Complete playable vertical slice.
5. Visual, interaction, and performance polish.
6. Expansion only after the slice passes acceptance checks.
7. Packaging and final verification.

At each gate, state what is verified, what remains uncertain, and whether the next gate is justified. Do not spend tokens narrating routine actions. Prefer concise progress updates and concrete artifacts.

## 8. Definition of done

A feature is complete only when it builds, runs, is integrated into the actual application, has been exercised in the intended scenario, and has no known blocking defect. A visual feature also needs a screenshot or reproducible visual check. A performance claim needs a measured workload, resolution, settings, hardware, and method.

The final handoff must distinguish:
- Implemented and verified.
- Implemented but not fully verified.
- Prototype/approximation.
- Deferred.
- Blocked by asset rights, cost, or technical constraints.

Never describe a planned feature as implemented. Never claim the project exceeds another project merely by listing effects. Demonstrate quality through the running application and evidence.
