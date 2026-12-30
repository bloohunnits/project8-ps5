// The on-screen performance display and the choices of the game's own menu: Options > HD SETTINGS (p8_textures/hdmenu.py makes that page).
// Without that menu file the old shortcuts work: a click on the right half of the touchpad or touchpad + D-pad up for the display,
// touchpad + D-pad down for the drawing size.
#include "hud.h"

#include <imgui.h>
#include <rex/platform/perf.h>
#include <rex/ui/ui_system.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>

#include <unistd.h>

extern std::atomic<unsigned> rex_ps5_output_size;
extern "C" int ps5_touch_right_clicks;
extern std::atomic<bool> rex_ps5_texture_pack_on, rex_ps5_skater_pack_on;
extern std::atomic<int> rex_ps5_board;
void p8_new_picture();
void p8_apply_filter(int filter);
void p8_apply_contact(bool on);
/** False when this start has no ray tracing: then it takes the next one. */
bool p8_apply_rays(bool on);
void p8_apply_delay(unsigned mode);
namespace hud {
namespace {
constexpr unsigned kFrames = 180;
std::atomic<float> g_ms[kFrames];
std::atomic<unsigned> g_count{0}, g_size{0};
std::atomic<bool> g_visible{false};  // Off for a new player: it covers the picture
std::mutex g_line_mutex;
std::string g_line;

double Now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/** The counter's value for the last frame, or -1. */
long long Counter(const char* name) {
  const auto id = rex::platform::FindCounter(name);
  return id ? static_cast<long long>(rex::platform::GetSnapshotCounter(*id)) : -1;
}

// Touchpad + down on the D-pad: the drawing size of the next start. The layer fixes it at launch, in whole multiples of the 360's 1040x584.
std::atomic<int> g_next_scale{0};  // 1 or 2; 3 and 4: soft shadows off and on; 5: ray tracing on
std::atomic<double> g_message_until{0};
constexpr const char* kSize = "/app0/drawing_size.txt";


class Dialog final : public rex::ui::DialogBase {
 public:
  explicit Dialog(int scale) : scale_(scale) {}
  // The game's own frames already repaint the screen.
  bool NeedsContinuousPaint() const override { return false; }
  bool Draw(ImGuiIO& io) override {
    if (Now() < g_message_until) {
      const float u = io.DisplaySize.y / 1080.0f;
      static const char* const kLines[] = {"", "Next start: Low, 1040x584", "Next start: Normal, 2080x1168", "Next start: soft shadows off", "Next start: soft shadows on", "Next start: ray tracing on"};
      const char* line = kLines[g_next_scale.load()];
      ImDrawList* d = ImGui::GetForegroundDrawList();
      d->AddRectFilled({40 * u, 30 * u}, {640 * u, 96 * u}, IM_COL32(8, 10, 16, 220), 10 * u);
      d->AddText(nullptr, 34 * u, {60 * u, 44 * u}, IM_COL32(235, 238, 245, 255), line);
    }
    if (!g_visible) return true;
    const unsigned count = g_count, have = std::min(count, kFrames);
    const float unit = io.DisplaySize.y / 1080.0f;
    float ms[kFrames] = {}, second = 0, worst = 0;
    unsigned in_second = 0;
    for (unsigned i = 0; i < have; i++) {
      const float v = g_ms[(count - 1 - i) % kFrames];
      ms[kFrames - 1 - i] = v;
      if (second < 1000) { second += v; worst = std::max(worst, v); in_second++; }
    }
    // The two graphics threads report at different moments, so a single reading can be half a frame: keep the highest.
    gpu_peak_ = std::max(gpu_peak_, Counter("gpu_frame_us"));
    draws_peak_ = std::max(draws_peak_, Counter("draw_calls"));
    unsigned slow = 0;
    for (const float v : ms) slow += v >= 26;
    const double now = Now();
    if (now - shown_at_ >= 0.5 && second > 0) {
      // Twice a second, so the numbers can be read.
      shown_at_ = now;
      fps_ = 1000.0f * in_second / second;
      average_ = second / in_second;
      worst_ = worst;
      gpu_ = gpu_peak_ / 1000.0f;
      draws_ = draws_peak_;
      gpu_peak_ = draws_peak_ = 0;
      char line[200];
      snprintf(line, sizeof line, "%.1f fps, average %.1f worst %.1f ms, slow %u, gpu %.1f ms, draws %lld, new shaders %lld", fps_, average_, worst_, slow, gpu_, draws_, shaders_);
      std::lock_guard lock(g_line_mutex);
      g_line = line;
    }
    if (const long long made = Counter("pipeline_cache_misses"); made > 0 && count != seen_) shaders_ += made;
    seen_ = count;

    ImDrawList* d = ImGui::GetForegroundDrawList();
    const float s = 22 * unit, w = 480 * unit, x = io.DisplaySize.x - w - 30 * unit;
    float y = 24 * unit;
    d->AddRectFilled({x, y}, {x + w, y + 250 * unit}, IM_COL32(8, 10, 16, 190), 10 * unit);
    const auto text = [&](float size, ImU32 color, const char* format, auto... values) {
      char line[160];
      snprintf(line, sizeof line, format, values...);
      d->AddText(nullptr, size, {x + 16 * unit, y}, color, line);
      y += size * 1.2f;
    };
    const ImU32 white = IM_COL32(235, 238, 245, 255), good = IM_COL32(120, 230, 150, 255), fair = IM_COL32(250, 210, 90, 255), bad = IM_COL32(255, 110, 100, 255);
    y += 8 * unit;
    text(s * 1.7f, fps_ >= 57 ? good : fps_ >= 40 ? fair : bad, "%.0f FPS", fps_);
    text(s, white, "Frame %.1f ms   worst %.0f ms", average_, worst_);
    text(s, white, "GPU %.1f ms   slow frames %u of %u", gpu_, slow, kFrames);
    text(s, white, "Drawing %ux%u   TV %ux%u", (g_size >> 16) * scale_, (g_size & 0xFFFF) * scale_, rex_ps5_output_size >> 16, rex_ps5_output_size & 0xFFFF);
    text(s, white, "Draws %lld   new shaders %lld", draws_, shaders_);
    // The last 180 new pictures (three seconds at full speed); the line marks 16.7 ms, 60 frames a second.
    const float h = 58 * unit, top = y + 4 * unit, step = (w - 32 * unit) / kFrames;
    for (unsigned i = 0; i < kFrames; i++) {
      const float v = std::min(ms[i], 50.0f) / 50 * h, left = x + 16 * unit + i * step;
      d->AddRectFilled({left, top + h - v}, {left + std::max(step, 1.0f), top + h}, ms[i] < 18 ? good : ms[i] < 26 ? fair : bad);
    }
    const float line = top + h - 16.7f / 50 * h;
    d->AddLine({x + 16 * unit, line}, {x + w - 16 * unit, line}, IM_COL32(255, 255, 255, 120));
    return true;
  }

