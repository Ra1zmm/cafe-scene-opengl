// Cafe 3D - C++17 / OpenGL 3.3 core
// Entry point: window + context creation, input handling, main loop and the
// command-line screenshot mode used for the report.

#include <glad/glad.h> // must precede GLFW (it provides the GL headers)
#include <GLFW/glfw3.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include "Cafe.h"
#include "Camera.h"
#include "Config.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifndef CAFE_RESOURCE_DIR
#define CAFE_RESOURCE_DIR "."
#endif

namespace {

namespace fs = std::filesystem;

// ---- Command line (headless screenshots for the report) ---------------------
struct Options {
    std::string screenshotPath; // render one frame, save it as PNG and exit
    std::optional<glm::vec3> position;
    std::optional<float> yaw;
    std::optional<float> pitch;
    std::optional<float> fov;
    bool night = false;
    bool doorOpen = false;
    bool noShadows = false;
    bool sunOff = false;
    bool pointOff = false;
    bool spotsOff = false;
    std::optional<float> sunIntensity;
    std::optional<float> pointIntensity;
    std::optional<float> spotIntensity;
    std::optional<glm::vec3> pointPosition;
    std::optional<glm::vec3> spotOffset;
    std::optional<glm::vec2> sunAngles; // azimuth, elevation
};

void printUsage() {
    std::cout << "Usage: CafeScene [--screenshot file.png] [--pos x,y,z] [--yaw deg] [--pitch deg] [--fov deg]\n"
                 "                 [--night] [--door-open] [--no-shadows] [--sun-off] [--point-off] [--spots-off]\n"
                 "                 [--sun-intensity v] [--point-intensity v] [--spot-intensity v]\n"
                 "                 [--point-pos x,y,z] [--spot-offset x,z] [--sun-angles azimuth,elevation]\n";
}

std::vector<float> parseFloats(const std::string& text, std::size_t count) {
    std::vector<float> values;
    std::stringstream stream(text);
    std::string part;
    while (std::getline(stream, part, ',')) values.push_back(std::stof(part));
    if (values.size() != count) throw std::invalid_argument("expected " + std::to_string(count) + " numbers in " + text);
    return values;
}

Options parseOptions(int argc, char** argv) {
    Options options;
    const std::vector<std::string> args(argv + 1, argv + argc);
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        auto value = [&]() -> const std::string& {
            if (i + 1 >= args.size()) throw std::invalid_argument("missing value after " + arg);
            return args[++i];
        };
        auto vec3 = [&]() {
            const auto v = parseFloats(value(), 3);
            return glm::vec3(v[0], v[1], v[2]);
        };
        if (arg == "--screenshot") options.screenshotPath = value();
        else if (arg == "--pos") options.position = vec3();
        else if (arg == "--yaw") options.yaw = std::stof(value());
        else if (arg == "--pitch") options.pitch = std::stof(value());
        else if (arg == "--fov") options.fov = std::stof(value());
        else if (arg == "--night") options.night = true;
        else if (arg == "--door-open") options.doorOpen = true;
        else if (arg == "--no-shadows") options.noShadows = true;
        else if (arg == "--sun-off") options.sunOff = true;
        else if (arg == "--point-off") options.pointOff = true;
        else if (arg == "--spots-off") options.spotsOff = true;
        else if (arg == "--sun-intensity") options.sunIntensity = std::stof(value());
        else if (arg == "--point-intensity") options.pointIntensity = std::stof(value());
        else if (arg == "--spot-intensity") options.spotIntensity = std::stof(value());
        else if (arg == "--point-pos") options.pointPosition = vec3();
        else if (arg == "--spot-offset") {
            const auto v = parseFloats(value(), 2);
            options.spotOffset = glm::vec3(v[0], 0.0f, v[1]);
        } else if (arg == "--sun-angles") {
            const auto v = parseFloats(value(), 2);
            options.sunAngles = glm::vec2(v[0], v[1]);
        } else if (arg == "--help" || arg == "-h") {
            printUsage();
            std::exit(EXIT_SUCCESS);
        } else throw std::invalid_argument("unknown option " + arg);
    }
    return options;
}

