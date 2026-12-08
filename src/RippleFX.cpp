// RippleFX - see RippleFX.h for what it does and how to use it.

#include "RippleFX.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace ripplefx {

//                     drop drag rings   gap ms     radius  height%  fade damp visc refr shade step spring damp
const Liquid WATER = {  700,  3, 2, 3, 100, 190,  2, 4,  75, 125,  70,   6,   0,   3,   4,   16,   6,   4};
const Liquid GLOOP = { 1000,  4, 2, 3, 180, 300,  3, 5,  80, 120,  70,   6,   3,   2,   5,   26,   8,   2};

namespace {

const int32_t TWIST_MAX = 4 * 4096;   // most twist: 4 radians (about 230 degrees), in 1/4096

inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
inline uint16_t swap16(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }

// Lighten/darken a native-order RGB565 pixel, all three channels at once: the pixel is spread
// over 32 bits as ..GGGGGG.....RRRRR......BBBBB (a spare bit above each channel), the shade is
// added/subtracted in one go, and a channel that over/underflowed is set to full/zero.
const uint32_t SPREAD_MASK = 0x07E0F81Fu;
const uint32_t GUARD_BITS = 0x08010020u;   // the spare bit above blue, red and green

inline uint32_t spread(uint16_t c) { return ((uint32_t)c | ((uint32_t)c << 16)) & SPREAD_MASK; }
inline uint16_t unspread(uint32_t x) { return (uint16_t)(x | (x >> 16)); }
inline uint32_t fieldsOf(uint32_t guards) {   // guard bits -> all ones in their channels
  return (guards - (guards >> 5)) | ((guards >> 6) & 0x00200000u);
}
inline uint32_t shadeAmount(int s) {          // s for red/blue, 2s for green
  return (uint32_t)s | ((uint32_t)s << 11) | ((uint32_t)(2 * s) << 21);
}
inline uint16_t shadeNative(uint16_t c, int s) {
  if (s > 0) {
    uint32_t x = spread(c) + shadeAmount(s);
    return unspread((x | fieldsOf(x & GUARD_BITS)) & SPREAD_MASK);
  }
  uint32_t x = (spread(c) | GUARD_BITS) - shadeAmount(-s);   // an underflowed channel used its guard
  return unspread(x & fieldsOf(x & GUARD_BITS));
}

}  // namespace

bool RippleFX::begin(int width, int height) {
  end();
  if (width < 4 || height < 4) return false;
  w_ = width;
  h_ = height;
  cw_ = (width + 1) / 2;
  ch_ = (height + 1) / 2;
  sw_ = cw_ + 2;
  size_t waterCells = (size_t)sw_ * (ch_ + 2);
  waterA_ = (int16_t *)calloc(waterCells, sizeof(int16_t));
  waterB_ = (int16_t *)calloc(waterCells, sizeof(int16_t));
  swX_ = (int8_t *)calloc((size_t)cw_ * ch_, 1);
  swY_ = (int8_t *)calloc((size_t)cw_ * ch_, 1);
  sinT_ = (int16_t *)malloc(2049 * sizeof(int16_t));
  cosM1T_ = (int16_t *)malloc(2049 * sizeof(int16_t));
  if (!waterA_ || !waterB_ || !swX_ || !swY_ || !sinT_ || !cosM1T_) {
    end();
    return false;
  }
  // sin and cos-1 in 1/4096, for -4..4 rad in steps of 1/256 rad
  for (int i = 0; i <= 2048; i++) {
    float a = (i - 1024) / 256.0f;
    sinT_[i] = (int16_t)lroundf(sinf(a) * 4096);
    cosM1T_[i] = (int16_t)lroundf((cosf(a) - 1) * 4096);
  }
  if (liquid_.dropHeight == 0) liquid_ = WATER;
  swR_ = clampi(width / 3, 20, 120);
  swCx_ = width / 2;
  swCy_ = height / 2;
  return true;
}

void RippleFX::end() {
  free(waterA_); free(waterB_); free(swX_); free(swY_); free(sinT_); free(cosM1T_);
  waterA_ = waterB_ = nullptr;
  swX_ = swY_ = nullptr;
  sinT_ = cosM1T_ = nullptr;
  waterActive_ = swirlActive_ = false;
  twist_ = twistVel_ = 0;
  swBox_[2] = swBox_[3] = -1;
}

