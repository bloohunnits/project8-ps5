// Project 8's setup, a program of its own beside the game's eboot.bin: finds the player's disc, unpacks it, converts and compiles the game's code
// on this PS5, and hands over to the game. It runs once; the game starts it when game_code.so is missing or belongs to another version.
// Stopped half way, it goes on where it was. GPL-3.0-or-later.
#include "codegen/manifest.h"
#include "codegen/progress_reporter.h"
#include "codegen/project_recompiler.h"
#include "codegen/tool_runtime.h"
#include "rexglue/log_categories.h"
#include <rex/logging/logger.h>
#include <rex/version.h>
#include "compiler_files.h"
#include "linker.h"
extern "C" {
#include "fast_heap.h"
}
#include "buttons.h"
#include "menu.h"
#include "disc.h"
#include "loading.h"
#include "screen.h"
#include <fcntl.h>
#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <netinet/in.h>
#include <pthread.h>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
extern "C" {
int sceKernelUsleep(unsigned);
int sceSystemServiceHideSplashScreen(void);
int sceKernelSendNotificationRequest(int, void*, size_t, int);
int sceSystemServiceLoadExec(const char*, const char* const*);
size_t sceKernelGetDirectMemorySize(void);
int sceKernelAvailableDirectMemorySize(int64_t, int64_t, size_t, int64_t*, size_t*);
__attribute__((visibility("hidden"))) void* __dso_handle = nullptr;
}
static char g_log[1 << 18]; static std::atomic<size_t> g_size{0}; static std::mutex g_lock; static std::atomic<size_t> g_most{0}; static std::atomic<bool> g_over{false}; static int g_file = -1;
static const auto g_start = std::chrono::steady_clock::now();
static double Now() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count(); }
static void Say(const char* f, ...) {
  char line[1200]; int n = snprintf(line, 32, "%7.2f  ", Now()); va_list a; va_start(a, f); n += vsnprintf(line + n, sizeof line - 2 - n, f, a); va_end(a);
  if (n > int(sizeof line) - 2) n = sizeof line - 2; line[n++] = '\n';
  std::lock_guard l(g_lock); if (g_file >= 0) (void)!write(g_file, line, size_t(n)); if (g_size + n < sizeof g_log) { memcpy(g_log + g_size, line, n); g_size += n; }
}
static void Tell(const char* text) {
  static struct { int head[11]; char icon_from_uri; char message[3075]; } r; static_assert(sizeof r == 3120);
  snprintf(r.message, 1024, "%s", text); sceKernelSendNotificationRequest(0, &r, sizeof r, 0);
}
static size_t Mapped() { int64_t at = 0; size_t big = 0; const size_t all = sceKernelGetDirectMemorySize(); return sceKernelAvailableDirectMemorySize(0, int64_t(all), 0x10000, &at, &big) ? 0 : all - big; }
static void* Watch(void*) { while (!g_over) { const size_t m = Mapped(); if (m > g_most) g_most = m; sceKernelUsleep(100000); } return nullptr; }
static bool Send(int c, const void* d, size_t n) { for (auto p = static_cast<const char*>(d); n;) { const ssize_t w = send(c, p, n, 0); if (w <= 0) return false; p += w; n -= size_t(w); } return true; }
static std::mutex g_picture; static std::vector<uint32_t> g_shown;
// What the screen says. The worker changes it, the picture's thread shows it.
struct Status { std::string title, line, note; double from = 0, to = 0, since = 0, takes = 1; bool bar = true, stopped = false; };
static std::mutex g_status_lock; static Status g_status; static std::atomic<double> g_exact{-1};
static void Show(const Status& s) { std::lock_guard l(g_status_lock); g_status = s; g_status.since = Now(); g_exact = -1; }
static std::string Left(double seconds) { return seconds > 90 ? "About " + std::to_string(int(seconds / 60 + .5)) + " minutes left." : seconds > 45 ? "About a minute left." : "Less than a minute left."; }
static std::atomic<double> g_left{0};                                                   // seconds after this step
static void* Picture(void*) {
  double shown = 0;
  for (;;) {
    const double t = Now(); Status s; { std::lock_guard l(g_status_lock); s = g_status; }
    // A step without its own count moves by the clock: evenly for the time it usually takes, slower and slower after that, never past its end.
    const double k = (t - s.since) / s.takes, part = g_exact >= 0 ? double(g_exact) : k < .9 ? k : 1 - .1 * std::exp(-(k - .9) * 10 * .5), want = s.from + (s.to - s.from) * part;
    shown = s.bar ? std::max(shown, want) : 0; std::string note = s.note; if (note.empty()) note = "This only happens once. " + Left(g_left + s.takes * std::max(0., 1 - part));
    const LoadingText text{s.title.c_str(), s.line.c_str(), note.c_str(), s.bar ? float(shown) : -1.f, s.stopped};
    const uint32_t* p = loading_draw(t, &text); screen_show(p); if (!g_shown.empty()) { std::lock_guard l(g_picture); memcpy(g_shown.data(), p, g_shown.size() * 4); }
    const double rest = 1 / 30. - (Now() - t); if (rest > 0) sceKernelUsleep(unsigned(rest * 1e6));
  }
}
static void* Serve(void* at) {
  const int port = int(intptr_t(at)), s = socket(AF_INET, SOCK_STREAM, 0), one = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(uint16_t(port)); if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) || listen(s, 4)) { Say("port %d is not available", port); return nullptr; }
  for (;;) {
    const int c = accept(s, nullptr, nullptr); if (c < 0) { sceKernelUsleep(200000); continue; }
    if (port == 9977) Send(c, g_log, g_size);
    else { std::lock_guard l(g_picture); Send(c, g_shown.data(), g_shown.size() * 4); }
    close(c);
  }
}
class Reporter final : public rex::codegen::IProgressReporter {
  void BinaryLoaded(const rex::codegen::BinaryIdentity& i) override { Say("loaded %.*s, title %08X", int(i.name.size()), i.name.data(), i.title_id); }
  void ModuleStarted(std::string_view n, size_t, size_t) override { Say("start %.*s", int(n.size()), n.data()); }
  void ModulePhaseStarted(std::string_view n) override { Say("phase %.*s, memory %.2f GB", int(n.size()), n.data(), Mapped() / 1073741824.0); }
  void ModuleFinished(std::chrono::milliseconds t) override { Say("module done, %.1f s", t.count() / 1000.0); }
  void ProjectPhaseStarted(std::string_view n) override { Say("project phase %.*s", int(n.size()), n.data()); }
  void ProjectPhaseFinished() override {}
};
class Sink final : public rex::log::ILogSink {
  void Write(const rex::log::Message& m) override { if (int(m.level) >= int(rex::log::Level::kInfo)) Say("log: %.*s", int(m.text.size()), m.text.data()); }
  void Flush() override {}
};
class Tool final : public rex::codegen::ToolApp { public: Tool() : ToolApp("rexglue", "/app0/setup_root") {} };
static const std::string kBuild = "/app0/build", kGen = kBuild + "/gen", kPieces = kBuild + "/pieces", kKit = "/app0/kit";
[[noreturn]] static void Stop(const std::string& title, const std::string& line, const std::string& note) {
  g_over = true; Say("STOPPED: %s | %s", title.c_str(), line.c_str()); Show({title, line, note, 0, 0, 0, 1, false, true}); for (;;) sceKernelUsleep(1000000);
}
static const char* const kAgain = "Close the app and open it again to go on from here.";
static bool RunConverter(std::string* why) {
  Tool tool; Reporter reporter; static Sink sink; (void)REX_LOGGER().AddCategories(rexglue::kLogCategories); auto guard = REX_LOGGER().AddSink(sink);
  auto manifest = rex::codegen::ManifestConfig::Load(kBuild + "/manifest.toml"); if (!manifest) { *why = "the manifest could not be read"; return false; }
  rex::codegen::ProjectRecompiler r(std::move(*manifest));
  auto result = r.Run({.reporter = &reporter, .ignore_stamp = true, .sdk_version = REXGLUE_VERSION_FLOOR "-" REXGLUE_VERSION_CHANNEL, .tools = &tool});
  if (!result) *why = std::string(result.error().GetDescription());
  return bool(result);
}
static char* Slurp(const std::string& path, size_t* size) {
  FILE* f = fopen(path.c_str(), "rb"); if (!f) return nullptr; fseek(f, 0, SEEK_END); *size = size_t(ftell(f)); fseek(f, 0, SEEK_SET);
  char* d = static_cast<char*>(malloc(*size + 1)); const bool ok = d && fread(d, 1, *size, f) == *size; fclose(f); if (!ok) { free(d); return nullptr; } d[*size] = 0; return d;
}
static std::string Read(const std::string& path) { size_t n = 0; char* d = Slurp(path, &n); std::string s = d ? std::string(d, n) : ""; free(d); return s; }
static bool Put(const std::string& path, const char* d, size_t n) {   // the file is there whole or not at all
  const std::string part = path + ".part"; FILE* f = fopen(part.c_str(), "wb"); if (!f) return false; const bool ok = fwrite(d, 1, n, f) == n; return fclose(f) == 0 && ok && !rename(part.c_str(), path.c_str());
}
static void GaveUp(const char* why) { Stop("The game could not be built", why, kAgain); }
// The folder that stands for the disc; waits for a disc if there is none.
static std::string Disc(const std::string& want) {
  const std::string d = "/app0/disc", listed = Read(d + "/image.txt"), image = listed.substr(0, listed.find('\n'));   // image: "" when the disc's files are in the folder themselves
  if (access((d + "/default.xex").c_str(), F_OK) == 0 && (image.empty() || disc::Look(image, want) == disc::Found::kGood)) {
    Show({"Checking your disc", "Looking at the game's files", "", 0, .01, 0, 1}); if (disc::Sha256(d + "/default.xex") == want) return d; Say("%s: another version of the game", d.c_str());
  }
  mkdir("/data/project8", 0777);
  for (;;) {
    bool wrong = false; std::vector<std::string> places{"/app0", "/app0/disc", "/data/project8", "/data/homebrew", "/data"}; for (int i = 0; i < 8; i++) { places.push_back("/mnt/usb" + std::to_string(i)); places.push_back("/mnt/usb" + std::to_string(i) + "/project8"); }
    for (const auto& p : places) { std::error_code e; for (auto it = std::filesystem::directory_iterator(p, e); !e && it != std::filesystem::directory_iterator(); it.increment(e)) {
      std::string x = it->path().extension().string(); for (char& c : x) c = char(tolower(c)); if (x != ".iso") continue; const std::string iso = it->path().string(); const auto f = disc::Look(iso, want); Say("%s: %d", iso.c_str(), int(f)); wrong |= f == disc::Found::kWrongGame; if (f != disc::Found::kGood) continue;
      Show({"Found your disc", "Reading what is on it", "", 0, .01, 0, 1}); const std::string bad = disc::Use(iso, d); if (!bad.empty()) Stop("Your disc could not be used", bad, kAgain); Say("using %s", iso.c_str()); return "/app0/disc"; } }
    Show({"Your disc is needed", wrong ? "That is not the version of Project 8 this app needs (USA, Europe)." : "Put your Project 8 .iso in  /data/project8  or on a USB drive.", "Setup starts by itself as soon as it finds it.", 0, 0, 0, 1, false, true}); sceKernelUsleep(3000000);
  }
}
// Puts the PS5 buttons into copies of the disc's picture files, as a mod. Takes a few seconds, once per version of the drawings.
static void Buttons(const std::string& from) {
  const std::string want = Read(kKit + "/buttons.txt"); if (want.empty() || Read("/app0/buttons.key") == want) return;
  const double t = Now(); Show({"Drawing the PS5 buttons", "Putting them into your game's pictures", "", 0, .01, 0, 8}); mkdir("/app0/mods", 0777);
  const bool off = access("/app0/mods/ps5_buttons", F_OK) != 0 && access("/app0/mods/off_ps5_buttons", F_OK) == 0;   // switched off by the player: stays off
  const auto r = buttons::Make(from, kKit + "/buttons.raw", off ? "/app0/mods/off_ps5_buttons" : "/app0/mods/ps5_buttons"); Say("BUTTONS %d of %d files in %.1f s%s%s", r.made, r.all, Now() - t, r.left.empty() ? "" : ", left as on the disc:", r.left.c_str());
  if (!r.bad.empty()) Stop("The buttons could not be made", r.bad, "Free about 1 GB on the PS5, then open the app again.");
  if (!Put("/app0/buttons.key", want.data(), want.size())) Stop("The buttons could not be saved", "The PS5 can't write to the app's folder.", kAgain);
}
// The game's own menu with our page in it, once per version of the patch. Without it the game plays all the same.
static void Menu(const std::string& from) {
  const std::string want = Read(kKit + "/menu.txt"); if (want.empty() || Read("/app0/menu.key") == want) return;
  Show({"Making the HD menu", "From your disc's own menu", "", 0, .01, 0, 2}); const std::string why = menu::Make(from, kKit + "/menu.patch", "/app0/mods"); Say("MENU %s", why.empty() ? "made" : why.c_str());
  if (!Put("/app0/menu.key", want.data(), want.size())) Stop("The menu could not be saved", "The PS5 can't write to the app's folder.", kAgain);
}
enum { kThreads = 12 };
static size_t g_all = 1; static std::atomic<size_t> g_got{0}; static double g_compile_from = 0; static size_t g_whole = 0, g_kept = 0; static double g_part = 0;  // g_part: done before this start
static std::vector<const char*> g_args; static std::vector<std::pair<size_t, std::string>> g_pieces; static std::atomic<size_t> g_next{0}, g_done{0}; static std::atomic<bool> g_bad{false};
static void* Compile(void* index) {
  fast_heap_enter(int(intptr_t(index)));
  for (size_t i; !g_bad && (i = g_next++) < g_pieces.size();) {
    const char* name = g_pieces[i].second.c_str(); char path[300], why[900]; char* o = nullptr; size_t n = 0; snprintf(path, sizeof path, "/gen/%s", name);
    if (!compiler_run(g_args.data(), int(g_args.size()), path, &o, &n, why, sizeof why)) { Say("%s: %s", name, why); g_bad = true; break; }
    snprintf(path, sizeof path, "%s/%s.o", kPieces.c_str(), name); if (!Put(path, o, n)) { Say("cannot write %s", path); g_bad = true; }
    compiler_free(o); fast_heap_tidy(); const size_t d = ++g_done + g_kept, got = g_got += g_pieces[i].first; const double part = double(got) / g_all, took = Now() - g_compile_from;
    { std::lock_guard l(g_status_lock); g_status.line = std::to_string(d) + " of " + std::to_string(g_whole) + " parts done"; if (took > 8) { g_status.takes = took / std::max(part - g_part, .01); g_status.since = Now() - part * g_status.takes; } } g_exact = part; if (d % 20 == 0) Say("%zu of %zu pieces, memory %.2f GB", d, g_whole, Mapped() / 1073741824.0);
  }
  fast_heap_leave(); return nullptr;
}
static void LinkSays(const char* t) { Say("linker: %s", t); }
[[noreturn]] static void Start() { const int no = sceSystemServiceLoadExec("/app0/eboot.bin", nullptr); Say("the game was not started: 0x%08x", no); Stop("Project 8 is ready", "Close the app and open it again to play.", "This only happens once."); }
static void* Build(void*) {
  try {
    const double t0 = Now(); const std::string key = Read(kKit + "/version.txt"), want = Read(kKit + "/disc.sha256").substr(0, 64); if (key.empty() || want.size() != 64) Stop("Setup is incomplete", "A file of the app is missing.", "Install the app again.");
    const std::string from = Disc(want); Buttons(from); Menu(from);
    if (access("/app0/game_code.so", F_OK) == 0 && Read("/app0/game_code.key") == key) { Say("the game is built already"); Start(); }   // only the disc had moved
    std::error_code e; if (Read(kBuild + "/version.txt") != key) { std::filesystem::remove_all(kBuild, e); mkdir(kBuild.c_str(), 0777); if (!Put(kBuild + "/version.txt", key.data(), key.size())) Stop("The game could not be built", "The PS5 can't write to the app's folder.", kAgain); }
    for (const auto& d : {kGen, kPieces}) mkdir(d.c_str(), 0777);
    constexpr double base = 0, rest = 1; std::string why;
    if (access((kGen + "/done").c_str(), F_OK) != 0) {
      g_left = 155; Show({"Converting the game", "Turning the Xbox 360 program into PS5 code", "", base + .01, base + rest * .30, 0, 66});
      std::string m = Read(kKit + "/manifest.toml"); for (size_t p; (p = m.find("@DISC@")) != std::string::npos;) m.replace(p, 6, from); for (size_t p; (p = m.find("@OUT@")) != std::string::npos;) m.replace(p, 5, kGen); if (!Put(kBuild + "/manifest.toml", m.data(), m.size())) why = "The PS5 can't write to the app's folder.";
      if (!why.empty() || !RunConverter(&why)) Stop("The game could not be converted", why, kAgain); if (!Put(kGen + "/done", "1", 1)) Stop("The game could not be converted", "The PS5 can't write to the app's folder.", kAgain);
      Say("CONVERTED in %.1f s, most memory %.2f GB", Now() - t0, g_most / 1073741824.0);
    } else Say("the converted code is there already");
    const double t1 = Now(); g_left = 2; Show({"Building the game", "Getting ready", "", base + rest * .30, base + rest * .99, 0, 152});
    size_t n = 0; char* a = Slurp(kKit + "/args.txt", &n); char* pack = a ? Slurp(kKit + "/headers.pack", &n) : nullptr; if (!pack) Stop("Setup is incomplete", "A file of the app is missing.", "Install the app again.");
    for (char *save, *l = strtok_r(a, "\n", &save); l; l = strtok_r(nullptr, "\n", &save)) g_args.push_back(l);
    for (size_t i = 0; i < n;) { char* x = strchr(pack + i, '\n'); *x = 0; char* sp = strrchr(pack + i, ' '); *sp = 0; const size_t size = strtoul(sp + 1, nullptr, 10); compiler_hold(pack + i, x + 1, size); i = size_t(x + 1 - pack) + size + 1; }
    std::vector<std::string> names; size_t kept = 0;
    for (const auto& f : std::filesystem::directory_iterator(kGen)) {
      const std::string name = f.path().filename().string(); const bool cpp = name.ends_with(".cpp"); if (!cpp && !name.ends_with(".h")) continue;
      size_t size = 0; char* d = Slurp(f.path().string(), &size); if (!d) Stop("The game could not be built", "The converted code can't be read.", kAgain);
      compiler_hold(("/gen/" + name).c_str(), d, size); if (!cpp) continue; names.push_back(name); if (access((kPieces + "/" + name + ".o").c_str(), F_OK) == 0) { kept++; g_got += size; } else g_pieces.push_back({size, name}); g_all += size;
    }
    g_whole = names.size(); g_kept = kept; g_all -= 1; std::sort(names.begin(), names.end()); std::sort(g_pieces.rbegin(), g_pieces.rend()); g_part = double(g_got) / std::max<size_t>(g_all, 1); g_exact = g_part; compiler_begin(g_args.data(), int(g_args.size()), GaveUp); Say("%zu pieces, %zu of them kept", g_whole, kept);
    pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, size_t{16} << 20); pthread_t id[kThreads]; g_compile_from = Now();
    for (int i = 0; i < kThreads; i++) if (pthread_create(&id[i], &at, Compile, reinterpret_cast<void*>(intptr_t(i)))) Stop("The game could not be built", "The PS5 gave no thread.", kAgain);
    for (auto t : id) pthread_join(t, nullptr);
    if (g_bad) Stop("The game could not be built", "A part failed. There may be too little free space.", kAgain);
    Say("COMPILED %zu pieces in %.1f s, most memory %.2f GB, %zu MB given back", size_t(g_done), Now() - t1, g_most / 1073741824.0, fast_heap_release() >> 20);
    g_left = 0; Show({"Almost there", "Putting the game together", "", base + rest * .99, 1, 0, 2}); const std::string made = kBuild + "/game_code.so";
    std::vector<std::string> l{"-m", "elf_x86_64", "-shared", "-s", "-z", "max-page-size=0x4000", "-z", "now", "--hash-style=both", "--no-gc-sections", "--threads=8", "-T", kKit + "/game.ld", "-soname", "game_code.so", "--version-script=" + kKit + "/game.map", "-o", made, kKit + "/game_glue.o"};
    for (auto& p : names) l.push_back(kPieces + "/" + p + ".o");
    std::vector<const char*> lp; for (auto& s : l) lp.push_back(s.c_str());
    if (!linker_run(lp.data(), int(lp.size()), LinkSays)) { std::filesystem::remove_all(kPieces, e); Stop("The game could not be put together", "There may be too little free space.", kAgain); }
    Say("HASH %s", disc::Sha256(made).c_str());
    if (rename(made.c_str(), "/app0/game_code.so") || !Put("/app0/game_code.key", key.data(), key.size())) Stop("The game could not be saved", "The PS5 can't write to the app's folder.", kAgain);
    if (access("/app0/keep_build.txt", F_OK) != 0) std::filesystem::remove_all(kBuild, e);
    std::filesystem::remove_all("/app0/setup_root", e); g_exact = 1; Say("FINISHED in %.0f s", Now() - t0); sceKernelUsleep(1200000);
    Start();
  } catch (const std::exception& x) { Stop("The setup stopped", x.what(), kAgain); } catch (...) { Stop("The setup stopped", "Unknown problem.", kAgain); }
}
int main(int, char**) {
  g_file = open("/app0/setup.txt", O_WRONLY | O_CREAT | O_TRUNC, 0666); const char* step = ""; const int no = screen_open(&step); if (no < 0) { Say("no picture: %s 0x%08x", step, no); Tell("Project 8 setup: no picture. See setup.txt in the app's folder."); }
  pthread_t p; const bool test = access("/app0/test.txt", F_OK) == 0; if (test) { g_shown.resize(size_t(SCREEN_WIDTH) * SCREEN_HEIGHT); for (int port : {9977, 9978}) pthread_create(&p, nullptr, Serve, reinterpret_cast<void*>(intptr_t(port))); }
  pthread_create(&p, nullptr, Watch, nullptr); mkdir("/app0/setup_root", 0777); setenv("HOME", "/app0/setup_root", 1); Say("setup started");
  if (no >= 0 && loading_begin(kKit.c_str())) { Show({"Getting ready", "", "", 0, .01, 0, 2}); pthread_create(&p, nullptr, Picture, nullptr); } else Say("no picture");
  pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, size_t{64} << 20); if (const int rc = pthread_create(&p, &a, Build, nullptr)) Say("no thread: %d", rc); for (;;) sceKernelUsleep(1000000);
}
