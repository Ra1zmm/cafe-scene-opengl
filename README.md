# Café 3D — C++17 / OpenGL 3.3 core

An interactive 3D café that you can walk through. It has a bar counter with an espresso
machine, bottles and a glass cake dome, round tables with chairs, cups and a vase, pendant
lamps, a globe lamp, plants, chalkboards, a big window and a glass door onto the street.

* **Three types of light**: the sun (or moon) is a directional light, the globe lamp is a
  point light, and the three pendant lamps are spotlights. All of them use Blinn-Phong
  diffuse and specular shading.
* **Real-time shadows from every light**: an orthographic map for the sun, perspective maps
  for the spotlights, and a cube map for the point light.
* **Blended glass**: window, door, bottles, jars, glasses, vase and cake dome.
* **Day and night modes**, with a smooth transition between them.
* **Controls for each light**: intensity, position and on/off.
* **Free perspective camera** that you walk with the keyboard and turn with the mouse.
* **A door that opens on its hinge.**
* **Bonus: a planar mirror** that reflects the room in real time.

![Overview](docs/screenshots/01_overview_day.png)
![Night](docs/screenshots/09_night_tables.png)

The full write-up covers the architecture, the maths, each requirement and the results.
It is in **[Report.pdf](Report.pdf)**, and its source is [Report.md](Report.md).

---

## 1. Requirements

| | Windows 10/11 | Linux (Ubuntu/Debian, Fedora…) |
|---|---|---|
| Compiler | Visual Studio 2022 ("Desktop development with C++") or MinGW-w64 GCC ≥ 9 | GCC ≥ 9 or Clang ≥ 10 |
| CMake | ≥ 3.16 | ≥ 3.16 |
| GPU / driver | OpenGL 3.3 core | OpenGL 3.3 core (Mesa ≥ 17 is fine) |
| Internet | first configure only (downloads GLFW, GLM, stb) | same |

Linux packages needed to build GLFW (X11 backend):

```bash
# Debian / Ubuntu
sudo apt install build-essential cmake libgl1-mesa-dev libx11-dev libxrandr-dev \
                 libxinerama-dev libxcursor-dev libxi-dev
# Fedora
sudo dnf install gcc-c++ cmake mesa-libGL-devel libX11-devel libXrandr-devel \
                 libXinerama-devel libXcursor-devel libXi-devel
```

## 2. Dependencies (CMake FetchContent)

| Library | Version | How it is obtained |
|---|---|---|
| GLFW | 3.4 | `FetchContent` downloads the release tarball |
| GLM | 1.0.1 | `FetchContent` downloads the release tarball |
| stb (`stb_image_write`) | commit `6b5799b` | `FetchContent` downloads the pinned commit |
| GLAD | 0.1.36, GL 3.3 core | already generated as plain C source in `external/glad/` |

You don't install anything by hand. The first `cmake` configure downloads about 3 MB into
`build/_deps`. Git is not needed. There are no texture files either: every material
(wood, metal, fabric, tiles, chalk, the street outside) is generated in the fragment shader.

## 3. Build & run

### Windows (Visual Studio 2022)

```powershell
cd CafeScene
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
.\build\Release\CafeScene.exe
```

You can also open the folder in Visual Studio (File ▸ Open ▸ Folder), pick `CafeScene.exe`
as the startup item and press F5.

### Linux / macOS / MinGW

```bash
cd CafeScene
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/CafeScene
```

The program looks for `shaders/` in the current directory first. If it is not there, it
uses the source folder recorded at build time, so you can start it from any directory.

### Self-test

```bash
ctest --test-dir build -C Release --output-on-failure   # or run build/CafeSceneTests
```

The self-test needs no window. It checks:

* that every primitive mesh is well formed and wound counter-clockwise from outside;
* the mirror reflection matrix and the door hinge rotation;
* the light directions and the day/night light blending;
* the sorting order of transparent objects;
* the camera limits.

## 4. Controls

| Input | Action |
|---|---|
| `W` `A` `S` `D` | Walk forward / left / back / right (`Shift` = faster) |
| `Q` / `E` | Move down / up |
| Left mouse drag, arrow keys | Look around (yaw / pitch) |
| Mouse wheel | Zoom (changes the field of view, 25°–95°) |
| `R` | Reset the camera |
| **`N`** | **Day ↔ night** (smooth 1.5 s transition) |
| **`F`** | **Open / close the door** |
| `1` / `2` / `3` | Select the sun-moon (directional) / globe lamp (point) / pendant lamps (spots) |
| `+` / `-` (or keypad) | Make the selected light brighter / dimmer (hold to repeat) |
| `I` `K` `J` `L` `U` `O` | Move the selected light: back / front / left / right / up / down. For the sun, `J` `L` turn it and `I` `K` raise or lower it. |
| `T` | Switch the selected light on / off |
| `X` | Shadows on / off |
| `P` | Save a screenshot (`screenshot_N.png`) |
| `H` | Print help in the console |
| Esc | Quit |

The window title shows the FPS, day or night, the selected light and its intensity, and
the state of the door and of the shadows.

Keys are read by their **physical position**. On an AZERTY keyboard, `W A S D` are the
keys labelled `Z Q S D`, and `Q` / `E` are the keys labelled `A` / `E`.

### Command line (headless screenshots)

```
CafeScene --screenshot out.png [--pos x,y,z] [--yaw deg] [--pitch deg] [--fov deg]
          [--night] [--door-open] [--no-shadows] [--sun-off] [--point-off] [--spots-off]
          [--sun-intensity v] [--point-intensity v] [--spot-intensity v]
          [--point-pos x,y,z] [--spot-offset x,z] [--sun-angles azimuth,elevation]
```

This renders one frame, saves it and exits. Every image in `docs/screenshots/` was made
this way (see Report §12).

## 5. Project layout

```
CafeScene/
  CMakeLists.txt          build: FetchContent deps, cafe_core lib, app, self-test
  README.md  Report.md  Report.pdf
  src/
    main.cpp              window/context, input callbacks, main loop, CLI
    Config.h              ALL tunable constants (room, camera, lights, shadows)
    Cafe.h/.cpp           scene content, animation, render passes
    Primitives.h/.cpp     cube, plane, sphere, cylinder, cone, torus, prism (CPU meshes)
    Mesh.h/.cpp           VAO/VBO/EBO RAII wrapper
    Shader.h/.cpp         GLSL program RAII wrapper
    Camera.h/.cpp         first-person perspective camera
    ShadowMaps.h/.cpp     2D depth-map array (sun, spots) and depth cube map (point light)
    ReflectionTarget.h/.cpp  off-screen framebuffer for the mirror
    SceneMath.h/.cpp      reflection, hinge, light blending, sorting (pure maths)
  shaders/                scene (lighting + materials), mirror, depth, depth_cube
  external/glad/          generated OpenGL 3.3 core loader
  tests/test_scene.cpp    self-test
  docs/screenshots/       rendered results used in the report
```

## 6. Troubleshooting

* **"Cannot create an OpenGL 3.3 core window"**: update the GPU driver. Inside a
  virtual machine, enable 3D acceleration or use Mesa's llvmpipe.
* **"Cannot find the shaders/ folder"**: run the program from the `CafeScene/` folder.
* **FetchContent download fails**: the first configure needs internet. Behind a
  proxy, set `HTTPS_PROXY` before running `cmake`.