int RippleFX::randomIn(int lo, int hi) {
  rand_ = rand_ * 1103515245u + 12345u;
  return lo + (int)((rand_ >> 16) % (uint32_t)(hi - lo + 1));
}

// ---------------------------------------------------------------- ripples

void RippleFX::drop(int px, int py, int height, int radius) {
  if (!waterA_) return;
  int cx = px / 2 + 1, cy = py / 2 + 1;
  const int r2 = radius * radius;
  for (int dy = -radius; dy <= radius; dy++)
    for (int dx = -radius; dx <= radius; dx++) {
      int x = cx + dx, y = cy + dy;
      if (x < 1 || x > cw_ || y < 1 || y > ch_) continue;
      int d2 = dx * dx + dy * dy;
      if (d2 > r2) continue;
      int16_t &cell = waterA_[y * sw_ + x];
      cell = (int16_t)clampi(cell + height * (r2 - d2) / r2, -20000, 20000);
    }
  waterActive_ = true;
}

void RippleFX::queueRings(int x, int y, uint32_t now) {
  const Liquid &L = liquid_;
  int rings = randomIn(L.ringsMin, L.ringsMax);
  int gap = randomIn(L.gapMinMs, L.gapMaxMs);
  int radius = randomIn(L.radiusMin, L.radiusMax);
  int height = L.dropHeight * randomIn(L.heightMinPct, L.heightMaxPct) / 100;
  height = height * 14 / (radius * radius + 5);   // even out small and big splashes (radius 3 = as set)
  for (int k = 0; k < rings; k++) {
    for (Pulse &p : pulses_)
      if (!p.used) {
        p = {(int16_t)x, (int16_t)y, (int16_t)height, (int16_t)radius, now + (uint32_t)(k * gap), true};
        break;
      }
    height = height * L.ringFadePct / 100;
  }
}

void RippleFX::splash(int x, int y, uint32_t nowMs) {
  queueRings(clampi(x, 0, w_ - 1), clampi(y, 0, h_ - 1), nowMs);
}

// One step: B becomes the next state, then A and B swap. Returns false once it's all still.
bool RippleFX::stepWater() {
  int energy = 0;
  const int visc = liquid_.viscShift, damp = liquid_.dampShift;
  for (int y = 1; y <= ch_; y++) {
    int16_t *a = waterA_ + y * sw_, *b = waterB_ + y * sw_;
    for (int x = 1; x <= cw_; x++) {
      int sum = a[x - 1] + a[x + 1] + a[x - sw_] + a[x + sw_];
      int v = (sum >> 1) - b[x];
      if (visc) v += ((sum >> 2) - v) >> visc;   // thick liquid: pull towards the neighbours
      v -= v >> damp;
      b[x] = (int16_t)v;
      energy |= (unsigned)(v + 1) > 2u;           // anything beyond -1..1 counts as moving
    }
  }
  int16_t *t = waterA_; waterA_ = waterB_; waterB_ = t;
  if (!energy) {                                  // settle the last tiny values so it's truly flat
    size_t n = (size_t)sw_ * (ch_ + 2) * sizeof(int16_t);
    memset(waterA_, 0, n);
    memset(waterB_, 0, n);
  }
  return energy != 0;
}

// ---------------------------------------------------------------- whirlpool

void RippleFX::clearSwirlBox() {
  for (int y = swBox_[1]; y <= swBox_[3]; y++) {
    memset(swX_ + y * cw_ + swBox_[0], 0, swBox_[2] - swBox_[0] + 1);
    memset(swY_ + y * cw_ + swBox_[0], 0, swBox_[2] - swBox_[0] + 1);
  }
  swBox_[2] = swBox_[3] = -1;
}

