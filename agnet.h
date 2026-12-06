// Copyright (c) 2026 Arsakia Gems Team. All rights reserved.
// Creator: GodMoor (Arsakia Gems). See LICENSE: no copying, modification or redistribution without written permission.
// net.h - minimal SA-MP 0.3.7 (RakNet 3.x) client core, ported from AGRakClient
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

// ============================ BitStream ============================
struct BS {
  uint8_t buf[640];
  int bits, rd;
  void clear() { memset(buf, 0, sizeof(buf)); bits = 0; rd = 0; }
  BS() { clear(); }
  void load(const uint8_t* d, int bytes) { clear(); if (bytes > (int)sizeof(buf)) bytes = sizeof(buf); memcpy(buf, d, bytes); bits = bytes * 8; }
  // ---- write ----
  void wbits(const uint8_t* in, int n, bool rightAlign) {
    if (n <= 0 || bits + n > (int)sizeof(buf) * 8 - 8) return;
    int off = 0;
    while (n > 0) {
      uint8_t b = in[off];
      if (n < 8 && rightAlign) b <<= (8 - n);
      int m = bits & 7;
      if (m == 0) buf[bits >> 3] = b;
      else {
        buf[bits >> 3] |= b >> m;
        if (8 - m < n) buf[(bits >> 3) + 1] = (uint8_t)(b << (8 - m));
      }
      bits += (n >= 8) ? 8 : n;
      n -= 8; off++;
    }
  }
  void wbytes(const void* p, int nbytes) { wbits((const uint8_t*)p, nbytes * 8, true); }
  void w1(bool b) { uint8_t v = b ? 1 : 0; wbits(&v, 1, true); }
  void w8(uint8_t v) { wbytes(&v, 1); }
  void w16(uint16_t v) { wbytes(&v, 2); }
  void w32(uint32_t v) { wbytes(&v, 4); }
  void wf(float v) { wbytes(&v, 4); }
  void wcomp(const uint8_t* le, int size) {          // unsigned compressed
    int cur = size - 1;
    while (cur > 0) {
      if (le[cur] == 0) w1(true);
      else { w1(false); wbits(le, (cur + 1) * 8, true); return; }
      cur--;
    }
    if ((le[cur] & 0xF0) == 0) { w1(true); wbits(le + cur, 4, true); }
    else { w1(false); wbits(le + cur, 8, true); }
  }
  void wcomp16(uint16_t v) { wcomp((uint8_t*)&v, 2); }
  void wcomp32(uint32_t v) { wcomp((uint8_t*)&v, 4); }
  void walign(const uint8_t* d, int nbytes) {
    bits = (bits + 7) & ~7;
    if (bits + nbytes * 8 > (int)sizeof(buf) * 8) return;
    memcpy(buf + (bits >> 3), d, nbytes); bits += nbytes * 8;
  }
  // ---- read ----
  bool rbits(uint8_t* out, int n, bool alignRight = true) {
    if (n <= 0 || rd + n > bits) return false;
    int off = 0;
    while (n > 0) {
      int take = n >= 8 ? 8 : n;
      int bi = rd >> 3, m = rd & 7;
      uint16_t v = (uint16_t)(buf[bi] << 8) | (bi + 1 < (int)sizeof(buf) ? buf[bi + 1] : 0);
      uint8_t b = (v >> (8 - m)) & 0xFF;
      if (take < 8) { b &= (uint8_t)(0xFF << (8 - take)); if (alignRight) b >>= (8 - take); }
      out[off++] = b; rd += take; n -= take;
    }
    return true;
  }
  bool r1(bool& b) { uint8_t v; if (!rbits(&v, 1)) return false; b = v & 1; return true; }
  bool r8(uint8_t& v) { return rbits(&v, 8); }
  bool r16(uint16_t& v) { return rbits((uint8_t*)&v, 16); }
  bool r32(uint32_t& v) { return rbits((uint8_t*)&v, 32); }
  bool rf(float& v) { return rbits((uint8_t*)&v, 32); }
  bool rcomp(uint8_t* out, int size) {
    memset(out, 0, size);
    int cur = size - 1;
    while (cur > 0) {
      bool b; if (!r1(b)) return false;
      if (b) { out[cur] = 0; cur--; }
      else return rbits(out, (cur + 1) * 8);
    }
    bool b; if (!r1(b)) return false;
    if (b) { if (!rbits(out + cur, 4)) return false; }
    else { if (!rbits(out + cur, 8)) return false; }
    return true;
  }
  bool rcomp16(uint16_t& v) { return rcomp((uint8_t*)&v, 2); }
  bool rcomp32(uint32_t& v) { return rcomp((uint8_t*)&v, 4); }
  bool ralign(uint8_t* out, int nbytes) {
    rd = (rd + 7) & ~7;
    if (rd + nbytes * 8 > bits) return false;
    memcpy(out, buf + (rd >> 3), nbytes); rd += nbytes * 8; return true;
  }
  int unread() const { return bits - rd; }
};

