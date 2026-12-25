# Character Surface (Phase 1) — Technical Design

| Status | Author | Last Updated | Related Specs / Tickets |
|---|---|---|---|
| Implemented | MakersDozen maintainers | 2026-12-16 | MakersDozen plan, phase 1; `character-pipeline.md` |

## Table of Contents

1. Introduction
2. Glossary
3. Background and Current Architecture
4. Requirements
5. Assumptions, Constraints, and Open Questions
6. Design Tenets / Goals
7. Alternatives Considered
8. Proposed Solution
9. Failure Scenarios and Edge Cases
10. Cross-Cutting Concerns
11. Backward Compatibility and Migration
12. Rollout and Rollback
13. Observability
14. Test Plan
15. Dependencies and Implementation Plan
16. Future Work
17. References

### 1. Introduction

Phase 0 builds a bare, untextured body. Phase 1 gives it a surface: a skin texture made from a few layered controls,
clothing fitted to the body from MakeHuman proxy garments, a mesh simplified to a triangle budget, and one texture
atlas per character so the whole character draws in one call.

#### 1.1 Problem Statement

A character needs believable skin and clothes, and it must stay cheap: low-end targets such as the Raspberry Pi 5
cannot afford several materials, large textures or dense meshes per character. MakeHuman's garments are the largest
freely licensed wardrobe that fits Anny's base mesh, but they come as separate meshes and textures.

### 2. Glossary

| Term | Meaning |
|---|---|
| Proxy garment | A MakeHuman `.mhclo` file binding each vertex of an `.obj` mesh to three base mesh vertices, with an `.mhmat` material. |
| Base mesh | MakeHuman's body mesh, whose vertex numbers proxy files use. Anny's vertices are a subset of it. |
| Binding | Three base mesh vertices, three weights and an offset that place one garment vertex. |
| Hidden vertices | Base mesh vertices a garment covers (`delete_verts`); body triangles made only of them are removed. |
| Surface | The skin or one garment; each has its own texture space and shader. |
| Atlas | One square texture holding the charts of every surface of a character. |
| Chart | A connected piece of a surface's texture space, packed into the atlas as a unit. |
| Texel span | How many of a surface's own texture units one atlas texel covers. |

### 3. Background and Current Architecture

Phase 0 (`character-pipeline.md`) evaluates the Anny rest body, reduces the rig, builds a skinned mesh in glTF's
frame and writes one GLB with one untextured material. JunkEngine's stock cook (`tools/Cook`) generates tangents when
a material has a normal texture (`Cooker.cpp`, mikktspace), simplifies meshes for levels of detail
(per mesh through `junk.lod.*` extras since E9) and merges primitives that share a material into one draw.

The engine vendors meshoptimizer 1.3 and stb (`ThirdParty::Meshoptimizer`, `ThirdParty::StbImage`,
`ThirdParty::StbImageWrite`) when it builds its tools. It vendors xatlas only for its baker (`JUNK_BAKE`), so
MakersDozen vendors xatlas itself (`third_party/xatlas`, target `ThirdParty::Xatlas`, skipped when the engine already
defines it).

Anny's default model ships a texture coordinate layout shared with MakeHuman's base mesh, and a segmentation image of
that layout (`anny/data/mpfb2/...`). MPFB2 ships region masks (lips, nails) in the same layout.

### 4. Requirements

#### 4.1 Functional Requirements

| ID | Requirement |
|---|---|
| FR-1 | The spec's `skin` controls (melanin, hemoglobin, pores, mottling, wrinkles, roughness, decals) set the skin's look. |
| FR-2 | Wrinkles default from age when the spec leaves them out. |
| FR-3 | Lips, nails, the inside of the mouth and the eyes are coloured as regions of their own. |
| FR-4 | The spec's `clothing` ids are read from a wardrobe directory of MakeHuman proxy garments and fitted to the body. |
| FR-5 | Body triangles a garment hides are removed. |
| FR-6 | Garment vertices follow the body: they take the skin weights of the vertices they bind to. |
| FR-7 | Each garment's name, author and licence go into the GLB and the build report. A garment without a licence is refused. |
| FR-8 | Body and clothing together are simplified to `lod.lod0Triangles` (8000 for heroes, 4000 for NPCs by default). |
| FR-9 | Every opaque surface is baked into one atlas of `textureSize` (1024 for heroes, 512 for NPCs by default), base colour, tangent-space normal and an occlusion-roughness map, so the opaque character has one material and cooks to one draw. |
| FR-10 | A garment whose material is `transparent` (hair, eyebrows, eyelashes) is drawn as a cutout: its own texture, alpha-tested at one half, two-sided, one more draw per such garment. |