 private:
  int scale_;
  double shown_at_ = 0;
  float fps_ = 0, average_ = 0, worst_ = 0, gpu_ = 0;
  long long gpu_peak_ = 0, draws_peak_ = 0, draws_ = 0, shaders_ = 0;
  unsigned seen_ = 0;
};
}  // namespace

void Add(rex::ui::IUISystem& ui, int scale) { ui.AddDialog(std::make_unique<Dialog>(scale)); }

std::string Line() {
  std::lock_guard lock(g_line_mutex);
  return g_line;
}

void OnFrame(unsigned width, unsigned height, bool repeat) {
  static double last = 0;
  g_size = width << 16 | height;
  if (repeat) return;  // The picture before it stays up that much longer, which the next new frame's time shows.
  p8_new_picture();
  const double now = Now();
  if (last > 0) {
    g_ms[g_count % kFrames] = float((now - last) * 1000);
    g_count++;
  }
  last = now;
}

int SavedScale() {
  int scale = 2;
  if (FILE* f = fopen(kSize, "r")) { if (fgetc(f) == '1') scale = 1; fclose(f); }
  return scale;
}

static void SaveNumber(const char* path, int value) {
  if (FILE* f = fopen(path, "w")) { fputc('0' + value, f); fclose(f); }
}
static int LoadNumber(const char* path, int otherwise) {
  int value = otherwise;
  if (FILE* f = fopen(path, "r")) { if (const int c = fgetc(f); c >= '0' && c <= '9') value = c - '0'; fclose(f); }
  return value;
}

// One digit each. The filter is gpu.xenos.picture_filter: 1 smooth edges, 2 sharper picture.
constexpr const char *kShown = "/app0/hud.txt", *kFilter = "/app0/hd_filter.txt", *kMenus = "/app0/hd_menus.txt",
                     *kContact = "/app0/hd_contact.txt", *kShadows = "/app0/hd_shadows.txt", *kRays = "/app0/hd_rays.txt", *kDelay = "/app0/hd_delay.txt", *kSkater = "/app0/hd_skater.txt", *kBoard = "/app0/hd_board.txt", *kBoardWear = "/app0/hd_board_wear.txt";
const char* const kRaysLevel = "/app0/rays/z_houses.rays";
int SavedFilter() { return LoadNumber(kFilter, 3) & 3; }
bool SavedMenus() { return LoadNumber(kMenus, 1) != 0; }
bool SavedContact() { return LoadNumber(kContact, 1) != 0; }
bool SavedSoftShadows() { return LoadNumber(kShadows, 1) != 0; }
// Off until asked for: with everything else on it costs the 60 FPS in busy places.
bool SavedRays() { return LoadNumber(kRays, 1) != 0 && access(kRaysLevel, R_OK) == 0; }
bool SavedDelay() { return LoadNumber(kDelay, 1) != 0; }
bool SavedSkater() { return LoadNumber(kSkater, 1) != 0; }
int SavedBoard() { return std::min(LoadNumber(kBoard, 5), 5); }

// The board's wear, 0..255. Fixed stages, or by the grinds so far: worn after about 150, thrashed after about 300.
static int g_grinds = [] { int n = 0; if (FILE* f = fopen(kBoardWear, "r")) { if (fscanf(f, "%d", &n) != 1) n = 0; fclose(f); } return std::clamp(n, 0, 300); }();
static void SaveGrinds() { if (FILE* f = fopen(kBoardWear, "w")) { fprintf(f, "%d", g_grinds); fclose(f); } }
void ApplyBoard(int choice) {
  static constexpr int kStage[] = {-1, 0, 84, 138, 189};
  rex_ps5_board = choice < 5 ? kStage[choice] : g_grinds * 189 / 300 / 6 * 6;  // In small steps: each one draws the deck anew
}

// The game starts at brightness 5 each time. Here it stays as the player set it, one for ray tracing off and one for on (that picture takes more).
constexpr const char* kBright = "/app0/hd_brightness.txt";
static int g_bright[2] = {6, 6};
static void LoadBright() { if (FILE* f = fopen(kBright, "r")) { int a, b; if (fscanf(f, "%d %d", &a, &b) == 2) g_bright[0] = std::clamp(a, 0, 10), g_bright[1] = std::clamp(b, 0, 10); fclose(f); } }
static void SaveBright() { if (FILE* f = fopen(kBright, "w")) { fprintf(f, "%d %d", g_bright[0], g_bright[1]); fclose(f); } }
bool SavedRaysAtStart() { static const bool was = SavedRays(); return was; }

namespace {
struct Choice { uint32_t name; int seen; };
constexpr int kChoices = 11, kFirstMenu = 5;  // A menu file from before the last four rows still works
Choice g_choices[kChoices] = {};  // hd_fps, hd_smooth, hd_sharp, hd_menus, hd_size, hd_contact, hd_shadows, hd_rays, hd_delay, hd_skater, hd_board
uint32_t g_grind_name = 0;
uint32_t g_ready = 0;  // hd_ready: 0 in the script file, so 0 here means the game has just loaded its scripts
uint32_t Read32(const uint8_t* base, uint32_t at) { uint32_t v; std::memcpy(&v, base + at, 4); return __builtin_bswap32(v); }
uint32_t NameOf(const char* s) {
  uint32_t crc = 0xFFFFFFFFu;
  for (; *s; s++) { crc ^= uint8_t(*s); for (int i = 0; i < 8; i++) crc = crc & 1 ? 0xEDB88320u ^ (crc >> 1) : crc >> 1; }
  return crc;
}
/** The game's table of script values (0x8274A4B4): name at +4, value at +12, next at +16. 0 when it holds no such number. */
uint32_t Node(const uint8_t* base, uint32_t name) {
  const uint32_t table = Read32(base, 0x8274A4B4);
  if (table < 0x10000) return 0;
  uint32_t node = Read32(base, table + ((name << 2) & 0x1FFFC));
  for (int i = 0; node && i < 4096; i++, node = Read32(base, node + 16))
    if (Read32(base, node + 4) == name) return base[node + 2] == 1 ? node : 0;
  return 0;
}
}  // namespace

/** On one of the game's threads, every time it reads the controller. The menu's rows flip the numbers; the files here are what counts. */
void OnMenu(uint8_t* base) {
  static unsigned round = 0;
  if (round++ % 8) return;
  static const char* const names[] = {"hd_fps", "hd_smooth", "hd_sharp", "hd_menus", "hd_size", "hd_contact", "hd_shadows", "hd_rays", "hd_delay", "hd_skater", "hd_board"};
  if (!g_ready) { for (int i = 0; i < kChoices; i++) g_choices[i].name = NameOf(names[i]); g_grind_name = NameOf("hd_grinds"); g_ready = NameOf("hd_ready"); }
  const uint32_t ready = Node(base, g_ready);
  if (!ready) return;
  uint32_t node[kChoices];
  for (int i = 0; i < kChoices; i++) if (!(node[i] = Node(base, g_choices[i].name)) && i < kFirstMenu) return;
  static const uint32_t bright_name = NameOf("se_brightness"), pack_name = NameOf("hd_pack"), rays_name = NameOf("hd_rays_here");
  static int bright_seen = -1;
  const auto put = [base](uint32_t node, uint32_t value) { const uint32_t v = __builtin_bswap32(value); std::memcpy(base + node + 12, &v, 4); };
  const uint32_t bright = Node(base, bright_name);
  const auto rays_on = [] { return g_choices[7].seen == 1 && SavedRaysAtStart() ? 1 : 0; };
  if (!Read32(base, ready + 12)) {
    // Put the saved choices in. (The game may move a number when a script changes it, so its place says nothing.)
    const int filter = SavedFilter(), now[kChoices] = {g_visible.load(), filter & 1, filter >> 1, SavedMenus(), SavedScale() == 2, SavedContact(), SavedSoftShadows(), SavedRays(), SavedDelay(), SavedSkater(), SavedBoard()};
    for (int i = 0; i < kChoices; i++) { if (!node[i]) continue; const uint32_t v = __builtin_bswap32(uint32_t(now[i])); std::memcpy(base + node[i] + 12, &v, 4); g_choices[i].seen = now[i]; }
    // Rows whose files are not there stay out of the menu.
    if (const uint32_t n = Node(base, pack_name)) put(n, access("/app0/textures2x.pack", R_OK) == 0);
    if (const uint32_t n = Node(base, rays_name)) put(n, access(kRaysLevel, R_OK) == 0);
    LoadBright();
    if (bright) put(bright, bright_seen = g_bright[rays_on()]);
    base[ready + 15] = 1;
    return;
  }
  if (bright && bright_seen >= 0)
    if (const int now = int(Read32(base, bright + 12)); now != bright_seen && now >= 0 && now <= 10) { bright_seen = g_bright[rays_on()] = now; SaveBright(); }
  static uint32_t grinds_seen = 0;
  if (const uint32_t n = Node(base, g_grind_name)) {
    const uint32_t grinds = Read32(base, n + 12);
    if (grinds > grinds_seen && g_choices[10].seen == 5 && g_grinds < 300) {
      g_grinds = std::min(300, g_grinds + int(std::min(grinds - grinds_seen, 5u)));
      ApplyBoard(5);
      if (g_grinds % 5 == 0 || g_grinds == 300) SaveGrinds();
    }
    grinds_seen = grinds;
  }
  for (int i = 0; i < kChoices; i++) {
    if (!node[i]) continue;
    const uint32_t value = Read32(base, node[i] + 12);
    const int now = i == 10 ? int(std::min(value, 5u)) : value != 0;
    if (now == g_choices[i].seen) continue;
    g_choices[i].seen = now;
    if (i == 0) { g_visible = now != 0; SaveNumber(kShown, now); }
    else if (i <= 2) { const int filter = g_choices[1].seen | g_choices[2].seen << 1; SaveNumber(kFilter, filter); p8_apply_filter(filter); }
    else if (i == 3) { SaveNumber(kMenus, now); rex_ps5_texture_pack_on = now != 0; }
    else if (i == 5) { SaveNumber(kContact, now); p8_apply_contact(now != 0); }
    // Its shaders are a second set, made on the loading screen: built while playing, surfaces would be missing for seconds.
    else if (i == 6) { SaveNumber(kShadows, now); g_next_scale = now ? 4 : 3; g_message_until = Now() + 5; }
    // The driver is asked for ray tracing only at a start with it on, so off stays as it was.
    else if (i == 7) { SaveNumber(kRays, now); if (!p8_apply_rays(now != 0) && now) { g_next_scale = 5; g_message_until = Now() + 5; } if (bright) put(bright, bright_seen = g_bright[rays_on()]); }
    else if (i == 8) { SaveNumber(kDelay, now); p8_apply_delay(now ? 15 : 0); }
    else if (i == 9) { SaveNumber(kSkater, now); rex_ps5_skater_pack_on = now != 0; }
    else if (i == 10) { SaveNumber(kBoard, now); if (now == 1) { g_grinds = 0; SaveGrinds(); } ApplyBoard(now); }  // New: a fresh board
    else { SaveNumber(kSize, now ? 2 : 1); g_next_scale = now ? 2 : 1; g_message_until = Now() + 5; }
  }
}

static void SizeButtons(unsigned buttons) {
  static bool held = false;
  const bool both = (buttons & 0x22) == 0x22;
  if (both && !held) {
    const int next = SavedScale() == 2 ? 1 : 2;
    if (FILE* f = fopen(kSize, "w")) { fputc('0' + next, f); fclose(f); g_next_scale = next; g_message_until = Now() + 5; }
  }
  held = both;
}

void OnButtons(unsigned buttons) {
  static bool held = false;
  static int clicks = 0;
  static const bool in_menu = [] { g_visible = LoadNumber(kShown, 0) != 0; return access("/app0/mods/zz_hdmenu", F_OK) == 0; }();
  if (in_menu) return;
  SizeButtons(buttons);
  const bool both = (buttons & 0x21) == 0x21;
  const int now = __atomic_load_n(&ps5_touch_right_clicks, __ATOMIC_RELAXED);
  if ((both && !held) || now != clicks) {
    g_visible = !g_visible;
    SaveNumber(kShown, g_visible);
  }
  held = both; clicks = now;
}
}  // namespace hud