void applyOptions(const Options& o, Cafe& cafe, Camera& camera) {
    scene::LightSettings& l = cafe.lights();
    if (o.sunOff) l.sunOn = false;
    if (o.pointOff) l.pointOn = false;
    if (o.spotsOff) l.spotsOn = false;
    if (o.sunIntensity) l.sunIntensity = *o.sunIntensity;
    if (o.pointIntensity) l.pointIntensity = *o.pointIntensity;
    if (o.spotIntensity) l.spotIntensity = *o.spotIntensity;
    if (o.pointPosition) l.pointPosition = *o.pointPosition;
    if (o.spotOffset) l.spotOffset = *o.spotOffset;
    if (o.sunAngles) {
        l.sunAzimuth = o.sunAngles->x;
        l.sunElevation = o.sunAngles->y;
    }
    cafe.setNightImmediately(o.night);
    cafe.setDoorImmediately(o.doorOpen);
    if (o.noShadows) cafe.toggleShadows();
    camera.set(o.position.value_or(camera.position()), o.yaw.value_or(camera.yaw()), o.pitch.value_or(camera.pitch()));
    if (o.fov) camera.setFov(*o.fov);
}

// shaders/ is looked up in the working directory first, then in the source
// tree recorded at build time.
fs::path findResourceRoot() {
    for (const fs::path& candidate : {fs::current_path(), fs::path(CAFE_RESOURCE_DIR)}) {
        if (fs::exists(candidate / "shaders" / "scene.vert")) return candidate;
    }
    throw std::runtime_error("Cannot find the shaders/ folder. Run the program from the project root.");
}

void printControls() {
    std::cout << "Controls:\n"
                 "  W A S D / Q E        walk / down, up (hold Shift to go faster)\n"
                 "  Left mouse drag      look around (arrow keys too)\n"
                 "  Mouse wheel          zoom (field of view)        R  reset camera\n"
                 "  N                    day <-> night               F  open / close the door\n"
                 "  1 2 3                select sun/moon, globe lamp, pendant spotlights\n"
                 "  + / -                brighter / dimmer (selected light)\n"
                 "  I K J L U O          move the selected light (sun: J L turn, I K raise/lower)\n"
                 "  T                    switch the selected light on / off\n"
                 "  X  shadows on/off    P  screenshot (PNG)    H  help    Esc  quit\n";
}

// ---- RAII helpers for GLFW ------------------------------------------------------
struct GlfwSession {
    GlfwSession() {
        glfwSetErrorCallback([](int code, const char* message) {
            std::cerr << "[glfw] error " << code << ": " << message << '\n';
        });
        if (glfwInit() != GLFW_TRUE) throw std::runtime_error("glfwInit failed");
    }
    ~GlfwSession() { glfwTerminate(); }
    GlfwSession(const GlfwSession&) = delete;
    GlfwSession& operator=(const GlfwSession&) = delete;
};

struct WindowDeleter {
    void operator()(GLFWwindow* window) const { glfwDestroyWindow(window); }
};
using WindowPtr = std::unique_ptr<GLFWwindow, WindowDeleter>;

// ---- Per-window application state (reached from GLFW callbacks) ----------------
struct App {
    Cafe* cafe = nullptr;
    Camera* camera = nullptr;
    bool dragging = false;
    double lastCursorX = 0.0;
    double lastCursorY = 0.0;
    int framebufferWidth = 0;
    int framebufferHeight = 0;
    bool screenshotRequested = false;
    int screenshotCounter = 0;
};

App& appOf(GLFWwindow* window) { return *static_cast<App*>(glfwGetWindowUserPointer(window)); }

bool saveScreenshot(const std::string& path, int width, int height) {
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    stbi_flip_vertically_on_write(1); // GL rows start at the bottom
    const bool ok = stbi_write_png(path.c_str(), width, height, 3, pixels.data(), width * 3) != 0;
    std::cout << (ok ? "Saved " : "FAILED to save ") << path << '\n';
    return ok;
}

