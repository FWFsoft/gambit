#include "Window.h"

#include <SDL2/SDL.h>
#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <glad/glad.h>
#endif
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>

#include "ShaderCompat.h"

#include <algorithm>
#include <cassert>
#include <stdexcept>

#include "EventBus.h"
#include "config/ScreenConfig.h"
#include "Logger.h"
#include "PadState.h"

namespace {
// Stick / trigger travel as -1..1 (triggers 0..1).
float normalizeAxis(Sint16 raw) {
  return raw < 0 ? raw / 32768.0f : raw / 32767.0f;
}
}  // namespace

Window::Window(const std::string& title, int width, int height, bool highDpi)
    : open(true) {
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) !=
      0) {
    throw std::runtime_error("Failed to initialize SDL: " +
                             std::string(SDL_GetError()));
  }

  // Set OpenGL attributes before creating the window
#ifdef __EMSCRIPTEN__
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
#else
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#endif
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

  sdlWindow = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED,
                               SDL_WINDOWPOS_CENTERED, width, height,
                               SDL_WINDOW_SHOWN | SDL_WINDOW_OPENGL |
                                   (highDpi ? SDL_WINDOW_ALLOW_HIGHDPI : 0));

  if (!sdlWindow) {
    throw std::runtime_error("Failed to create SDL window: " +
                             std::string(SDL_GetError()));
  }

  // Create OpenGL context
  glContext = SDL_GL_CreateContext(sdlWindow);
  if (!glContext) {
    throw std::runtime_error("Failed to create OpenGL context: " +
                             std::string(SDL_GetError()));
  }

  // Enable VSync
  SDL_GL_SetSwapInterval(1);

#ifndef __EMSCRIPTEN__
  // Initialize GLAD (not needed on Emscripten — WebGL provides GL directly)
  if (!gladLoadGLLoader((GLADloadproc)SDL_GL_GetProcAddress)) {
    throw std::runtime_error("Failed to initialize GLAD");
  }
#endif

  updateScale();

  // First of the frame's drawing (the renderers subscribe later): the
  // picture's place, and the bars. Every frame, because ImGui puts back the
  // viewport of the game's own target, which starts at the corner.
  EventBus::instance().subscribe<RenderEvent>([this](const RenderEvent&) {
    glViewport(pixels.x, pixelsBottom, pixels.w, pixels.h);
    if (!bars) return;
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
  });
  // Subscribe to swap buffers event
  EventBus::instance().subscribe<SwapBuffersEvent>(
      [this](const SwapBuffersEvent& e) { SDL_GL_SwapWindow(sdlWindow); });
}

Window::~Window() {
  shutdownImGui();
  if (controller) {
    SDL_GameControllerClose(controller);
    controller = nullptr;
  }
  if (glContext) {
    SDL_GL_DeleteContext(glContext);
  }
  if (sdlWindow) {
    SDL_DestroyWindow(sdlWindow);
  }
  SDL_Quit();
}

SDL_Window* Window::getWindow() const { return sdlWindow; }

void Window::setPosition(int x, int y) {
  SDL_SetWindowPosition(sdlWindow, x, y);
}

void Window::setSize(int width, int height) {
  assert(width > 0 && height > 0);
  SDL_SetWindowSize(sdlWindow, width, height);
  updateScale();
}

void Window::tileSideBySide(int slot, int count) {
  assert(count > 0 && slot >= 0 && slot < count);
  const int display = std::max(0, SDL_GetWindowDisplayIndex(sdlWindow));
  SDL_Rect usable;
  if (SDL_GetDisplayUsableBounds(display, &usable) != 0) {
    Logger::error("No usable display bounds: " + std::string(SDL_GetError()));
    return;
  }
  int top = 0, left = 0, bottom = 0, right = 0;
  SDL_GetWindowBordersSize(sdlWindow, &top, &left, &bottom, &right);
  // Widest 16:9 tile that fits, title bar included.
  const int tileW = usable.w / count;
  int w = tileW - left - right;
  int h = w * Config::Screen::HEIGHT / Config::Screen::WIDTH;
  const int maxH = usable.h - top - bottom;
  if (h > maxH) {
    h = maxH;
    w = h * Config::Screen::WIDTH / Config::Screen::HEIGHT;
  }
  setSize(w, h);
  setPosition(usable.x + slot * tileW + left, usable.y + top);
  Logger::info("Window tiled " + std::to_string(slot + 1) + "/" +
               std::to_string(count) + ": " + std::to_string(w) + "x" +
               std::to_string(h));
}

