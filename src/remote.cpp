// Lets a test on the Mac steer the game and fetch its test files without the PS5's file helper, which once hung for good on a write into
// the game's folder while the game was reading it. One request a connection:
//   run <bytes>\n<control lines>   -> ok\n
//   list\n                         -> <size> <name>\n for each file in /app0
//   get <name>\n                   -> <size>\n<bytes>     (-1 when there is no such file)
//   del <name>\n                   -> ok\n
#include "remote.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

namespace {
constexpr int kPort = 9977;

bool Send(int to, const void* data, size_t size) {
  for (const char* at = static_cast<const char*>(data); size;) {
    const ssize_t sent = send(to, at, size, MSG_NOSIGNAL);
    if (sent <= 0) return false;
    at += sent;
    size -= size_t(sent);
  }
  return true;
}
bool Send(int to, const std::string& text) { return Send(to, text.data(), text.size()); }

void Serve(int from, void (*run)(const std::string&)) {
  std::string line;
  for (char c; line.size() < 300 && recv(from, &c, 1, 0) == 1 && c != '\n';) line += c;
  const std::string name = line.size() > 4 ? line.substr(4) : "", path = "/app0/" + name;
  const bool plain = !name.empty() && name.find('/') == std::string::npos;
  struct stat info;
  if (line.rfind("run ", 0) == 0) {
    const size_t size = strtoul(name.c_str(), nullptr, 10);
    if (size > 65536) return;
    std::string text(size, 0);
    for (size_t have = 0; have < size;) {
      const ssize_t got = recv(from, text.data() + have, size - have, 0);
      if (got <= 0) return;
      have += size_t(got);
    }
    run(text);
    Send(from, "ok\n");
  } else if (line == "list") {
    std::string out;
    if (DIR* d = opendir("/app0")) {
      while (const dirent* e = readdir(d))
        if (stat((std::string("/app0/") + e->d_name).c_str(), &info) == 0 && S_ISREG(info.st_mode)) out += std::to_string(info.st_size) + " " + e->d_name + "\n";
      closedir(d);
    }
    Send(from, out);
  } else if (line.rfind("get ", 0) == 0 && plain) {
    FILE* f = stat(path.c_str(), &info) == 0 ? fopen(path.c_str(), "r") : nullptr;
    if (!f) { Send(from, "-1\n"); return; }
    std::vector<char> part(1 << 18);
    size_t left = size_t(info.st_size);
    bool good = Send(from, std::to_string(left) + "\n");
    while (good && left) {
      const size_t got = fread(part.data(), 1, std::min(left, part.size()), f);
      if (!got) break;
      good = Send(from, part.data(), got);
      left -= got;
    }
    fclose(f);
  } else if (line == "thumb" && !stat("/app0/tv.raw", &info)) {
    // The TV picture at half its width and height: a quarter of the wait.
    FILE* f = fopen("/app0/tv.raw", "r");
    unsigned head[4];
    if (!f || fread(head, 4, 4, f) != 4 || size_t(info.st_size) != 16 + size_t(head[0]) * head[1] * 4) { if (f) fclose(f); Send(from, "-1\n"); return; }
    const unsigned w = head[0], h = head[1];
    head[0] = w / 2, head[1] = h / 2;
    std::vector<unsigned> row(w);
    std::vector<char> out(16 + size_t(w / 2) * (h / 2) * 4);
    memcpy(out.data(), head, 16);
    auto* to = reinterpret_cast<unsigned*>(out.data() + 16);
    for (unsigned y = 0; y < h; y++) {
      if (fread(row.data(), 4, w, f) != w) break;
      if (y % 2 == 0 && y / 2 < h / 2) for (unsigned x = 0; x < w / 2; x++) *to++ = row[x * 2];
    }
    fclose(f);
    if (Send(from, std::to_string(out.size()) + "\n")) Send(from, out.data(), out.size());
  } else if (line.rfind("del ", 0) == 0 && plain) {
    unlink(path.c_str());
    Send(from, "ok\n");
  }
}
}  // namespace

bool p8_remote(void (*run)(const std::string& lines)) {
  char peer[64] = "";
  if (FILE* f = fopen("/app0/test.txt", "r")) {
    if (fscanf(f, "%63s", peer) != 1) peer[0] = 0;
    fclose(f);
  }
  in_addr allowed{};
  if (inet_pton(AF_INET, peer, &allowed) != 1) return false;
  const int door = socket(AF_INET, SOCK_STREAM, 0);
  if (door < 0) return false;
  const int yes = 1;
  setsockopt(door, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
  sockaddr_in here{};
  here.sin_len = sizeof here;
  here.sin_family = AF_INET;
  here.sin_port = htons(kPort);
  if (bind(door, reinterpret_cast<sockaddr*>(&here), sizeof here) != 0 || listen(door, 4) != 0) { close(door); return false; }
  for (;;) {
    sockaddr_in who{};
    socklen_t size = sizeof who;
    const int from = accept(door, reinterpret_cast<sockaddr*>(&who), &size);
    if (from < 0) { std::this_thread::sleep_for(std::chrono::seconds(1)); continue; }
    if (who.sin_addr.s_addr == allowed.s_addr) {
      const timeval limit{10, 0};  // a computer that went away does not hold the game's test thread
      setsockopt(from, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
      setsockopt(from, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);
      Serve(from, run);
    }
    close(from);
  }
}
