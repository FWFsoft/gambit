// The meter windows' saved layout (MeterLayout.h): a round trip, and every
// way the file can be wrong. Files go in a temporary folder.
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "Logger.h"
#include "MeterLayout.h"
#include "test_utils.h"

using namespace Meters;

namespace {

const float SW = 1280.0f, SH = 720.0f;

std::filesystem::path tempDir() {
  static std::filesystem::path dir = [] {
    auto d =
        std::filesystem::temp_directory_path() / "gambit_meter_layout_test";
    std::filesystem::remove_all(d);
    std::filesystem::create_directories(d);
    return d;
  }();
  return dir;
}

bool parses(const std::string& text, std::vector<LayoutWindow>* out = nullptr) {
  std::vector<LayoutWindow> w;
  std::string error;
  const bool ok = parseLayout(text, SW, SH, w, error);
  if (!ok) assert(w.empty() && !error.empty());
  if (out) *out = w;
  return ok;
}

const std::string HEAD = "version 1\n";
const std::string GOOD_LINE =
    "window stat=damage segment=current collapsed=0 locked=1 docked=1 w=220 "
    "h=0\n";

}  // namespace

TEST(MeterLayoutRoundTrip) {
  std::vector<LayoutWindow> in(3);
  in[0].stat = Stat::Dps;
  in[0].segment = Segment::Overall;
  in[1].stat = Stat::Interrupts;
  in[1].collapsed = true;
  in[1].docked = false;
  in[1].locked = false;
  in[1].x = 40;
  in[1].y = 300;
  in[1].w = 260;
  in[1].h = 110;
  in[2].stat = Stat::Taken;
  in[2].w = 300;

  const auto file = tempDir() / "roundtrip";
  assert(saveLayout(file.string(), in));
  assert(!std::filesystem::exists(file.string() + ".tmp"));
  std::vector<LayoutWindow> out;
  std::string error;
  assert(loadLayout(file.string(), SW, SH, out, error));
  assert(out.size() == 3);
  for (size_t i = 0; i < 3; i++) {
    assert(out[i].stat == in[i].stat && out[i].segment == in[i].segment);
    assert(out[i].collapsed == in[i].collapsed &&
           out[i].locked == in[i].locked);
    assert(out[i].docked == in[i].docked);
    assert(out[i].w == in[i].w && out[i].h == in[i].h);
  }
  assert(out[1].x == 40 && out[1].y == 300);
  // Saving again replaces the file whole.
  in.pop_back();
  assert(saveLayout(file.string(), in));
  assert(loadLayout(file.string(), SW, SH, out, error) && out.size() == 2);
}

TEST(MeterLayoutNamesNotNumbers) {
  LayoutWindow w;
  w.stat = Stat::Hps;
  w.segment = Segment::Overall;
  const std::string text = serializeLayout({w});
  assert(text.find("stat=hps") != std::string::npos);
  assert(text.find("segment=overall") != std::string::npos);
  // Every stat survives by name.
  for (int i = 0; i < STAT_COUNT; i++) {
    LayoutWindow a;
    a.stat = static_cast<Stat>(i);
    std::vector<LayoutWindow> back;
    assert(parses(serializeLayout({a}), &back) && back[0].stat == a.stat);
  }
}

TEST(MeterLayoutMissingAndUnreadable) {
  std::vector<LayoutWindow> out;
  std::string error;
  assert(!loadLayout((tempDir() / "nope").string(), SW, SH, out, error));
  assert(error == "no file" && out.empty());
  // A folder where the file should be.
  assert(!loadLayout(tempDir().string(), SW, SH, out, error));
}