// ============================ Auth key (SHA1 + transform) ============================
static void agSHA1(const char* message, uint32_t* out) {
  uint32_t h0 = 0x67452301, h1 = 0xEFCDAB89, h2 = 0x98BADCFE, h3 = 0x10325476, h4 = 0xC3D2E1F0;
  uint32_t len = (uint32_t)strlen(message);
  uint64_t bitlen = (uint64_t)len * 8;
  uint32_t complement = (55 - (len % 56)) + 8 * ((len + 8) / 64);
  uint32_t newlen = len + complement + 8 + 1;
  uint8_t pm[512];
  if (newlen > sizeof(pm)) return;
  memset(pm, 0, newlen);
  memcpy(pm, message, len);
  pm[len] = 0x80;
  for (int i = 0; i < 8; i++) pm[len + 1 + complement + i] = (uint8_t)(bitlen >> (56 - 8 * i));
  uint32_t chunks = newlen / 64;
  uint32_t w[80];
  for (uint32_t x = 0; x < chunks; x++) {
    for (uint32_t i = 0; i < 16; i++) {
      const uint8_t* p = &pm[x * 64 + i * 4];
      w[i] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    }
    for (uint32_t i = 16; i <= 79; i++) {
      uint32_t t = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
      w[i] = (t << 1) | (t >> 31);
    }
    uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
    for (uint32_t i = 0; i <= 79; i++) {
      uint32_t f, k;
      if (i <= 19) { f = (b & c) | ((~b) & d); k = 0x5A827999; }
      else if (i <= 39) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
      else if (i <= 59) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
      else { f = b ^ c ^ d; k = 0xCA62C1D6; }
      uint32_t temp = ((a << 5) | (a >> 27)) + f + e + k + w[i];
      e = d; d = c; c = (b << 30) | (b >> 2); b = a; a = temp;
    }
    h0 += a; h1 += b; h2 += c; h3 += d; h4 += e;
  }
  out[0] = h0; out[1] = h1; out[2] = h2; out[3] = h3; out[4] = h4;
}
static const uint8_t AUTH_TT[100] = {
  0x89,0x50,0x4E,0x47,0x0D,0x0A,0x1A,0x0A,0x00,0x00,0x00,0x0D,0x49,0x48,0x44,0x52,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x80,
  0x08,0x06,0x00,0x00,0x00,0xE4,0xB5,0xB7,0x0A,0x00,0x00,0x00,0x09,0x70,0x48,0x59,0x73,0x00,0x00,0x0B,0x13,0x00,0x00,0x0B,
  0x13,0x01,0x00,0x9A,0x9C,0x18,0x00,0x00,0x00,0x04,0x67,0x41,0x4D,0x41,0x00,0x00,0xB1,0x8E,0x7C,0xFB,0x51,0x93,0x00,0x00,
  0x00,0x20,0x63,0x48,0x52,0x4D,0x00,0x00,0x7A,0x25,0x00,0x00,0x80,0x83,0x00,0x00,0xF9,0xFF,0x00,0x00,0x80,0xE9,0x00,0x00,
  0x75,0x30,0x00,0x00 };
