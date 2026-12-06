// Copyright (c) 2026 Arsakia Gems Team. All rights reserved.
// Creator: GodMoor (Arsakia Gems). See LICENSE: no copying, modification or redistribution without written permission.
// agbot - headless SA-MP 0.3.7 client. Portable: Linux, Android (Termux), Windows, any CPU (little-endian).
// Live log only: kept in a small RAM ring, streamed to 127.0.0.1:<log_port>. Nothing is written to disk.
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define CLOSESOCK closesocket
#define BADSOCK INVALID_SOCKET
#define WOULDBLOCK_ERR (WSAGetLastError() == WSAEWOULDBLOCK)
#define SEND_FLAGS 0
#else
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
typedef int sock_t;
#define CLOSESOCK close
#define BADSOCK (-1)
#define WOULDBLOCK_ERR (errno == EAGAIN || errno == EWOULDBLOCK)
#ifdef MSG_NOSIGNAL
#define SEND_FLAGS MSG_NOSIGNAL
#else
#define SEND_FLAGS 0
#endif
#endif
#include "agnet.h"
#include <time.h>
#include <signal.h>

static volatile sig_atomic_t g_stop = 0, g_reload = 0;
static void onSig(int s) {
#ifdef SIGHUP
  if (s == SIGHUP) { g_reload = 1; return; }
#endif
  (void)s; g_stop = 1;
}

struct Conf {
  char user[32] = "", pass[40] = "", host[128] = "";
  int port = 7777, classId = 19, startHour = 0, endHour = 10, maxBackoff = 300, utcOffsetMin = 210, logPort = 7788;
};
static Conf cfg;
static sock_t sock = BADSOCK, lsock = BADSOCK;
static sockaddr_in dst;
static bool g_console = false;

static void setNonBlock(sock_t s) {
#ifdef _WIN32
  u_long m = 1; ioctlsocket(s, FIONBIO, &m);
#else
  fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
}
static bool loadConf(const char* path, Conf& c, bool quiet = false) {
  FILE* f = fopen(path, "r"); if (!f) { if (!quiet) fprintf(stderr, "cannot open %s\n", path); return false; }
  char line[256];
  while (fgets(line, sizeof line, f)) {
    char* p = line; while (*p == ' ' || *p == '\t') p++;
    if (*p == '#' || *p == '\n' || *p == '\r' || !*p) continue;
    char* eq = strchr(p, '='); if (!eq) continue; *eq = 0;
    char* k = p; char* v = eq + 1;
    for (char* e = k + strlen(k); e > k && (e[-1] == ' ' || e[-1] == '\t'); ) *--e = 0;
    while (*v == ' ' || *v == '\t') v++;
    v[strcspn(v, "\r\n")] = 0;
    if (!strcmp(k, "username")) snprintf(c.user, sizeof c.user, "%s", v);
    else if (!strcmp(k, "password")) snprintf(c.pass, sizeof c.pass, "%s", v);
    else if (!strcmp(k, "server")) snprintf(c.host, sizeof c.host, "%s", v);
    else if (!strcmp(k, "port")) c.port = atoi(v);
    else if (!strcmp(k, "class_id")) c.classId = atoi(v);
    else if (!strcmp(k, "start_hour")) c.startHour = atoi(v);
    else if (!strcmp(k, "end_hour")) c.endHour = atoi(v);
    else if (!strcmp(k, "utc_offset_minutes")) c.utcOffsetMin = atoi(v);
    else if (!strcmp(k, "max_backoff")) c.maxBackoff = atoi(v);
    else if (!strcmp(k, "log_port")) c.logPort = atoi(v);
  }
  fclose(f);
  if (c.maxBackoff < 10) c.maxBackoff = 10;
  return true;
}
static bool confOk(const Conf& c) {
  if (!c.user[0] || !c.host[0]) { fprintf(stderr, "config: username and server are required\n"); return false; }
  return true;
}

static uint32_t nowMs() {
#ifdef _WIN32
  return (uint32_t)GetTickCount();
#else
  timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000u + t.tv_nsec / 1000000u);
#endif
}
static tm localTm() { time_t t = time(0) + (time_t)cfg.utcOffsetMin * 60; return *gmtime(&t); }
static void sendUdp(const uint8_t* d, int n) { sendto(sock, (const char*)d, n, 0, (sockaddr*)&dst, sizeof dst); }

