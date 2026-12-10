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

## Bitácora

### Bloque 1 — la simulación sola (10/12, NRO `44f50cf9`)

- **Primeras corridas** (`6f90d52e`, `9e484a52`, `f7ac8755`): la app terminaba a los ~80 s sin
  pánico, sin `AppExit` y sin que `app.run` volviera. `salida.txt` cortaba en «arranca
  run_with_args»: se caía en `Startup`.
- **Causa:** un sistema de `Startup` de `main.rs` (el que pasa la agrupación de luces a la CPU) pide
  `ResMut<GlobalClusterSettings>`, y `bevy_pbr` sólo inserta ese recurso cuando hay mundo de
  render. El manejador de errores de NVForever lo trata como fatal.
- **Arreglo** (`44f50cf9`): con `NVF_SWITCH_HEADLESS=1`, el manejador anota cada sistema que falla,
  una vez cada uno, en el log y en `salida.txt`, y lo saltea. Fue el **único** sistema que dependía
  del render.
- **Corrida** (`corridas/switch-b1e-1210-1605/`): 486 s vivo, 13.920 frames, cerrado a mano. La
  partida `autosave` se restauró: 226 referencias cambiadas, 369 misiones y 319 instancias de
  script.
- **Costo del frame con la partida cargada:** **29,5 ms de trabajo por frame** en promedio (unos
  34 FPS), estable de 19:10 a 19:15, con picos de 230–260 ms cada 60 s más o menos. Los spans con
  nombre suman sólo unos 3 ms:

  | Span | ms por frame |
  |---|---|
  | `phys::tick` | 0,98 |
  | `phys::player_move` | 0,49 |
  | `phys::world_step` | 0,33 |
  | `ai::think` | 0,30 |
  | `phys::rapier_step` | 0,25 |

  Los otros ~26 ms son del planificador de Bevy, del ECS y de malloc. Ningún span los cubre.
- **El arranque sin render es mucho más rápido** que el del port principal (corrida
  `sincache-494ef240-1210-1303`):

  | Lector | Con render | Sin render |
  |---|---|---|
  | `GameData::build` | 475 s | **80 s** |
  | radio | 68 s | 2,0 s |
  | índice de física | 83 s | 2,6 s |
  | música | 41 s | 2,1 s |

  Los lectores no son lentos de por sí: en el port principal compiten por la CPU con la compilación
  de shaders (hasta 259 s cada uno) y con frames de 300 ms. Cocinar los datos del juego en la PC
  (`game.snap`, idea de New Vitas) ahorraría unos 80 s, no 475.
- **Lectura:** la simulación sola entra en 33 ms (29,5), así que el plan sigue con el bloque 2. El
  margen es poco: para 30 FPS con dibujo, el render tiene que ir en otro hilo (bloque 8) o hay que
  bajar esos ~26 ms sin nombre.
