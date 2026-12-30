#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "ArenaClient.h"
#include "ArenaDraw.h"
#include "Camera.h"
#include "EffectVisuals.h"
#include "FogOfWar.h"
#include "HeroFx.h"
#include "HeroTutorialClient.h"
#include "LiveHero.h"
#include "MeterLayout.h"
#include "PlayerProfile.h"
#include "PresentationLayer.h"
#include "SpellFx.h"
#include "TerrainGrid.h"

struct CollisionShape;
struct ClientObjective;

class ClientPrediction;
class EffectTracker;
class Texture;
struct ImDrawList;
struct ImVec2;

// Draws the match: everything in the world above the tile layer (ground
// markers, characters, enemies, attack effects, floating numbers) and the
// in-game HUD (ability bar, round / zone / ship status, scoreboard, the
// infusion screen).
//
// All drawing goes through Dear ImGui draw lists; the hero moves in HeroFx
// are drawn by one shader queued into the same lists (SpellFx). render()
// must be called between ImGui::NewFrame() and ImGui::Render().
class ArenaView {
public:
  // Nameplates on or off (the saved setting; UISystem applies it).
  void setNameplates(bool on) { nameplates = on; }
  ArenaView(ArenaClient *arena, ClientPrediction *prediction,
            EffectTracker *effects, Camera *camera);

  // World layer + HUD for the Playing state.
  void render();
  // The match as the server last described it (the main menu reads it to
  // say whether the match you left is still running).
  const ArenaClient *arenaClient() const { return arena; }
  // Closes the suit screen opened with B; false if it wasn't showing. The
  // intermission suit screen is the phase itself and isn't closed by this.
  bool closeSuitScreen();
  void openSuitScreen() { suitScreenOpen = true; }
  // Whether render() drew the suit screen this frame (B, or intermission at
  // the ship).
  bool suitScreenShowing() const { return suitShownThisFrame; }
  // The quick inventory view behind I: the infusion pack and what is
  // installed, as small squares with hover text. Call after render(). True
  // when the player asked to open the suit to install.
  bool drawPackScreen();

  // The look (docs/design/ART_DIRECTION.md): with a presentation layer the
  // world is drawn into its scene target, actors cast shadows, effects
  // light the ground and bloom, and the HUD is drawn after the resolve.
  void setPresentation(PresentationLayer *layer);
  // The map's set dressing (TiledMap::getProps); must outlive the view.
  void setProps(const std::vector<MapProp> *mapProps) { props = mapProps; }

  // Sprite lookup shared with the character select screen.
  struct CharacterSprite {
    Texture *texture = nullptr;
    int cellW = 0, cellH = 0;
    int directions = 1; // 8 = real turnaround, 1 = concept-art placeholder
  };
  const CharacterSprite *characterSprite(uint32_t characterId);

private:
  ArenaClient *arena;
  ClientPrediction *prediction;
  EffectTracker *effects;
  EffectVisuals effectFx; // how effects look (EffectVisuals.h)
  // Volgore's ultimate, time left (ms): pressed, or saving him from death.
  static float volgoreUltMs(const PlayerState& state) {
    if (state.characterId != Arena::CharacterId::Volgore) return 0.0f;
    if (state.kitY > 0.0f) return state.kitY;
    return (state.kitMode & Arena::Tuning::VOLGORE_INTO_RED_BIT) ? state.kitX
                                                                 : 0.0f;
  }
  // Heroes drawn live in 3D where they have a model (LiveHero.h).
  LiveHeroes liveHeroes;
  Camera *camera;
  PresentationLayer *presentation = nullptr; // not owned; may be null

  // Pools of light on the ground for this frame: players, enemies, effects,
  // telegraphs. Called by the presentation layer before the floor is drawn.
  void collectLights(std::vector<PresentationLayer::LightPool> &out) const;

  struct EnemySprite {
    Texture *texture = nullptr;
    int cellW = 0, cellH = 0;
    int idleFrames = 1, runFrames = 1, dieFrames = 1;
  };
  struct FxSprite {
    Texture *texture = nullptr;
    int cellW = 0, cellH = 0;
    int frames = 1;
  };

