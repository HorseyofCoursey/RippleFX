// RippleFX - Basic example: the effects on a generated test picture, for any board and screen.
//
// Fill in the two functions marked "YOUR SCREEN" and "YOUR TOUCH" with your own display and
// touch code. Until you do, AUTO_DEMO splashes ripples by itself so you can see it working
// as soon as the drawing function is filled in.
//
// RAM needed: the picture (W*H*2 bytes) + RippleFX (about W*H*1.5 + 8 KB) + one strip buffer.
// 240x240 needs about 220 KB - fine on an ESP32; use a smaller picture on smaller chips.

#include <RippleFX.h>

const int W = 240, H = 240;     // your picture / screen size in pixels
const int STRIP = 8;            // rows rendered and sent at a time
#define AUTO_DEMO 1             // 1 = random splashes every couple of seconds (for trying it out)

RippleFX fx;
uint16_t *picture;              // the original picture, RGB565
uint16_t strip[W * STRIP];      // one strip of the finished picture

// ---- YOUR SCREEN: send `rows` rows of pixels, starting at row y, to the display.
// For example with TFT_eSPI:      tft.pushImage(0, y, W, rows, pixels);
// or Adafruit GFX (SPITFT):       tft.startWrite(); tft.setAddrWindow(0, y, W, rows);
//                                 tft.writePixels(pixels, W * rows); tft.endWrite();
void drawRows(int y, int rows, const uint16_t *pixels) {
}

// ---- YOUR TOUCH: return true while a finger is down, with its position in picture pixels.
bool readTouch(int &x, int &y) {
  return false;
}

// A colourful test picture: stripes and rings, so the bending is easy to see.
void makeTestPicture() {
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      int dx = x - W / 2, dy = y - H / 2;
      int ring = (dx * dx + dy * dy) / 300 % 2;
      uint8_t r = (x * 255 / W), g = (y * 255 / H), b = ((x / 12 + y / 12) % 2) ? 220 : 60;
      if (ring) { r = 255 - r; g = 255 - g; }
      picture[y * W + x] = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
    }
}

void drawAll() {
  for (int y = 0; y < H; y += STRIP) {
    int rows = min(STRIP, H - y);
    fx.render(picture, strip, y, y + rows);
    drawRows(y, rows, strip);
  }
}

void setup() {
  Serial.begin(115200);
  picture = (uint16_t *)malloc(W * H * sizeof(uint16_t));
  if (!picture || !fx.begin(W, H)) {
    Serial.println("RippleFX: not enough memory - try a smaller picture");
    while (true) delay(1000);
  }
  makeTestPicture();
  fx.setLiquid(ripplefx::WATER);   // or ripplefx::GLOOP
  // fx.setSwappedBytes(true);     // if your screen takes byte-swapped RGB565 straight from memory
  drawAll();
}

void loop() {
  uint32_t now = millis();
  int x, y;
  if (readTouch(x, y)) fx.touch(x, y, now);
  else fx.release();

#if AUTO_DEMO
  static uint32_t nextSplash = 0;
  if ((int32_t)(now - nextSplash) >= 0) {
    fx.splash(random(W), random(H), now);
    nextSplash = now + 1500 + random(1500);
  }
#endif

  if (fx.update(now)) drawAll();   // only redraw when something moved
}