#### 4.2 Non-Functional Requirements

| ID | Requirement |
|---|---|
| NFR-1 | No Python at application build time; the region image and seed garments are exported once with the model. |
| NFR-2 | Output is deterministic: the same spec, model and wardrobe give the same GLB bytes. |
| NFR-3 | JunkEngine is not changed. |
| NFR-4 | The cooked character is one draw with three textures on the `pi` and `android` profiles, plus one draw with one texture per cutout garment (three for hair, eyebrows and eyelashes). |

#### 4.3 Out of Scope

Faces and expressions (need morph targets, engine change request E1); per-region roughness or specular maps;
cloth simulation; hair that sways in the wind (needs engine change requests E13 to E15); garments that change shape
with pose beyond skinning.

### 5. Assumptions, Constraints, and Open Questions

#### 5.1 Assumptions

- Anny's vertices map one to one onto base mesh vertices (`base_mesh_vertex_indices`), and Anny's frame is MakeHuman's
  scaled by 0.1 and turned Z up, so glTF's frame is MakeHuman's scaled by 0.1. Proxy offsets are therefore scaled by
  0.1 into metres.
- MPFB2's region masks share Anny's texture layout. This was checked: the lips, ears and eyelid masks lie inside
  Anny's head segment.

#### 5.2 Constraints

- One material per character: the stock cook makes one draw per material per mesh.
- MakeHuman's community garments could not be fetched from the build container (the asset host was unreachable), so
  the repository ships two seed garments generated from the Anny body itself (§8.3.3). Real garments are dropped
  into a wardrobe directory and read the same way.

#### 5.3 Open Questions

- Which MakeHuman community garments to ship: each must carry a licence that allows redistribution (most are CC0 or
  CC-BY); the wardrobe records it either way.
- The skin constants in §8.3.1 are starting values to tune by eye on device, not measured values.

### 6. Design Tenets / Goals

1. One draw per character on low-end targets.
2. Licences travel with the assets: nothing enters a character without its terms.
3. Read the formats artists already have (MakeHuman proxies) instead of inventing one.
4. Bake at build time; spend nothing at run time that a texture can hold.

### 7. Alternatives Considered

| Option | Pros | Cons | Verdict |
|---|---|---|---|
| One material per garment | No atlas; garment textures used as they are | One draw per garment; several textures per character | Rejected (NFR-4) |
| Hand-painted skin textures per character | Best quality | Needs artists; no customisation | Rejected |
| Procedural skin in a custom shader at run time | No textures | Needs engine shader changes; costs fragment time on a Pi | Rejected (NFR-3, tenet 4) |
| Layered skin baked into an atlas at build time | Customisable; one texture; no engine change | Detail limited by atlas size | **Chosen** |
| Simplify body and clothes separately | Simpler | Budget split must be guessed per outfit | Rejected: simplified together |
| Pack charts with a custom packer | No new dependency | xatlas is mature and the engine already uses it for its baker | Rejected |

### 8. Proposed Solution

#### 8.1 High-Level Design

```mermaid
flowchart LR
    subgraph once["Once per Anny release"]
        py["export_anny.py"] --> regions[("skin_regions.png")]
        py --> seed[("data/wardrobe seed garments")]
    end
    subgraph scan["Once per scan"]
        detail["training/scan_detail"] --> relief[("face_relief.png, skin_pores.png")]
    end
    wardrobe[("wardrobe: .mhclo / .obj / .mhmat")] --> load["Wardrobe::create"]
    seed --> load
    body["phase 0 body mesh"] --> dress["dressBody"]
    load --> dress
    dress --> budget["fitTriangleBudget"] --> pack["packAtlas"]
    regions --> skin["SkinShader"]
    relief --> skin
    pack --> bake["bakeAtlas"]
    skin --> bake
    load --> gshader["GarmentShader"] --> bake
    bake --> glb["writeCharacterGlb"]
    glb --> cook[["junk-cook"]]
    classDef new fill:#d4f8d4,stroke:#2e7d32
    classDef modified fill:#fff3c4,stroke:#b28704
    classDef existing fill:#eeeeee,stroke:#666666
    class regions,seed,load,dress,budget,pack,skin,bake,gshader new
    class py,body,glb modified
    class wardrobe,cook existing
```

