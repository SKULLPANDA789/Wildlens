# 3D model credits

## African elephant (`Elephant.wlm`, `Elephant_African_Elephant_Male_skin_*.wlt`, `Elephant_Elephant_Eye_c.wlt`)

**African Elephant Bull 3D model by AnimalAnimator.com (https://animalanimator.com), licensed under CC BY 4.0.**

* Source: https://github.com/animalanimator/african-elephant-rig-blender (release v3.0, 2026-10-22), file `african-elephant-bull-rigged-animated.glb`
  (SHA-256 `6737C6504A6E3BDE75410981F3309E8AF42DA0FE06FEF55A1CCC2FE5CE0C8F60`). Kept in `assets_src/animals/` with the author's LICENSE, README and CITATION in `assets_src/animals/sources/`.
* Licence: Creative Commons Attribution 4.0 International, https://creativecommons.org/licenses/by/4.0/ (use, including commercial, and changes are allowed with credit).
* What it is: an anatomically rigged African bush elephant bull (*Loxodonta africana*): 77,768 triangles for the body, a 107-joint skeleton, 8K colour and 4K normal and roughness maps, and five animations built from published studies of elephant locomotion (idle, walk, run, eating, threat and charge).
* Changes made for WILDLENS: converted by `tools/cook` into the game's model format (three levels of detail, the colour map resampled to 4096 and the normal and roughness maps to 2048, block-compressed); the clips renamed Idle, Walk, Run and Eat; the Attack clip is not used; the model is scaled at run time to a cow, a young animal and a calf. No other change to the mesh, the rig or the animations.

## Plains zebra (`Zebra.wlm`, `Zebra_skin_*.wlt`)

**Equus burchelli (accession LM392) by Auckland Museum Collections, CC BY 2.0** (https://creativecommons.org/licenses/by/2.0/).

* Source: the museum's photograph of a mounted plains zebra, https://www.flickr.com/photos/aucklandmuseum_collections/48724342466/ , via Wikimedia Commons: https://commons.wikimedia.org/wiki/File:Equus_burchelli_(48724342466).jpg
* What was made from it: the specimen's side-on silhouette, inflated into a rounded 3D body (`tools/zebra`: torso with neck, head, mane and tail; four legs; two ears), with the specimen's own coat, stripes, eye and nostril as the colour map. The display plinth, the paper label and the tape were removed from the picture.
* Changes made for WILDLENS: the 3D shape (the photograph is flat), the skeleton, the skin weights and every animation are the project's own work (`tools/zebra`, `tools/cook/safari_models.inl`); the picture was cropped, retouched, lightly evened out and resampled.

## The eight Highland animals

From the Terra project (https://github.com/dcramer/terra, MIT): see `assets/manifest.csv` for each model's source and licence.
