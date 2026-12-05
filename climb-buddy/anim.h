#pragma once

// How a picture clip is stored.
//
// Each pose is a list of frames. Right now every pose has one frame.
// tools/convert_art.py adds another frame when it finds a file like
// art/sprites/gecko_happy_1.png, and the count below updates.
// The drawing code plays whatever is in the list, so new frames do not
// need a change in the animation logic.

#include <stdint.h>
#include <stddef.h>

const int kSpriteW = 80;
const int kSpriteH = 80;
const int kBgW = 320;
const int kBgH = 180;
// Magenta (0xF81F) byte-swapped, like every word in the art arrays.
// pushImage compares it with the raw array words and skips matches.
const uint16_t kClear = 0x1FF8;

struct ArtFrame {
  const uint16_t *pixels;
  uint8_t top;    // first row that is not transparent, used when hanging from a branch
  uint8_t bottom; // last row that is not transparent, the soles of the feet
  uint8_t left;   // first column that is not transparent
  uint8_t right;  // last column that is not transparent
};

struct ArtClip {
  const ArtFrame *frames;
  uint8_t count;
  uint16_t frameMs;
};

inline const ArtFrame &clipFrame(const ArtClip &clip, uint32_t now) {
  uint8_t count = clip.count;
  if (count <= 1) {
    return clip.frames[0];
  }
  uint16_t step = clip.frameMs == 0 ? 125 : clip.frameMs;
  return clip.frames[(now / step) % count];
}

inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