*Legend: green = new, yellow = modified, grey = unchanged.*

1. The export script also writes the skin region image and two seed garments.
2. `md build` reads the wardrobe and finds the spec's clothing.
3. `dressBody` removes hidden body triangles and places each garment on the body.
4. `fitTriangleBudget` simplifies body and clothing together.
5. `splitSurfaces` takes cutout garments out of the mesh; `packAtlas` packs every other surface's charts into one
   atlas.
6. `bakeAtlas` shades every atlas texel with its surface's shader, then pads the charts.
7. The GLB has one material with base colour and normal textures, plus one primitive with its own cutout material
   per cutout garment; the cook makes one draw for the atlas and one per cutout.

#### 8.2 Components

| Component | Location | Status |
|---|---|---|
| Region image and seed garment export | `training/anny_export/export_anny.py` | Modified |
| `RgbaImage`, PNG and JPEG reading, PNG writing, sRGB conversion | `tools/Surface/Image` | New |
| `parseGarment`, `loadGarment`, `Wardrobe` | `tools/Surface/Garment`, `Wardrobe` | New |
| `dressBody` | `tools/Surface/ClothingFit` | New |
| `fitTriangleBudget` | `tools/Surface/TriangleBudget` | New |
| `SurfaceShader`, `SkinShader`, `GarmentShader` | `tools/Surface` | New |
| `packAtlas`, `bakeAtlas` | `tools/Surface/Atlas` | New |
| `splitSurfaces` | `tools/Surface/MeshParts` | New |
| `CharacterPart`, cutout materials | `tools/Gltf/CharacterGltf` | Modified |
| `buildCharacter` | `tools/Build` | Modified: takes `BuildResources` |
| `md build` | `tools/Cli` | Modified: loads the region image and the wardrobe |
| `AnnyModel::baseMeshVertexIndices` | `tools/Character` | Modified |

#### 8.3 Low-Level Design

##### 8.3.1 Interfaces and Classes

- `Surface::parseGarment(id, proxy, obj)` reads the header (`name`, `author`, `license`, `x_scale`/`y_scale`/`z_scale`),
  the `verts` bindings (one vertex, or three vertices, three weights and an offset) and `delete_verts` (numbers and
  `a - b` ranges). Faces are triangulated as fans; texture rows are flipped to glTF's convention. Errors name the file
  and line.
- `Surface::dressBody` maps base mesh vertex numbers to Anny vertices, removes body triangles whose three corners are
  hidden, and places garment vertex `i` at `Σ wₖ·bodyₖ + 0.1 · offset ⊙ scale`, where each axis's scale is the body's
  span between the axis's two reference vertices over the reference distance. A garment vertex's skin weights are its
  bound vertices' weights mixed by the binding weights, cut to the strongest four. Garment vertices are split where
  texture coordinates differ. Garments are layered in the order they are worn: each body vertex records how far out
  along its normal the garments so far reach (only through binding corners of non-zero weight), and a later garment
  vertex nearer than that depth plus a 4 mm gap, mixed over its binding, is pushed out along the mixed body normal.
  Vertices over body vertices that nothing covers yet are left where their offsets put them. A garment that is not
  cut out also keeps at least 4 mm off the skin; hair, brows and lashes keep the distance their offsets give.
- `Surface::hideCoveredSurfaces` then removes what the layers above hide, for any garment, with or without
  MakeHuman's list of hidden vertices: a vertex of the skin or of a garment is covered when a ray along its normal
  meets, within 6 cm, a garment worn after it that is not cut out. Triangles whose corners are all covered and not
  next to an uncovered vertex go, so a one-edge band stays under each neckline, cuff and hem. Vertices are kept, so
  the morph targets, made by dressing the reshaped body again, still line up. Skin that is not there cannot show
  through as the body moves; in the overalls and the shirt nothing pokes through at rest or with the arms raised,
  where 11 skin vertices showed through the shirt before.