  // Baked, fully animated sheets from tools/sprite_forge. When a character
  // or enemy has one it replaces the placeholder sprite.
  // Where a carried thing sits in one frame: pixels from the feet, its
  // roll, and whether it is in front of the carrier (see sprite_forge).
  struct ActorSocket {
    float x = 0.0f, y = 0.0f, rollDeg = 0.0f;
    bool front = true;
  };
  // Where a hero's shoulders are in one frame (shoulders.txt, written by
  // tools/sprite_forge/shoulders.py): sheet pixels from the feet, which way
  // the chest faces in 16ths of a turn, and its lean in radians.
  struct ShoulderPoint {
    float x = 0.0f, y = 0.0f;
    int turn = 0;
    float roll = 0.0f;
  };
  struct ActorAnim {
    int start = 0, frames = 1, fps = 10;
    bool loop = true;
    std::vector<ActorSocket> sockets; // direction * frames + frame, or empty
    std::vector<ShoulderPoint> shoulders; // the same, for worn pieces
    std::vector<PunchFx::Cell> fists;     // the same, for punch trails
  };
  struct ActorSheet {
    Texture *texture = nullptr;
    // A sheet too big for one texture goes on over pages of `pageRows` rows:
    // Name.png is page 0, then Name.1.png, Name.2.png ... ("pages" line).
    std::vector<Texture *> pages; // pages 1.. (page 0 is `texture`)
    int pageRows = 0, pageCount = 1;
    int cellW = 0, cellH = 0, pivotX = 0, pivotY = 0, columns = 1;
    float scale = 1.0f; // drawn this much larger (chunkier art pixels)
    std::unordered_map<std::string, ActorAnim> anims;
    float shoulderWidth = 0.0f; // world units, 0 if not in shoulders.txt
    // Hero sheets load on first use (loadHeroSheets): most of the ~1 GB of
    // actor art belongs to heroes, and a match uses at most four of them.
    std::string path;
    bool smooth = false;
    std::string hero;    // owning hero for lazy sheets, "" if loaded eagerly
    bool failed = false; // texture would not load; don't retry every frame
    // Drawn from its live 3D model (LiveHero.h): no sheet texture is
    // loaded, the anims above only time the clips.
    bool live = false;
    std::string name;
    const ActorAnim *find(const std::string &name) const {
      auto it = anims.find(name);
      return it == anims.end() ? nullptr : &it->second;
    }
  };
  // Mutable: actorFor() loads a hero's sheets the first time one is asked for.
  mutable std::unordered_map<std::string, ActorSheet> actorSheets;
  const ActorSheet *actorFor(const std::string &name) const;
  void loadHeroSheets(const std::string &hero) const;
  static bool loadSheetTexture(ActorSheet &sheet);
  // Valthor's relic: worn by him, thrown onto the ally he makes Regent, and
  // back on him the moment that ends. One per Valthor, by his player id.
  struct RelicView {
    uint32_t wearer = 0;  // whose shoulders it is on, or flying to
    uint32_t from = 0;    // whose it left
    float since = -10.0f; // when it left them
  };
  std::unordered_map<uint32_t, RelicView> relicViews;
  // Each hero's shoulders as last drawn, in screen pixels from the feet.
  struct ShoulderSpot {
    float x = 0.0f, y = -58.0f;
    float scale = 1.0f;
  };
  std::unordered_map<uint32_t, ShoulderSpot> shoulderSpots;
  void loadShoulders();
  void updateRelics();
  float relicFlight(const RelicView &relic) const; // 0..1, 1 once it is on
  void drawRelic(ImDrawList *dl, ImVec2 at, int turn, float roll, float scale,
                 ImU32 tint, ImU32 light);
  void drawWornRelic(ImDrawList *dl, uint32_t playerId, const ActorSheet &body,
                     const ActorAnim &clip, int direction, float elapsed,
                     ImVec2 feet, ImU32 tint, ImU32 light);
  void drawRelicsInFlight(ImDrawList *dl);
  // Nyx: when each Nyx last changed form (to time her drop and lift), which
  // way she faced when she set the CRT down, and where her swarm is drawn
  // (eased toward the server's position between state updates).
  struct NyxView {
    uint8_t form = 0;
    float formSince = 0.0f;
    int crtDirection = 0;
    float swarmX = 0.0f, swarmY = 0.0f;
    float lastSeconds = 0.0f;
    bool seen = false;
  };
  std::unordered_map<uint32_t, NyxView> nyxViews;
  void updateNyxView(const PlayerState &state);
  void drawNyxSwarm(ImDrawList *dl, const PlayerState &state);
  // Kade's mirrors: a person-high pane standing where he set it, its glass
  // turned to the mirror it is joined to.
  void drawKadeMirror(ImDrawList *dl, const ArenaClient::Zone &zone);
  // The barriers between each Kade's mirrors (oldest to newest).
  void drawKadeBarriers(ImDrawList *dl);
  // Refraction Wall held: the mirror as a blue hologram where it is pinned,
  // turned the way the cursor says.
  void drawKadeHolograms(ImDrawList *dl);
  // Kade's mirror (if any) standing at this point.
  bool isKadeMirrorAt(float x, float y) const;
  void drawNyxCrt(ImDrawList *dl, const PlayerState &state);
  // Gravon: when the host last fell or rose (to play the fall, the fading
  // body and the rise), where he fell and which way he faced.
  struct GravonView {
    uint8_t form = 0;
    float formSince = -100.0f;
    float riseAt = -100.0f;
    float sheatheAt = -100.0f; // the blade went back on his back
    bool drawn = false;
    float fallX = 0.0f, fallY = 0.0f;
    int fallDirection = 0;
    bool seen = false;
  };
  std::unordered_map<uint32_t, GravonView> gravonViews;
  // Wade: which held state (on the canvas, on the stool, in the guard) the
  // server says he is in, and since when, to play its clip through once and
  // hold the last frame.
  struct WadeView {
    uint8_t held = 0; // one of the WADE_*_BIT held bits, or 0
    float since = -100.0f;
    // His last two punches, newest first: the one before plays out behind the
    // next one.
    struct Thrown {
      HeroFx::PunchPose pose;
      float contactAt = -100.0f; // on his action clock
      uint32_t cast = 0;
      bool any = false;
    };
    Thrown thrown[2];
    float stepX = 0.0f, stepY = 0.0f; // where his Step set off
  };
  std::unordered_map<uint32_t, WadeView> wadeViews;
  // Mina: where each ball has been (the trail) and what it was doing last
  // frame, for the moments: her foot on it, a head, a Perfect.
  struct MinaBallView {
    struct Point {
      float x, y, lift, at;
    };
    std::deque<Point> trail;
    float lift = 0.0f; // drawn height, eased so it never snaps
    bool stopped = false;
    float stoppedAt = -100.0f;
    // The timing ring: the lob it follows, and when that landed (-1: not yet).
    float lobMs = 0.0f, arc = -1.0f, landedAt = -1.0f;
  };
  struct MinaView {
    MinaBallView ball, big;
    uint32_t castCount = 0;
    float contactAt = -1.0f; // when her foot meets the ball; -1: none due
    bool perfect = false;    // that Kick, and the last one's moment
  };
  std::unordered_map<uint32_t, MinaView> minaViews;
  // Judas: which way the cut in hand will go, and when he last released one.
  struct JudasView {
    uint32_t castCount = 0;
    uint8_t mode = 0; // last frame's kitMode and kitMeter
    uint8_t meter = 0;
    float dirX = 0.0f, dirY = 0.0f;
    float drawAt = -100.0f;
  };
  std::unordered_map<uint32_t, JudasView> judasViews;
  void updateGravonView(const PlayerState &state);
  // The blade alone: stuck in the floor (direction < 0) or on a carrier's
  // back facing `direction`.
  void drawGravonBlade(ImDrawList *dl, const ArenaClient::PlayerView &view,
                       ImVec2 feet, int direction);
  void drawGravonFallen(ImDrawList *dl, const PlayerState &state);
  // Remembered per entity so a clip plays from its start and stopped
  // characters keep facing where they last looked.
  struct AnimState {
    std::string clip;
    float startSeconds = 0.0f;
    // Where in the clip it began, and how fast it plays (Wade's punches).
    float from = 0.0f, rate = 1.0f;
    // Wade's punches: seconds from the press to the fist landing, and when
    // the key landed by the wall clock.
    float windup = 0.0f, startedAt = 0.0f;
    float contactAt = 0.0f;  // the contact frame's time in the clip, seconds
    uint32_t castCount = 0;
    int direction = 0;
    // Players: the way they last faced (walking, or the cursor while
    // casting). Starts facing south, toward the camera.
    float faceX = 0.0f, faceY = 1.0f;
  };
  std::unordered_map<uint32_t, AnimState> playerAnim;