// ---- Callbacks ------------------------------------------------------------------
void onFramebufferSize(GLFWwindow* window, int width, int height) {
    App& app = appOf(window);
    app.framebufferWidth = width; // viewport, projection and mirror texture follow next frame
    app.framebufferHeight = height;
}

void onKey(GLFWwindow* window, int key, int /*scancode*/, int action, int /*mods*/) {
    if (action == GLFW_RELEASE) return;
    App& app = appOf(window);
    Cafe& cafe = *app.cafe;
    // Brightness keys auto-repeat while held; every other key acts once per press.
    switch (key) {
    case GLFW_KEY_EQUAL:
    case GLFW_KEY_KP_ADD: cafe.scaleSelectedIntensity(cfg::kIntensityStep); return;
    case GLFW_KEY_MINUS:
    case GLFW_KEY_KP_SUBTRACT: cafe.scaleSelectedIntensity(1.0f / cfg::kIntensityStep); return;
    default: break;
    }
    if (action != GLFW_PRESS) return;
    switch (key) {
    case GLFW_KEY_ESCAPE: glfwSetWindowShouldClose(window, GLFW_TRUE); break;
    case GLFW_KEY_N: cafe.toggleNight(); break;
    case GLFW_KEY_F: cafe.toggleDoor(); break;
    case GLFW_KEY_X: cafe.toggleShadows(); break;
    case GLFW_KEY_T: cafe.toggleSelectedLight(); break;
    case GLFW_KEY_1: cafe.selectLight(LightId::directional); break;
    case GLFW_KEY_2: cafe.selectLight(LightId::point); break;
    case GLFW_KEY_3: cafe.selectLight(LightId::spots); break;
    case GLFW_KEY_R: app.camera->reset(); break;
    case GLFW_KEY_P: app.screenshotRequested = true; break;
    case GLFW_KEY_H: printControls(); break;
    default: break;
    }
}

void onScroll(GLFWwindow* window, double /*xoffset*/, double yoffset) {
    appOf(window).camera->zoom(-static_cast<float>(yoffset) * cfg::kScrollFovStep);
}

void onMouseButton(GLFWwindow* window, int button, int action, int /*mods*/) {
    if (button != GLFW_MOUSE_BUTTON_LEFT) return;
    App& app = appOf(window);
    app.dragging = action == GLFW_PRESS;
    glfwGetCursorPos(window, &app.lastCursorX, &app.lastCursorY);
}

void onCursorPos(GLFWwindow* window, double x, double y) {
    App& app = appOf(window);
    if (!app.dragging) return;
    const auto dx = static_cast<float>(x - app.lastCursorX);
    const auto dy = static_cast<float>(y - app.lastCursorY);
    app.lastCursorX = x;
    app.lastCursorY = y;
    app.camera->look(dx * cfg::kMouseSensitivity, -dy * cfg::kMouseSensitivity);
}

// Held keys: continuous, frame-rate independent camera and light motion.
void processHeldKeys(GLFWwindow* window, Camera& camera, Cafe& cafe, float dt) {
    auto down = [window](int key) { return glfwGetKey(window, key) == GLFW_PRESS; };
    auto axis = [&](int negative, int positive) { return (down(positive) ? 1.0f : 0.0f) - (down(negative) ? 1.0f : 0.0f); };

    const float speed = cfg::kMoveSpeed * (down(GLFW_KEY_LEFT_SHIFT) ? cfg::kFastFactor : 1.0f) * dt;
    const glm::vec3 walk{axis(GLFW_KEY_A, GLFW_KEY_D), axis(GLFW_KEY_Q, GLFW_KEY_E), axis(GLFW_KEY_S, GLFW_KEY_W)};
    if (walk != glm::vec3(0.0f)) camera.move(walk * speed);

    const float turn = cfg::kKeyLookSpeed * dt;
    camera.look(axis(GLFW_KEY_LEFT, GLFW_KEY_RIGHT) * turn, axis(GLFW_KEY_DOWN, GLFW_KEY_UP) * turn);

    const glm::vec3 light{axis(GLFW_KEY_J, GLFW_KEY_L), axis(GLFW_KEY_O, GLFW_KEY_U), axis(GLFW_KEY_K, GLFW_KEY_I)};
    if (light != glm::vec3(0.0f)) cafe.moveSelectedLight(light, dt);
}