// Fills the displacement map for the current twist. Only the stirred circle is written.
void RippleFX::computeSwirl() {
  clearSwirlBox();
  if (!swirlActive_) return;
  const int R2 = swR_ * swR_, invR2 = (1 << 24) / R2;   // t * invR2 >> 12 = t / R2 in 1/4096
  int x0 = clampi((swCx_ - swR_) / 2, 0, cw_ - 1), x1 = clampi((swCx_ + swR_) / 2, 0, cw_ - 1);
  int y0 = clampi((swCy_ - swR_) / 2, 0, ch_ - 1), y1 = clampi((swCy_ + swR_) / 2, 0, ch_ - 1);
  for (int cy = y0; cy <= y1; cy++) {
    int py = cy * 2 + 1 - swCy_;
    int8_t *ox = swX_ + cy * cw_, *oy = swY_ + cy * cw_;
    for (int cx = x0; cx <= x1; cx++) {
      int px = cx * 2 + 1 - swCx_;
      int r2 = px * px + py * py;
      if (r2 >= R2) continue;
      int u = ((R2 - r2) * invR2) >> 12;          // 0..4096 from the edge to the centre
      int f = (u * u) >> 12;                      // falloff: smooth, strongest in the middle
      int a = (int)(((int64_t)twist_ * f) >> 12);
      int idx = clampi((a >> 4) + 1024, 0, 2048);
      int sn = sinT_[idx], cm = cosM1T_[idx];
      int dx = (px * cm - py * sn) >> 12, dy = (px * sn + py * cm) >> 12;
      ox[cx] = (int8_t)clampi(dx, -127, 127);
      oy[cx] = (int8_t)clampi(dy, -127, 127);
    }
  }
  swBox_[0] = x0; swBox_[1] = y0; swBox_[2] = x1; swBox_[3] = y1;
}

// One step of the spring that unwinds the twist (only once the finger has lifted).
void RippleFX::stepSwirl() {
  if (!fingerDown_) twistVel_ -= twist_ >> liquid_.twistSpring;
  twistVel_ -= twistVel_ >> liquid_.twistDamp;
  twist_ += twistVel_;
  if (twist_ > TWIST_MAX) { twist_ = TWIST_MAX; twistVel_ = 0; }
  if (twist_ < -TWIST_MAX) { twist_ = -TWIST_MAX; twistVel_ = 0; }
  if (!fingerDown_ && abs(twist_) < 40 && abs(twistVel_) < 12) twist_ = twistVel_ = 0;
  swirlActive_ = twist_ != 0 || twistVel_ != 0;
}

// ---------------------------------------------------------------- input and time

void RippleFX::touch(int x, int y, uint32_t now) {
  if (!waterA_) return;
  x = clampi(x, 0, w_ - 1);
  y = clampi(y, 0, h_ - 1);
  if (!wasTouching_) {
    if (ripplesOn_) queueRings(x, y, now);
    lastX_ = x; lastY_ = y; lastDrop_ = now;
    hn_ = hi_ = 0;
    angValid_ = false;
  } else if (ripplesOn_) {
    int mx = x - lastX_, my = y - lastY_;
    if (mx * mx + my * my > 64 && now - lastDrop_ > 30) {   // a wake behind a dragging finger
      drop(x, y, liquid_.dropHeight / 2, liquid_.dragRadius);
      lastX_ = x; lastY_ = y; lastDrop_ = now;
    }
  }
  wasTouching_ = true;
  fingerDown_ = true;
  if (!stirOn_) return;

  // whirlpool: follow the circle the finger draws (centre = average of its recent positions)
  if (now - lastSample_ >= 25) {
    hx_[hi_] = x; hy_[hi_] = y;
    hi_ = (hi_ + 1) % 16;
    if (hn_ < 16) hn_++;
    lastSample_ = now;
  }
  if (hn_ < 4) return;
  float ccx = 0, ccy = 0;
  for (int i = 0; i < hn_; i++) { ccx += hx_[i]; ccy += hy_[i]; }
  ccx /= hn_; ccy /= hn_;
  float rx = x - ccx, ry = y - ccy, r = sqrtf(rx * rx + ry * ry);
  if (r <= 8) { angValid_ = false; return; }
  float ang = atan2f(ry, rx);
  if (angValid_) {
    float d = ang - lastAng_;
    if (d > (float)M_PI) d -= 2 * (float)M_PI;
    if (d < -(float)M_PI) d += 2 * (float)M_PI;
    int radius = clampi((int)(r * 2), 50, 120);
    if (!swirlActive_) { swCx_ = (int)ccx; swCy_ = (int)ccy; swR_ = radius; }
    swCx_ += ((int)ccx - swCx_) / 4;
    swCy_ += ((int)ccy - swCy_) / 4;
    swR_ += (radius - swR_) / 4;
    twist_ = clampi(twist_ + (int32_t)(d * 4096 * stirGain_), -TWIST_MAX, TWIST_MAX);
    swirlActive_ = true;
    swirlDirty_ = true;
  }
  lastAng_ = ang;
  angValid_ = true;
}

