---
title: "Café 3D: an interactive OpenGL scene"
subtitle: "Computer Graphics project report — C++17 and OpenGL 3.3"
date: "December 2026"
header-includes:
  - \usepackage{caption}
  - \captionsetup{labelformat=empty}
---

# 1. Introduction and objectives

This project is an interactive 3D model of a real kind of place: a small street-corner
café. You walk through it with a first-person camera. It has a bar counter with an
espresso machine, round tables with chairs and cups, pendant lamps, a globe lamp, plants,
chalkboards, a large window and a glass door onto the street, and a wall mirror.

It is written in **C++17** on the **OpenGL 3.3 core profile**. It uses GLFW for the window
and input, GLAD to load OpenGL, GLM for the maths and stb_image_write to save screenshots.
There are no texture files: every material is generated in the fragment shader.

The assignment asks for:

1. At least **8 different 3D objects**, built from different primitives (spheres, planes,
   triangles, cubes, cylinders…).
2. At least **3 surface materials** (wood, metal, glass, plastic…).
3. At least **one transparent object** drawn with OpenGL blending.
4. At least **2 types of light** (directional, point, spot) giving direct illumination.
5. Realistic **diffuse and specular** reflection, and **shadows**.
6. Light **intensity and position** that the user can change.
7. **Day and night** modes.
8. A **perspective camera** that the user can move and turn.
9. An object that **opens and closes** (a door or a window).
10. Bonus: a **mirror** whose reflection follows the camera and the objects.

All ten are implemented. §15 maps each one to the code that implements it. The program
was compiled and run for this report, and every image in §13 is a frame it rendered.

# 2. The place

The café is a room 12 m wide (x), 10 m deep (z) and 3.4 m high (y). The unit is the metre
and y points up. The street side is at $z = +5$.

```
            back wall (z = -5): shelves with bottles and coffee jars
      +-------------------------------------------------------------+
      |                 [====== bar counter ======]  3 stools        |
      |                  espresso machine, grinder, cake dome        |
 mirror                                                          wall menu
 (x=-6)   (table 3)                                              (x=+6)
      |                      globe lamp (point light)        A-frame |
      |                                                       sign   |
      |   (table 1)        (table 2)                          plant  |
      |   pendant lamp     pendant lamp                              |
      +=====[ window 5.6 m x 1.8 m ]========[door]===================+
            street side (z = +5): pavement, painted street backdrop
```

Each table has two chairs, cups on saucers, a water glass, and either a vase of flowers or
a plate with a doughnut. A pendant lamp hangs over each table.

# 3. Architecture

```
main.cpp ── GLFW window + GL 3.3 context, input, main loop, command line
   │
   └── Cafe  (Cafe.h/.cpp) ── scene content, animation, render passes
         ├── Mesh × 10       Primitives.cpp → VAO/VBO/EBO (Mesh.cpp)
         ├── Shader × 4      scene, mirror, depth, depth_cube
         ├── DepthMapArray   sun (1 layer) and spots (3 layers)    ShadowMaps.cpp
         ├── CubeDepthMap    point light                            ShadowMaps.cpp
         ├── ReflectionTarget  off-screen framebuffer for the mirror
         └── SceneMath       reflection, hinge, sorting, light blending (pure maths)
Camera (Camera.cpp) ── first-person perspective camera
Config.h ── every tunable constant (room, camera, lights, shadows)
```

| File | Role |
|---|---|
| `src/main.cpp` | Creates the 3.3 core context (4× MSAA, VSync). Handles the keyboard and mouse, the delta-time loop, the window title and the `--screenshot` mode. |
| `src/Config.h` | All constants: room size, camera limits, light colours and intensities, shadow map sizes. |
| `src/Primitives.cpp` | Builds the meshes on the CPU: cube, plane, UV sphere, cylinder, cone, torus and triangular prism. No OpenGL here, so it can be tested. |
| `src/Mesh.cpp` | Uploads one mesh to a VAO with position, normal and UV attributes. Owns its buffers (RAII, move-only). |
| `src/Cafe.cpp` | Places every object, runs the door and day/night animations, and draws the frame in three passes. |
| `src/SceneMath.cpp` | Mirror reflection matrix, hinge rotation, sun direction, easing, back-to-front sorting, day/night light blending. No OpenGL, unit-tested. |
| `src/Camera.cpp` | Yaw, pitch, field of view, walking inside the room. |
| `src/ShadowMaps.cpp` | Depth textures and framebuffers for the three kinds of shadow. |
| `src/ReflectionTarget.cpp` | Colour texture and depth buffer for the mirror pass. Resized with the window. |
| `shaders/scene.*` | Lighting, procedural materials, shadows, glass. |
| `shaders/mirror.*` | Shows the reflection texture on the mirror. |
| `shaders/depth*.*` | Shadow passes. |

