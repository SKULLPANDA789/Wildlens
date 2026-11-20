# WILDLENS — Research, Asset Discovery, and Rights

## 1. Purpose

This file governs external research and the selection of assets. Research must reduce implementation risk, not become an endless browsing exercise. Search for assets that can actually be integrated into a native C++/OpenGL application and legally included in the intended distribution.

## 2. Research sequence

Research these categories in order of importance to the vertical slice:
1. Candidate animal models, including rigging and animation clips.
2. Environment assets: terrain, rocks, trees, grass, plants, water, and ground materials.
3. Photographic reference for species appearance, habitat, behaviour, and lighting.
4. Audio: calls, ambience, wind, water, footsteps, and vehicle sounds if applicable.
5. Vehicle models and usable mechanical/animation assets, only if a vehicle is in scope.
6. Technical references for rendering, animation, camera optics, and performance.

Use targeted queries. Prefer official asset pages and licence texts over search-result snippets, reposts, or forum claims. Record the date checked. Do not spend large amounts of cloud-agent tokens repeatedly searching the same sources; consolidate findings and stop when the evidence is sufficient to make a scope decision.

## 3. Asset categories must not be confused

- **Reference photograph:** useful for visual study or an in-game field-guide panel if licensed. It is not a 3D animal.
- **Texture/material:** may be used on a suitable mesh if the licence permits it. It does not supply anatomy, topology, rigging, or animation.
- **Static 3D model:** can be rendered but may not support locomotion or behaviour.
- **Rigged model:** has a skeleton but may still lack usable animation clips.
- **Animated asset:** must be inspected for clip quality, transitions, root motion, scale, and suitability.
- **Audio recording:** has its own rights and attribution requirements; rights to an image do not grant rights to an associated sound.
- **Dataset:** dataset access and licence do not automatically grant rights to redistribute individual media files.

Do not describe a photographic reference as an “authentic 3D asset,” or a static model as a fully animated animal.

## 4. Candidate source families

Investigate sources such as Smithsonian Open Access, Wikimedia Commons, government wildlife agencies and national parks, iNaturalist, GBIF, OBIS, public-domain repositories, reputable 3D asset libraries, and creator-hosted asset pages. These are discovery routes, not blanket endorsements. Terms vary by item, contributor, jurisdiction, and asset component.

National Geographic and other editorial photography outlets should be treated as reference sources unless an explicit licence or permission authorizes the intended use. Cornell Macaulay Library recordings and media are not automatically free to redistribute. Government-produced material is not automatically public domain in every country or for every contributor. Verify the individual item.

## 5. Rights verification checklist

For every asset considered for inclusion, establish:
- Exact asset title and creator/rightsholder.
- Canonical source page and direct download location.
- Date accessed and version.
- Exact licence name and link to the licence or permission.
- Whether commercial use is allowed, if relevant to intended distribution.
- Whether modification, conversion, and redistribution are allowed.
- Attribution wording and placement requirements.
- Share-alike or other downstream obligations.
- Rights for every embedded texture, animation, sound, and dependency.
- Whether the source page's terms impose additional restrictions.
- Whether the asset can legally be bundled with the project.

CC0 and verified public-domain assets are generally easiest. CC BY can be usable with correct attribution. CC BY-SA needs compatibility review. Non-commercial terms are not suitable for a project that may later be distributed commercially. “Free download,” “royalty-free,” or “free for personal use” is not enough evidence. If terms are unclear, classify the asset as **UNVERIFIED — DO NOT SHIP**.

Do not bypass login requirements, paywalls, download restrictions, robots rules, or rate limits. Do not use leaked, pirated, or ripped game assets.

## 6. Technical quality gate

For each 3D candidate inspect:
- File format and import path (prefer glTF 2.0 where practical).
- Mesh quality, topology, scale, orientation, and polygon count.
- Texture maps, resolution, UV quality, material definitions, and texture licence.
- Skeleton structure, skin weights, animation clips, root motion, and transition quality.
- Whether the model includes eyes, mouth/beak, claws/feet, feathers/fur, and other visually important features.
- Whether LODs exist or can be produced within budget.
- File size, memory footprint, and expected draw-call cost.
- Whether the asset can be used without a proprietary runtime or editor.

For vegetation and terrain assets inspect tiling, scale, pivots, LODs, wind support, material maps, and repetition risk. For audio inspect format, sample rate, loop points, channel count, and licence.

## 7. Resolution and performance