  // Ability effects drawn by a shader (HeroFx.cpp over SpellFx).
  std::unique_ptr<SpellFx> spells;
  void flushSpells(ImDrawList *dl);
  void loadFists();
  // Whoever is throwing a punch this frame; filled as the bodies are drawn.
  std::unordered_map<uint32_t, HeroFx::PunchPose> punchPoses;
  // Hits drawn this frame, per puncher and whether it is their latest punch.
  std::map<std::pair<uint32_t, float>, int> burstsShown;  // by punch
  // Where each enemy's Worn Down pips were drawn last frame (zoomed screen),
  // and how many the local Wade's Liver Shot has pulled off its head so far.
  struct WornPips {
    float x[8] = {};
    float y = 0.0f;
    int count = 0;
  };
  std::unordered_map<uint32_t, WornPips> wornPips;
  mutable uint32_t liverTarget = 0;
  mutable int liverTaken = 0;
  mutable float liverTakenAt = -1.0f;
  bool punchPose(const ArenaClient::PlayerView &view, const ActorSheet &body,
                 const ActorAnim &clip, int direction, float elapsed,
                 ImVec2 feet, HeroFx::PunchPose &pose) const;
  // Wade's effects around drawing his body, and what is left of his moments.
  void drawWadeStates(ImDrawList *dl, const ArenaClient::PlayerView &view,
                      const ActorSheet &body, const ActorAnim &clip,
                      float elapsed, ImVec2 feet, bool front);
  void drawWadeGhosts(ImDrawList *dl, const ArenaClient::PlayerView &view,
                      const ActorSheet &body, const ActorAnim &clip,
                      float elapsed, ImVec2 feet);
  void drawWadeFloor(ImDrawList *dl);
  // The impact frame's flat floor (ImpactFrame.h).
  void drawImpactFloor(ImDrawList *dl);
  // Bodies an effect covered, drawn again faintly on top (LookConfig).
  void drawCoveredBodies(ImDrawList *dl, size_t coverStart);
  // Your own effects at full strength, everyone else's dimmer (Clarity).
  float fxAlpha(uint32_t ownerId) const;
  // False if this is not one of his, or it keeps the stock look.
  bool drawWadeEffect(ImDrawList *dl, const ArenaClient::Fx &f);
  // Mina's moments (HeroFx::minaFloor, minaAir), and the Big One's dark and
  // flash over everything but the effects.
  HeroFx::MinaShot minaShot(const ArenaClient::Fx &f) const;
  void drawMinaMoments(ImDrawList *dl, bool floor);
  void drawMinaDark(ImDrawList *dl);
  void drawVolgoreMoments(ImDrawList* dl, bool floor);
  HeroFx::VolgoreShot volgoreShot(const ArenaClient::Fx& f) const;
  float minaDarkness = 0.0f;               // this frame, 0..1
  std::vector<LiveHeroes::Draw> minaFlips; // drawn this frame, mid-backflip
  std::vector<LiveHeroes::Draw> minaRuns;  // drawn this frame, in Penalty
  // Valthor's Hand Below: when it rose and last struck, and whom.
  struct HandView {
    float since = 0.0f;
    float blowAt = -100.0f;
    float blowX = 0.0f, blowY = 0.0f, blowGrown = 0.0f;
  };
  std::unordered_map<uint32_t, HandView> handViews;
  void updateHands();
  // The server's stock tether, burst and ring for a blow the Hand now shows.
  bool shownByHand(const ArenaClient::Fx &f) const;
  // The local player's hitstop last frame: a rise means a hit just landed.
  float lastLocalHitStopMs = 0.0f;
  std::unordered_map<uint32_t, AnimState> enemyAnim;
  // When each enemy's current taunt began (ImGui time), for the word's pop.
  std::unordered_map<uint32_t, double> tauntSince;
  // Where each carrier's hands were last drawn, so a grappled foe can be
  // pinned to them (and drawn in front of or behind the carrier).
  struct CarryPoint {
    float worldX = 0.0f, worldY = 0.0f;
    float screenX = 0.0f, screenY = 0.0f;
    float rollDeg = 0.0f;
    bool front = true, faceLeft = false;
    float seenAt = -1.0f;
  };
  std::unordered_map<uint32_t, CarryPoint> carryPoints;
  const CarryPoint *carrierNear(float x, float y) const;
  static int actorFrameIndex(const ActorAnim &anim, float elapsed, bool hold,
                             int forcedFrame);
  // Mina's C4 ball (or the Big One) centred on `centre`, `radius` across
  // half its width, from her real models (the MinaBombs sheet). It rolls
  // along (dx, dy) by `elapsed` seconds, or sits still when elapsed < 0.
  void drawMinaBomb(ImDrawList *dl, ImVec2 centre, float radius, bool big,
                    float dx, float dy, float elapsed);
  void drawThrownChain(ImDrawList *dl, ImVec2 origin, float angle, float radius,
                       float fade);
  void drawMoltenShockwave(ImDrawList *dl, ImVec2 origin, float dirX,
                           float dirY, float length, float halfWidth, float t,
                           uint32_t seed);
  void drawActorFrame(ImDrawList *dl, const ActorSheet &sheet,
                      const ActorAnim &anim, int direction, float elapsed,
                      ImVec2 feet, float scale, unsigned int tint,
                      bool hold = true, int forcedFrame = -1,
                      float rotation = 0.0f, bool castShadow = false,
                      unsigned int light = 0, unsigned int outline = 0,
                      float yawDeg = NAN);