void configureGlState() {
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_MULTISAMPLE);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS); // no seams between point-shadow cube faces
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
}

int run(const Options& options) {
    GlfwSession glfw;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
    glfwWindowHint(GLFW_SAMPLES, cfg::kMsaaSamples);

    WindowPtr window(glfwCreateWindow(cfg::kWindowWidth, cfg::kWindowHeight, cfg::kWindowTitle, nullptr, nullptr));
    if (!window) throw std::runtime_error("Cannot create an OpenGL 3.3 core window (driver too old?)");
    glfwMakeContextCurrent(window.get());
    glfwSwapInterval(1); // VSync

    if (gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress)) == 0) {
        throw std::runtime_error("gladLoadGLLoader failed");
    }
    std::cout << "OpenGL " << glGetString(GL_VERSION) << " | " << glGetString(GL_RENDERER) << '\n';
    configureGlState();

    Cafe cafe(findResourceRoot()); // GL resources: destroyed before the window
    Camera camera;
    applyOptions(options, cafe, camera);

    App app;
    app.cafe = &cafe;
    app.camera = &camera;
    glfwGetFramebufferSize(window.get(), &app.framebufferWidth, &app.framebufferHeight);
    glfwSetWindowUserPointer(window.get(), &app);

    // ---- Headless screenshot mode -------------------------------------------
    if (!options.screenshotPath.empty()) {
        cafe.render(camera, app.framebufferWidth, app.framebufferHeight);
        glFinish();
        return saveScreenshot(options.screenshotPath, app.framebufferWidth, app.framebufferHeight) ? EXIT_SUCCESS
                                                                                                   : EXIT_FAILURE;
    }

    // ---- Interactive mode ---------------------------------------------------
    glfwSetFramebufferSizeCallback(window.get(), onFramebufferSize);
    glfwSetKeyCallback(window.get(), onKey);
    glfwSetScrollCallback(window.get(), onScroll);
    glfwSetMouseButtonCallback(window.get(), onMouseButton);
    glfwSetCursorPosCallback(window.get(), onCursorPos);
    printControls();

    double lastTime = glfwGetTime();
    double fpsTimer = 0.0;
    int fpsFrames = 0;
    while (glfwWindowShouldClose(window.get()) == GLFW_FALSE) {
        const double now = glfwGetTime();
        const double frameTime = now - lastTime;
        const float dt = std::min(static_cast<float>(frameTime), cfg::kMaxFrameDelta);
        lastTime = now;
        glfwPollEvents();

        if (app.framebufferWidth <= 0 || app.framebufferHeight <= 0) { // minimised
            glfwWaitEvents();
            lastTime = glfwGetTime();
            continue;
        }

        processHeldKeys(window.get(), camera, cafe, dt);
        cafe.update(dt);
        cafe.render(camera, app.framebufferWidth, app.framebufferHeight);

        if (app.screenshotRequested) {
            app.screenshotRequested = false;
            saveScreenshot("screenshot_" + std::to_string(++app.screenshotCounter) + ".png", app.framebufferWidth,
                           app.framebufferHeight);
        }
        glfwSwapBuffers(window.get());

        ++fpsFrames;
        fpsTimer += frameTime;
        if (fpsTimer >= 0.5) {
            std::ostringstream title;
            title << cfg::kWindowTitle << " | " << static_cast<int>(fpsFrames / fpsTimer + 0.5) << " FPS | "
                  << cafe.statusText();
            glfwSetWindowTitle(window.get(), title.str().c_str());
            fpsTimer = 0.0;
            fpsFrames = 0;
        }
    }
    return EXIT_SUCCESS;
}

} // namespace

int main(int argc, char** argv) {
    try {
        return run(parseOptions(argc, argv));
    } catch (const std::exception& error) {
        std::cerr << "Fatal: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