void Window::updateScale() {
  int w = 0, h = 0;
  SDL_GetWindowSize(sdlWindow, &w, &h);
  int dw = 0, dh = 0;
  SDL_GL_GetDrawableSize(sdlWindow, &dw, &dh);
  if (w <= 0 || h <= 0 || dw <= 0 || dh <= 0) return;  // minimized
  picture = PictureFit::of(w, h);
  if (imguiReady) applyImGuiFit();
  // The world pass draws into the current viewport before ImGui sets it:
  // make it the picture's place in the new drawable size straight away.
  pixels = PictureFit::of(dw, dh);
  bars = pixels.barred(dw, dh);
  pixelsBottom = dh - pixels.y - pixels.h;  // GL counts from below
  glViewport(pixels.x, pixelsBottom, pixels.w, pixels.h);
  ImGui_ImplOpenGL3_SetPictureOrigin(pixels.x, pixelsBottom);
}

void Window::applyImGuiFit() {
  ImGui_ImplSDL2_SetMouseScale(
      static_cast<float>(Config::Screen::WIDTH) / picture.w,
      static_cast<float>(Config::Screen::HEIGHT) / picture.h,
      static_cast<float>(picture.x), static_cast<float>(picture.y));
}

void Window::setFullscreen(bool on) {
  if (on == isFullscreen()) return;
  if (SDL_SetWindowFullscreen(sdlWindow,
                              on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) != 0) {
    Logger::error("Could not change full screen: " +
                  std::string(SDL_GetError()));
    return;
  }
  // Some systems resize later and say so with a window event (pollEvents).
  updateScale();
  Logger::info(std::string("Full screen ") + (on ? "on" : "off"));
}

bool Window::isFullscreen() const {
  return (SDL_GetWindowFlags(sdlWindow) & SDL_WINDOW_FULLSCREEN) != 0;
}

void Window::holdCursor(bool on) {
#ifndef __EMSCRIPTEN__  // a page cannot hold the cursor without hiding it
  if (on == cursorHeld) return;
  cursorHeld = on;
  SDL_SetWindowMouseGrab(sdlWindow, on ? SDL_TRUE : SDL_FALSE);
#else
  (void)on;
#endif
}

bool Window::hasFocus() const {
  return (SDL_GetWindowFlags(sdlWindow) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

void Window::bindController(int index) {
  assert(index >= -1);
  dropController();
  controllerIndex = index;
  controllerEverBound = false;
  refreshController();
}

void Window::dropController() {
  if (!controller) return;
  SDL_GameControllerClose(controller);
  controller = nullptr;
  controllerInstance = -1;
  // Whatever was held on it is released.
  EventBus::instance().publish(ControllerDisconnectedEvent{});
}

void Window::openController(int device) {
  assert(!controller);
  controller = SDL_GameControllerOpen(device);
  if (!controller) {
    Logger::error("Could not open controller: " + std::string(SDL_GetError()));
    return;
  }
  controllerEverBound = true;
  controllerInstance =
      SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller));
  // Player light on pads that have one: 1 for the first client, 2 for the
  // second.
  SDL_GameControllerSetPlayerIndex(controller, controllerIndex);
  const char* name = SDL_GameControllerName(controller);
  Logger::info("Controller " + std::to_string(controllerIndex) +
               " bound: " + std::string(name ? name : "unknown"));
}

void Window::refreshController(int addedDevice) {
  if (controller && !SDL_GameControllerGetAttached(controller)) {
    Logger::info("Controller disconnected");
    dropController();
  }

  if (!controller && controllerIndex >= 0) {
    if (!controllerEverBound) {
      // First bind: the Nth device that SDL recognises as a game controller.
      int seen = 0;
      for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (!SDL_IsGameController(i)) continue;
        if (seen++ != controllerIndex) continue;
        openController(i);
        break;
      }
    } else if (addedDevice >= 0 && SDL_IsGameController(addedDevice)) {
      // We lost ours: take the one that was just plugged in. Counting to
      // the Nth again could pick up the other player's controller.
      openController(addedDevice);
    }
  }

  PadState::bound = controller != nullptr;
  if (!controller) PadState::active = false;

  // Menus are navigated by this client's own controller only, never by
  // whichever one ImGui would find first.
  if (imguiReady) {
    ImGui_ImplSDL2_SetGamepadMode(ImGui_ImplSDL2_GamepadMode_Manual,
                                  controller ? &controller : nullptr,
                                  controller ? 1 : 0);
  }
}