  // Fog of war (FogOfWar.h): shared crew sight. The model is rebuilt each
  // frame; drawFog lays it over the finished world.
  std::unique_ptr<FogOfWar> fog;
  unsigned int fogTexture = 0;
  bool fogEnabled = true; // F3 turns it off, for comparisons
  bool fogWasInLobby = false;
  void collectSight(std::vector<FogOfWar::Source> &out) const;
  void updateFog();
  void drawFog(ImDrawList *dl);
  // Whether something standing here is drawn (always true with fog off).
  // `reach` is the thing's size: an attack is shown as soon as any of it
  // enters sight, so nothing that can hurt you lands unannounced.
  bool inSight(float worldX, float worldY, float reach = 0.0f) const;
  // Things that do not move (pickups) stay drawn where the crew has been.
  bool wasSeen(float worldX, float worldY) const;

  bool manifestLoaded = false;
  std::unordered_map<std::string, CharacterSprite> characterSprites;
  std::unordered_map<std::string, EnemySprite> enemySprites;
  std::unordered_map<std::string, FxSprite> fxSprites;
  Texture *shipTexture = nullptr;

  // The crash intro (ArenaIntro.cpp), drawn for MatchPhase::Intro: a shot
  // of the planet from space, the burning ship falling into it, black, then
  // the world fades in as the crew gets up from the wreck.
  float introClock = -1.0f;   // seconds; smooth, follows the server's
  float introGetUp = -1.0f;   // 0 (down) to 1 (standing); -1 outside it
  float introSkipHeld = 0.0f; // seconds the skip key has been held
  bool introSkipSent = false;
  unsigned int introGlowTexture = 0;
  bool renderIntro(float dt); // true while the intro owns the frame
  // The dungeon exit (ArenaEnding.cpp): the b-roll that owns the frame after
  // a won run, the ring where the crew leaves, and its minimap marker.
  bool renderEnding();
  void drawExit(ImDrawList *dl);
  void drawExitOnMinimap(ImDrawList *dl);
  void resolveSceneFirst(ImDrawList *dl);
  void drawIntroSpace(ImDrawList *dl, float elapsed);
  void drawIntroSkip(ImDrawList *dl, float elapsed, float dt);
  unsigned int introGlow();

