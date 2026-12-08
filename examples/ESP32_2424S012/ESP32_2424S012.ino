// RippleFX on the ESP32-2424S012C: ESP32-C3 with a 1.28" round 240x240 GC9A01 screen and a
// CST816 capacitive touch chip, all on one board. A complete working example.
//
// Tap for ripples, drag for a wake, circle a finger to stir a whirlpool.
// BOOT button switches between water and gloop.
//
// Libraries: "Adafruit GC9A01A" (and Adafruit GFX). Board: any ESP32-C3 board definition
// works (e.g. "XIAO_ESP32C3"); the pins below are fixed on this PCB.

#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GC9A01A.h>
#include <RippleFX.h>

#define TFT_SCK   6
#define TFT_MOSI  7
#define TFT_CS   10
#define TFT_DC    2
#define TFT_BL    3
#define TP_SDA    4
#define TP_SCL    5
#define TP_RST    1
#define TP_ADDR   0x15
#define BTN_BOOT  9

const int W = 240, H = 240, STRIP = 8;

Adafruit_GC9A01A tft(TFT_CS, TFT_DC, -1);   // this board has no screen reset pin
RippleFX fx;
uint16_t *picture;
uint16_t strip[W * STRIP];

// CST816: finger count at register 0x02, then the X and Y position.
bool readTouch(int &x, int &y) {
  Wire.beginTransmission(TP_ADDR);
  Wire.write(0x02);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)TP_ADDR, (uint8_t)5) != 5) return false;
  uint8_t d[5];
  for (int i = 0; i < 5; i++) d[i] = Wire.read();
  if (d[0] == 0) return false;
  x = ((d[1] & 0x0F) << 8) | d[2];
  y = ((d[3] & 0x0F) << 8) | d[4];
  return x < W && y < H;
}

// A picture to play with: a radial colour wheel with a checker overlay. Replace this with your
// own image (for example decode a JPEG into `picture` with the JPEGDEC library).
void makePicture() {
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      float a = atan2f(y - H / 2, x - W / 2);
      uint8_t r = 128 + 127 * sinf(a), g = 128 + 127 * sinf(a + 2.1f), b = 128 + 127 * sinf(a + 4.2f);
      if (((x / 20) + (y / 20)) % 2) { r = r * 3 / 4; g = g * 3 / 4; b = b * 3 / 4; }
      picture[y * W + x] = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
    }
}

void drawAll() {
  tft.startWrite();
  for (int y = 0; y < H; y += STRIP) {
    fx.render(picture, strip, y, y + STRIP);
    tft.setAddrWindow(0, y, W, STRIP);
    tft.writePixels(strip, W * STRIP);   // Adafruit takes native RGB565 and swaps it itself
  }
  tft.endWrite();
}

void setup() {
  Serial.begin(115200);
  pinMode(BTN_BOOT, INPUT_PULLUP);
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);

  pinMode(TP_RST, OUTPUT);              // wake the touch chip
  digitalWrite(TP_RST, LOW);  delay(10);
  digitalWrite(TP_RST, HIGH); delay(60);
  Wire.begin(TP_SDA, TP_SCL, 400000);

  SPI.begin(TFT_SCK, -1, TFT_MOSI, TFT_CS);
  tft.begin(80000000);

  picture = (uint16_t *)malloc(W * H * sizeof(uint16_t));
  if (!picture || !fx.begin(W, H)) {
    Serial.println("not enough memory");
    while (true) delay(1000);
  }
  makePicture();
  drawAll();
}

void loop() {
  uint32_t now = millis();

  if (digitalRead(BTN_BOOT) == LOW) {   // switch liquid
    static bool gloop = false;
    gloop = !gloop;
    fx.setLiquid(gloop ? ripplefx::GLOOP : ripplefx::WATER);
    Serial.println(gloop ? "gloop" : "water");
    while (digitalRead(BTN_BOOT) == LOW) delay(10);
  }

  int x, y;
  if (readTouch(x, y)) fx.touch(x, y, now);
  else fx.release();

  if (fx.update(now)) drawAll();
}