void RippleFX::release() {
  wasTouching_ = false;
  fingerDown_ = false;
}

bool RippleFX::update(uint32_t now) {
  if (!waterA_) return false;
  if (!stepClockSet_) { lastStep_ = now; stepClockSet_ = true; }
  for (Pulse &p : pulses_)   // pulses of a tap that are due
    if (p.used && (int32_t)(now - p.at) >= 0) { drop(p.x, p.y, p.height, p.radius); p.used = false; }

  if (!waterActive_ && !swirlActive_) {
    lastStep_ = now;
    return false;
  }
  const int stepMs = liquid_.stepMs ? liquid_.stepMs : 16;
  int steps = (int)((now - lastStep_) / stepMs);
  if (steps > 4) { steps = 4; lastStep_ = now; }   // never try to catch up more than this
  else lastStep_ += steps * stepMs;
  bool wasWater = waterActive_, wasSwirl = swirlActive_;
  for (int i = 0; i < steps && waterActive_; i++) waterActive_ = stepWater();
  for (int i = 0; i < steps && swirlActive_; i++) stepSwirl();
  if (steps > 0 || swirlDirty_ || wasSwirl != swirlActive_) {
    computeSwirl();
    swirlDirty_ = false;
  }
  return steps > 0 || wasWater != waterActive_ || wasSwirl != swirlActive_;
}

// ---------------------------------------------------------------- drawing

void RippleFX::render(const uint16_t *src, uint16_t *out, int y0, int y1) const {
  y0 = clampi(y0, 0, h_);
  y1 = clampi(y1, y0, h_);
  if (!waterA_) return;
  const int refr = liquid_.refractShift, shade = liquid_.shadeShift, bend = maxBend_;
  for (int y = y0; y < y1; y++) {
    uint16_t *o = out + (size_t)(y - y0) * w_;
    const uint16_t *row = src + (size_t)y * w_;
    if (!waterActive_ && !swirlActive_) {          // nothing moving: plain copy
      memcpy(o, row, (size_t)w_ * sizeof(uint16_t));
      continue;
    }
    const int cy = y >> 1;
    const int16_t *h = waterA_ + (cy + 1) * sw_ + 1;
    const int8_t *sx = swX_ + cy * cw_, *sy = swY_ + cy * cw_;
    for (int cx = 0; cx < cw_; cx++) {
      const int x = cx * 2, n = x + 1 < w_ ? 2 : 1;
      const int dx = h[cx - 1] - h[cx + 1];          // the water's slope here
      const int dy = h[cx - sw_] - h[cx + sw_];
      const int tx = sx[cx], ty = sy[cx];            // the whirlpool's twist here
      if ((dx | dy | tx | ty) == 0) {                // flat and untwisted: copy
        o[x] = row[x];
        if (n == 2) o[x + 1] = row[x + 1];
        continue;
      }
      const int bx = clampi(dx >> refr, -bend, bend) + tx;
      const int by = clampi(dy >> refr, -bend, bend) + ty;
      const int s = clampi((dx + dy) >> shade, -15, 15);
      const int v = clampi(y + by, 0, h_ - 1);
      const uint16_t *srow = src + (size_t)v * w_;
      for (int k = 0; k < n; k++) {
        uint16_t p = srow[clampi(x + k + bx, 0, w_ - 1)];
        if (s) p = swapped_ ? swap16(shadeNative(swap16(p), s)) : shadeNative(p, s);
        o[x + k] = p;
      }
    }
  }
}

}  // namespace ripplefx