  // HUD state
  int selectedGenus = 0; // infusion item picked in the suit screen
  int selectedPart = 0;  // (genus 0 = none)
  int selectedGrade = 1; // Arena::GRADE_*
  // An Exalted slot waiting for the player to confirm Ascension: the node
  // (Arena::CORE_NODE for the core; -1 = none) and the item.
  int pendingAscendNode = -1;
  int pendingAscendGenus = 0, pendingAscendPart = 0;
  bool openAscendPopup = false;
  // Each player's Ascendant genus last frame (for the banner when one
  // ascends), and the local player's own Ascension flash.
  std::unordered_map<uint32_t, uint8_t> knownAscended;
  float ascendFlashUntil = 0.0f;
  Arena::Genus ascendFlashGenus = Arena::Genus::None;
  void trackAscensions();
  bool suitScreenOpen = false; // toggled with B outside intermission
  // The combat log (L): every hit on a hero, heal and down, scrollable.
  bool combatLogOpen = false;
  bool logOnlyMe = true;
  bool logHeals = false;
  void drawCombatLog();
  void drawDeathRecap(float top);
  // A crewmate's death recap, opened from their dead crew frame.
  uint32_t recapHeroId = 0;
  void drawRecapPanel();
  std::string logLineText(const ArenaClient::LogLine &line) const;
  bool suitShownThisFrame = false;
  // The ship's tier last frame, and until when the suit screen stands aside
  // to show a freshly upgraded ship.
  int lastShipTier = 0;
  float shipRevealUntil = 0.0f;
  // The local player just picked up an infusion: a ring of its genus.
  float pickupFlashUntil = 0.0f;
  float lastPickupBanner = -100.0f;
  Arena::Genus pickupFlashGenus = Arena::Genus::None;
  void onLocalPickup(uint32_t itemId);
  bool effectLab = false; // F12: number keys drive effect verbs
  void drawEffectLabPanel();
  void drawTrainingMeter();
  // What a hero's tutorial lights up this frame (HeroTutorialClient.h).
  HeroTutorial::Spots tutorialSpots;
  void drawTrainingDummy(ImDrawList *dl, const ArenaClient::EnemyView &view,
                         ImVec2 feet, ImU32 hoverLight, ImU32 targetRim);

public:
  // --training: a plain room. The damage meter and dummy guide show; the
  // wreck, the ship ring, fog, scenery, the round bar, scoreboard and
  // minimap do not.
  static bool trainingRoom;

public:
  // Call every frame of the title; after the press, render() carries on.
  void preload();

private:
  float timeSeconds = 0.0f;