**Scene description.** The scene is a list of draw items. Each item holds a mesh, a model
matrix, a material and a few flags: does it cast a shadow, is it double-sided, does it move
with the door or a lamp, does it glow with a light. Every frame, an item's final matrix is
`attachment × model`. The attachment is the identity for fixed objects, the hinge rotation
for the door parts, and a translation for the lamps the user moves.

**One frame:**

1. **Shadow pass.** Render depth from the sun, from each of the three spotlights and into the
   six faces of the point light's cube map. A light that is switched off is skipped.
2. **Mirror pass.** Render the room as seen in the mirror into a texture (§11).
3. **Main pass.** Draw opaque objects, then the mirror, then the glass objects sorted from
   far to near.

# 4. Modelling: objects and primitives

## 4.1 The primitives

Seven primitives are built in `Primitives.cpp`. Each one is a unit shape. The model matrix
scales and places it.

| Primitive | Definition | Used for (examples) |
|---|---|---|
| Cube | side 1, 24 vertices (4 per face, so each face has its own normal) | walls, floor, ceiling beams, counter, shelves, chair seats and backs, window and door frames, espresso machine |
| Plane | 1 × 1 in the XZ plane, normal +Y | mirror surface, street backdrop |
| Sphere | UV sphere, radius 1 | globe lamp, bulbs, cake dome, vase, plant foliage, flowers, beans |
| Cylinder | radius 1, $y \in [0,1]$, with caps | table tops and bases, stool poles and seats, cups, saucers, plates, bottles, jars, water glasses, pots, cords, foot rail |
| Cone | base radius 1 at $y=0$, apex at $y=1$, open or capped | lamp shades (open, double-sided), bottle shoulders, grinder hopper |
| Torus | major radius 1 around Y, given minor radius | doughnuts, stool foot rings, cup handles |
| Triangular prism | triangle $(-0.5,0), (0.5,0), (0,1)$ extruded along z | A-frame chalkboard sign |

So the scene uses all the primitives the assignment names (spheres, planes, triangles,
cubes, cylinders) plus cones and tori. More than 25 distinct objects are built from them;
some of them combine several primitives:

| Object | Primitives |
|---|---|
| Bar stool | cylinder (base) + cylinder (pole) + torus (foot ring) + cylinder (seat) |
| Bottle | cylinder (body) + cone (shoulder) + cylinder (neck) + cylinder (cap) |
| Pendant lamp | open cone (shade) + cylinder (cord) + sphere (bulb) |
| Cup | cylinder (saucer) + cylinder (cup) + cylinder (coffee) + torus (handle) |
| Cake stand | cylinder (plate) + three tori (doughnuts) + sphere (glass dome) + sphere (knob) |
| Chair | cubes (seat, back, rail) + cylinders (legs) |
| Globe lamp | sphere (glowing globe) + cylinder (brass cap) + cylinder (cord) |
| Plant | cylinder (pot, soil, trunk) + spheres (foliage) |
| A-frame sign | triangular prism |

## 4.2 Winding and normals

OpenGL treats a triangle as front-facing when its vertices are counter-clockwise on screen.
Back-face culling is on, so every triangle must be counter-clockwise **seen from outside**,
or the shape shows holes. For each primitive the index order was worked out by hand, and
the self-test (§12) checks it on every triangle: the geometric normal
$(b-a) \times (c-a)$ must point the same way as the vertex normals. The cube and the plane are
built from one helper, `addQuad(centre, u, v)`, whose normal is $u \times v$ and whose
corners $-u-v,\ +u-v,\ +u+v,\ -u+v$ are counter-clockwise around it.

Normals are transformed with the **normal matrix** $(M_{3\times3}^{-1})^{T}$, computed per
item on the CPU. Almost every object is scaled non-uniformly (a cube becomes a 5.5 m × 1 m ×
0.8 m counter), and with a plain $M$ the normals would tilt.

