// RippleFX - touch ripples and a stir-to-whirlpool twist for pictures on small screens.
//
// Works on any RGB565 picture held in RAM, any size, with any display and any touch
// controller: you report touches, call update(), and render() hands you the rippled and
// twisted picture row by row to send to your screen however you like.
//
// How it works
//   Ripples: a classic two-buffer height-field water simulation at half resolution (one
//   cell = 2x2 pixels). The picture is shifted by the water's slope (refraction) and
//   lightened/darkened by it (highlights). A tap drops 2-3 pulses a random gap apart, so
//   each touch makes a slightly different set of rings; dragging leaves a wake.
//   Whirlpool: circling a finger twists the picture around the centre of the circle,
//   strongest in the middle and fading out; when the finger lifts, a spring unwinds it.
//   "Water" wobbles back, "gloop" (a thicker, slower liquid) oozes back.
//
// Hot loops are integer-only (no floating point per pixel), so it suits small MCUs.
// Memory, for a W x H picture: about W*H*1.5 bytes plus 8 KB of tables (240x240: ~95 KB).
// The source picture itself must be in RAM (render() reads it at random positions).
//
// MIT licence - see LICENSE.

#pragma once
#include <stdint.h>
#include <stddef.h>

namespace ripplefx {

// How the liquid behaves. Start from WATER or GLOOP and change what you like.
struct Liquid {
  int16_t dropHeight;        // how hard a tap pushes the surface
  uint8_t dragRadius;        // splash size left by a dragging finger, cells (2 px each)
  uint8_t ringsMin, ringsMax;     // pulses per tap (each makes a ring)
  uint16_t gapMinMs, gapMaxMs;    // time between pulses: sets the spacing of the rings
  uint8_t radiusMin, radiusMax;   // tap splash size, cells: small = fine quick waves, big = broad
  uint8_t heightMinPct, heightMaxPct;  // tap strength range, % of dropHeight
  uint8_t ringFadePct;       // each pulse is this % of the one before
  uint8_t dampShift;         // bigger = waves last longer (each step loses 1/2^n)
  uint8_t viscShift;         // thickness: 0 = none, smaller = thicker (smears fine ripples into bulges)
  uint8_t refractShift;      // bigger = less bending of the picture
  uint8_t shadeShift;        // bigger = fainter highlights
  uint8_t stepMs;            // time per simulation step: bigger = slower-moving liquid
  uint8_t twistSpring;       // whirlpool: how hard the twist pulls back (bigger = weaker)
  uint8_t twistDamp;         // whirlpool: how quickly it calms (smaller = calmer)
};

extern const Liquid WATER;   // lively, 2-3 rings per tap, twist wobbles back
extern const Liquid GLOOP;   // thick and slower, soft bulges, twist oozes back

class RippleFX {
 public:
  RippleFX() = default;
  ~RippleFX() { end(); }

  // Picture size in pixels. Allocates the working memory; false if there isn't enough.
  bool begin(int width, int height);
  void end();

  void setLiquid(const Liquid &liquid) { liquid_ = liquid; }
  const Liquid &liquid() const { return liquid_; }

  // true if your RGB565 pixels are byte-swapped (big-endian, as most SPI panels take them
  // straight from memory); false for normal native-order RGB565. Default false.
  void setSwappedBytes(bool swapped) { swapped_ = swapped; }

  void setRipples(bool on) { ripplesOn_ = on; }   // taps and drags make ripples (default on)
  void setStir(bool on) { stirOn_ = on; }         // circling finger twists the picture (default on)
  void setStirGain(float gain) { stirGain_ = gain; }   // twist per radian of finger travel (default 0.8)
  void setMaxBend(int pixels) { maxBend_ = pixels; }   // most the ripples shift a pixel (default 14)

  // Touch input, in picture pixels. Call touch() every loop while a finger is down
  // (at least ~20 times a second for the whirlpool to follow), and release() when it lifts.
  void touch(int x, int y, uint32_t nowMs);
  void release();

  // Rings at (x, y) as if tapped there - for buttons, demos, or random rain.
  void splash(int x, int y, uint32_t nowMs);

  // Advances the simulation to nowMs. Returns true if the picture changed and should be
  // redrawn. Cheap when nothing is moving.
  bool update(uint32_t nowMs);

  // Anything still moving or twisted? When false, render() is a plain copy and you can
  // send the original picture instead.
  bool active() const { return waterActive_ || swirlActive_; }

  // Writes picture rows y0 .. y1-1 with the effects applied into out (width pixels per
  // row, rows packed). src is the whole original picture, width*height pixels, read-only.
  // Any row range works, so you can render in strips as small as your RAM likes.
  void render(const uint16_t *src, uint16_t *out, int y0, int y1) const;

 private:
  struct Pulse { int16_t x, y, height, radius; uint32_t at; bool used; };

  void drop(int px, int py, int height, int radius);
  void queueRings(int x, int y, uint32_t now);
  bool stepWater();
  void stepSwirl();
  void computeSwirl();
  void clearSwirlBox();
  int randomIn(int lo, int hi);

  Liquid liquid_{};
  int w_ = 0, h_ = 0;          // picture size
  int cw_ = 0, ch_ = 0;        // cells (2x2 pixels)
  int sw_ = 0;                 // water row stride (cells + a border of still water)
  int16_t *waterA_ = nullptr, *waterB_ = nullptr;
  int8_t *swX_ = nullptr, *swY_ = nullptr;
  int16_t *sinT_ = nullptr, *cosM1T_ = nullptr;
  bool swapped_ = false, ripplesOn_ = true, stirOn_ = true;
  float stirGain_ = 0.8f;
  int maxBend_ = 14;

  bool waterActive_ = false;
  bool swirlActive_ = false;
  bool fingerDown_ = false;
  bool wasTouching_ = false;
  uint32_t lastStep_ = 0;
  bool stepClockSet_ = false;
  uint32_t rand_ = 12345;

  Pulse pulses_[12] = {};
  int lastX_ = 0, lastY_ = 0;
  uint32_t lastDrop_ = 0;

  // whirlpool state
  int32_t twist_ = 0, twistVel_ = 0;   // radians in 1/4096
  int swCx_ = 0, swCy_ = 0, swR_ = 80;
  int swBox_[4] = {0, 0, -1, -1};
  int hx_[16] = {}, hy_[16] = {}, hn_ = 0, hi_ = 0;
  uint32_t lastSample_ = 0;
  float lastAng_ = 0;
  bool angValid_ = false;
  bool swirlDirty_ = false;
};

}  // namespace ripplefx

using ripplefx::RippleFX;