void Window::pollEvents() {
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    // Mouse positions in the game's layout coordinates, whatever size the
    // window is (ImGui and the game both read them from here).
    if (event.type == SDL_MOUSEMOTION) {
      event.motion.x = picture.layoutX(event.motion.x);
      event.motion.y = picture.layoutY(event.motion.y);
      event.motion.xrel = event.motion.xrel * Config::Screen::WIDTH / picture.w;
      event.motion.yrel = event.motion.yrel * Config::Screen::HEIGHT / picture.h;
    } else if (event.type == SDL_MOUSEBUTTONDOWN ||
               event.type == SDL_MOUSEBUTTONUP) {
      event.button.x = picture.layoutX(event.button.x);
      event.button.y = picture.layoutY(event.button.y);
    } else if (event.type == SDL_WINDOWEVENT &&
               event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
      updateScale();
    } else if (event.type == SDL_KEYDOWN &&
               event.key.keysym.sym == SDLK_RETURN &&
               (event.key.keysym.mod & KMOD_ALT) != 0) {
      // Not an Enter for the menu or the game behind it.
      if (!event.key.repeat) {
        EventBus::instance().publish(ToggleFullscreenEvent{});
      }
      continue;
    }

    // Let ImGui handle events first
    ImGui_ImplSDL2_ProcessEvent(&event);

    // Check if ImGui wants to capture this event
    ImGuiIO& io = ImGui::GetIO();
    bool imguiWantsKeyboard = io.WantCaptureKeyboard;

    if (event.type == SDL_QUIT) {
      // Window closed (its X, Alt+F4) or Quit pressed: say so, so a window
      // that vanishes can be told apart from a crash.
      Logger::info("Quit: SDL_QUIT (window closed)");
      open = false;
    } else if (event.type == SDL_KEYDOWN && !event.key.repeat) {
      // Ignore key repeat events (held keys) — InputSystem tracks key state
      // Always allow ESC and I for menu navigation, except that an I typed
      // into a text field (the Settings host address) is a letter.
      bool isMenuKey = (event.key.keysym.sym == SDLK_ESCAPE ||
                        (event.key.keysym.sym == SDLK_i && !io.WantTextInput));

      if (isMenuKey || !imguiWantsKeyboard) {
        EventBus::instance().publish(KeyDownEvent{event.key.keysym.sym});
      }
    } else if (event.type == SDL_KEYUP && !imguiWantsKeyboard) {
      EventBus::instance().publish(KeyUpEvent{event.key.keysym.sym});
    } else if (event.type == SDL_CONTROLLERDEVICEADDED) {
      refreshController(event.cdevice.which);  // device index
    } else if (event.type == SDL_CONTROLLERDEVICEREMOVED) {
      refreshController();
    } else if (event.type == SDL_CONTROLLERBUTTONDOWN ||
               event.type == SDL_CONTROLLERBUTTONUP) {
      if (controller && event.cbutton.which == controllerInstance) {
        EventBus::instance().publish(ControllerButtonEvent{
            event.cbutton.button, event.type == SDL_CONTROLLERBUTTONDOWN});
      }
    } else if (event.type == SDL_CONTROLLERAXISMOTION) {
      if (controller && event.caxis.which == controllerInstance) {
        EventBus::instance().publish(ControllerAxisEvent{
            event.caxis.axis, normalizeAxis(event.caxis.value)});
      }
    } else if (event.type == SDL_MOUSEMOTION) {
      EventBus::instance().publish(
          MouseMoveEvent{event.motion.x, event.motion.y});
    } else if (event.type == SDL_MOUSEBUTTONDOWN) {
      // Clicks on UI (infusion panel, menus) must not fire abilities.
      if (!io.WantCaptureMouse) {
        EventBus::instance().publish(MouseButtonEvent{
            event.button.button, true, event.button.x, event.button.y});
      }
    } else if (event.type == SDL_MOUSEBUTTONUP) {
      // Always deliver releases so a held button can never get stuck.
      EventBus::instance().publish(MouseButtonEvent{
          event.button.button, false, event.button.x, event.button.y});
    }
  }
}

bool Window::isOpen() const { return open; }

void Window::close() { open = false; }

void Window::initImGui() {
  // Setup Dear ImGui context
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();

  // Disable imgui.ini file (we'll handle settings ourselves)
  io.IniFilename = nullptr;

  // Setup Platform/Renderer backends
  ImGui_ImplSDL2_InitForOpenGL(sdlWindow, glContext);
  ImGui_ImplOpenGL3_Init(GAMBIT_GLSL_VERSION_IMGUI);  // Cross-platform GL version

  // Setup Dear ImGui style (dark theme)
  ImGui::StyleColorsDark();

  imguiReady = true;
  applyImGuiFit();
  refreshController();

  Logger::info("ImGui initialized");
}

void Window::shutdownImGui() {
  imguiReady = false;
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplSDL2_Shutdown();
  ImGui::DestroyContext();
}