# 5. Materials

The assignment asks for at least three materials. The café has ten kinds, chosen per draw
item by an integer `uKind`. Each material also carries a colour (sRGB), a specular strength
$k_s$, a shininess $n$, an opacity and a pattern scale. All patterns are procedural, built
from a hash, value noise and four-octave fractal noise (fbm) in `scene.frag`. They are
computed from the **world position**, so they do not stretch when an object is scaled.

| Material | $k_s$ / $n$ | How it looks and how it is made |
|---|---|---|
| **Wood** (tables, chairs, counter, shelves, beams, frames) | 0.25 / 24 | Growth rings: $\sin(38(y+z) + 9\,\mathrm{fbm})$ darkens and lightens the colour, plus fine noise fibres along x. |
| **Metal** (chrome stools and machine, brass rails and frames, black steel) | 0.9 / 64–128 | Brushed streaks (noise stretched along one axis). Specular takes the metal's own colour, the diffuse part is cut to 20 %, and the metal reflects some ambient light. |
| **Glass** (window, door, bottles, jars, water glasses, vase, cake dome) | 1.0 / 160 | Transparent, blended (§8). Opacity rises at grazing angles (Fresnel). |
| **Ceramic** (cups, saucers, plates) | 0.6 / 96 | Smooth and glossy: small, sharp highlights. |
| **Fabric** (seat cushions, stool seats) | 0.04 / 8 | Weave pattern from two crossed sines. Almost no highlight. |
| **Tiles** (floor) | 0.2 / 32 | 50 cm black-and-white checkerboard with grout lines. The grout has no highlight. |
| **Plaster** (walls) | low | Green panelling below 1 m, a brass rail at 1 m, cream plaster above. |
| **Chalk** (sign, wall menu) | low | Smudged dark board with rows of light "handwriting" made of noise. |
| **Emissive** (bulbs, globe) | — | Unlit. Glows with the current colour and intensity of its light, so it goes dark when the light is off. |
| **Outdoor** (street backdrop) | — | Unlit painted street: sky, buildings with windows; at night a dark sky with stars and lit windows. |

Plain materials (stone counter top, leaves, terracotta, plastic caps) use the colour with
their own $k_s$ and $n$.

# 6. Lighting

## 6.1 Light model

Every lit fragment uses the **Blinn-Phong** model. For each light with direction $L$ (unit,
towards the light), radiance $E$, view direction $V$, normal $N$ and half vector
$H = \frac{L+V}{\lVert L+V \rVert}$:

$$ C = A\,\rho \;+\; \sum_{\text{lights}} E \cdot s \cdot a \cdot \max(N\!\cdot\!L, 0)\,\big(\rho + k_s\,c_s\,\max(N\!\cdot\!H,0)^{\,n}\big) $$

* $\rho$ is the albedo (diffuse colour) after the material pattern.
* $k_s$ and $n$ are the specular strength and shininess; $c_s$ is white, or the albedo for metals.
* $s \in [0,1]$ is the shadow factor (§7) and $a$ the distance attenuation.
* $A$ is the ambient light: a **hemisphere** light that mixes a ground colour and a sky
  colour by the normal's height, $A = \mathrm{mix}(A_{\text{ground}}, A_{\text{sky}}, \tfrac12 + \tfrac12 N_y)$.
  Ceilings get a little less light than floors, which reads better than one flat constant.

The specular term is multiplied by $N\cdot L$ so that a highlight fades out at the
terminator instead of cutting off. Surfaces that are visible from both sides (lamp shades)
flip their normal when `gl_FrontFacing` is false.

All the lighting is done in **linear** colour. Material colours are written in sRGB and
converted with $c^{2.2}$. At the end the result goes through an exposure factor, a fitted
ACES filmic curve (it compresses bright values smoothly instead of clipping them to white)
and the gamma $c^{1/2.2}$.

## 6.2 The three light types

**Directional light: the sun, or the moon at night.** Its direction comes from two angles,
azimuth $\varphi$ and elevation $\theta$:
$L = (\cos\theta \sin\varphi,\ \sin\theta,\ \cos\theta\cos\varphi)$. Azimuth 0 points to the
street (+z). It has no attenuation. It only enters through the window and the door, because
everything else is walls that cast shadows.

