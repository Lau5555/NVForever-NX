# nvforever switch — NVForever directo en la Switch

La simulación de NVForever sobre el ECS de Bevy (sin tocar) y un renderer propio sobre deko3d, sin
`bevy_render`, wgpu, naga ni shaders compilados en la consola. Rama `nvforever-switch`; NRO
«nvforever switch» en `sdmc:/switch/nvforever-switch/`.

## Por qué

En la Switch, NVForever con Bevy gasta 37–47 ms de CPU por frame en el mundo (extract, binning y
cola de wgpu por entidad: 924 entidades de malla en Goodsprings) y compila shaders en la consola
(minutos). El GPU no es el cuello (7–20 ms).

## Qué dibuja el juego (lo que el renderer tiene que leer del mundo)

Entidades con `Mesh3d` + `GlobalTransform` + `ViewVisibility` y uno de estos materiales:

| Material | Dónde | Qué es |
|---|---|---|
| `StandardMaterial` + `NifSurface` | nvf-assets/nif_material.rs | casi todo el mundo y los actores |
| `NifSurfaceBlend` | nvf-assets/nif_surface_blend.rs | superficies con mezcla |
| `TerrainLayers` | nvforever/terrain.rs | terreno |
| `BarkWind`, `LeafCards`, `TreeBillboards` | nvforever/tree.rs | árboles |
| `GrassSway` | nvforever/grass.rs | pasto |
| `WaterMaterial` | nvforever/water.rs | agua |
| `SkyDisplay`, `CloudVolumeMaterial` | sky.rs, volumetric_clouds.rs | cielo |
| `GlowMaterial` | distant_lights.rs | luces lejanas |

Interfaz: `bevy_ui` (HUD, menús, Pip-Boy) y egui. Las mallas quedan en `Assets<Mesh>` del mundo
principal mientras no haya mundo de render (nadie las extrae).

## Bloques (un cambio y una medición cada uno)

1. **Simulación sola** (`NVF_SWITCH_HEADLESS=1`): el RenderPlugin sin backend. Mide el piso: lo que
   cuesta un frame sin dibujar. Si pasa de 33 ms, primero se optimiza la simulación.
2. **Presentar**: el renderer propio abre deko3d y la swapchain y limpia a un color por frame.
3. **Mundo estático, una textura**: `Mesh3d` + `GlobalTransform` + la textura base, un shader
   fijo (GLSL → UAM en el build). Cámara del juego.
4. **Lotes por celda** (idea de New Vitas): lo estático de una celda junto en pocos buffers, por
   textura y modo de alfa.
5. **Actores** (skinning), **terreno**, **árboles y pasto**.
6. **HUD**, después **menús y Pip-Boy** (los nodos de `bevy_ui` como quads).
7. **Luz del sol y niebla**, **sombras**, **agua**, **cielo**.
8. **Hilo de dibujo** con un frame de desfase.