// ---- live log: RAM ring + loopback stream ----
enum { RING = 128, LINE = 176, MAXCLI = 4 };
static char ring[RING][LINE]; static int ringN = 0;
static sock_t cli[MAXCLI];
static void cliSend(int i, const char* s, size_t n) {
  if (cli[i] == BADSOCK) return;
  if (send(cli[i], s, (int)n, SEND_FLAGS) < 0 && !WOULDBLOCK_ERR) { CLOSESOCK(cli[i]); cli[i] = BADSOCK; }
}
static void onLog(int lvl, const char* m) {
  static const char* nm[] = {"INFO", "OK", "WARN", "ERROR", "CHAT"};
  tm lt = localTm();
  char l[LINE]; int n = snprintf(l, sizeof l - 1, "%02d:%02d:%02d [%s] %s", lt.tm_hour, lt.tm_min, lt.tm_sec, nm[lvl >= 0 && lvl < 5 ? lvl : 0], m);
  if (n < 0) return;
  if (n > LINE - 2) n = LINE - 2;
  l[n++] = '\n'; l[n] = 0;
  memcpy(ring[ringN % RING], l, n + 1); ringN++;
  if (g_console) { fputs(l, stdout); fflush(stdout); }
  for (int i = 0; i < MAXCLI; i++) cliSend(i, l, n);
}
static void acceptClients() {
  for (;;) {
    sock_t c = accept(lsock, 0, 0); if (c == BADSOCK) return;
    setNonBlock(c);
    int slot = -1; for (int i = 0; i < MAXCLI; i++) if (cli[i] == BADSOCK) { slot = i; break; }
    if (slot < 0) { CLOSESOCK(c); continue; }
    cli[slot] = c;
    int start = ringN > RING ? ringN - RING : 0;
    for (int i = start; i < ringN; i++) cliSend(slot, ring[i % RING], strlen(ring[i % RING]));
  }
}
static bool startLogServer() {
  if (cfg.logPort <= 0) return false;
  lsock = socket(AF_INET, SOCK_STREAM, 0); if (lsock == BADSOCK) return false;
  int one = 1; setsockopt(lsock, SOL_SOCKET, SO_REUSEADDR, (const char*)&one, sizeof one);
  sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(cfg.logPort); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (bind(lsock, (sockaddr*)&a, sizeof a) || listen(lsock, 4)) { CLOSESOCK(lsock); lsock = BADSOCK; return false; }
  setNonBlock(lsock); return true;
}
static bool inWindow() {
  int h = localTm().tm_hour;
  if (cfg.startHour == cfg.endHour) return true;
  return cfg.startHour < cfg.endHour ? (h >= cfg.startHour && h < cfg.endHour) : (h >= cfg.startHour || h < cfg.endHour);
}
static bool resolve() {
  memset(&dst, 0, sizeof dst); dst.sin_family = AF_INET; dst.sin_port = htons(cfg.port);
  if (inet_pton(AF_INET, cfg.host, &dst.sin_addr) == 1) return true;
  addrinfo hints; memset(&hints, 0, sizeof hints); hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
  addrinfo* res = 0;
  if (getaddrinfo(cfg.host, 0, &hints, &res) || !res) return false;
  dst.sin_addr = ((sockaddr_in*)res->ai_addr)->sin_addr; freeaddrinfo(res); return true;
}
static void msleepSock(int ms) { timeval tv; tv.tv_sec = ms / 1000; tv.tv_usec = (ms % 1000) * 1000; select(0, 0, 0, 0, &tv); }

// `agbot --watch [config]` : print the live log of a running agbot
static int watchMode(const char* path) {
  Conf c; loadConf(path, c, true);
  sock_t s = socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(c.logPort); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (s == BADSOCK || connect(s, (sockaddr*)&a, sizeof a)) { fprintf(stderr, "agbot is not running (port %d)\n", c.logPort); return 1; }
  char b[512]; int n;
  while ((n = recv(s, b, sizeof b, 0)) > 0) { fwrite(b, 1, n, stdout); fflush(stdout); }
  return 0;
}

int main(int argc, char** argv) {
  const char* path = 0; bool watch = false;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "-f") || !strcmp(argv[i], "--foreground")) g_console = true;
    else if (!strcmp(argv[i], "--watch")) watch = true;
    else path = argv[i];
  }
  if (!path) { FILE* t = fopen("agbot.conf", "r"); if (t) { fclose(t); path = "agbot.conf"; } else path = "/etc/agbot/agbot.conf"; }
#ifdef _WIN32
  WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
  if (watch) return watchMode(path);
  if (!loadConf(path, cfg) || !confOk(cfg)) return 1;
  signal(SIGINT, onSig); signal(SIGTERM, onSig);
#ifdef SIGHUP
  signal(SIGHUP, onSig);
