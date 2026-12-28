// Two small unpacking functions the game calls for the lights of what it draws, and its limit on occluders, handled as the public Project 8
// port handles them (Project8Native, BSD-3: src/build/src/guest_u8x4_unpack.h, guest_vertex_unpack.h and title_replacement_hooks.cpp there).
// The port's headers need its settings layer (rex/cvar.h, rex/hook.h), which this build does not have, so the few lines that do the work
// are written out here.
//
// Switched by bits of p8_timing (guest_timing.cpp), so each can be compared in one run of the game.
#include "thps_p8_pch.h"

#include <atomic>
#include <bit>
#include <cstdint>
#include <cstring>

#include <immintrin.h>

extern std::atomic<uint32_t> p8_timing;

namespace {
constexpr uint32_t kU8x4 = 2048;       // four bytes to four floats without the converted vector code
constexpr uint32_t kVertex = 4096;     // the whole 252-byte record to its 496-byte form in one go (does not call the one above)
constexpr uint32_t kOccluders = 8192;  // a view keeps up to 80 occluders, the size of the game's table

// The game fills its constant tables on the first call and sets these flags. Until then its own code runs.
constexpr uint32_t kU8Ready = 0x827E6020u, kAlignedU8Ready = 0x827E6040u, kPackedReady = 0x827E6090u;
constexpr uint32_t kInputSize = 252, kOutputSize = 496;

bool On(uint32_t bit) { return p8_timing.load(std::memory_order_relaxed) & bit; }

uint32_t Read32(const uint8_t* at) {
  uint32_t value;
  std::memcpy(&value, at, 4);
  return __builtin_bswap32(value);
}
void Write32(uint8_t* at, uint32_t value) {
  value = __builtin_bswap32(value);
  std::memcpy(at, &value, 4);
}
/** Four floats in the 360's byte order. */
void WriteFloats(uint8_t* to, __m128 values) {
  const __m128i swap = _mm_set_epi8(12, 13, 14, 15, 8, 9, 10, 11, 4, 5, 6, 7, 0, 1, 2, 3);
  _mm_storeu_si128(reinterpret_cast<__m128i*>(to), _mm_shuffle_epi8(_mm_castps_si128(values), swap));
}

/** Four bytes to four floats, each divided by 256. */
void Bytes(const uint8_t* from, uint8_t* to) {
  uint32_t bytes;
  std::memcpy(&bytes, from, 4);
  const __m128i whole = _mm_cvtepu8_epi32(_mm_cvtsi32_si128(static_cast<int32_t>(bytes)));
  WriteFloats(to, _mm_mul_ps(_mm_cvtepi32_ps(whole), _mm_set1_ps(1.0f / 256.0f)));
}

/** A direction packed as 10, 11 and 11 signed bits. The game's fourth lane is the packed word times 0, so it keeps the word's sign. */
void Packed(const uint8_t* from, uint8_t* to) {
  const uint32_t word = Read32(from);
  const int32_t x = static_cast<int32_t>(word << 22) >> 22;
  const int32_t y = static_cast<int32_t>(word << 11) >> 21;
  const int32_t z = static_cast<int32_t>(word) >> 21;
  const __m128 scale = _mm_castsi128_ps(_mm_set_epi32(0, 0x3A802008, 0x3A802008, 0x3B004020));
  const __m128 sign = _mm_castsi128_ps(_mm_set_epi32(static_cast<int32_t>(word & 0x80000000u), 0, 0, 0));
  WriteFloats(to, _mm_or_ps(_mm_mul_ps(_mm_cvtepi32_ps(_mm_set_epi32(0, z, y, x)), scale), sign));
}

/** Three floats as they are, and a fourth word. */
void Xyz(const uint8_t* from, uint8_t* to, uint32_t w) {
  std::memcpy(to, from, 12);
  Write32(to + 12, w);
}

/** One word, four times. */
void Splat(const uint8_t* from, uint8_t* to) {
  int32_t word;
  std::memcpy(&word, from, 4);
  _mm_storeu_si128(reinterpret_cast<__m128i*>(to), _mm_set1_epi32(word));
}

void Unpack(const uint8_t* in, uint8_t* out) {
  constexpr uint32_t kMinusZero = 0x80000000u;
  Bytes(in + 244, out + 0);
  Packed(in + 220, out + 16);
  Bytes(in + 224, out + 32);
  Packed(in + 232, out + 48);
  Bytes(in + 236, out + 64);

  // Two point lights: position with the packed color in its fourth word, range with the intensity in its fourth word. The port once read
  // color and intensity from the first words instead, and lit characters turned white.
  Xyz(in + 0, out + 80, kMinusZero);
  Bytes(in + 12, out + 96);
  Xyz(in + 16, out + 112, kMinusZero);
  Xyz(in + 32, out + 128, kMinusZero);
  Bytes(in + 44, out + 144);
  Xyz(in + 48, out + 160, kMinusZero);

  Packed(in + 76, out + 176);
  std::memcpy(out + 192, in + 64, 16);
  Bytes(in + 92, out + 208);
  std::memcpy(out + 224, in + 80, 16);
  std::memcpy(out + 240, in + 96, 16);

  const uint32_t flags = Read32(in + 248);
  const bool rows = in[248] & 1;
  if (rows) {
    // Nine rows of three floats. The game's unaligned read keeps the word that follows when a row starts on 16 bytes, and leaves 0 otherwise.
    for (uint32_t i = 0; i < 9; ++i) {
      if ((i & 3) == 0) std::memcpy(out + 256 + i * 16, in + 112 + i * 12, 16);
      else Xyz(in + 112 + i * 12, out + 256 + i * 16, 0);
    }
  }

  Splat(in + 228, out + 400);
  Splat(in + 240, out + 416);
  Splat(in + 28, out + 432);
  Splat(in + 60, out + 448);
  Splat(in + 108, out + 464);

  Write32(out + 480, std::rotl(flags, 2) & 3);
  Write32(out + 484, std::rotl(flags, 5) & 7);
  Write32(out + 488, std::rotl(flags, 7) & 3);
  Write32(out + 492, rows ? 1 : 0);
}
}  // namespace