  void loadManifest();
  // First boot: the title loads the match's sprites while it is up, so the
  // press rolls into the crash, and the crash into play, without a stop.
  bool preloading = false;
  const EnemySprite *enemySprite(Arena::EnemyKind kind);

  // World
  void renderWorld(ImDrawList *dl);
  void drawGround(ImDrawList *dl);
  void drawCoreAim(ImDrawList *dl);
  // Classic controls on the ground: where a click sent you (green: move,
  // red: attack) and a ring under the enemy you are attacking.
  void drawOrders(ImDrawList *dl);
  // A cursor reticle while A waits for the click that aims an attack-move.
  void drawAttackMoveCursor(ImDrawList *dl);
  // The cursor over an enemy: a sword, tip on the hotspot.
  static void drawSwordCursor(ImDrawList *dl, ImVec2 tip);
  uint32_t lastClickSerial = 0;
  float clickShownAt = -10.0f;
  void drawEntities(ImDrawList *dl);
  void drawAir(ImDrawList *dl);
  void drawOverhead(ImDrawList *dl);
  void drawPlayer(ImDrawList *dl, const ArenaClient::PlayerView &view,
                  float worldX, float worldY, bool isLocal);
  void drawEnemy(ImDrawList *dl, const ArenaClient::EnemyView &view);
  void drawPickup(ImDrawList *dl, uint32_t itemId, float worldX, float worldY);
  void drawShip(ImDrawList *dl);
  // Between rounds, with enough banked scrap for the ship's next tier.
  bool canUpgradeShip() const;
  // "Inside for the night" at the ship's current tier.
  float shipSafeRadius() const;
  void drawShipWreckage(ImDrawList *dl, ImVec2 centre, float damage, int tier,
                        bool smoke);
  void drawRoofTurrets(ImDrawList *dl, ImVec2 anchor, int tier, ImU32 tint);
  // A derelict turret objective: the roof turret's own sprites, broken. The
  // gun slumps on its mount, barrel tipped down, smoking and sparking; once
  // repaired the gun is up on the ship's roof and only the empty mount is
  // left. False if the turret sprites are missing (the caller draws a
  // stand-in).
  bool drawDerelictTurret(ImDrawList *dl, ImVec2 foot, bool repaired,
                          uint32_t salt);
  // The baked salvage pile (tools/sprite_forge/actors/scrap.py); false if
  // the sheet is missing.
  bool scrapSprite(const ActorSheet **sheet, const ActorAnim **idle);
  // ---- The planet's scenery (ArenaWorld.cpp) -----------------------------
  // Set dressing from the map's Props layer (not owned; may be null).
  const std::vector<MapProp> *props = nullptr;
  // Beyond this a place's beacon is not seen (world pixels from the hero).
  static constexpr float BEACON_RANGE = 2600.0f;
  int tourStop = -1; // N: the last scenery stop the camera jumped to
  void footprintBox(float x, float y, float alongX, float alongY, float angle,
                    ImVec2 out[4]) const;
  void footprintRound(float x, float y, float radius, int n, ImVec2 *out,
                      float jitter = 0.0f, uint32_t seed = 0) const;
  Arena::Genus regionGenusAt(float x, float y) const;
  // Draws the art in an asset slot if it exists; false = draw a placeholder.
  bool drawSlotArt(ImDrawList *dl, const std::string &slot, float x, float y,
                   int variant, float scale);
  void drawProp(ImDrawList *dl, const MapProp &prop, uint32_t index);
  void drawFlora(ImDrawList *dl, const MapProp &prop, Arena::Genus genus,
                 uint32_t seed);
  // Biome dressing placeholders (trees, cacti, reeds...); false if `prop`
  // is not a vegetation kind.
  bool drawVegetation(ImDrawList *dl, const MapProp &prop, uint32_t seed);
  void drawCityBlock(ImDrawList *dl, const MapProp &prop, uint32_t seed);
  bool drawCityArt(ImDrawList *dl, const MapProp &prop, uint32_t seed);
  // Alpha for a tall thing covering the screen box (left..right, top..bottom)
  // whose front edge is at world y `frontY`: 0.28 (a ghost) if any hero
  // stands behind it, else 1. Heroes must never vanish (Clarity).
  float ghostAlpha(float left, float right, float top, float bottom,
                   float frontY) const;
  void drawLandmark(ImDrawList *dl, const MapProp &prop, uint32_t seed);
  // Instance 0's set pieces (docs/design/INSTANCE0_NARRATIVE.md): burn
  // barrels, hull plates, scrap heaps... False if `prop` is none of them.
  bool drawSetPiece(ImDrawList *dl, const MapProp &prop, uint32_t seed);
  // LookStudy "rooms" (RoomsStudy.cpp): walls, arches, steps and dressing.
  static bool roomsOn();
  struct RoomLight {
    float x, y, radius;
    ArenaDraw::Rgb colour;
    float strength;
  };
  std::vector<RoomLight> roomLights;
  void lightRooms();
  ArenaDraw::Rgb roomLight(float x, float y) const;
  int roomParts(const MapProp &prop) const;
  float roomDepth(const MapProp &prop, int part) const;
  bool drawRoomPiece(ImDrawList *dl, const MapProp &prop, uint32_t seed,
                     int part);
  // The light a place casts on what the crew can see: the map's "ambient"
  // props (Instance 0's segments) blended at (x, y). Writes the colour and
  // a strength scale; false where no ambient prop reaches (the planet).
  bool ambientAt(float x, float y, ArenaDraw::Rgb &colour,
                 float &strength) const;
  void drawObjectiveSite(ImDrawList *dl, const ClientObjective &objective,
                         uint32_t id);
  // A shut instance door (CollisionSystem "door<n>"): slate posts, a barred
  // field of light between them, and, for the pylon door, one pip a pylon
  // still standing (what opens it).
  void drawDoor(ImDrawList *dl, const CollisionShape &door, int index);
  void drawDistant(ImDrawList *dl);
  void sceneryLights(
      const std::function<void(float, float, float, ArenaDraw::Rgb, float)>
          &add) const;

