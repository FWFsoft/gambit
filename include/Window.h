#pragma once

#include <SDL2/SDL.h>

#include <string>

#include "PictureFit.h"

class Window {
 public:
  // highDpi: draw at the display's full pixel density (Retina). Used for
  // windows smaller than the game's layout size, so the scaled-down
  // picture stays sharp.
  Window(const std::string& title, int width, int height,
         bool highDpi = false);
  ~Window();

  void pollEvents();
  bool isOpen() const;
  void close();

  // Accessor for the SDL window (needed for OpenGL swap)
  SDL_Window* getWindow() const;

  // Initialize/shutdown ImGui (must be called after OpenGL context creation)
  void initImGui();
  void shutdownImGui();

  // Which game controller drives this client: the Nth connected controller
  // (0 = first), or -1 for none (the default). Two clients on one machine
  // bind 0 and 1. Call before initImGui.
  //
  // If the controller is not connected yet it is picked up when it appears.
  // If it is lost later, the client takes the next controller that is
  // plugged in, never one that is already connected: that one may be
  // another client's.
  void bindController(int index);

  // Move the window (screen coordinates), for side-by-side clients.
  void setPosition(int x, int y);

  // Resize the window. The game keeps drawing and reading the mouse at
  // Config::Screen::WIDTH x HEIGHT; the picture is scaled to fit, and keeps
  // its shape (PictureFit.h).
  void setSize(int width, int height);

  // Couch co-op: size this window to one of `count` 16:9 tiles side by
  // side across the desktop's usable area, and put it in tile `slot`.
  void tileSideBySide(int slot, int count);

  // Borderless, at the desktop's resolution. Alt+Enter does the same, and
  // publishes ToggleFullscreenEvent instead so the choice is saved.
  void setFullscreen(bool on);
  bool isFullscreen() const;

  // Keep the cursor inside the window (PictureFit.h, holdsCursor). Cheap to
  // call every frame.
  void holdCursor(bool on);
  bool hasFocus() const;

 private:
  SDL_Window* sdlWindow;
  SDL_GLContext glContext;
  bool open;
  bool imguiReady = false;
  bool cursorHeld = false;
  // Where the picture is in the window, for the mouse.
  PictureFit picture;
  // The same in framebuffer pixels, for drawing.
  PictureFit pixels;
  int pixelsBottom = 0;
  bool bars = false;  // the picture does not fill the window
  void updateScale();
  void applyImGuiFit();
  int controllerIndex = -1;
  bool controllerEverBound = false;
  SDL_GameController* controller = nullptr;
  SDL_JoystickID controllerInstance = -1;

  // Drop the controller if it was unplugged; open one if we have none.
  // addedDevice is the SDL device index of a controller that was just
  // plugged in, or -1.
  void refreshController(int addedDevice = -1);
  void openController(int device);
  void dropController();
};