// Four bytes to four floats (the game's: a table lookup and a vector permute). The game's vector load stops at the end of a 16-byte block,
// so four bytes that cross one are left to it.
extern "C" REX_FUNC(__imp__sub_82354398);
extern "C" REX_FUNC(sub_82354398) {
  if (!On(kU8x4) || !(REX_LOAD_U32(kU8Ready) & 1) || (ctx.r4.u32 & 15) > 12) return __imp__sub_82354398(ctx, base);
  const uint32_t to = ctx.r3.u32 & ~15u;
  Bytes(reinterpret_cast<const uint8_t*>(REX_RAW_ADDR(ctx.r4.u32)), reinterpret_cast<uint8_t*>(REX_RAW_ADDR(to)));
  ctx.fpscr.SetFlushMode(ctx.vscr.nj);  // as the game's code leaves it
}

// A light record unpacked for drawing (the game's: nine calls to small unpackers and many vector copies). Records that are not on 16 bytes,
// or that overlap, are left to the game.
extern "C" REX_FUNC(__imp__sub_82354BE0);
extern "C" REX_FUNC(sub_82354BE0) {
  if (!On(kVertex)) return __imp__sub_82354BE0(ctx, base);
  const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
  const bool ready = (REX_LOAD_U32(kU8Ready) & 1) && (REX_LOAD_U32(kAlignedU8Ready) & 1) && (REX_LOAD_U32(kPackedReady) & 3) == 3;
  const bool overlap = uint64_t{from} < uint64_t{to} + kOutputSize && uint64_t{to} < uint64_t{from} + kInputSize;
  if (!ready || ((to | from) & 15) || overlap) return __imp__sub_82354BE0(ctx, base);
  Unpack(reinterpret_cast<const uint8_t*>(REX_RAW_ADDR(from)), reinterpret_cast<uint8_t*>(REX_RAW_ADDR(to)));
  ctx.fpscr.SetFlushMode(ctx.vscr.nj);
}

// A number from the game's scripts by its checksum. Only the question "max_occluders" from the function that collects a view's occluders
// is answered here; it asks again for every view, so the switch takes effect at once. More occluders hide more of what is behind them.
extern "C" REX_FUNC(__imp__sub_822163F0);
extern "C" REX_FUNC(sub_822163F0) {
  if (ctx.r3.u32 == 0x01E400EFu && uint32_t(ctx.lr) == 0x82361068u && On(kOccluders)) {
    ctx.r3.u64 = 80;
    return;
  }
  __imp__sub_822163F0(ctx, base);
}