TEST(MeterLayoutBrokenFilesGiveNothing) {
  assert(parses(HEAD + GOOD_LINE));
  assert(!parses(""));    // empty
  assert(!parses(HEAD));  // zero windows
  assert(!parses("# only a comment\n"));
  assert(!parses(std::string("\x01\xff\xfe garbage \0\x80", 18)));
  assert(!parses(HEAD + "window stat=dam"));  // truncated
  assert(!parses(HEAD +
                 "window stat=damage segment=current collapsed=0 locked=1"));
  assert(!parses(GOOD_LINE));                  // no version
  assert(!parses("version 2\n" + GOOD_LINE));  // newer format
  assert(!parses("version 0\n" + GOOD_LINE));
  assert(!parses("version 1\nversion 1\n" + GOOD_LINE));
  assert(!parses(HEAD + "window stat=bogus segment=current collapsed=0 "
                        "locked=1 docked=1 w=220 h=0\n"));
  assert(!parses(HEAD + "window stat=3 segment=current collapsed=0 locked=1 "
                        "docked=1 w=220 h=0\n"));
  assert(!parses(HEAD + "window stat=damage segment=fight7 collapsed=0 "
                        "locked=1 docked=1 w=220 h=0\n"));
  assert(!parses(HEAD + "window stat=damage segment=current collapsed=2 "
                        "locked=1 docked=1 w=220 h=0\n"));
  assert(!parses(HEAD + "window stat=damage segment=current collapsed=0 "
                        "locked=1 docked=1 w=nan h=0\n"));
  assert(!parses(HEAD + "window stat=damage segment=current collapsed=0 "
                        "locked=1 docked=1 w=inf h=0\n"));
  assert(!parses(HEAD + "window stat=damage segment=current collapsed=0 "
                        "locked=1 docked=1 w=1e30 h=0\n"));
  assert(!parses(HEAD + "window stat=damage segment=current collapsed=0 "
                        "locked=1 docked=1 w=-5 h=0\n"));
  assert(!parses(HEAD + "window stat=damage segment=current collapsed=0 "
                        "locked=1 docked=1 w=0 h=0\n"));
  assert(!parses(HEAD + "window stat=damage segment=current collapsed=0 "
                        "locked=1 docked=1 w=220 h=-1\n"));
  assert(!parses(HEAD + "window stat=damage segment=current collapsed=0 "
                        "locked=1 docked=1 w=220x h=0\n"));
  assert(!parses(HEAD + "window stat=damage segment=current collapsed=0 "
                        "locked=1 docked=0 w=220 h=0\n"));  // no x, y
  assert(!parses(HEAD + "window stat=damage segment=current collapsed=0 "
                        "locked=0 docked=0 x=nan y=0 w=220 h=0\n"));
  assert(!parses(HEAD + "window stat=damage stat=dps segment=current "
                        "collapsed=0 locked=1 docked=1 w=220 h=0\n"));
  assert(!parses(HEAD + "window stat=damage segment=current collapsed=0 "
                        "locked=1 docked=1 w=220 h=0 colour=red\n"));
  assert(!parses(HEAD + GOOD_LINE + "oops\n"));  // one bad line spoils all
  // Too many windows, and a huge file.
  std::string many = HEAD;
  for (size_t i = 0; i <= LAYOUT_MAX_WINDOWS; i++) many += GOOD_LINE;
  assert(!parses(many));
  std::string hundreds = HEAD;
  for (int i = 0; i < 500; i++) hundreds += GOOD_LINE;
  assert(!parses(hundreds));
  assert(!parses(HEAD + std::string(LAYOUT_MAX_BYTES + 1, ' ')));
  // The most it takes is fine.
  std::string full = HEAD;
  for (size_t i = 0; i < LAYOUT_MAX_WINDOWS; i++) full += GOOD_LINE;
  assert(parses(full));
}

TEST(MeterLayoutTruncatedFileOnDisk) {
  LayoutWindow w;
  w.docked = false;
  w.locked = false;
  w.x = 100;
  w.y = 100;
  const std::string text = serializeLayout({w, w});
  // Every cut-off of a valid file is either rejected or a smaller valid
  // layout; it never crashes and never yields a half window.
  for (size_t cut = 0; cut < text.size(); cut++) {
    std::vector<LayoutWindow> out;
    if (parses(text.substr(0, cut), &out)) {
      assert(!out.empty() && out.size() <= 2);
    }
  }
  const auto file = tempDir() / "cut";
  {
    std::ofstream o(file, std::ios::binary);
    o << text.substr(0, text.size() - 12);
  }
  std::vector<LayoutWindow> out;
  std::string error;
  assert(!loadLayout(file.string(), SW, SH, out, error) && out.empty());
}

