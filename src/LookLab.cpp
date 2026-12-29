#include "LookLab.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <glad/glad.h>
#endif
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <vector>

#include "FilmFinish.h"
#include "LiveHero.h"
#include "Logger.h"

namespace {

struct Target {
  GLuint fbo = 0, color = 0, depth = 0, tex = 0;
};

// A multisampled colour + depth/stencil target (the lab's mainRT, 4x).
Target multisampled(int w, int h) {
  Target t;
  glGenRenderbuffers(1, &t.color);
  glBindRenderbuffer(GL_RENDERBUFFER, t.color);
  glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA8, w, h);
  glGenRenderbuffers(1, &t.depth);
  glBindRenderbuffer(GL_RENDERBUFFER, t.depth);
  glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_DEPTH24_STENCIL8, w,
                                   h);
  glGenFramebuffers(1, &t.fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                            GL_RENDERBUFFER, t.color);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                            GL_RENDERBUFFER, t.depth);
  return t;
}

Target textured(int w, int h) {
  Target t;
  glGenTextures(1, &t.tex);
  glBindTexture(GL_TEXTURE_2D, t.tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glGenFramebuffers(1, &t.fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                         t.tex, 0);
  return t;
}

bool savePng(GLuint fbo, int w, int h, const std::string &path) {
  std::vector<unsigned char> px(static_cast<size_t>(w) * h * 4);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
  SDL_Surface *s =
      SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ABGR8888);
  if (!s)
    return false;
  for (int y = 0; y < h; y++) {
    std::memcpy(static_cast<unsigned char *>(s->pixels) + y * s->pitch,
                &px[static_cast<size_t>(h - 1 - y) * w * 4],
                static_cast<size_t>(w) * 4);
  }
  std::filesystem::path p(path);
  if (p.has_parent_path())
    std::filesystem::create_directories(p.parent_path());
  const bool ok = IMG_SavePNG(s, path.c_str()) == 0;
  SDL_FreeSurface(s);
  return ok;
}

} // namespace

int LookLab::run(SDL_Window *window, const Options &o) {
  LiveHeroes heroes;
  FilmFinish film;
  const float heroH = heroes.heightOf(o.hero);
  if (heroH <= 0.0f) {
    Logger::error("LookLab: no live art for " + o.hero);
    return 1;
  }
  std::string clip = o.clip;
  int frames = heroes.framesOf(o.hero, clip);
  if (frames <= 0) {
    Logger::error("LookLab: " + o.hero + " has no clip " + clip);
    return 1;
  }
  const int W = o.width, H = o.height;
  Target shot = multisampled(W, H);
  Target scene = textured(W, H); // the shot, resolved (the film's input)
  Target out = textured(W, H);   // after the film
  LiveHeroes::panelOpen() = o.panel;
  float frameSlider = o.frame, yaw = o.yawDeg;
  bool play = false;
  const auto start = std::chrono::steady_clock::now();
  auto last = start;
  float playT = 0.0f;

  for (int n = 0;; n++) {
    SDL_Event e;
    bool quit = false;
    while (SDL_PollEvent(&e)) {
      ImGui_ImplSDL2_ProcessEvent(&e);
      if (e.type == SDL_QUIT)
        quit = true;
      if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE)
        quit = true;
      if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_F3)
        LiveHeroes::panelOpen() = !LiveHeroes::panelOpen();
    }
    if (quit)
      break;
    const auto now = std::chrono::steady_clock::now();
    const float seconds = std::chrono::duration<float>(now - start).count();
    const float dt =
        std::min(0.1f, std::chrono::duration<float>(now - last).count());
    last = now;
    if (play) {
      playT += dt;
      frameSlider = std::fmod(playT * 30.0f, static_cast<float>(frames)) /
                    static_cast<float>(frames);
    }

    // 1. The shot (the lab's mainRT), cleared to the room's colour.
    glBindFramebuffer(GL_FRAMEBUFFER, shot.fbo);
    glViewport(0, 0, W, H);
    glDisable(GL_SCISSOR_TEST);
    const bool room = LiveHeroes::techniques().room;
    if (room) {
      glClearColor(0x0d / 255.0f, 0x1a / 255.0f, 0x1c / 255.0f, 1.0f);
    } else {
      glClearColor(0x2a / 255.0f, 0x3a / 255.0f, 0x3e / 255.0f, 1.0f);
    }
    glDepthMask(GL_TRUE);
#ifdef __EMSCRIPTEN__
    glClearDepthf(1.0f);
#else
    glClearDepth(1.0);
#endif
    glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    const LiveHeroes::View view =
        LiveHeroes::labCamera(heroH, static_cast<float>(W) / H);
    heroes.drawLab(o.hero, clip, frameSlider * static_cast<float>(frames - 1),
                   yaw, view, LiveHeroes::labLight(), true);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, shot.fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, scene.fbo);
    glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    // 2. The film finish.
    glBindFramebuffer(GL_FRAMEBUFFER, out.fbo);
    glViewport(0, 0, W, H);
    if (LiveHeroes::techniques().film) {
      film.apply(scene.tex, W, H, seconds);
    } else {
      glBindFramebuffer(GL_READ_FRAMEBUFFER, scene.fbo);
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, out.fbo);
      glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT,
                        GL_NEAREST);
    }

    if (!o.screenshot.empty() && n == o.screenshotFrame) {
      if (savePng(out.fbo, W, H, o.screenshot)) {
        Logger::info("LookLab: saved " + o.screenshot);
      } else {
        Logger::error("LookLab: could not save " + o.screenshot);
      }
      if (o.quitAfterShot)
        break;
    }

    // 3. To the window, fitted, with the panel.
    int ww = 0, wh = 0;
    SDL_GL_GetDrawableSize(window, &ww, &wh);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, ww, wh);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    const float s =
        std::min(static_cast<float>(ww) / W, static_cast<float>(wh) / H);
    const int dw = static_cast<int>(W * s), dh = static_cast<int>(H * s);
    const int dx = (ww - dw) / 2, dy = (wh - dh) / 2;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, out.fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, W, H, dx, dy, dx + dw, dy + dh, GL_COLOR_BUFFER_BIT,
                      GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();
    LiveHeroes::techniquesPanel();
    if (LiveHeroes::panelOpen()) {
      ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
      ImGui::Begin("Pose", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
      ImGui::SliderFloat("Frame", &frameSlider, 0.0f, 1.0f);
      ImGui::Checkbox("Play", &play);
      ImGui::SliderFloat("Facing", &yaw, -180.0f, 180.0f);
      ImGui::End();
    }
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SDL_GL_SwapWindow(window);
  }
  glDeleteFramebuffers(1, &shot.fbo);
  glDeleteRenderbuffers(1, &shot.color);
  glDeleteRenderbuffers(1, &shot.depth);
  glDeleteFramebuffers(1, &scene.fbo);
  glDeleteTextures(1, &scene.tex);
  glDeleteFramebuffers(1, &out.fbo);
  glDeleteTextures(1, &out.tex);
  return 0;
}