**Point light: the globe lamp** in the middle of the room, 2.75 m high, warm tungsten
colour. It lights in all directions with attenuation
$a = 1 / (1 + 0.22\,d + 0.20\,d^2)$.

**Spotlights: the three pendant lamps**, one above each table, pointing straight down. A
spot has an inner angle (22°, full intensity) and an outer angle (36°, zero). Between them
the intensity falls off smoothly:
$\mathrm{cone} = \mathrm{smoothstep}(\cos 36°, \cos 22°, -L\cdot D)$, where $D$ is the spot
direction. Attenuation is $a = 1/(1 + 0.25\,d + 0.30\,d^2)$.

With every light on there are **five light sources** of three different types.

# 7. Shadows

Each light has its own shadow map. The maps are rendered at the start of each frame from
the light's point of view, storing depth only.

| Light | Projection | Map | Filtering |
|---|---|---|---|
| Sun / moon | orthographic box 22 m × 22 m × 40 m around the room, looking along $-L$ | 2048², layer 0 of a 2D array texture | 3 × 3 PCF |
| 3 spots | perspective, field of view 2·36° + 10°, from the shade looking down | 1024², layers 0–2 of one 2D array texture | 3 × 3 PCF |
| Point (globe) | 6 perspective views of 90° (cube map) | 1024² per face; stores linear distance $\lVert p - l\rVert / \text{far}$ | 5 taps |

The depth textures use OpenGL's built-in **depth comparison** (`GL_COMPARE_REF_TO_TEXTURE`,
sampled with `sampler2DArrayShadow` and `samplerCubeShadow`). With linear filtering, each
tap already returns a filtered 0..1 value. Nine taps on a 3 × 3 grid then give soft edges.
Putting the three spot maps in one array texture means they use one texture unit and one
sampler instead of three.

**Shadow acne** comes from comparing a surface with its own depth. Three measures stop it:

* a slope-scaled **polygon offset** (`glPolygonOffset(2, 4)`) when the maps are rendered;
* a **normal offset**: the fragment looks up its shadow 2 cm above the surface, along $N$;
* a small constant **bias** in the comparison.

Some objects do not cast shadows on purpose. Glass would block the sun completely, so the
window and the door let it through, and the sun draws bright patches on the floor
(screenshots 3, 12). The bulbs and the globe would trap their own light. Back-face culling
is off in the shadow passes, so the open lamp shades cast shadows from both sides.

# 8. Transparency

Transparent objects use **alpha blending**. Blending is order-dependent, so glass is drawn
last, after every opaque object and the mirror:

1. The glass objects are **sorted back to front** by the distance from the eye to their
   centre (`scene::backToFront`, a stable sort).
2. **Depth writes are off** (`glDepthMask(GL_FALSE)`), but the depth test stays on. Glass
   behind an opaque object is still hidden, and glass never hides other glass.
3. Each object is drawn **twice**: first its back faces (`glCullFace(GL_FRONT)`), then its
   front faces. A bottle or a dome then shows its far wall through its near wall, in the
   right order.
4. The shader outputs **premultiplied alpha**,
   $(\text{body}\cdot\alpha + \text{highlight},\ \alpha)$, with
   `glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA)`. The result is
   $C = C_{\text{glass}} + (1-\alpha)\,C_{\text{behind}}$. A specular highlight is added at
   full strength even on nearly clear glass, which is how real glass looks.

Opacity follows a Schlick-style **Fresnel** term:
$\alpha = \min(\alpha_0 + 0.6\,(1 - |N\cdot V|)^5,\ 0.95)$. Glass looked at straight on
is almost clear; seen at a grazing angle it reflects more and becomes opaque.

# 9. Interaction

## 9.1 Light intensity and position

Keys `1`, `2`, `3` select the sun/moon, the globe lamp or the pendant spots. Then:

* `+` / `-` multiply the selected light's intensity by 1.15 or divide it by 1.15, between
  0.05 and 12. Holding the key repeats it.
* `I J K L U O` move it: back, left, front, right, up, down, at 1.5 m/s. The globe moves
  freely inside the room, and its cord stretches to stay attached to the ceiling. The
  pendants slide horizontally, up to 1.5 m from their table. The sun turns instead: `J`/`L`
  change its azimuth and `I`/`K` its elevation (5° to 85°), at 40°/s.
* `T` switches the selected light on or off.

