# RippleFX

Touch ripples and a stir-to-whirlpool twist for pictures on small screens.

Tap the screen and rings spread out from your finger, bending the picture underneath like water
and catching the light. Drag a finger to leave a wake. Circle a finger to stir a whirlpool that
twists the picture, then let go and watch it unwind. Switch to **gloop** for a thick, slow
liquid that oozes back instead of wobbling.

<p align="center"><img src="docs/demo.gif" width="320" alt="RippleFX running on a round touch-screen pendant"></p>

RippleFX doesn't care what screen or touch controller you use. You give it a picture (RGB565, in
RAM), tell it where the finger is, and it hands back the rippled, twisted picture row by row
for you to send to your display however you like: TFT_eSPI, Adafruit GFX, LVGL, your own SPI code.

## Install

Arduino IDE: *Sketch → Include Library → Add .ZIP Library...* and pick a zip of this repo.
PlatformIO: add the repo URL to `lib_deps`.

## Quick start

```cpp
#include <RippleFX.h>

RippleFX fx;
uint16_t *picture;            // your picture, W x H RGB565
uint16_t strip[240 * 8];      // a few rows of output

void setup() {
  picture = ...;              // load or draw your picture
  fx.begin(240, 240);
}

void loop() {
  uint32_t now = millis();
  int x, y;
  if (readTouch(x, y)) fx.touch(x, y, now);   // every loop while a finger is down
  else fx.release();

  if (fx.update(now)) {                       // true when the picture changed
    for (int row = 0; row < 240; row += 8) {
      fx.render(picture, strip, row, row + 8);
      drawRows(row, 8, strip);                // your display code
    }
  }
}
```

See `examples/Basic` (fill in two functions for your screen and touch) and
`examples/ESP32_2424S012` (a complete sketch for the ESP32-2424S012C round touch board).

## API

| Call | What it does |
|---|---|
| `begin(w, h)` | Picture size in pixels. Allocates memory; false if there isn't enough. |
| `touch(x, y, ms)` | A finger is down at x, y. Call it every loop while it stays down. |
| `release()` | The finger lifted. |
| `splash(x, y, ms)` | Rings at x, y as if tapped (buttons, demos, rain). |
| `update(ms)` | Advances the liquid. Returns true if you should redraw. |
| `render(src, out, y0, y1)` | Rows y0 .. y1-1 of the finished picture into `out`. |
| `active()` | Anything still moving or twisted? |
| `setLiquid(ripplefx::WATER / GLOOP / your own)` | How the liquid behaves. |
| `setSwappedBytes(true)` | Your pixels are byte-swapped RGB565 (as many SPI panels take them). |
| `setRipples(bool)`, `setStir(bool)` | Turn either effect off. |
| `setStirGain(f)`, `setMaxBend(px)` | Whirlpool sensitivity, and how far ripples may bend the picture. |

## Making your own liquid

`ripplefx::Liquid` holds everything: tap strength, rings per tap and their spacing, splash
size, how long waves last (`dampShift`), thickness (`viscShift`), how much they bend and light
the picture, how fast it moves (`stepMs`), and how the whirlpool unwinds. Copy `WATER` or
`GLOOP` and change a few numbers:

```cpp
ripplefx::Liquid honey = ripplefx::GLOOP;
honey.stepMs = 40;      // slower
honey.viscShift = 2;    // thicker
fx.setLiquid(honey);
```

## How it works

- **Ripples** use the classic two-buffer height-field water algorithm (each cell becomes half
  the sum of its four neighbours minus its own previous value, slightly damped), at half
  resolution: one cell is 2x2 pixels. The picture is shifted by the water's slope (refraction)
  and lightened or darkened by it (highlights). A tap drops 2-3 pulses a random gap apart, with
  random size and strength, so no two splashes look quite the same.
- **Gloop** adds a viscosity term that pulls every cell towards its neighbours each step,
  smearing fine ripples into soft bulges, and runs the simulation more slowly.
- **The whirlpool** tracks the centre of the circle the finger is drawing and how far it has
  turned, and twists the picture around that centre: most in the middle, fading to nothing at
  the edge. While the finger is down the twist builds up; when it lifts, a spring unwinds it.

All per-pixel work is integer (shading adds to all three RGB565 channels in one 32-bit
operation), so it runs on microcontrollers without a floating-point unit.

## Requirements

- A 32-bit microcontroller: ESP32 (any), RP2040, SAMD51, STM32, Teensy...
- RAM: the picture itself (W x H x 2 bytes) plus about W x H x 1.5 bytes + 8 KB for RippleFX.
  240x240 needs about 115 KB + 95 KB.
- The picture must be in RAM: `render()` reads it at shifted positions. Video works too: decode
  each frame into the buffer and call `render()` as usual.

## Licence

MIT - see `LICENSE`. Originally written for a round touch-screen pendant.