static const uint8_t AUTH_CODE[20] = {0xFF,0x25,0x34,0x39,0x4D,0x00,0x90,0x90,0x90,0x90,0x56,0x57,0x50,0x8B,0x44,0x24,0x14,0x8D,0x0C,0x80};
static uint8_t agTransform(uint8_t value, uint8_t xorr) {
  uint8_t r = value;
  for (uint8_t i = 0; i < 100; i++) r = r ^ AUTH_TT[i] ^ xorr;
  return r;
}
static char agHexCh(uint8_t a) { char r = a + '0'; if (a + '0' > '9') r = a + '7'; return r; }
static void genAuthKey(char* buf, const char* authIn) {
  uint32_t out[5]; uint8_t* pb = (uint8_t*)out;
  agSHA1(authIn, out);
  for (uint8_t i = 0; i < 5; i++)   pb[i] = agTransform(pb[i], 0x2F);
  for (uint8_t i = 5; i < 10; i++)  pb[i] = agTransform(pb[i], 0x45);
  for (uint8_t i = 10; i < 15; i++) pb[i] = agTransform(pb[i], 0x6F);
  for (uint8_t i = 15; i < 20; i++) pb[i] = agTransform(pb[i], 0xDB);
  for (uint8_t i = 0; i < 20; i++)  pb[i] ^= AUTH_CODE[i];
  for (int i = 0, j = 0; i < 40; j++) { buf[i++] = agHexCh(pb[j] >> 4); buf[i++] = agHexCh(pb[j] & 0xF); }
  buf[40] = 0;
}
// random "gpci" string (same idea as the original: random alnum * factor, printed as hex)
static int genGpci(char* buf, uint32_t factor) {
  static const char an[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
  alignas(4) uint8_t out[24];
  for (int i = 0; i < 24; i++) out[i] = an[rand() % (sizeof(an) - 1)];
  out[23] = 0;
  uint32_t* wd = (uint32_t*)out; uint64_t carry = 0;
  for (int i = 0; i < 6; i++) { uint64_t t = (uint64_t)wd[i] * factor + carry; wd[i] = (uint32_t)t; carry = t >> 32; }
  int pos = 0; bool nz = false;
  for (int i = 0; i < 24; i++) {
    uint8_t hi = out[i] >> 4, lo = out[i] & 0xF;
    if (nz || hi) { buf[pos++] = hi > 9 ? hi + 55 : hi + 48; nz = true; }
    if (nz || lo) { buf[pos++] = lo > 9 ? lo + 55 : lo + 48; nz = true; }
  }
  if (!pos) buf[pos++] = '0';
  buf[pos] = 0; return pos;
}

// ============================ Protocol ============================
static const uint8_t SAMP_ENCR[256] = { 0x27, 0x69, 0xFD, 0x87, 0x60, 0x7D, 0x83, 0x02, 0xF2, 0x3F, 0x71, 0x99, 0xA3, 0x7C, 0x1B, 0x9D, 0x76, 0x30, 0x23, 0x25, 0xC5, 0x82, 0x9B, 0xEB, 0x1E, 0xFA, 0x46, 0x4F, 0x98, 0xC9, 0x37, 0x88, 0x18, 0xA2, 0x68, 0xD6, 0xD7, 0x22, 0xD1, 0x74, 0x7A, 0x79, 0x2E, 0xD2, 0x6D, 0x48, 0x0F, 0xB1, 0x62, 0x97, 0xBC, 0x8B, 0x59, 0x7F, 0x29, 0xB6, 0xB9, 0x61, 0xBE, 0xC8, 0xC1, 0xC6, 0x40, 0xEF, 0x11, 0x6A, 0xA5, 0xC7, 0x3A, 0xF4, 0x4C, 0x13, 0x6C, 0x2B, 0x1C, 0x54, 0x56, 0x55, 0x53, 0xA8, 0xDC, 0x9C, 0x9A, 0x16, 0xDD, 0xB0, 0xF5, 0x2D, 0xFF, 0xDE, 0x8A, 0x90, 0xFC, 0x95, 0xEC, 0x31, 0x85, 0xC2, 0x01, 0x06, 0xDB, 0x28, 0xD8, 0xEA, 0xA0, 0xDA, 0x10, 0x0E, 0xF0, 0x2A, 0x6B, 0x21, 0xF1, 0x86, 0xFB, 0x65, 0xE1, 0x6F, 0xF6, 0x26, 0x33, 0x39, 0xAE, 0xBF, 0xD4, 0xE4, 0xE9, 0x44, 0x75, 0x3D, 0x63, 0xBD, 0xC0, 0x7B, 0x9E, 0xA6, 0x5C, 0x1F, 0xB2, 0xA4, 0xC4, 0x8D, 0xB3, 0xFE, 0x8F, 0x19, 0x8C, 0x4D, 0x5E, 0x34, 0xCC, 0xF9, 0xB5, 0xF3, 0xF8, 0xA1, 0x50, 0x04, 0x93, 0x73, 0xE0, 0xBA, 0xCB, 0x45, 0x35, 0x1A, 0x49, 0x47, 0x6E, 0x2F, 0x51, 0x12, 0xE2, 0x4A, 0x72, 0x05, 0x66, 0x70, 0xB8, 0xCD, 0x00, 0xE5, 0xBB, 0x24, 0x58, 0xEE, 0xB4, 0x80, 0x81, 0x36, 0xA9, 0x67, 0x5A, 0x4B, 0xE8, 0xCA, 0xCF, 0x9F, 0xE3, 0xAC, 0xAA, 0x14, 0x5B, 0x5F, 0x0A, 0x3B, 0x77, 0x92, 0x09, 0x15, 0x4E, 0x94, 0xAD, 0x17, 0x64, 0x52, 0xD3, 0x38, 0x43, 0x0D, 0x0C, 0x07, 0x3C, 0x1D, 0xAF, 0xED, 0xE7, 0x08, 0xB7, 0x03, 0xE6, 0x8E, 0xAB, 0x91, 0x89, 0x3E, 0x2C, 0x96, 0x42, 0xD9, 0x78, 0xDF, 0xD0, 0x57, 0x5D, 0x84, 0x41, 0x7E, 0xCE, 0xF7, 0x32, 0xC3, 0xD5, 0x20, 0x0B, 0xA7 };
enum { REL_UNREL = 6, REL_UNREL_SEQ = 7, REL_RELIABLE = 8, REL_ORDERED = 9, REL_REL_SEQ = 10 };
enum { P_INT_PING = 6, P_PONG = 9, P_CONN_REQ = 11, P_AUTH = 12, P_RPC = 20, P_DETECT = 23,
       P_OPEN_REQ = 24, P_OPEN_REPLY = 25, P_COOKIE = 26, P_ATTEMPT_FAILED = 29, P_NEW_INCOMING = 30,
       P_NO_FREE = 31, P_DISCONNECT = 32, P_LOST = 33, P_ACCEPTED = 34, P_BANNED = 36, P_BAD_PASS = 37,
       P_TIMESTAMP = 40, P_STATIC = 41, P_STATS = 205, P_PLAYER_SYNC = 207, P_SPECTATOR = 212 };
enum { R_INITGAME = 139, R_CLIENTJOIN = 25, R_REQCLASS = 128, R_REQSPAWN = 129, R_SPAWN = 52,
       R_UPDSCORES = 155, R_REJECTED = 130, R_CLIENTMSG = 93, R_DIALOGRESP = 62, R_SETSPAWNINFO = 68,
       R_SETPOS = 12, R_SETHEALTH = 14, R_MONEY = 18, R_ANGLE = 19, R_RESETMONEY = 20, R_ARMOUR = 66,
       R_SPECTATING = 124, R_DRUNK = 35, R_DIALOG = 61 };
enum NetState { NS_IDLE, NS_WIFI, NS_COOKIE, NS_REPLY, NS_CONNREQ, NS_JOINING, NS_ONLINE, NS_WAIT };

#pragma pack(push, 1)
struct OnFootSync {
  uint16_t lr, ud, keys; float pos[3]; float quat[4]; uint8_t health, armour, weapon, special;
  float speed[3]; float surf[3]; uint16_t surfInfo; int32_t anim;
};
struct SpawnInfo { uint8_t team; int32_t skin; uint8_t unk; float pos[3]; float rot; int32_t w[3]; int32_t ammo[3]; };
#pragma pack(pop)

struct SampNet {
  // hooks
  void (*sendUdp)(const uint8_t*, int) = 0;
  uint32_t (*nowMs)() = 0;
  void (*logCb)(int lvl, const char*) = 0;     // lvl: 0 info, 1 ok, 2 warn, 3 error, 4 chat

  // config
  char user[32] = "", pass[40] = "";
  uint8_t ip[4] = {0, 0, 0, 0}; uint16_t port = 7777; int classId = 19;

  // public state (for UI)
  NetState state = NS_IDLE;
  uint16_t playerId = 0; char host[72] = ""; int money = 0; float health = 100, armour = 0;
  bool logined = false, spawned = false, gameInited = false, joined = false, spectating = false;
  uint32_t connectedAt = 0, lastRx = 0, rxCount = 0, txCount = 0, reconnects = 0;
  int waitLeft = 0;

  // internals
  uint32_t tState = 0, tSleep = 0, tOnfoot = 0, tStats = 0, tPing = 0, tKeep = 0, tScores = 0;
  int tries = 0; bool classReq = false; int drunk = 0, lastMoney = 0, lastDrunk = 0;
  uint16_t msgNum = 0, ordIdx[32], seqIdx[32]; uint32_t challenge = 0;
  float pos[3] = {0, 0, 0}, rot = 0; SpawnInfo si; uint16_t dialogId = 0;
  uint16_t ackQ[24]; int ackN = 0; uint16_t seen[96]; int seenPos = 0;
  struct Rs { bool used; uint16_t msg; uint8_t d[600]; int len; uint32_t t; uint8_t n; } rs[12];
  uint8_t tx[640];

  void L(int lvl, const char* fmt, ...) __attribute__((format(printf, 3, 4))) {
    char b[120]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a); if (logCb) logCb(lvl, b);
  }
  void resetConn() {
    msgNum = 0; memset(ordIdx, 0, sizeof ordIdx); memset(seqIdx, 0, sizeof seqIdx); ackN = 0;
    memset(seen, 0xFF, sizeof seen); seenPos = 0; memset(rs, 0, sizeof rs);
    gameInited = joined = logined = spawned = spectating = classReq = false;
    money = lastMoney = drunk = lastDrunk = 0; health = 100; armour = 0; dialogId = 0;
  }
  void begin(const char* u, const char* p, const uint8_t* ipv, uint16_t prt) {
    strncpy(user, u, 31); strncpy(pass, p, 39); memcpy(ip, ipv, 4); port = prt; memset(&si, 0, sizeof si);
    resetConn(); state = NS_IDLE;
  }
  // ---- low level send ----
  void sendDatagram(const uint8_t* b, int len) {
    if (!sendUdp || len <= 0 || len > 600) return;
    uint8_t cs = 0; for (int i = 0; i < len; i++) cs ^= b[i] & 0xAA;
    tx[0] = cs; uint8_t unk = 0;
    for (int i = 0; i < len; i++) {
      uint8_t v = SAMP_ENCR[b[i]];
      if (unk) v ^= (uint8_t)(port ^ 0xCC);
      tx[1 + i] = v; unk ^= 1;
    }
    sendUdp(tx, len + 1); txCount++;
  }
  void sendUser(const uint8_t* data, int nbits, uint8_t rel, uint8_t chan = 0) {
    BS d; d.w1(false);
    uint16_t mn = msgNum++;
    d.w16(mn);
    uint8_t c = rel; d.wbits(&c, 4, true);
    if (rel == REL_UNREL_SEQ || rel == REL_REL_SEQ || rel == REL_ORDERED) {
      uint8_t ch = chan & 31; d.wbits(&ch, 5, true);
      uint16_t idx = (rel == REL_ORDERED) ? ordIdx[ch]++ : seqIdx[ch]++;
      d.w16(idx);
    }
    d.w1(false);                                  // not split
    d.wcomp16((uint16_t)nbits);
    d.walign(data, (nbits + 7) / 8);
    int len = (d.bits + 7) / 8;
    sendDatagram(d.buf, len);
    if (rel == REL_RELIABLE || rel == REL_ORDERED || rel == REL_REL_SEQ) {
      for (auto& r : rs) if (!r.used) { r.used = true; r.msg = mn; r.len = len; memcpy(r.d, d.buf, len); r.t = nowMs(); r.n = 0; break; }
    }
  }
  void sendBS(const BS& b, uint8_t rel, uint8_t chan = 0) { sendUser(b.buf, b.bits, rel, chan); }
  void sendByte(uint8_t id, uint8_t rel) { sendUser(&id, 8, rel); }
  void rpc(uint8_t id, const BS& p, uint8_t rel = REL_RELIABLE) {
    BS o; o.w8(P_RPC); o.w8(id);
    o.wcomp32((uint32_t)p.bits);
    if (p.bits > 0) o.wbits(p.buf, p.bits, false);
    sendBS(o, rel);
  }
  void flushAcks() {
    if (!ackN) return;
    BS d; d.w1(true); d.wcomp16((uint16_t)ackN);
    for (int i = 0; i < ackN; i++) { d.w1(true); d.w16(ackQ[i]); }
    sendDatagram(d.buf, (d.bits + 7) / 8); ackN = 0;
  }
  // ---- game actions ----
  void doSpawn() {
    if (!spawned) { pos[0] = si.pos[0]; pos[1] = si.pos[1]; pos[2] = si.pos[2]; rot = si.rot; }
    BS a; rpc(R_REQSPAWN, a); BS b; rpc(R_SPAWN, b);
    spectating = false; L(1, "You have been spawned!");
  }
  void dialogResponse(uint16_t id, uint8_t btn, uint16_t item, const char* txt) {
    BS b; uint8_t n = (uint8_t)strlen(txt);
    b.w16(id); b.w8(btn); b.w16(item); b.w8(n); b.wbytes(txt, n);
    if (n == 0) { /* nothing */ }
    rpc(R_DIALOGRESP, b, REL_ORDERED);
  }
  void sendClientJoin() {
    char gp[64]; genGpci(gp, 0x3e9);
    BS b; uint8_t mod = 1, nl = (uint8_t)strlen(user), gl = (uint8_t)strlen(gp), vl = 0;
    int32_t ver = 4057; uint32_t resp = challenge ^ (uint32_t)ver;
    b.w32((uint32_t)ver); b.w8(mod); b.w8(nl); b.wbytes(user, nl); b.w32(resp);
    b.w8(gl); b.wbytes(gp, gl); b.w8(vl);
    rpc(R_CLIENTJOIN, b);
  }
  void fail(const char* msg, uint32_t waitMs = 10000) {
    L(3, "%s", msg);
    state = NS_WAIT; tSleep = nowMs() + waitMs; reconnects++; resetConn();
    L(2, "Reconnecting in %d seconds.", (int)(waitMs / 1000));
  }
  // ---- receive ----
  void onRx(const uint8_t* d, int len) {
    if (len < 1) return;
    lastRx = nowMs(); rxCount++;
    uint8_t id = d[0];
    if (state == NS_COOKIE && id == P_COOKIE && len == 3) {
      uint16_t ck = d[1] | (d[2] << 8); ck ^= 0x6969;
      uint8_t c[3] = {P_OPEN_REQ, (uint8_t)(ck & 0xFF), (uint8_t)(ck >> 8)};
      sendDatagram(c, 3); state = NS_REPLY; tState = nowMs(); tries = 0; return;
    }
    if (id == P_OPEN_REPLY && len <= 2) {
      if (state == NS_COOKIE || state == NS_REPLY) { sendByte(P_CONN_REQ, REL_RELIABLE); state = NS_CONNREQ; tState = nowMs(); }
      return;
    }
    if (len <= 2) {
      if (id == P_BANNED) fail("You are banned.", 60000);
      else if (id == P_NO_FREE) fail("The server is full.");
      else if (id == P_BAD_PASS) fail("Invalid server password.");
      return;
    }
    if (state < NS_CONNREQ || state == NS_WAIT) return;
    BS s; s.load(d, len);
    bool hasAcks; if (!s.r1(hasAcks)) return;
    if (hasAcks) {
      uint16_t cnt; if (!s.rcomp16(cnt)) return;
      for (uint16_t i = 0; i < cnt; i++) {
        bool eq; uint16_t mn, mx; if (!s.r1(eq) || !s.r16(mn)) return;
        if (!eq) { if (!s.r16(mx)) return; if (mx < mn) return; } else mx = mn;
        for (uint32_t m = mn; m <= mx; m++) for (auto& r : rs) if (r.used && r.msg == (uint16_t)m) r.used = false;
      }
    }
    while (s.unread() >= 24) {
      uint16_t mn; uint8_t rel = 0; uint8_t ch = 0; uint16_t oi = 0; bool split; uint16_t blen;
      if (!s.r16(mn)) break;
      if (!s.rbits(&rel, 4)) break;
      if (rel < REL_UNREL || rel > REL_REL_SEQ) break;
      if (rel == REL_UNREL_SEQ || rel == REL_REL_SEQ || rel == REL_ORDERED) { if (!s.rbits(&ch, 5) || !s.r16(oi)) break; }
      if (!s.r1(split)) break;
      if (split) { uint16_t sid; uint32_t si2, sc; if (!s.r16(sid) || !s.rcomp32(si2) || !s.rcomp32(sc)) break; }
      if (!s.rcomp16(blen)) break;
      int nb = (blen + 7) / 8; if (blen == 0 || nb > 560) break;
      uint8_t pk[570]; memset(pk, 0, sizeof pk);
      if (!s.ralign(pk, nb)) break;
      bool reliable = (rel == REL_RELIABLE || rel == REL_ORDERED || rel == REL_REL_SEQ);
      if (reliable && ackN < 24) ackQ[ackN++] = mn;
      bool dup = false; for (int i = 0; i < 96; i++) if (seen[i] == mn) { dup = true; break; }
      if (dup) continue;
      seen[seenPos] = mn; seenPos = (seenPos + 1) % 96;
      if (split) { L(2, "split packet ignored"); continue; }
      handlePacket(pk, nb, blen);
    }
    flushAcks();
  }
  void handlePacket(const uint8_t* p, int nb, int nbits) {
    int off = 0; uint8_t id = p[0];
    if (id == P_TIMESTAMP) { if (nb <= 5) return; off = 5; id = p[5]; }
    const uint8_t* q = p + off; int qn = nb - off;
    switch (id) {
      case P_DISCONNECT: fail("Connection was closed by the server."); break;
      case P_BANNED: fail("You are banned.", 60000); break;
      case P_ATTEMPT_FAILED: fail("Connection attempt failed."); break;
      case P_NO_FREE: fail("The server is full."); break;
      case P_BAD_PASS: fail("Invalid server password."); break;
      case P_LOST: fail("The connection was lost."); break;
      case P_AUTH: {
        if (qn < 2) break; uint8_t al = q[1]; if (al > 200 || al + 2 > qn) break;
        char a[260]; memcpy(a, q + 2, al); a[al] = 0;
        char key[64]; genAuthKey(key, a);
        BS b; uint8_t kl = (uint8_t)strlen(key); b.w8(P_AUTH); b.w8(kl); b.wbytes(key, kl);
        sendBS(b, REL_RELIABLE); break; }
      case P_ACCEPTED: {
        if (qn < 13) break;
        BS s; s.load(q, qn); uint8_t x8; uint32_t a32; uint16_t prt, pid; uint32_t ch;
        s.r8(x8); s.r32(a32); s.rbits((uint8_t*)&prt, 16); s.r16(pid); s.r32(ch);
        playerId = pid; challenge = ch; joined = true; state = NS_JOINING; tState = nowMs();
        L(1, "Connected. Joining the game...");
        BS n; n.w8(P_NEW_INCOMING); n.wbytes(ip, 4); n.w16(port); sendBS(n, REL_RELIABLE);
        BS pg; pg.w8(P_INT_PING); pg.w32(nowMs()); sendBS(pg, REL_UNREL);
        sendByte(P_STATIC, REL_RELIABLE);
        sendClientJoin(); break; }
      case P_INT_PING: {
        if (qn < 5) break; uint32_t t; memcpy(&t, q + 1, 4);
        BS b; b.w8(P_PONG); b.w32(t); b.w32(nowMs()); sendBS(b, REL_UNREL); break; }
      case P_RPC: handleRpc(q, qn); break;
      default: break;
    }
  }
  void handleRpc(const uint8_t* q, int qn) {
    BS s; s.load(q, qn); uint8_t x, rid; uint32_t nbits;
    if (!s.r8(x) || !s.r8(rid) || !s.rcomp32(nbits)) return;
    uint8_t rb[600]; memset(rb, 0, sizeof rb);
    BS r;
    if (nbits > 0) {
      if (nbits > 4800 || (int)nbits > s.unread()) return;
      if (!s.rbits(rb, nbits, false)) return;
      r.load(rb, (nbits + 7) / 8); r.bits = nbits;
    }
    switch (rid) {
      case R_INITGAME: rpcInitGame(r); break;
      case R_REJECTED: {
        uint8_t why = 0; r.r8(why);
        const char* m = why == 1 ? "Bad SA-MP version." : why == 2 ? "Bad nickname." : why == 3 ? "Bad mod version." : why == 4 ? "Bad player ID." : "ConnectionRejected: unknown";
        L(3, "%s", m); break; }
      case R_CLIENTMSG: rpcMsg(r); break;
      case R_REQCLASS: { uint8_t ok = 0; r.r8(ok); if (ok) r.rbits((uint8_t*)&si, sizeof(si) * 8); break; }
      case R_DIALOG: rpcDialog(r); break;
      case R_SETPOS: { r.rf(pos[0]); r.rf(pos[1]); r.rf(pos[2]); break; }
      case R_ANGLE: r.rf(rot); break;
      case R_SETSPAWNINFO: { if (r.rbits((uint8_t*)&si, sizeof(si) * 8)) { pos[0] = si.pos[0]; pos[1] = si.pos[1]; pos[2] = si.pos[2]; } break; }
      case R_SETHEALTH: r.rf(health); break;
      case R_ARMOUR: r.rf(armour); break;
      case R_SPECTATING: {
        uint32_t t = 0; r.r32(t);
        if (spectating && !t && !spawned) { doSpawn(); spawned = true; }
        spectating = t != 0; break; }
      case R_DRUNK: { uint32_t v; if (r.r32(v)) drunk = (int)v; break; }
      case R_MONEY: { uint32_t v; if (r.r32(v)) money += (int)v; break; }
      case R_RESETMONEY: money = 0; break;
      default: break;
    }
  }
  void rpcInitGame(BS& r) {
    bool b; float f; uint32_t u; uint8_t c; uint16_t pid = playerId;
    r.r1(b); r.r1(b); r.r1(b); r.r1(b); r.rf(f); r.r1(b); r.rf(f); r.r1(b); r.r1(b); r.r1(b);
    r.r32(u); r.r16(pid); r.r1(b); r.r32(u); r.r8(c); r.r8(c); r.rf(f); r.r1(b); r.r32(u); r.r1(b);
    r.r32(u); r.r32(u); r.r32(u); r.r32(u); r.r8(c); r.r8(c); r.r8(c); r.r8(c);
    uint8_t hl = 0; r.r8(hl);
    memset(host, 0, sizeof host);
    if (hl) { uint8_t tmp[256]; memset(tmp, 0, sizeof tmp); r.rbits(tmp, hl * 8); memcpy(host, tmp, hl > 64 ? 64 : hl); }
    playerId = pid; gameInited = true; state = NS_ONLINE; connectedAt = nowMs();
    L(1, "Connected to %.28s", host);
  }
  void rpcMsg(BS& r) {
    uint32_t col, len; if (!r.r32(col) || !r.r32(len) || len > 256) return;
    uint8_t m[260]; memset(m, 0, sizeof m); if (len) r.rbits(m, len * 8);
    char o[260]; int n = 0;
    for (uint32_t i = 0; i < len && m[i]; i++) {
      if (m[i] < 32) continue;
      if (i + 7 < len && m[i] == '{' && m[i + 7] == '}') { i += 7; continue; }
      o[n++] = m[i];
    }
    o[n] = 0;
    L(4, "%s", o);
    if (!logined && (!strcmp(o, "It appears that you're using RakSAMP.") ||
        !strcmp(o, "You will be automatically put to sleep and you cannot get out from asleep mode.") || strstr(o, "Welcome "))) {
      L(1, "Login successfully."); doSpawn(); logined = true;
    }
  }
  void rpcDialog(BS& r) {
    if (!gameInited) return;
    uint16_t id; uint8_t style, tl, b1l, b2l; char t[256], b1[64], b2[64];
    if (!r.r16(id) || !r.r8(style) || !r.r8(tl)) return;
    memset(t, 0, sizeof t); if (tl) r.rbits((uint8_t*)t, tl * 8);
    r.r8(b1l); memset(b1, 0, sizeof b1); if (b1l && b1l < 64) r.rbits((uint8_t*)b1, b1l * 8);
    r.r8(b2l);
    dialogId = id;
    if (id == 1) { doSpawn(); dialogResponse(id, 1, 0, ""); }
    else if (id == 2) { dialogResponse(id, 1, 0, pass); L(0, "Login request has been sent."); }
    else if (id == 3) { fail("Your password isn't correct.", 120000); }
    dialogId = 0;
  }
  // ---- main tick ----
  void startConnect() {
    resetConn(); state = NS_COOKIE; tState = 0; tries = 0; lastRx = nowMs();
    L(0, "Connecting to %d.%d.%d.%d:%d..", ip[0], ip[1], ip[2], ip[3], port);
  }
  void update() {
    uint32_t now = nowMs();
    if (state == NS_IDLE || state == NS_WIFI) return;
    if (state == NS_WAIT) {
      waitLeft = (tSleep > now) ? (int)((tSleep - now + 999) / 1000) : 0;
      if (now >= tSleep) startConnect();
      return;
    }
    if (state == NS_COOKIE || state == NS_REPLY) {
      if (now - tState > 1000) {
        tState = now;
        if (++tries > 6) { fail("Connection attempt failed."); return; }
        uint8_t c[3] = {P_OPEN_REQ, 0, 0};
        if (state == NS_COOKIE) sendDatagram(c, 3);
      }
      return;
    }
    // connected states
    if (now - lastRx > 15000) { fail("The connection was lost."); return; }
    if ((state == NS_CONNREQ || state == NS_JOINING) && now - tState > 20000) { fail("Connection attempt failed."); return; }
    for (auto& r : rs) if (r.used && now - r.t > 900) {
      if (r.n++ > 12) { r.used = false; continue; }
      r.t = now; sendDatagram(r.d, r.len);
    }
    if (now - tKeep > 5000) { tKeep = now; sendByte(P_DETECT, REL_RELIABLE); }
    if (state != NS_ONLINE) return;
    if (!gameInited) return;
    if (!spawned) {
      if (!classReq) { BS b; b.w32((uint32_t)classId); rpc(R_REQCLASS, b); classReq = true; }
    } else {
      if (now - tOnfoot >= 50) {
        tOnfoot = now;
        if (!spectating) {
          OnFootSync o; memset(&o, 0, sizeof o);
          o.health = (uint8_t)health; o.armour = (uint8_t)armour; o.quat[3] = rot;
          memcpy(o.pos, pos, 12);
          BS b; b.w8(P_PLAYER_SYNC); b.wbytes(&o, sizeof o); sendBS(b, REL_UNREL_SEQ);
        } else {
          uint8_t sp[2 + 2 + 2 + 12]; memset(sp, 0, sizeof sp); memcpy(sp + 6, pos, 12);
          BS b; b.w8(P_SPECTATOR); b.wbytes(sp, sizeof sp); sendBS(b, REL_UNREL_SEQ);
        }
      }
      if (now - tStats >= 1000 || money != lastMoney || drunk != lastDrunk) {
        tStats = now; drunk -= (rand() % 90 + 20); if (drunk < 0) drunk = 0;
        BS b; b.w8(P_STATS); b.w32((uint32_t)money); b.w32((uint32_t)drunk); sendBS(b, REL_RELIABLE);
        lastMoney = money; lastDrunk = drunk;
      }
    }
    if (now - tScores >= 3000) { tScores = now; BS e; rpc(R_UPDSCORES, e); }
  }
};