- A garment whose `.mhclo` header has `rigid` (a MakersDozen field) keeps the shape its `.obj` file gives it. Its
  bindings still say where it goes, but each connected piece, such as each shoe, is then replaced by its authored
  shape under the scale, rotation and translation that carry it closest to the bound positions (Umeyama's method),
  and it is not pushed out. Shoes bound to Anny's feet otherwise came out with twice the authored creases, and the
  shape sliders crumpled them further; fitted this way they keep the authored creases on every body, and the shape
  sliders only move, turn and scale them. Both pairs of shoes are rigid.
- `Surface::fitTriangleBudget` uses `meshopt_simplifyWithAttributes` with normals (weight 0.5) and texture
  coordinates (weight 1.0) as attributes. Vertices that share a position but not attributes are seams, which
  meshoptimizer moves only together, so seams do not open. It reports when the budget cannot be met.
- `Surface::packAtlas` takes a density per vertex. It splits the mesh into charts (triangles joined by shared
  vertices) and scales each chart's texture coordinates so its atlas texels per metre are proportional to the
  area-weighted mean of its triangles' densities, a triangle's density being the mean of its corners'. A small
  shoe texture and a large shirt texture then get the same detail per metre on the body. It hands the scaled
  coordinates to xatlas as a UV mesh with the chart as the face material (so charts never merge), packs
  without rotating charts (so tangent-space normals stay valid) and shrinks the texel density by 10 % until the
  charts fit one atlas, at most 12 times. Corners xatlas leaves uncharted (zero-area texture triangles) take a charted
  corner's position.
- `Surface::bakeAtlas` rasterizes each triangle in the atlas, interpolates the surface's own coordinates, calls the
  surface's shader, then grows the covered texels outward by the padding so bilinear filtering and mipmaps do not
  reach empty texels. It writes three images: base colour, tangent-space normal, and occlusion in red with
  roughness in green (metalness 0 in blue), glTF's layout, so one image is both the material's occlusion and its
  metallic-roughness texture. Empty texels are fully open and fully rough.
- `Surface::SkinShader` computes the albedo as `R₀ · exp(−(m·σₘ + h·σₕ))` per channel, with melanin `m` and
  hemoglobin `h` (lips add 0.6 to `h` by their mask), mixes in MPFB2's skin and nail colours, replaces the inside of
  the mouth and the eyes by region colours, lays decals over the result, and derives the normal from a height field
  of value-noise pores and anisotropic wrinkles. Pores (0.5 mm) and wrinkles (12 mm by 3 mm) have a size on the body,
  turned into texture space by `metresPerTextureUnit(mesh)`, the square root of the mesh's surface area over its
  texture area; each fades out as a texel grows from a quarter to half its size and is left out past that, so a small
  atlas shows smooth skin rather than pores blown up to texel size. Mottling scales melanin by
  `1 + 0.6 · mottling · n₁` and adds `0.3 · mottling · n₂` to hemoglobin, where each `n` is value noise at 25 mm
  (weight 0.65) and 6 mm (weight 0.35), centred on zero and faded by texel size like the pores. Every constant here
  (`R₀ = (0.86, 0.71, 0.63)`, `σₘ = (1.41, 1.78, 2.13)`, `σₕ = (0.05, 0.45, 0.40)`, the region colours, the noise
  scales and the normal slope 2.0) is a starting value to tune by eye; the MPFB2 mix colour and strengths come from
  `mpfb2/settings/enhanced_settings.default.json`.
- `Surface::SkinRelief` lays detail measured from a scan over the procedural detail. The face relief is a height
  image in Anny's texture layout (grey 32768 flat, white 0.002 texture units up); its slopes, taken across a texel
  either side, add to the normal's, at half strength at no wrinkles and full strength at full wrinkles, since the
  scan is of a man of 50, and faded by texel size like a 3 mm feature. Where it covers the face (any 32 pixel cell
  with a pixel that is not flat, blended across a cell) it takes the place of the procedural wrinkles, whose
  stretched noise reads as streaks next to real folds. The pore tile repeats every 24.2 mm in place of the pore
  noise, scaled to the noise's spread (0.2145), so `skin.pores` means the same with or without it. Both are optional
  to the shader; `md build` always reads them.
- A garment material with `transparent True` makes the garment a cutout (`Garment::m_cutout`).
  `Surface::splitSurfaces(mesh, surfaces)` takes the triangles of the named surfaces out into parts that keep their
  own vertices and texture coordinates; the rest goes to the atlas. `Build::buildCharacter` appends each part's
  vertices after the atlased ones, so skinning and morph targets cover them, and writes the part as a
  `Gltf::CharacterPart`: a primitive over the same vertex attributes and targets with its own indices and material.
  A cutout material is alpha mode `MASK` with glTF's default cutoff of one half and `doubleSided`, with the
  garment's texture at its own size, or its colour when it has none.
- `Surface::GarmentShader` samples the garment's texture, or uses its `diffuseColor`, converted to linear light, its
  normal map (`normalmapTexture`, decoded and normalised) and occlusion map (`aomapTexture`, red channel) where the
  material names them, and gives the material's `roughness` (a MakersDozen field; 0.85, woven cloth, when absent).
  The skin's roughness is the spec's `skin.roughness` raised by the pores (`√(r² + (0.6 · pores)²)`, the same however
  finely the skin is textured, so the face's sheen matches the neck's) and mixed by the region masks towards 0.35 on
  lips, 0.25 on nails and 0.2 inside the mouth; eyeballs are 0.05 and the socket 0.25.
  The opaque material's roughness factor is 1, so the baked
  map alone sets it; a cutout material's roughness factor is its garment's roughness.
- A garment whose `.mhclo` header has `sway s` (a MakersDozen field, s in [0, 1]) sways on guide chains, as hair does:
  the parts of it resting on the body stay put and the parts hanging free swing. `Surface::addSwayChains` finds the
  bone that carries most of its weight; the garment's vertices within 1.5 cm of that bone's skin rest, and every other
  vertex hangs as far as the shortest way over the garment's triangles to a resting vertex (strand cards, which touch
  nothing, take the way of the nearest vertex that has one). Where each way leaves the body is its departure; the
  departures are gathered into up to `guides n` groups (a MakersDozen field, 1 to 32, 16 when absent), seeded far
  apart, balanced over eight rounds and each centre moved onto a departure. A group that hangs at least 1.5 cm gets a
  chain from its centre in four to six links of about 4 cm, each bone on the vertex nearest the middle of the group's
  vertices at its distance. Free vertices share their weight between the chains of the two groups whose centres lie
  nearest their departure, by inverse square distance, and between the two bones of their link, fading in over their
  first centimetre from the body. A chain's root carries no skin, so each chain costs one skin joint per link: a
  pack holds at most 256, which is why the short hair and the ponytail have 8 guides and the bob 16. Colliders keep
  the chains off the body: a ball on that bone and capsules on its two ancestors, each the median distance of the
  skin it carries, shrunk to 90% of the nearest chain bone and left out under 1 cm. `Build::buildCharacter` writes
  them as JunkEngine's `junk.springChain` (stiffness s; drag from the garment's `drag d` line, 0 to 30 per second, or
  5; and `damping` and `gravityScale` from its `damping` and `gravity` lines when it has them) and
  `junk.springColliders` node extras, and added bones follow their parent through the shape sliders. The engine pulls
  each point a share s of the way back to its pose every sixtieth of a second, so gravity alone holds a point about
  g·s_g/3600 × (1 − s)/s below its pose: the stiffness has to be high for hair to keep its styled shape. The short hair
  has sway 0.5, the bob 0.3 and the ponytail 0.2, all with gravity 0.35 and drag 20, so they sag about 1, 2 and 4 mm
  and the creator's breeze moves their tips about 1, 2 and 3 cm; damping is 0.2, 0.15 and 0.12.
