// IMA ADPCM (4 bits per sample, 4:1 against 16-bit PCM) for messages and prompts stored on the phone
// (6 Nov). Standard WAV format 0x11, mono, 16 kHz, 256-byte blocks of 505 samples, so the files open
// in ordinary audio tools. 9.9 MB of flash holds about 20 minutes this way (5 minutes as plain PCM).
// The finished phone will use Opus via the server; this is a stand-in with the same behaviour.
// The readers also accept plain 16-bit PCM WAV (messages stored before 6 Nov).
#pragma once
#include <Arduino.h>
#include <FS.h>

namespace adpcm {

constexpr uint32_t RATE = 16000;
constexpr uint16_t BLOCK = 256;                          // bytes per block
constexpr uint16_t BLOCK_SAMPLES = (BLOCK - 4) * 2 + 1;  // 505
constexpr uint32_t HEADER = 60;                          // RIFF + fmt (20) + fact + data headers

static const int16_t STEP[89] = {
  7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
  130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060,
  1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484,
  7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
static const int8_t INDEX_ADJ[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};

struct State { int32_t pred = 0; int idx = 0; };

inline int16_t decodeNibble(State& s, uint8_t n) {
  const int step = STEP[s.idx];
  int diff = step >> 3;
  if (n & 4) diff += step;
  if (n & 2) diff += step >> 1;
  if (n & 1) diff += step >> 2;
  s.pred += (n & 8) ? -diff : diff;
  s.pred = constrain(s.pred, -32768L, 32767L);
  s.idx = constrain(s.idx + INDEX_ADJ[n], 0, 88);
  return int16_t(s.pred);
}

inline uint8_t encodeNibble(State& s, int16_t x) {
  const int step = STEP[s.idx];
  int diff = x - s.pred;
  uint8_t n = 0;
  if (diff < 0) { n = 8; diff = -diff; }
  if (diff >= step) { n |= 4; diff -= step; }
  if (diff >= step >> 1) { n |= 2; diff -= step >> 1; }
  if (diff >= step >> 2) n |= 1;
  decodeNibble(s, n);  // track what the decoder will reconstruct
  return n;
}

// One block: 4-byte header (first sample, step index), then 504 samples, low nibble first.
inline void encodeBlock(State& s, const int16_t* in, uint8_t* out) {
  s.pred = in[0];
  out[0] = uint8_t(in[0]); out[1] = uint8_t(uint16_t(in[0]) >> 8); out[2] = uint8_t(s.idx); out[3] = 0;
  for (int i = 0; i < (BLOCK - 4); ++i) {
    const uint8_t lo = encodeNibble(s, in[1 + 2 * i]), hi = encodeNibble(s, in[2 + 2 * i]);
    out[4 + i] = lo | (hi << 4);
  }
}
inline void decodeBlock(const uint8_t* in, int16_t* out) {
  State s;
  s.pred = int16_t(in[0] | (in[1] << 8));
  s.idx = constrain(int(in[2]), 0, 88);
  out[0] = int16_t(s.pred);
  for (int i = 0; i < (BLOCK - 4); ++i) {
    out[1 + 2 * i] = decodeNibble(s, in[4 + i] & 15);
    out[2 + 2 * i] = decodeNibble(s, in[4 + i] >> 4);
  }
}

inline void put16(uint8_t* p, uint16_t v) { p[0] = v; p[1] = v >> 8; }
inline void put32(uint8_t* p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
inline uint16_t get16(const uint8_t* p) { return p[0] | p[1] << 8; }
inline uint32_t get32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }

inline void makeHeader(uint8_t* h, uint32_t samples) {
  const uint32_t blocks = (samples + BLOCK_SAMPLES - 1) / BLOCK_SAMPLES, data = blocks * BLOCK;
  memcpy(h, "RIFF", 4); put32(h + 4, HEADER - 8 + data); memcpy(h + 8, "WAVEfmt ", 8);
  put32(h + 16, 20); put16(h + 20, 0x11); put16(h + 22, 1); put32(h + 24, RATE);
  put32(h + 28, RATE * BLOCK / BLOCK_SAMPLES); put16(h + 32, BLOCK); put16(h + 34, 4); put16(h + 36, 2); put16(h + 38, BLOCK_SAMPLES);
  memcpy(h + 40, "fact", 4); put32(h + 44, 4); put32(h + 48, samples);
  memcpy(h + 52, "data", 4); put32(h + 56, data);
}

// Writes samples as they come; close() fills in the header.
class Writer {
 public:
  bool open(fs::FS& fs, const char* path) {
    f = fs.open(path, FILE_WRITE);
    if (!f) return false;
    uint8_t h[HEADER] = {};
    n = 0; total = 0; ok = f.write(h, HEADER) == HEADER;
    return ok;
  }
  void push(int16_t x) {
    buf[n++] = x; ++total;
    if (n == BLOCK_SAMPLES) flush();
  }
  bool close() {
    if (!f) return false;
    if (n) { while (n < BLOCK_SAMPLES) buf[n++] = 0; flush(); }
    uint8_t h[HEADER];
    makeHeader(h, total);
    f.seek(0);
    ok = ok && f.write(h, HEADER) == HEADER;
    f.close();
    return ok;
  }
  uint32_t samples() const { return total; }
  bool good() const { return ok; }
 private:
  void flush() { uint8_t out[BLOCK]; encodeBlock(st, buf, out); ok = ok && f.write(out, BLOCK) == BLOCK; n = 0; }
  File f;
  State st;
  int16_t buf[BLOCK_SAMPLES];
  uint16_t n = 0;
  uint32_t total = 0;
  bool ok = false;
};

// Reads IMA ADPCM or 16-bit PCM WAV (mono, 16 kHz) as 16-bit samples.
class Reader {
 public:
  bool open(fs::FS& fs, const char* path) {
    f = fs.open(path);
    if (!f) return false;
    uint8_t h[12];
    if (f.read(h, 12) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return fail();
    bool haveFmt = false;
    total = 0; fact = 0;
    for (;;) {
      uint8_t c[8];
      if (f.read(c, 8) != 8) return fail();
      const uint32_t len = get32(c + 4);
      if (!memcmp(c, "fmt ", 4)) {
        uint8_t fm[20] = {};
        if (len < 16 || f.read(fm, min<uint32_t>(len, 20)) != min<uint32_t>(len, 20)) return fail();
        if (len > 20) f.seek(f.position() + len - 20);
        fmt = get16(fm); const uint16_t ch = get16(fm + 2); const uint32_t rate = get32(fm + 4);
        const uint16_t align = get16(fm + 12), bits = get16(fm + 14);
        if (ch != 1 || rate != RATE) return fail();
        if (fmt == 1 && bits != 16) return fail();
        if (fmt == 0x11 && (align != BLOCK || bits != 4)) return fail();
        if (fmt != 1 && fmt != 0x11) return fail();
        haveFmt = true;
      } else if (!memcmp(c, "fact", 4)) {
        uint8_t v[4]; if (f.read(v, 4) != 4) return fail();
        fact = get32(v); if (len > 4) f.seek(f.position() + len - 4);
      } else if (!memcmp(c, "data", 4)) {
        if (!haveFmt) return fail();
        dataLen = min<uint32_t>(len, f.size() - f.position());
        total = fmt == 1 ? dataLen / 2 : (fact ? fact : dataLen / BLOCK * BLOCK_SAMPLES);
        break;
      } else {
        f.seek(f.position() + len + (len & 1));
      }
    }
    pos = 0; have = idx = 0;
    return true;
  }
  uint32_t samples() const { return total; }
  bool next(int16_t& x) {  // false at the end
    if (pos >= total) return false;
    if (idx >= have && !refill()) return false;
    x = buf[idx++]; ++pos;
    return true;
  }
  void close() { if (f) f.close(); }
 private:
  bool fail() { f.close(); return false; }
  bool refill() {
    idx = 0;
    if (fmt == 1) { have = f.read(reinterpret_cast<uint8_t*>(buf), sizeof buf) / 2; return have > 0; }
    uint8_t blk[BLOCK];
    if (f.read(blk, BLOCK) != BLOCK) { have = 0; return false; }
    decodeBlock(blk, buf); have = BLOCK_SAMPLES;
    return true;
  }
  File f;
  uint16_t fmt = 0;
  uint32_t fact = 0, dataLen = 0, total = 0, pos = 0;
  int16_t buf[BLOCK_SAMPLES];
  uint16_t have = 0, idx = 0;
};

}  // namespace adpcm