TEST(MeterLayoutKeepsWindowsOnScreen) {
  std::vector<LayoutWindow> out;
  // Saved on a bigger screen, or dragged far off.
  assert(parses(HEAD +
                    "window stat=damage segment=current collapsed=0 locked=0 "
                    "docked=0 x=5000 y=9000 w=220 h=90\n"
                    "window stat=dps segment=current collapsed=0 locked=0 "
                    "docked=0 x=-400 y=-50 w=220 h=90\n",
                &out));
  assert(out[0].x + out[0].w <= SW && out[0].y + LAYOUT_HEADER_H <= SH);
  assert(out[0].x >= 0 && out[0].y >= 0);
  assert(out[1].x == 0 && out[1].y == 0);
  // Sizes come back inside what the window code allows.
  assert(parses(HEAD + "window stat=damage segment=current collapsed=0 "
                       "locked=0 docked=0 x=0 y=0 w=5 h=4000\n",
                &out));
  assert(out[0].w == LAYOUT_MIN_W && out[0].h == LAYOUT_MAX_H);
  assert(parses(HEAD + "window stat=damage segment=current collapsed=0 "
                       "locked=0 docked=0 x=0 y=0 w=99999 h=3\n",
                &out));
  assert(out[0].w == LAYOUT_MAX_W && out[0].h > 0);
  // A docked window is always locked.
  assert(parses(HEAD + "window stat=damage segment=current collapsed=0 "
                       "locked=0 docked=1 w=220 h=0\n",
                &out));
  assert(out[0].locked);
  // A small screen: still reachable.
  std::string error;
  assert(parseLayout(HEAD + "window stat=damage segment=current collapsed=0 "
                            "locked=0 docked=0 x=900 y=600 w=300 h=90\n",
                     640.0f, 360.0f, out, error));
  assert(out[0].x + out[0].w <= 640.0f && out[0].y + LAYOUT_HEADER_H <= 360.0f);
}

TEST(MeterLayoutPathPerSlot) {
  unsetenv("GAMBIT_METER_LAYOUT_FILE");
  setenv("HOME", "/h", 1);
  assert(layoutFilePath(-1) == "/h/.gambit/meter_layout");
  assert(layoutFilePath(0) == "/h/.gambit/meter_layout_slot0");
  assert(layoutFilePath(1) == "/h/.gambit/meter_layout_slot1");
  setenv("GAMBIT_METER_LAYOUT_FILE", "/x/y", 1);
  assert(layoutFilePath(1) == "/x/y");
  unsetenv("GAMBIT_METER_LAYOUT_FILE");
}

TEST(MeterLayoutSaveFailsQuietly) {
  // A folder is in the way of the file: false, no crash, no stray .tmp.
  const auto blocked = tempDir() / "blocked";
  std::filesystem::create_directories(blocked / "inner");
  assert(!saveLayout(blocked.string(), {LayoutWindow{}}));
  assert(!std::filesystem::exists(blocked.string() + ".tmp"));
  assert(!saveLayout("", {LayoutWindow{}}));
}

int main() {
  Logger::init();
  test_MeterLayoutRoundTrip();
  test_MeterLayoutNamesNotNumbers();
  test_MeterLayoutMissingAndUnreadable();
  test_MeterLayoutBrokenFilesGiveNothing();
  test_MeterLayoutTruncatedFileOnDisk();
  test_MeterLayoutKeepsWindowsOnScreen();
  test_MeterLayoutPathPerSlot();
  test_MeterLayoutSaveFailsQuietly();
  std::filesystem::remove_all(tempDir());
  return 0;
}