Shadows follow at once, because the shadow maps are rebuilt every frame from the current
light positions (screenshots 10–13).

## 9.2 Day and night

`N` switches between day and night. The change takes 1.5 s: a value $t$ moves linearly from
0 to 1 and is eased with $\mathrm{ease}(t) = 3t^2 - 2t^3$. Everything that depends on the
time of day is interpolated with that one value (`scene::computeFrameLights`):

| | Day ($t=0$) | Night ($t=1$) |
|---|---|---|
| Directional light | sun, warm white, intensity $I$ | moon, pale blue, $0.12\,I$ |
| Ambient sky / ground | bright, cool sky | very dark |
| Interior lamps | 30 % (daylight dominates) | 100 % |
| Exposure | 1.0 | 0.9 |
| Street backdrop | blue sky, grey buildings | dark sky with stars, lit windows |

At night the café is lit by its own lamps: warm pools of light under the pendants and around
the globe, with their shadows (screenshot 9).

## 9.3 Camera

The camera is a first-person **perspective** camera (`Camera.cpp`):

* projection: `glm::perspective(fov, aspect, 0.05, 60)`, with the field of view 65° by default;
* view: `glm::lookAt(position, position + forward, up)`, with
  $\text{forward} = (\cos p \sin y,\ \sin p,\ -\cos p \cos y)$ for yaw $y$ and pitch $p$.

`W A S D` walk on the floor plane (the forward vector is flattened, so looking down does
not make you sink), `Q`/`E` go down and up, and `Shift` is faster. Dragging the mouse or the
arrow keys turn the view, and the wheel zooms by changing the field of view (25°–95°).
Pitch is limited to ±85° so the view never flips. The position is clamped 25 cm inside the
walls, so the camera cannot leave the room or see through a wall. The aspect ratio and the
viewport follow the window size.

## 9.4 The door

The glass door turns about a vertical hinge at $h = (2.0,\ 0,\ 5.05)$. All its parts
(stiles, rails, glass, handle) share one attachment matrix:

$$ M_{\text{door}}(t) = T(h)\, R_y\big(\mathrm{ease}(t) \cdot 95°\big)\, T(-h) $$

$T(-h)$ brings the hinge to the origin, $R_y$ rotates, and $T(h)$ puts the hinge back, so
the hinge line stays fixed. `F` opens or closes it over 1.2 s. It swings inwards, into the
café. The opening shows the street, and sunlight enters through it (screenshots 6, 7, 15).

# 10. Controls

| Input | Action |
|---|---|
| `W A S D`, `Q` / `E`, `Shift` | Walk, down / up, faster |
| Mouse drag, arrow keys | Look around |
| Mouse wheel | Zoom (field of view) |
| `N` | Day / night |
| `F` | Open / close the door |
| `1` `2` `3` | Select sun-moon / globe lamp / pendant spots |
| `+` `-`, `I J K L U O`, `T` | Intensity, position, on/off of the selected light |
| `X` | Shadows on / off |
| `R`, `P`, `H`, `Esc` | Reset camera, screenshot, help, quit |

The window title shows the frame rate, day or night, the selected light with its intensity,
and the state of the door and of the shadows. Keys are read by physical position: on an
AZERTY keyboard, walk with `Z Q S D`.

# 11. Bonus: the mirror

The mirror is a 4 m × 1.8 m sheet on the left wall, in the plane $x = -5.985$. It shows the
room as it is at that moment: it moves with the camera, and it shows the door opening, the
lights changing and day turning to night (screenshots 4, 5).

**Reflection matrix.** For a plane $n\cdot p + d = 0$ with unit normal $n$, the mirror image
of a point $p$ is $p' = p - 2(n\cdot p + d)\,n$. As a 4 × 4 matrix:

$$ R = \begin{pmatrix} I - 2nn^{T} & -2d\,n \\ 0 & 1 \end{pmatrix} $$

Here $n = (1,0,0)$ and $d = 5.985$. $R$ is its own inverse ($R^2 = I$) and its determinant is
$-1$. The self-test checks both.

**Mirror pass.** The scene is drawn into an off-screen texture of the same size as the
window, with the view matrix $V R$ and the normal projection. This is the room seen by a
camera placed behind the mirror, at the mirror image of the real camera. Three details make
it correct:

* $\det R = -1$ swaps clockwise and counter-clockwise on screen, so front faces would be
  culled. The pass uses `glFrontFace(GL_CW)` and switches back after.
* Everything behind the mirror (the wall it hangs on) would now be between the virtual
  camera and the room. A user **clip plane** removes it: the vertex shader writes
  `gl_ClipDistance[0] = dot(worldPos, plane)` and `GL_CLIP_DISTANCE0` is enabled for this
  pass only.
* The specular highlights use the reflected eye position $R\,e$.

**Showing it.** A point $p$ on the mirror is its own mirror image ($Rp = p$). So in the
mirror pass it lands on exactly the same pixel as in the normal view. The mirror shader can
therefore read the reflection texture at its own screen position,
`texture(uReflection, gl_FragCoord.xy / viewportSize)`, with no extra matrix. The colour is
tinted very slightly (90–95 %) like silvered glass.

The cost is a second render of the scene, without the shadow pass (the shadow maps are
shared).

# 12. Build, test and verification

**Build.** CMake 3.16 or newer. GLFW 3.4, GLM 1.0.1 and stb are downloaded by
`FetchContent` (pinned versions). The GLAD loader is committed as generated C source. The
code compiles with `-Wall -Wextra -Wpedantic` (or `/W4` with MSVC). The README gives the
commands for Windows and Linux.

**Self-test.** `CafeSceneTests` runs 51 checks without a window, through CTest:

* every primitive: valid indices, unit normals, all triangles counter-clockwise from outside;
* the reflection matrix: a known point maps to its mirror image, points on the mirror stay
  put, determinant $-1$, $R^2 = I$;
* the hinge: the hinge point stays fixed and the free edge moves inwards (−z) at 90°;
* the sun direction, `stepTowards` (no overshoot) and the easing curve;
* back-to-front sorting;
* day/night blending: sun by day, moon by night, lamps brighter at night, switched-off lights
  emit nothing, radiance is linear in intensity;
* the camera: yaw convention, walls stop it, pitch and field of view are limited.

**Verification.** For this report the project was built and run on Ubuntu 24.04 with
GCC 13.3, CMake 3.28 and the Mesa 25.2 software renderer (llvmpipe), headless under Xvfb.
The build gave no warnings and all 51 checks passed. The screenshots were then rendered with
the program's `--screenshot` option (next section). The script that renders them is
`docs/render_screenshots.sh`.

# 13. Results

All images are 1280 × 720 frames rendered by the program itself with `--screenshot`.

![1 · The café by day, from the entrance. Sunlight through the window and the door, the bar on the right, the mirror at the back.](docs/screenshots/01_overview_day.png){width=88%}

![2 · Same view at night (`N`): moonlight, the globe lamp and the three pendant spots.](docs/screenshots/02_overview_night.png){width=88%}

![3 · Window and door from inside. The glass casts no shadow, so sunlight reaches the floor through the window and the door.](docs/screenshots/03_window_sunlight.png){width=88%}

![4 · The mirror reflects the bar, the shelves and the chalk menu on the opposite wall.](docs/screenshots/04_mirror.png){width=88%}

![5 · Another viewpoint: the mirror now shows the window, the street and the tables. The reflection follows the camera.](docs/screenshots/05_mirror_other_view.png){width=88%}

![](docs/screenshots/06_door_closed.png){width=49%} ![](docs/screenshots/07_door_open.png){width=49%}

*6–7 · The glass door closed and open (`F`). It turns about its hinge and lets the street and the sunlight in.*

![8 · Glass on the bar: the cake dome over the doughnuts, bottles and jars. Highlights stay bright on clear glass; metal stools show coloured highlights.](docs/screenshots/08_glass_counter.png){width=88%}

![9 · Night: warm pools under the pendant lamps, chair and table shadows from the spots and the globe, lit windows across the street, and the mirror.](docs/screenshots/09_night_tables.png){width=88%}

![](docs/screenshots/10a_point_dim.png){width=49%} ![](docs/screenshots/10b_point_bright.png){width=49%}

*10 · Intensity: the globe lamp alone at 0.5 and at 4.0 (`+`/`-`).*

![](docs/screenshots/11a_point_left.png){width=49%} ![](docs/screenshots/11b_point_right.png){width=49%}

*11 · Position: the globe lamp moved to the left and to the right (`I J K L U O`). The lit area and the shadows move with it.*

