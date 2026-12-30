// Project 8 on PS5: the console starts a title with no arguments, no home folder and a small main stack.
// This gives the game its arguments and runs its own main on a thread with room.
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fcntl.h>
#include <pthread.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

extern "C" {
int sceKernelUsleep(unsigned);
int sceSystemServiceHideSplashScreen(void);
int __real_main(int, char**);
#if P8_SPLIT
int p8_connect_game(const char* path);
int sceKernelSendNotificationRequest(int device, void* request, size_t size, int blocking);
int sceSystemServiceLoadExec(const char* path, const char* const* argv);
#endif
__attribute__((visibility("hidden"))) void* __dso_handle = nullptr;
}

static int g_log = -1;
static void Say(const std::string& line) {
  if (g_log >= 0) (void)write(g_log, (line + "\n").c_str(), line.size() + 1);
}

#if P8_SPLIT
/** A message in the corner of the TV. */
static void Tell(const char* text) {
  static struct { int head[11]; char icon_from_uri; char message[3075]; } request;  // 3120 bytes, the text at byte 45
  static_assert(sizeof request == 3120);
  snprintf(request.message, 1024, "%s", text);
  sceKernelSendNotificationRequest(0, &request, sizeof request, 0);
}
static std::string FirstLine(const char* path) {
  char line[200] = ""; if (FILE* f = fopen(path, "r")) { if (!fgets(line, sizeof line, f)) line[0] = 0; fclose(f); }
  std::string s(line); while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back(); return s;
}
/** The setup is a program of its own that runs once. It makes game_code.so on this console and notes for which version of the app. */
static bool SetupNeeded() {
  const std::string want = FirstLine("/app0/kit/version.txt");
  // The disc: its files in the folder, or image.txt with the place of the .iso, which may have been moved or unplugged
  const std::string image = FirstLine("/app0/disc/image.txt");
  if (access("/app0/disc/default.xex", F_OK) != 0 || (!image.empty() && access(image.c_str(), F_OK) != 0)) return true;
  // The PS5 button pictures, made from the player's disc (setup writes the note even if a picture was left as it is)
  const std::string buttons = FirstLine("/app0/kit/buttons.txt");
  if (!buttons.empty() && FirstLine("/app0/buttons.key") != buttons) return true;
  // The HD menu comes with an update: setup makes it in a moment, the built game stays.
  if (const auto menu = FirstLine("/app0/kit/menu.txt"); !menu.empty() && FirstLine("/app0/menu.key") != menu && access("/app0/setup.bin", F_OK) == 0) return true;
  return access("/app0/game_code.so", F_OK) != 0 || (!want.empty() && FirstLine("/app0/game_code.key") != want);
}
#endif

static void* Run(void*) {
  std::vector<std::string> args = {"thps_p8", "--game_data_root=/app0/disc", "--user_data_root=/app0/user", "--cache_root=/app0/cache",
                                   "--log_level=info"};
  // One more argument per line, so a test run needs no new build.
  if (FILE* f = fopen("/app0/args.txt", "r")) {
    char line[512];
    while (fgets(line, sizeof line, f)) {
      std::string s(line);
      while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
      // "env NAME=VALUE" sets a variable, for the graphics driver.
      if (const size_t eq = s.find('='); s.rfind("env ", 0) == 0 && eq != std::string::npos) setenv(s.substr(4, eq - 4).c_str(), s.substr(eq + 1).c_str(), 1);
      else if (!s.empty() && s[0] != '#') args.push_back(s);
    }
    fclose(f);
  }
  // Scripted test runs keep their hands off the player's saves.
  if (access("/app0/test.txt", F_OK) == 0) args[2] = "--user_data_root=/app0/user_test";
#if P8_SPLIT
#endif
  std::vector<char*> argv;
  for (auto& a : args) { Say("arg " + a); argv.push_back(a.data()); }
  argv.push_back(nullptr);
  const int code = __real_main(int(args.size()), argv.data());
  Say("the game's main returned " + std::to_string(code));
  fflush(nullptr);
  _exit(code);
}

extern "C" int __wrap_main(int, char**) {
  g_log = open("/app0/log.txt", O_WRONLY | O_CREAT | O_TRUNC, 0666);
  Say("Project 8 start-up, built " __DATE__ " " __TIME__);
  for (const char* d : {"/app0/user", "/app0/cache", "/app0/logs"}) mkdir(d, 0777);
  setenv("HOME", "/app0/user", 1);
  setenv("THPS_P8_LOG_DIR", "/app0/logs", 1);
  if (freopen("/app0/errors.txt", "w", stderr)) setvbuf(stderr, nullptr, _IOLBF, 0);
  if (freopen("/app0/output.txt", "w", stdout)) setvbuf(stdout, nullptr, _IOLBF, 0);
#if P8_SPLIT
  if (SetupNeeded()) {
    Say("starting the setup");
    const int no = access("/app0/setup.bin", F_OK) == 0 ? sceSystemServiceLoadExec("/app0/setup.bin", nullptr) : -1;
    char text[160]; snprintf(text, sizeof text, "Project 8: the setup could not be started (0x%08x). Install the app again.", unsigned(no));
    Say(text); Tell(text); sceKernelUsleep(3000000); _exit(1);
  }
  const int game_code = p8_connect_game("/app0/game_code.so");
  Say("game code: " + std::to_string(game_code));
  if (game_code != 0) {
    unlink("/app0/game_code.key");  // so the next start makes it again
    Tell("Project 8: the game code could not be loaded. Open the app again to build it once more.");
    sceKernelUsleep(3000000);
    _exit(1);
  }
#endif
  pthread_t thread;
  pthread_attr_t attributes;
  pthread_attr_init(&attributes);
  pthread_attr_setstacksize(&attributes, size_t{16} << 20);
  Say("main thread: " + std::to_string(pthread_create(&thread, &attributes, Run, nullptr)));
  for (int i = 1;; i++) {
    sceKernelUsleep(5000000);
    if (i <= 60) Say("alive " + std::to_string(i * 5) + " s");
  }
}