#endif
  srand((unsigned)time(0) ^ (unsigned)nowMs());
  for (int i = 0; i < MAXCLI; i++) cli[i] = BADSOCK;
  sock = socket(AF_INET, SOCK_DGRAM, 0); if (sock == BADSOCK) { fprintf(stderr, "socket failed\n"); return 1; }
  setNonBlock(sock);
#ifdef _WIN32
  { DWORD b = 0, r = 0; WSAIoctl(sock, _WSAIOW(IOC_VENDOR, 12), &b, sizeof b, 0, 0, &r, 0, 0); }
#endif
  static SampNet net;
  net.sendUdp = sendUdp; net.nowMs = nowMs; net.logCb = onLog; net.classId = cfg.classId;
  if (!startLogServer()) fprintf(stderr, "note: live log port %d unavailable\n", cfg.logPort);
  onLog(0, "agbot by Arsakia Gems Team - creator GodMoor");
  onLog(0, "Live log only, nothing is saved");
  bool active = false; uint32_t lastRecon = 0, streak = 0, onlineSince = 0, lastResolve = 0, nextResolve = 0;
  uint8_t rx[1500];
  while (!g_stop) {
    if (g_reload) {
      g_reload = 0; Conf c; if (loadConf(path, c) && confOk(c)) { cfg = c; net.classId = cfg.classId; onLog(1, "config reloaded"); }
    }
    uint32_t now = nowMs();
    bool want = inWindow();
    if (want && !active && (int32_t)(now - nextResolve) >= 0) {
      if (!resolve()) { onLog(3, "DNS resolve failed, retry in 30s"); nextResolve = now + 30000; }
      else {
        uint8_t ip[4]; memcpy(ip, &dst.sin_addr, 4);
        net.begin(cfg.user, cfg.pass, ip, cfg.port); net.classId = cfg.classId;
        net.startConnect(); active = true; streak = 0; lastRecon = net.reconnects; lastResolve = now; onlineSince = 0;
        onLog(1, "schedule: window open, connecting");
      }
    } else if (!want && active) {
      if (net.state >= NS_JOINING && net.state != NS_WAIT) for (int i = 0; i < 3; i++) net.sendByte(P_DISCONNECT, REL_UNREL);
      net.state = NS_IDLE; active = false; onLog(0, "schedule: window closed, offline");
    }
    fd_set rf; FD_ZERO(&rf); int mx = 0;
    FD_SET(sock, &rf); mx = (int)sock;
    if (lsock != BADSOCK) { FD_SET(lsock, &rf); if ((int)lsock > mx) mx = (int)lsock; }
    for (int i = 0; i < MAXCLI; i++) if (cli[i] != BADSOCK) { FD_SET(cli[i], &rf); if ((int)cli[i] > mx) mx = (int)cli[i]; }
    timeval tv; tv.tv_sec = 0; tv.tv_usec = active ? 15000 : 500000;
    if (select(mx + 1, &rf, 0, 0, &tv) > 0) {
      if (FD_ISSET(sock, &rf)) for (int i = 0; i < 64; i++) {
        int r = recv(sock, (char*)rx, sizeof rx, 0); if (r <= 0) break;
        if (active) net.onRx(rx, r);
      }
      if (lsock != BADSOCK && FD_ISSET(lsock, &rf)) acceptClients();
      for (int i = 0; i < MAXCLI; i++) if (cli[i] != BADSOCK && FD_ISSET(cli[i], &rf)) {
        char d[64]; int r = recv(cli[i], d, sizeof d, 0);
        if (r == 0 || (r < 0 && !WOULDBLOCK_ERR)) { CLOSESOCK(cli[i]); cli[i] = BADSOCK; }
      }
    }
    if (!active) continue;
    net.update();
    now = nowMs();
    if (net.reconnects != lastRecon) {   // exponential backoff: never hammer a server that bans/full
      lastRecon = net.reconnects; streak++;
      uint32_t cap = (uint32_t)cfg.maxBackoff * 1000, d = 10000;
      for (uint32_t i = 1; i < streak && d < cap; i++) d *= 2;
      if (d > cap) d = cap;
      if ((int32_t)(net.tSleep - now) < (int32_t)d) net.tSleep = now + d;
      onLog(2, "next attempt delayed (backoff)");
      if (now - lastResolve > 60000 && resolve()) lastResolve = now;
    }
    if (net.state == NS_ONLINE) { if (!onlineSince) onlineSince = now; if (now - onlineSince > 60000) streak = 0; }
    else onlineSince = 0;
  }
  if (active && net.state >= NS_JOINING && net.state != NS_WAIT) for (int i = 0; i < 3; i++) net.sendByte(P_DISCONNECT, REL_UNREL);
  onLog(0, "agbot stopped");
  (void)msleepSock;
  return 0;
}