![](docs/screenshots/12a_sun_high.png){width=49%} ![](docs/screenshots/12b_sun_low.png){width=49%}

*12 · The sun at 60° and at 14° elevation: the patches of sunlight on the floor move and stretch.*

![](docs/screenshots/13a_only_sun.png){width=32%} ![](docs/screenshots/13b_only_point.png){width=32%} ![](docs/screenshots/13c_only_spots.png){width=32%}

*13 · One light at a time: directional (sun), point (globe), spots (pendants). Each one casts its own shadows.*

![](docs/screenshots/14a_shadows_on.png){width=49%} ![](docs/screenshots/14b_shadows_off.png){width=49%}

*14 · The globe lamp with shadows on and off (`X`). Without shadow maps, light passes through tables and chairs.*

![15 · The door open at night: the dark street with lit windows.](docs/screenshots/15_open_door_night.png){width=88%}

# 14. Limitations and possible improvements

* **Lighting model.** Blinn-Phong is not energy-conserving, and the only indirect light is
  the hemisphere ambient term: a sunlit floor does not light the ceiling. Physically based
  shading and screen-space ambient occlusion would make corners and contact areas more
  convincing.
* **Shadows.** Resolutions are fixed. The sun's map covers one box around the room, so very
  low sun angles get coarser shadows. Cascaded shadow maps would fix that. The PCF soft edge
  has the same width everywhere, unlike a real penumbra.
* **Glass.** Sorting is per object, so two glass objects that intersect can blend in the
  wrong order. Glass does not refract and casts no shadow at all; real glass would cast a
  faint, tinted one.
* **Mirror.** It is planar and shows one reflection: the mirror is not drawn inside its own
  reflection, which only matters with two facing mirrors. The second render roughly doubles
  the cost of a frame. The reflection texture is not multisampled, so edges in the mirror are
  less smooth than in the rest of the image.
* **Outside.** The street is a painted backdrop, not 3D, so it shows no parallax through the
  window.
* **Lights.** The three pendant spots share one intensity, colour and on/off switch.

# 15. Requirements and where they are implemented

| # | Requirement | Where |
|-|-------|------------|
| 1 | ≥ 8 objects from different primitives | `prim::cube/plane/sphere/cylinder/cone/torus/prism` (Primitives.cpp); `Cafe::build` (Cafe.cpp); §4 |
| 2 | ≥ 3 materials | `MaterialKind`, `Material` (Cafe.h); material helpers in Cafe.cpp; `surface()` in scene.frag; §5 |
| 3 | Transparent object with blending | glass items; sorted, double-pass premultiplied blending in `Cafe::drawScene`; glass branch of scene.frag; §8 |
| 4 | ≥ 2 light types | directional, point and 3 spots: `scene::computeFrameLights` (SceneMath.cpp); `addLight` and `main` in scene.frag; §6 |
| 5 | Diffuse, specular, shadows | Blinn-Phong in scene.frag; `DepthMapArray`, `CubeDepthMap` (ShadowMaps.cpp); `Cafe::renderShadows`; `shadow2D`, `shadowPoint`; §6–7 |
| 6 | Light intensity and position | `Cafe::scaleSelectedIntensity`, `moveSelectedLight`, `toggleSelectedLight`; keys in main.cpp; §9.1 |
| 7 | Day / night | `Cafe::toggleNight`, `update`; `scene::computeFrameLights`; `outdoor()` in scene.frag; §9.2 |
| 8 | Perspective camera, move and turn | `Camera` (Camera.cpp); input in main.cpp; §9.3 |
| 9 | Opening door | `scene::rotateAroundVertical`; `Attach::door` in `Cafe::attachment`; `F` key; §9.4 |
| 10 | Bonus: mirror | `scene::reflectionMatrix`; `ReflectionTarget`; pass 2 in `Cafe::render`; mirror.frag; `gl_ClipDistance` in scene.vert; §11 |

# 16. Conclusion

The café meets the ten points of the assignment, the bonus mirror included. Three choices
did most of the work. Keeping the maths (reflection, hinge, light blending, sorting) in
plain functions without OpenGL made it possible to test it. Giving every light its own
shadow map, the spots included, is what makes the night scene read as a lit room rather
than flat colours. And generating the materials in the shader kept the project free of
asset files while still giving wood, metal, glass, fabric and tiles visibly different
surfaces.