  // A terrain rock: an inked block standing on its footprint.
  void drawRock(ImDrawList *dl, const CollisionShape &rock, bool inReach,
                bool bonding);

  // HUD
  void renderHud();
  void drawMomentBars();
  void drawAbilityBar();
  // Twelve-slot heroes: the compact, centre-gathered HUD.
  void drawCompactHud();
  // Nameplates: health bars and names over heads (a setting, off by
  // default; Z toggles it). Effect icons never show over heads.
  bool nameplates = false;
  bool overheadDetail = false; // this frame: nameplates on
  // The selected target (#89 D1): name, health, and every effect on it
  // with its stacks and a clock running down.
  void drawTargetPlate();
  void drawPlateAggro(ImDrawList *dl, uint32_t enemyId, ImVec2 at, float width);
  // Longest time left seen for each effect on the plate's target: the
  // clock's full turn (an effect can outlast its base duration).
  uint32_t plateTargetId = 0;
  bool plateTargetIsEnemy = true;
  std::unordered_map<uint8_t, float> plateEffectMs;
  void drawStatusBar();
  void drawScrapTracker();
  void drawInstanceBar(); // an instance run (INSTANCE_0.md)
  void drawScoreboard(bool expanded);
  // Live meters under the scoreboard (MeterBook.h). Each window shows one
  // stat for one segment; its header switches both, and hovering a hero's
  // bar lists the sources behind the number.
  void drawMeters();
  struct MeterWindow {
    uint32_t id = 0; // stable across closes (ImGui ids, popups)
    Meters::Stat stat = Meters::Stat::Damage;
    Meters::Segment segment = Meters::Segment::Current;
    bool collapsed = false; // header only
    bool locked = true;     // unlocked: drag to move, grip to resize
    bool docked = true;     // stacked under the scoreboard (never moved)
    bool place = false;     // put it at x, y, w, h next frame
    float x = 0.0f, y = 0.0f;
    float w = 220.0f;
    float h = 0.0f; // 0: as tall as its rows
  };
  std::vector<MeterWindow> meterWindows = {
      {1, Meters::Stat::Damage, Meters::Segment::Current},
      {2, Meters::Stat::Healing, Meters::Segment::Current}};
  uint32_t nextMeterWindowId = 3;
  // Keeping the layout between launches, in the player profile
  // (PlayerProfile.h). A store with no path keeps nothing on disk (test and
  // demo runs).
public:
  // Takes the saved layout from the profile (the default stays if it has
  // none) and keeps the profile up to date from now on. `legacyPath`, if
  // given and the profile is new, is the old meter_layout file, imported once.
  void useMeterLayout(PlayerProfile::Store *store,
                      const std::string &legacyPath = "");
  // Writes a layout change that has not been written yet.
  void flushMeterLayout();
  ~ArenaView();

private:
  PlayerProfile::Store *profileStore = nullptr;
  std::string meterLayoutSeen;  // last frame's layout text
  std::string meterLayoutSaved; // what the file holds
  double meterLayoutChangedAt = 0.0;
  void keepMeterLayout();
  std::vector<Meters::LayoutWindow> meterLayout() const;
  // What a window asked for this frame (applied after all are drawn).
  struct MeterAsk {
    float bottom = 0.0f; // where the next docked window goes
    bool duplicate = false;
    bool close = false;
  };
  // Draws one window; a docked one goes at (right edge, stackY).
  MeterAsk drawMeterWindow(size_t index, float stackY);
  std::string meterSourceName(uint32_t heroId, const Meters::Source &s) const;
  void drawBanners();
  void drawMinimap();
  void drawSuitScreen(bool intermission);
  // Night away from the ship: the camp, who is in it, and what dawn brings.
  void drawCampPanel();
  // Where walkable ground meets ground nobody can cross: a rock rim on
  // walls, a foam line on water, so a blocked edge never looks walkable.
  void drawBlockedEdges(ImDrawList *dl);
  bool localAtShip() const;
  // Inside a field station's radius tonight (issue #45): the suit opens.
  bool localAtFieldStation() const;
  void drawLobby();
  void drawEndScreen();
  void drawDownedOverlay();
  void drawPadAllyTarget();
  void drawPrompts();
  void drawCameraHud();
  void handleHotkeys();
  // ---- The crew (ArenaCrewHud.cpp, issues #103-#105) ---------------------
  // A frame per crewmate down the left: portrait, name, archetype colour,
  // health, effects; red flash on a big hit. Clicking one publishes
  // AllyFrameClickedEvent.
  void drawCrewFrames();
  // An arrow at the screen edge toward each off-screen crewmate who is low,
  // down or calling for help, with their health and effects.
  void drawCrewEdgeCues();
  // World layer: Isaac's Blessing (a gold column on the blessed ally, a
  // sparkle on each echoed heal), Lifeline's bond (pulses along it), and
  // help calls where they were made.
  void drawCrewWorld(ImDrawList *dl);
  // Overhead layer: rolling damage / heal counters by each hero, and
  // Lifeline's channel bar on the bond.
  void drawCrewOverhead(ImDrawList *dl);
  // The Worn Down on the enemy a Wade at (x, y) is fighting: the one under
  // the cursor, else the one selected, else the most on any close by.
  int wadeTargetStacks(float x, float y) const;
  // Where the crew frames were drawn this frame (top-left, bottom-right) so
  // other HUD pieces can stay clear; empty when none were drawn.
  float crewFramesBottom = 0.0f;
  // The frame last clicked, and when (a brief outline confirms the click).
  uint32_t frameClickedId = 0;
  float frameClickedAt = -100.0f;

  // Helpers
  // World layers are laid out at 1x and then magnified as a whole
  // (see renderWorld), so toScreen ignores zoom. Overhead text and bars are
  // drawn afterwards at their final position with toZoomedScreen so they
  // stay crisp.
  ImVec2 toScreen(float worldX, float worldY) const;
  float liftAt(float worldX, float worldY) const;
  const TerrainGrid *terrain() const;
  ImVec2 toZoomedScreen(float worldX, float worldY) const;
  // Culling for world layers: is a 1x layout position (toScreen) inside the
  // view once magnified, with this much room around it (layout pixels)?
  bool inView(ImVec2 layout, float left, float top, float right,
              float bottom) const;
  bool localPosition(float &x, float &y) const;
  uint32_t localId() const;
};
