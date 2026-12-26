# 3D-SDL-PLOTTER-GAME

A 3D SDL game project, powered by an embeddable, object-oriented **ray tracing
library**. The ray tracer is written so its core has **no dependency on SDL** —
you build a scene, pick a camera and a shading model, render into a plain
32-bit ARGB pixel buffer, and present it however the game likes (SDL, OpenGL,
Metal, an off-screen image, ...). An optional `SDLViewport` adapter is included
for quick SDL integration.
based off of my work in this repo 
https://github.com/Dakotahernandez/c-_raytracing-rendering_using_SDL_PLOTTER

## 1: first iteration of game engine

The first playable build: a ray-traced FPS arena with textured walls, mirror
and glossy spheres, real-time reflections, shadows, an enemy/score HUD, and a
level-select menu. Running ~44-66 FPS at the internal render resolution.

![Arena: orange & mirror spheres, brick pillar](photos/Screenshot%202026-06-28%20at%208.33.10%E2%80%AFPM.png)
![Close-up: glossy, green & mirror spheres](photos/Screenshot%202026-06-28%20at%208.33.32%E2%80%AFPM.png)
![Mirror sphere reflecting the brick room](photos/Screenshot%202026-06-28%20at%208.33.45%E2%80%AFPM.png)
![Tower room with crates and targets](photos/Screenshot%202026-06-28%20at%208.34.10%E2%80%AFPM.png)
![Level one: single target in a clean room](photos/Screenshot%202026-06-28%20at%208.34.28%E2%80%AFPM.png)

## 2: a complete game loop

Enemies now hunt you, weapons are picked up and run out of ammo, and every
level ends in a win or a loss with a result screen. The new level is
`maps/02_breakout.map`, three rooms with a boss at the end. Both pictures come
from the headless `render_level` tool, so they show the level without the HUD.

![Breakout: patrols between the columns of the hall](photos/breakout_hall.png)
![Breakout: the warden, a runner and a sniper in the guard room](photos/breakout_warden.png)

### How to play

Destroy every enemy in the level. You have 100 health. After 5 seconds without
taking damage it slowly comes back.

- **Grunts, brutes and runners** (orange, green and pink) notice you when they
  see you, walk around walls to reach you, and hurt you on contact.
- **Snipers** (chrome) stand still. One that sees you turns red while it aims
  for 2.5 seconds, then hits. Break its line of sight and it loses its aim.
- **The warden** (large and red) takes 40 damage to bring down.
- You start with a sidearm that never runs out. Walk over the floating boxes
  for a **pistol**, **shotgun** or **rifle**. A second box of the same kind is
  more ammo.
- The score is points per enemy, plus a bonus for time and for health left.
  The fastest time per level is kept in `saves/best_times.txt` (not in git) and
  shown in the menu.

## Layout

```
include/raytracer/   Public headers (the library API)
  Vec3.h             Vector / color math
  Ray.h              Ray type
  Material.h         Surface material + ready-made presets
  Texture.h          Texture interface + Solid/Checker/Gradient/Image (PPM)
  Hittable.h         Abstract intersectable + HitRecord (with UVs)
  Sphere.h Plane.h Box.h   Concrete shapes (hot-swappable geometry)
  Light.h            Light interface + PointLight / DirectionalLight
  Camera.h           Camera interface + Perspective / Orthographic
  Shader.h           Shader interface + Phong / Normal / Flat models
  RayCaster.h        Interface shaders use to spawn secondary rays
  Scene.h            Geometry + lights container
  RayTracer.h        The Renderer (owns Camera + Shader strategies)
  SDLViewport.h      Optional SDL window/texture adapter
  ImageWriter.h      Save a rendered buffer as PNG or PPM (no dependency)
src/                 RayTracer.cpp, Sphere.cpp, ImageIO.cpp
examples/            demo_main.cpp (interactive SDL demo)
game/                FPS game + level editor (see Dev tools)
assets/              materials.def, prefabs.def, textures/*
maps/                01_level_one, 02_breakout, arena, tower (levels)
tools/               render_level.cpp (render a level without a window)
tests/               unit tests, run with ctest
third_party/         stb_image.h (vendored PNG/JPG/... decoder)
```

## OOP / hot-swapping design