- A garment whose `.mhclo` header has `strands l` (a MakersDozen field, l in metres, at most 0.5) grows strand cards
  when the spec turns `hairStrands` on (see the character creator design): the short hair has 0.06, the bob and
  the ponytail 0.12. `Surface::growHairCards` grows two layers: an under layer of wide, short cards (10,000 per
  square metre, 75% of l, 1 mm off the hair, 85% of the hair's colour and a weaker highlight) that fills the volume,
  and an outer layer of narrow cards (6,000 per square metre, up to l, 4 mm off) whose share `messiness m` (a
  MakersDozen field in [0, 1]) lift up to 8% of l further at their tips as stray hairs. Cards face along the hair
  mesh's normals averaged with their neighbours' four times, so neighbouring cards catch the light alike instead of
  each showing its own highlight, and grow along the texture's strand direction averaged the same way, so they run
  together. `Surface::strandCardTiles` draws the cards' 512 × 256 tile, 20 strands about two texels wide per band,
  each with its own opacity, a fifth darker at the roots and fading to nothing at each card's edges, and a shift tile
  that moves each strand's highlights on its own. Under the hair,
  `Surface::coveredShares` finds the skin that every hair style covers, softened over three edges, and
  `Surface::paintScalp` tints it to 60% of the darkest style's colour and takes 40% of its ambient occlusion, so the
  scalp does not show pale between cards and the hairline fades in.
- `Surface::eyeDirections` finds each eye's vertices by the region image's alpha (both sides of the eye, 127 and
  up), tells the eyes apart by the sign of X, fits a sphere to each and gives every eye vertex its direction from
  that centre. `Surface::paintEyes` then draws, into every skin tone's maps, a pupil within 0.11 rad of the eye's
  axis (+Z), an iris to 0.41 rad (darker toward its rim, brighter near the pupil, streaked around it) and the
  white beyond, all at roughness 0.04 with a flat normal, so the studio's reflection shows as a wet highlight. Eye
  vertices are left out of the skin map, so the eyes take no scattering.
- `Build::buildCharacter(spec, resources, specDirectory)` runs the pipeline above. Atlas densities: skin weighted
  most to the head or a bone under it gets 2.5, skin under either wrist 1.5, other skin and textured garments 1,
  and untextured garments 1/16, as one colour needs few texels. The face is what people look at, and the hands
  come next.

##### 8.3.2 API Contracts

`md build --anny <model.mdanny> --output <dir> [--wardrobe <dir>] <spec>...` now also reads
`<model directory>/skin_regions.png`, `face_relief.png` and `skin_pores.png`. A spec with `clothing` needs `--wardrobe`.
`md_add_characters(... WARDROBE <dir>)` passes the wardrobe and makes the build depend on its files and on the three
skin images.

##### 8.3.3 Data Model

- Skin region image (`data/anny/skin_regions.png`, 1024², RGBA, glTF row order): red is the lips mask, green the
  stronger of the finger and toe nail masks, blue 255 inside the mouth (cavity and tongue), alpha 255 for the eyeball's
  back, 170 for its front and 85 for the eye socket, from Anny's segmentation colours within a tolerance of 30.
- Face relief (`data/anny/face_relief.png`, 2048², 16-bit grey, rows in the shader's v order): the height of scan
  HSR0040-Body-004's face over Anny's face after fitting the one to the other, less the scan's own smoothed surface,
  kept from the brows to the chin. Pore tile (`data/anny/skin_pores.png`, 256², 16-bit grey, tileable, 24.2 mm
  across): log luminance less its blur from a patch of the same scan's cheek, so pores are dark. Both CC BY 4.0,
  Digital Reality Lab; `training/scan_detail` says how they were made.
- Seed garments (`data/wardrobe/tshirt`, `trousers`): the Anny faces any of whose vertices is dominated by the
  garment's bones (spine, clavicles, shoulders and upper arms for the shirt; root, pelvis, upper and lower legs for the
  trousers), pushed out along the vertex normal by 4 and 5 mm. Each vertex binds to its own base vertex and two
  neighbours with weights (1, 0, 0) and the normal push as its offset. Vertices covered on every side are hidden.
  Licence MIT, author MakersDozen.
- The GLB's asset extras gain `makersDozen.garments`: id, name, author and licence of each garment, and
  `makersDozen.credits`: whose work the body and the scanned skin detail are, with their licences. The report gains
  `triangleBudget`, `textureSize` and `garments`.

##### 8.3.4 Flows

See §8.1.

##### 8.3.5 Integration Points

The stock cook generates tangents from the normal texture and keeps the single material, so the character cooks to one
draw with two textures. Checked on the dressed hero (before the occlusion-roughness map was added): `draws=1 textures=2
skins=1` for `pi` and `android` with `lod.levels=2`.

##### 8.3.6 Configuration and Feature Gating

No new options. The vendored xatlas builds only when the engine has not defined `ThirdParty::Xatlas`.

### 9. Failure Scenarios and Edge Cases

| Scenario | Behaviour |
|---|---|
| Spec names clothing and no wardrobe is given | `INVALID_ARGUMENT`: "clothing … needs a wardrobe". |
| Clothing id not in the wardrobe | `INVALID_ARGUMENT` naming the id. |
| Garment without a `license` line | `INVALID_DATA`; the wardrobe does not load. |
| Binding to a base vertex Anny lacks | `INVALID_DATA` naming the garment and vertex. |
| Garment mesh and bindings disagree in vertex count | `INVALID_DATA` giving both counts. |
| Two garments share an id | `INVALID_ARGUMENT`. |
| Region image missing or not an image | `md build` fails naming the file. |
| Budget cannot be met without opening seams | The mesh keeps more triangles and the report carries a warning. |
| Charts do not fit one atlas after 12 shrinks | `UNSUPPORTED`. |
| Zero-area texture triangles | Their corners take a charted neighbour's coordinates; they cover no texels. |
| Decal image missing | `IO_FAILED` naming the file. |

### 10. Cross-Cutting Concerns

#### 10.1 Consistency

N/A — batch tool.

#### 10.2 Availability and Resiliency

N/A — build-time tool.

#### 10.3 Performance

Measured on the build container (x86-64, 4 cores, Release, one thread): the three example specs build together in
1.6 s, the dressed hero alone in about 0.5 s. Not measured on a Raspberry Pi 5. The bake is single-threaded.

#### 10.4 Scalability

Each character is independent; the wardrobe and model load once per `md build`.

#### 10.5 Resource Footprint

Example GLBs before cooking: 2.1 MB for the hero (1024² atlas), 0.6–0.7 MB for NPCs (512²). The dressed hero cooks to
a 2.3 MB pack.

#### 10.6 Security and Privacy

No new concerns: the tool reads the files the build names. Garment and decal paths resolve relative to the files that
name them.

### 11. Backward Compatibility and Migration

Specs from phase 0 build unchanged; they now get a textured skin. `buildCharacter` takes `BuildResources` in place of
the model; its callers are inside this repository. The model container gains `baseMeshVertexIndices`; it must be
exported again from Anny (done, `data/anny/anny.mdanny`).

### 12. Rollout and Rollback

N/A — no users yet.

### 13. Observability

#### 13.1 Metrics

The build report gives triangles against the budget, the atlas size and the garments with their licences.

#### 13.2 Alarms

N/A — build-time tool.

#### 13.3 Logging

Failures return `ToolError` and `md` prints them with the spec's path; a missed budget is a report warning.

### 14. Test Plan

| Test | Checks |
|---|---|
| `ImageTest` | PNG round trip and row-major layout, refusals, clamping, bilinear filtering, the sRGB curve, 16-bit grey decoding and widening of 8-bit images, grey sampling clamped or wrapped. |
| `GarmentTest` | Header, bindings, scales, hidden ranges, fan triangulation, row flip, licence and count refusals, line numbers in errors, materials with their normal and occlusion maps and roughness range, the sway stiffness and its range, the sway damping, gravity, drag, guide count and messiness and their ranges, the strand length and its range, the vertex positions, the rigid flag. |
| `WardrobeTest` | Reading a directory, ordering, lookup, duplicate ids, missing directories. |
| `ClothingFitTest` | Garment positions against the body's own vertices plus offsets, scale references, inherited skin weights, layering of outer garments outside inner ones, a garment that is not cut out at least 4 mm off the skin, each piece of a rigid garment keeping its authored shape where its bindings place it, scaled to fit, and staying put when it already fits or has no shape to keep, hidden triangle removal, refusing unknown vertices (on the real model). |
| `TriangleBudgetTest` | Meeting a budget, keeping corners, leaving small meshes alone, reporting a budget that cannot be met. |
| `SkinShaderTest` | Melanin darkens, hemoglobin reddens, region colours, unit normals, flat normals without detail, decals, roughness, mottling in melanin and blood left out when too fine, pores roughening alike however finely textured, smoother lips, nails, mouth and eyes, refusals, the face relief's slope by wrinkles and region and left out when too fine, wrinkles kept where the relief is flat, a pore tile in place of the noise that repeats, ignores contrast and tilts about as much, refused relief images and sizes. |
| `GarmentShaderTest` | Flat, open and as rough as the material without maps; normal maps decoded and normalised; occlusion from red. |
| `AtlasTest` | Charts inside the unit square, texels per metre by density and world size per chart, one shader per surface and the texel span it is given, empty texels, occlusion and roughness in red and green and grown past chart edges, refusals, baked vertex values, eye directions from the fitted centre of each eye (none for too few vertices, no sphere or no regions), the pupil, iris and white painted by angle with a darker iris rim, only over triangles whose corners all have a direction, the scalp tinted and shaded by how much hair covers it, only over triangles with a covered corner. |
| `HairCardsTest` | Cards rooted by area where the texture is opaque, growing down v and narrowing, floating and facing like the hair, following a curve, turning with the strands and onward through mirrored coordinates, downward where coordinates are degenerate, stopping where the texture fades or the hair ends, the nearest vertex's weights, the same cards from the same seed, nothing without a texture, triangles, segments or bands, normals smoothed over the hair (exactly, on a hinged pair of triangles), across a fold and over welded seams, cards combed along the averaged strand direction, also across a texture mirrored upside down, stray cards lifting toward their tips by a share of the length; the strand tile's bands, grey strands thinning toward their tips, shaded toward their roots, fading to nothing at their band's edges with an opacity of their own, one highlight shift per strand, overlaps keeping the most opaque, and empty tiles. |
| `HiddenSurfacesTest` | Covered skin hidden but for a band under the layer's edge, a wider band for a wider margin, nothing hidden beyond the reach, only covering surfaces worn later hiding anything, a garment under another hidden, vertices at one position counted as one and drawn when any of them is uncovered; covered shares within the reach, softened edge by edge, one share per position. |
| `SwayChainsTest` | A guide chain per group from where the hair leaves the body, skin joints for all but the roots, four to six links, none for hair hanging under 1.5 cm, no more chains than guides or departures, only free vertices moved, the fade over the first centimetre, sharing between a link's bones and between the two nearest groups, groups balanced before hanging, groups without chains, unreached vertices taking the nearest hang, hangs measured along welded surfaces, colliders on head, neck and chest shrunk clear of the chains. |
| `MeshPartsTest` | Parts in the order asked, vertices shared between parts and rest, empty parts dropped. |
| `CharacterGltfTest` | A part is a primitive over the same attributes and targets; cutout materials; strand flow and shift textures; refused parts and images. |
| `CharacterBuilderTest`, `CommandsTest` | Budgets and atlas sizes per role, garment records, one textured material in a GLB cgltf validates, wardrobe errors, cutout garments outside the atlas with their own texture or colour, cutouts and garments worn after them following shape sliders, face and hand detail on both rigs, untextured garments taking little atlas, skin under clothing hidden without a list of hidden vertices and kept under hair, guide chains and colliders for swaying hair that follow the shape sliders, with a damping and gravity only when the garment gives them and a default drag, two layers of strand cards with their tile and shift tile, stray strands for a messy style, the scalp tinted under strand hair and only where every hair style covers it, the scanned relief changing only the normal map. |

Each test was seen to fail with the behaviour it checks broken. Manual checks: the baked atlas of a dressed hero
inspected by eye; the examples cook with the stock `junk-cook` (`draws=1`).

### 15. Dependencies and Implementation Plan

#### 15.1 Dependencies

| Dependency | Version | Licence | Use |
|---|---|---|---|
| meshoptimizer | 1.3 (through JunkEngine) | MIT | Simplification |
| xatlas | vendored, see `third_party/README.md` | MIT | Chart packing |
| stb_image, stb_image_write | through JunkEngine | MIT / public domain | Image reading and PNG writing |
| MPFB2 region masks | through Anny | CC0-1.0 | Lips and nail masks |
| HSRD-100 scan HSR0040-Body-004 | Digital Reality Lab | CC BY 4.0 | Face relief and pore tile, derived; the scan is not kept |

#### 15.2 Implementation Plan

Done in one change: export, Surface module, builder and command wiring, tests, seed garments.

### 16. Future Work

Relief from more scans, to pick by the character's face; a region mask for the forehead and nose, which are oilier
and smoother; tuning the skin constants on device; drawing the pore tile at runtime once the engine has detail maps.

### 17. References

- MakeHuman proxy file format: MakeHuman 1.x `proxy.py`
- meshoptimizer: https://github.com/zeux/meshoptimizer
- xatlas: https://github.com/jpcy/xatlas
- `character-pipeline.md`
