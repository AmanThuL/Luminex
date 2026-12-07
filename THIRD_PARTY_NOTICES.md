# Third-party asset notices

The Apache-2.0 license in this repository covers Luminex source code. It does not cover files
downloaded into `Assets/Fetched/`, nor the gallery images derived from those files:
`docs/media/sponza.png`, `docs/media/editor-sponza.jpg` and `docs/media/damaged-helmet.png`.
Fetched third-party fonts retain their own licenses as listed below.

## Damaged Helmet

- Source: KhronosGroup/glTF-Sample-Assets, `Models/DamagedHelmet`
- Pinned commit: `2bac6f8c57bf471df0d2a1e8a8ec023c7801dddf`
- Retrieved files: `glTF-Binary/DamagedHelmet.glb`, `LICENSE.md`, and `metadata.json`
- Rebuild and glTF conversion: ctxwing, 2018, CC BY 4.0
- Earlier version of the model: theblueturtle_, 2016, CC BY-NC 4.0

Both upstream license layers apply. The CC-BY-NC-4.0 layer restricts the model and derivatives to
non-commercial use. `xmake setup` installs the exact upstream license and metadata beside the GLB;
retain those files and the attribution when using the model or publishing derived images. The
Luminex gallery image changes the upstream work by rendering it with Luminex lighting, camera,
shading, and image output.

Upstream license record:
<https://github.com/KhronosGroup/glTF-Sample-Assets/tree/2bac6f8c57bf471df0d2a1e8a8ec023c7801dddf/Models/DamagedHelmet>

License texts: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/legalcode) and
[CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/legalcode).

## Sponza

- Source: Morgan McGuire's Computer Graphics Archive, Crytek Sponza
- Retrieved input: the official approximately 78 MB OBJ+PNG archive and its `info.js` record
- License recorded by `info.js`: [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/legalcode)
- Attribution: Crytek Sponza, © 2010 Frank Meinl/Crytek

`docs/media/editor-sponza.jpg` shows Sponza rendered in the real Luminex editor with native TAA.
Its camera framing, lighting and image output are adaptations. The scene, editor content and
native macOS window frame are captured from the running application.

`xmake setup` verifies the source archive and then performs a deterministic local conversion to
the uncompressed core glTF subset used by Luminex. The converted geometry, materials, and image
references are adaptations of the upstream work and remain under CC BY 3.0; the conversion does
not relicense them under Apache-2.0. Retain this attribution and a link to the license when
redistributing the converted scene or publishing derived images.

Archive record and download: <https://casual-effects.com/data>

Suggested archive citation: Morgan McGuire, *Computer Graphics Archive*, July 2017,
<https://casual-effects.com/data>.

## San Miguel (optional)

- Source: Morgan McGuire's Computer Graphics Archive, `San_Miguel/San_Miguel.zip`
- Chosen input: `san-miguel-low-poly.obj`, its material file and referenced PNGs
- Author: Guillermo M. Leal Llaguno; improvements credited to Morgan McGuire, Guedis Cardenas,
  Michael Mara and Nicholas Hull
- Archive `info.js`: San Miguel 2.0, CC BY 3.0
- Enclosed `license.txt`: San Miguel 2.1, with research/educational use and attribution wording

`xmake setup --san-miguel` preserves both upstream records verbatim as `ARCHIVE_INFO.js` and
`LICENSE.txt`; `PROVENANCE.json` records source URLs, hashes, the chosen variant and adaptations.
The metadata/version discrepancy is preserved, not resolved by the local conversion. Retain both
records and credits with the fetched asset and derived comparisons. The conversion imports metre
geometry, approximates Phong materials, uses diffuse alpha for cutouts and selected tangent-space
normal maps; Luminex's lighting, camera and rendering further change derived images.

Archive record: <https://casual-effects.com/data>.

## Geist

- Source: [Geist 1.7.2](https://github.com/vercel/geist-font/releases/tag/v1.7.2)
- Files: unmodified static `Geist-Regular.ttf`, `Geist-Medium.ttf` and `GeistMono-Regular.ttf`
- License: SIL Open Font License 1.1, retained verbatim in `OFL.txt` alongside the fonts

`xmake setup` verifies the release archive and each face and license against pinned SHA-256
hashes. Building App copies the faces, `OFL.txt` and `SOURCE.txt` into its `Fonts` directory.
Sans digits use a runtime 0.6 em advance; Mono keeps its native advances. Screenshots show the
fonts in use; the font files retain their own license.

## Codicons

- Source: [@vscode/codicons 0.0.46-24](https://www.npmjs.com/package/@vscode/codicons/v/0.0.46-24)
- Author: Microsoft Corporation and contributors
- File: unmodified `package/dist/codicon.ttf`
- License: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/legalcode), retained verbatim
  alongside the font

`xmake setup` verifies the pinned archive, font and license hashes. Building App copies the font,
`Codicons-LICENSE.txt` and `Codicons-SOURCE.txt` to its `Fonts/` directory; keep them together when
distributing App. The editor merges the glyphs into its atlas at runtime without modifying the
font file. The font itself is not relicensed under Apache-2.0.

## glTF Validator

- Source: [KhronosGroup/glTF-Validator 2.0.0-dev.3.10](https://github.com/KhronosGroup/glTF-Validator/releases/tag/2.0.0-dev.3.10)
- Retrieved archive: `gltf_validator-2.0.0-dev.3.10-macos64.tar.xz`
- License: [Apache License 2.0](https://github.com/KhronosGroup/glTF-Validator/blob/2.0.0-dev.3.10/LICENSE)

`xmake setup` verifies the archive and executable SHA-256 hashes before using the pinned macOS
x86_64 binary in `ThirdParty/glTF-Validator/`. It runs under Rosetta on Apple Silicon and is used
to validate scene documents; it is not linked into App.

## C1 lab scene sets

The instrument studio, orrery court, lantern market and sentinel field use assets by AmanThuL. The pack's original models, materials and editable sources are licensed under [Creative Commons Attribution 4.0 International](https://creativecommons.org/licenses/by/4.0/). Credit AmanThuL, retain the license link and identify modifications when redistributing this material.

The [C1 asset release](https://github.com/AmanThuL/luminex-assets/releases/tag/c1-v1) carries each pack’s `LICENSE.md` and per-asset provenance. Setup verifies the archive and stages these notices beside its runtime assets. The Poly Haven source panoramas and tileable textures are CC0. The distant terrain uses USGS public-domain elevation data. The existing Damaged Helmet and Milk Truck retain their respective upstream licenses. Pack staging and runtime measurements are described in the [scene-set asset contract](docs/guides/scene-asset-contract.md).