Every major behavior is a polymorphic strategy you can replace at runtime:

| Concept   | Base class  | Built-in implementations                     |
|-----------|-------------|----------------------------------------------|
| Geometry  | `Hittable`  | `Sphere`, `Plane`, `Box`                     |
| Lights    | `Light`     | `PointLight`, `DirectionalLight`             |
| Camera    | `Camera`    | `PerspectiveCamera`, `OrthographicCamera`    |
| Shading   | `Shader`    | `PhongShader`, `NormalShader`, `FlatShader`  |
| Texture   | `Texture`   | `SolidColor`, `CheckerTexture`, `GradientTexture`, `ImageTexture` |

The `Renderer` (`RayTracer`) holds `std::shared_ptr<Camera>` and
`std::shared_ptr<Shader>`, so swapping the look or the projection is a single
assignment — no rebuild, no branching in the render loop.

```cpp
#include <raytracer/RayTracer.h>
#include <raytracer/Sphere.h>
#include <raytracer/Light.h>
#include <raytracer/Camera.h>
#include <raytracer/Shader.h>

Renderer tracer(width, height);
tracer.camera = std::make_shared<PerspectiveCamera>();
tracer.shader = std::make_shared<PhongShader>();

tracer.scene.add(std::make_shared<Sphere>(
    Vec3(0, 0, -5), 1.0, Materials::glossy(Color(0.9, 0.25, 0.25))));
tracer.scene.addLight(std::make_shared<PointLight>(Vec3(0, 3, -3)));

std::vector<uint32_t> pixels(size_t(width) * height);
tracer.render(pixels.data());          // fills an ARGB8888 buffer

// Hot-swap behavior at runtime:
tracer.shader = std::make_shared<NormalShader>();   // different look
tracer.camera = std::make_shared<OrthographicCamera>();
```

## Building

Requires CMake 3.15+, a C++17 compiler, and (for the demo) SDL2.

```sh
cmake -S . -B build
cmake --build build
./build/raytracer_demo      # if SDL2 was found
./build/fps_game            # the game: level-select menu + play
./build/level_editor       # the dev view: build/edit levels
```

The core `raytracer` static library builds even without SDL2, and so do the
tests and the `render_level` tool.

### Tests

```sh
ctest --test-dir build --output-on-failure
```

The rules of the game are in headers without SDL, so they are tested without a
window. The tests cover ray intersections, saving and loading every map, enemy
movement (never inside a wall), weapons, winning and dying. A small computer
player finishes every level, and a player who stands still loses every level.
The renderer is compared pixel by pixel with a plain reference version of
itself. For a build that also checks memory errors and undefined behavior, add
`-DRAYTRACER_SANITIZE=ON`.

GitHub Actions builds everything on Linux and macOS, runs the tests, and starts
the game and the editor for a few hundred frames.

### Rendering a level without a window

```sh
./build/render_level maps/arena.map arena.png
./build/render_level maps/02_breakout.map room.png --size 640 360 --samples 3 --pose 3.2 1.5 -15.6 -55 -6
./build/render_level maps/tower.map /tmp/walk.png --path camera.txt --frames 48
./build/render_level maps/arena.map /tmp/a.png --bench 100
```

It starts at the player's spawn point unless you give a `--pose` (x, y, z, yaw,
pitch). A `--path` file has one pose per line and renders a numbered image per
frame. `--bench` prints the time per frame.

### Speed

The game renders at 512 x 288. Time per frame before and after the changes to
the renderer, measured with `render_level --bench 60` (median, 4 threads on a
shared Linux cloud machine, so only compare the columns with each other):

| Level | Before | After |
|---|---|---|
| `01_level_one` | 15.2 ms | 4.8 ms |
| `02_breakout`  | 34.3 ms | 15.9 ms |
| `arena`        | 21.5 ms | 9.4 ms |
| `tower`        | 22.7 ms | 11.0 ms |

The pixels are the same. The old version copied a `Material` for every object a
ray touched, and with it a shared texture pointer whose counter all threads
fought over. Now the hit record points at the material, and threads take rows
from a shared queue instead of fixed bands. A bounding volume hierarchy was
tried too. With 7 to 40 objects in a level it was no faster, so it is not here.

To use the library from
the game's own CMake target:

```cmake
add_subdirectory(path/to/this/repo)
target_link_libraries(my_game PRIVATE raytracer::raytracer)
```

## The FPS game

`game/main.cpp` is a small first-person shooter rendered **entirely** with the
ray tracer — every pixel you see is a traced ray, including the mirror pillars'
reflections. It boots into a **level-select menu** listing every `maps/*.map`,
then plays the level you pick. Levels are authored in the separate
**[level editor](#dev-tools-the-unreal-style-level-editor)** and saved as
`.map` files, so building a level and playing it are the same content.

The play loop embeds the library in real time:

1. read input and update the `Game` (player, enemies, weapons, win and lose),
2. push the player's pose onto the renderer's `PerspectiveCamera`,
3. ray trace the scene into a low-res ARGB buffer, and
4. upscale to the window and draw the crosshair + HUD.

For interactivity the scene is traced at a reduced internal resolution and the
GPU upscales it to the window — that split is handled by the optional
`renderWidth/renderHeight` arguments on `SDLViewport`. Everything in a level is
loaded from data files (see **Dev tools** below) — nothing is hard-coded.

```sh
./build/fps_game                    # open the level-select menu
./build/fps_game maps/tower.map     # skip the menu and play one level
./build/fps_game --demo             # watch the computer player play
```

### Menu controls

| Input            | Action                          |
|------------------|---------------------------------|
| Up / Down        | Highlight a level               |
| `Enter` or click | Play the highlighted level      |
| `R`              | Rescan `maps/` for new levels   |
| `Esc`            | Quit                            |

### Play controls

| Input          | Action                                   |
|----------------|------------------------------------------|
| `W` `A` `S` `D`| Move (collides with walls and pillars)   |
| Mouse          | Look around                              |
| Left click     | Shoot (hold it with the rifle)           |
| `1` to `9`     | Switch weapon                            |
| Mouse wheel    | Next / previous weapon                   |
| `R`            | Restart the level                        |
| `Enter`        | After a win: next level. After a loss: try again |
| `M`            | Back to the level menu                   |
| `Esc`          | Back to the level menu                   |

## Dev tools: the Unreal-style level editor

`level_editor` is a standalone **dev view** for building the levels the game
plays. The 3D viewport is the ray tracer itself, with editor chrome — a
toolbar, a palette, an outliner and a details panel — drawn on top. It reads
the same data-driven content as the game, so any material or prefab you add is
immediately usable.

```sh
./build/level_editor                 # edit maps/arena.map
./build/level_editor maps/tower.map  # edit a specific level
```

Navigation is Unreal-like: **hold the right mouse button to look**, `WASD` +
`Q`/`E` to fly. The left mouse runs the active tool in the viewport, or clicks
the panels. Press **`P`** at any time to **Play-In-Editor** (test the level as
the real game), and `Esc` to drop back into the editor.

### Editor workflow

- **Tools** (`1` Select, `2` Place, `3` Delete, or the toolbar buttons).
- **Place**: pick a *category* and *item* in the left palette, then click the
  floor to drop it. The palette is built from your `.def` files.
- **Select**: click an object (it glows amber and fills the Details panel).
  Move it with the arrow keys, raise/lower with `PgUp`/`PgDn`, scale with
  `-`/`=`, duplicate with `Ctrl+D`, remove with `Delete`.
- **Outliner**: every placed object is listed on the left; click a row to
  select it.
- **Top-down view** (`T`): an orthographic plan view for laying out floor plans;
  toggle grid snapping with `G`.
- **Save** with `Ctrl+S` / `F5` (writes the `.map` back out), start a blank
  level with `Ctrl+N`.

| Input              | Action                                         |
|--------------------|------------------------------------------------|
| Right mouse (hold) | Look around                                    |
| `W A S D` `Q`/`E`  | Fly (Q/E = down/up)                            |
| `1` / `2` / `3`    | Select / Place / Delete tool                   |
| `[` / `]`          | Cycle brush category                           |
| `,` / `.` or wheel | Cycle item within the category                 |
| Left click (view)  | Run the active tool (place/select/delete)      |
| Arrows             | Move selection; `PgUp`/`PgDn` raise/lower      |
| `-` / `=`          | Scale the selection                            |
| `Ctrl+D` / `Delete`| Duplicate / delete the selection               |
| `G`                | Toggle grid snapping                           |
| `T`                | Toggle top-down orthographic view              |
| `Shift`+wheel      | Raise / lower the placement height             |
| `Ctrl+S` / `F5`    | Save the map                                    |
| `Ctrl+N`           | New / clear map                                |
| `P`                | Play-In-Editor (Esc returns)                    |
| `Esc`              | Quit                                           |

## Content pipeline: textures & designs

The game is fully **data-driven** so you can build levels and drop in new
content without recompiling. These plain-text files drive everything:

```
assets/materials.def   named surface looks (color / checker / gradient / image)
assets/prefabs.def      enemy / weapon / prop "designs"
assets/textures/*       image textures (PNG / JPG / BMP / PPM ...)
maps/*.map              levels that reference the names above
```

### Textures

Materials can be a flat color, a procedural checkerboard or gradient, or an
**image texture**. Image textures load common formats directly — **PNG**, JPG,
BMP, GIF, TGA, PSD (via the vendored public-domain
[stb_image](https://github.com/nothings/stb)) as well as binary PPM (P6). Just
drop a file into `assets/textures/` and point a material at it; no conversion
needed:

```
convert logo.svg assets/textures/logo.png   # or just copy any .png in
```

UVs are generated for spheres (spherical), planes (world X/Z) and boxes
(per-face), so walls, floors, crates and props all texture correctly. Example
`materials.def` entries:

```
material metal image    textures/metal.png 1.0 glossy
material brick image    textures/brick.ppm 1.0 matte
material floor checker   0.82 0.82 0.86  0.16 0.17 0.22  1.0 matte
material accent gradient 0.10 0.30 0.55  0.85 0.35 0.15  0.0 3.0 glossy
material chrome color    0.80 0.85 0.95  mirror
```

### Dropping in characters / enemies / weapons

Define a design once in `prefabs.def` and reference it by name from any map or
the editor's palette — no code changes:

```
enemy  brute  material enemy2 radius 0.70 speed 0.8 hp 3 damage 20 cooldown 1.5
weapon shotgun material weapon size 0.45 damage 3 label Shotgun rate 1.2 pellets 5 spread 4 ammo 12
prop   crate  shape box       material crate size 1.0
```

Every key is optional, so files from before the newer keys still load. In a map,
an enemy can be given a second point to patrol to until it sees you:

```
enemy grunt -6 1 -3          # waits here
enemy grunt -6 1 -3   6 -3   # walks between x -6 and x 6
```

The map format (`maps/*.map`) is documented at the top of
[game/Map.h](game/Map.h); the asset grammars are documented inside
[assets/materials.def](assets/materials.def) and
[assets/prefabs.def](assets/prefabs.def). Source layout:

```
game/Player.h        FPS controller + collision
game/Assets.h        material/texture + prefab loaders
game/Map.h           level data + load/save
game/World.h         instantiate a Map into renderer geometry + game state
game/Game.h          the rules: health, enemies, weapons, win and lose (no SDL)
game/Nav.h           how enemies find a way around walls
game/Bot.h           the computer player used by --demo and the tests
game/BestTimes.h     best time and score per level
game/PlayHUD.h       health, ammo, warnings and the result screen
game/Editor.h        editor data model (tools, selection, transforms)
game/EditorCamera.h  fly / top-down viewport camera + picking + projection
game/EditorUI.h      editor panels (toolbar / palette / outliner / details)
game/Overlay.h       tiny 2D UI layer (bitmap font, panels, buttons)
game/LevelBrowser.h  scans maps/*.map for the menu
game/main.cpp        the game: level-select menu + play
game/editor_main.cpp the dev view: the level editor
```


## Demo controls

| Key            | Action                                   |
|----------------|------------------------------------------|
| Mouse move     | Move the light (when in FOLLOW mode)     |
| `Space`        | Hold / release the light in place        |
| `1` / `2` / `3`| Phong / Normals / Flat shader            |
| `C`            | Toggle perspective / orthographic camera |
| `S`            | Cycle the hero sphere's material         |
| `A`            | Add a random sphere or box               |
| `X`            | Clear added shapes                       |
| `+` / `-`      | Increase / decrease anti-aliasing        |
| `Esc`          | Quit                                     |
