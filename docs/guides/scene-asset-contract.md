# Scene-set asset contract

**Status**: In progress

The four lab documents combine saved measurement fixtures with authored glTF assets. Build the set around the catalog document and check the result from the scene camera. A Blender-matched review camera provides a second view of the same geometry. The scene document owns every probe, its material values and motion class, the camera, its rail and the generator parameters. [Scene documents](scene-documents.md)

## Authoring and delivery

Export indexed glTF 2.0 triangle primitives in metres, +Y up, with a base-centred origin and stable source-node names. Each primitive has POSITION, NORMAL, TANGENT and one TEXCOORD_0. Use core metallic-roughness materials with OPAQUE or MASK alpha and embedded power-of-two PNGs. Base colour and emissive use sRGB. Normal and ORM use linear data, with occlusion in R, roughness in G and metallic in B. The sole pack extension is KHR_materials_emissive_strength. Use LINEAR or STEP node TRS animation. A 24-second loop starts at 0 and ends at 24 in the exported sampler times.

Deliver one directory per lab with models in `models/`, editable sources in `sources/`, a `placements.json` registry, provenance, license and a measured `REPORT.md`. Record the upstream license and attribution for each source or derivative, alongside its production and cleanup history. Separate dormant layers and dense source sculpts from runtime placements. TemporalLab's registry names world positions or offsets from a saved probe's bottom centre. The assembler applies the carrier transform exactly once.

| Set | Placement and review checks | Triangle ceiling | Materials | Texture bytes |
| --- | --- | ---: | ---: | ---: |
| MaterialLab | Check all 25 balls and the Helmet from both cameras. Mount each survey staff on its saved depth cube, 0.05 m behind centre. Keep chart factors, depth faces, disabled directionals and Studio Small 09 at 0.25. | 1,000,000 | 60 | 1,000,000,000 |
| TemporalLab | Fit the court around the 20 m blockout. Check silhouette, motion and disocclusion along the existing rail and against its 6 s orbit. | 500,000 | 40 | 600,000,000 |
| LightLab | Keep the eight pillars, 64 m floor, light identities, orbit and pile. Check lanterns at 16, 256 and 4,096 lights and the pile separately. | 1,000,000 static | 60 | 800,000,000 |
| VisibilityLab | Fit ranks inside 1 × 2 × 1 m at 3 m spacing. Check terrain contact, a unique commander, five boundary markers, both layouts and the no-pack lattice digest. | 5,000,000 at 4,096 instances | 12 | 200,000,000 |

Count exported triangle indices and seam-split vertices. The pack checker weights placed geometry by placement count. It reserves the largest rank mesh for each of the 4,091 ordinary field slots and counts the five markers. It charges a full RGBA8 mip chain once per distinct PNG payload and an RGBA16F chain per delivered HDR panorama. The producer's assembled-scene report also accounts for stock geometry and materials already supplied by Luminex, including the Helmet and Milk Truck. LightLab reports generated lantern triangles separately from its static budget. Per-file ceilings and set overrides live in [asset_budgets.json](../../Tools/Scenes/asset_budgets.json).

## Stage a revision

Build TextureBake and validate the pack from the repository root. For example, a local TemporalLab pack can be staged with these commands.

```sh
xmake build -P . TextureBake
python3 Tools/Scenes/check_asset_pack.py --selftest
python3 Tools/Scenes/check_asset_pack.py ../luminex-assets/packs/temporal-lab
python3 Tools/Scenes/stage_asset_pack.py ../luminex-assets/packs/temporal-lab \
  --texture-bake "$PWD/build/macosx/arm64/release/TextureBake"
```

Each model gets its own directory under `Assets/Fetched/C1/<set>/` so its baked image indices resolve beside its GLB. Start the corresponding integration script from the frozen pre-C1 document and its companions in a clean checkout. For TemporalLab, run `python3 Tools/Scenes/integrate_temporal_lab.py ../luminex-assets/packs/temporal-lab`. The script records the SHA-256 of every referenced payload and writes the canonical document. Repeat the same staging and integration procedure after changing a pack.

Build App and Tests, run `xmake test -P . Tests/unit`, then `MTL_DEBUG_LAYER=1 xmake test -P . Tests/gpu` on Metal 4. Run `python3 Tools/Scenes/validate_documents.py` after the unit tests to include the writer fixtures. Record the validator version and host when a different executable is supplied through `--validator`. Capture the set's Off, Native TAA and MetalFX reference rows and retain repeated captures, measured differences and the old document/hash pair for review. [Screenshot comparison](screenshot-comparison.md)

`xmake setup` downloads the four pinned ZIPs (about 2.7 GiB total) and checks each archive’s SHA-256. It installs the GLBs and HDR maps referenced by each catalog document, verifies their content hashes, and bakes the material textures. Each installed set contains its source URL, checksum, license and provenance. The original ZIPs, including the editable sources, stay in `.cache/c1-archives/`. [C1 asset release](https://github.com/AmanThuL/luminex-assets/releases/tag/c1-v1)

## Frame and startup ceilings

Use a Release Metal 4 build on Apple M3 Max, 1280 × 720, Native TAA at scale 1, default camera, classification and submission. The frame ceiling is **4 ms** for the median retired `frameGpuMs` in each default lab. For LightLab at 4,096 lights with Clustered, the ceiling is **6 ms**. Use three scored runs of 32 warmup and 256 measured frames and take the median of their medians. Report Direct lighting, 65,536-instance stress runs and occlusion diagnostics separately with their workload and population.

The startup ceiling is **12 seconds** from launching a fresh process to writing its first PNG on the same machine, using staged assets, baked material images and a warm filesystem cache. Use the median of three launches. First-time setup and downloads happen before this measurement.

The preceding slice measurements were 1.11 ms for MaterialLab, 0.88 ms for TemporalLab, 1.86 ms for LightLab at 256 lights, 4.94 ms at 4,096 Clustered lights, and 2.92 ms for VisibilityLab at 4,096 instances. During C1 integration, TemporalLab and LightLab took 10.01 s and 10.24 s to write a PNG. The same geometry using the document's fallback sky took 4.22 s and 4.54 s. Taking the same release CPU library through HDR decode, cube conversion, diffuse convolution, GGX specular prefiltering and DFG integration isolated 5.65 s in the 256-pixel specular prefilter. The diffuse step took 0.01 s. Decoding the distinct referenced glTF files took 1.65 s for each of these two labs in the same library. The document's sky face size also sets the base size of the five-level specular chain, so changing that value changes reflections as well as sky resolution.