Do not demand 4K textures everywhere. Select resolution based on camera distance, projected size, texel density, and memory budget. Use mipmaps and GPU texture compression where supported. Stream or unload assets by region/distance when useful. Close-up hero assets may justify 4K; background foliage usually does not. Keep an eye on the 6 GB VRAM reference budget.

## 8. Evidence ledger

Maintain a concise asset table in this file or in a machine-readable manifest inside the project. Required fields:

| Field | Meaning |
|---|---|
| Asset ID / title | Stable internal identifier and exact title |
| Type | Animal, rig, animation, vegetation, terrain, audio, reference, vehicle |
| Creator | Credited creator/rightsholder |
| Source | Canonical item page |
| Licence | Exact licence and evidence URL |
| Attribution | Required text and placement |
| Modifications | Conversion, edits, retargeting, compression |
| Technical notes | Format, dimensions, polycount, rig/clips, file size |
| Local path | Where the asset is stored |
| Status | Approved, unverified, rejected, or replaced |

A manifest may be JSON/CSV as part of the application repository; it does not justify adding more Markdown specifications. Preserve source files and checksums when practical. Keep unverified items in a research quarantine outside the distributable build.

## 9. Research decision

Conclude research with a short evidence-based recommendation: selected biome, selected animal assets, environment asset plan, camera/vehicle dependencies, known gaps, estimated integration effort, and rejected alternatives. Explain why the chosen scope is the best achievable result under the time, hardware, licensing, and token budget. Stop researching once the decision is sufficiently supported; proceed to prototype.


## 10. Research decision (recorded 2026-11-08)

**Selected:** Glen Affric, Scottish Highlands (real terrain around Loch Beinn a' Mheadhoin, centred 57.272 N, 4.965 W), in late September.

**Why:** the only fully rigged, consistently scaled, multi-clip animal roster found free of login walls is the `dcramer/terra` set (red deer, fox, hare, heron, mallard, ptarmigan: Idle, Walk, Trot, Run, Eat, plus Strike, Dabble, Fly). It fits this biome exactly, and Poly Haven CC0 pines, rocks and ground layers fit it too. Glen Affric is genuine Caledonian pine and red deer country.

**Rejected:** a savanna using the Rukh3D elephant (28 clips, CC BY 4.0), because no comparable zebra or lion clips existed and the lion is CC BY-NC. Quaternius animals: complete but stylised. Sketchfab direct: requires login. Paid packs: outside the budget. Microsoft-exporter static animals in `ir-engine` assets: good meshes, no rigs.

**Authority conflict (CLAUDE.md s3):** the user first said licensing need not block good assets for a private college demo, then later asked for rights to be verified on every asset. The later, stricter instruction is followed for new assets. The ledger is `assets/manifest.csv`. Red deer rows are `demo-only`: the repository is MIT and THIRD_PARTY.md documents its Tripo creatures, but the three red deer models are not individually listed there. They suit the demo; clear them before public release.

**Real-world data:**
| Source | Use | Terms |
|---|---|---|
| Copernicus DEM GLO-30 tiles N57 W005, W006 | Terrain geometry, core and far ring | Free with attribution, registry.opendata.aws/copernicus-dem (checked 2026-11-08) |
| Sentinel-2 L2A TCI, S2A_30VUJ_20240918 (10 m, 4.35% cloud) | Surface colour, woodland and heather classification, loch shoreline | Copernicus Sentinel data notice: free, full, open (checked 2026-11-08) |

The satellite image colours the DEM's geometry. It is never treated as geometry. Baked sun shading is removed using DEM normals and the acquisition's sun position. Wildlife photographs are not used as models or textures.

**Resolution decision (measured, not assumed).** At 1080p and 60 degrees, a pixel at 1.7 m covers 1.8 mm; through a 400 mm lens a pixel at 60 m covers 3 mm. Ground layers at 2K over about 2.4 m give 1.2 mm per texel, already beyond screen density, so 4K to 16K ground textures would add VRAM and no visible detail. Rock at 2K over 14 m was 7 mm per texel, visibly soft: fixed by a finer close-range scale (3.5 mm). Satellite data has no real detail beyond 10 m, so it was not upsampled further. HDRIs were rejected: a captured sky cannot follow the sun or the weather, and the spec forbids an unrelated static sky. Sky and ambient come from one atmosphere model.

**Known gaps:** no recorded audio (all procedural, stylised, labelled as such). Animal meshes are about 4k source triangles with procedural rigs: smoothed by PN subdivision, but higher-quality rigged fauna remains the largest visual gain available.
