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

// Which way a frame's drawing faces, before the actor mirrors it.
enum class Facing : int8_t { Left = -1, Front = 0, Right = 1 };

struct ArtFrame {
  const uint16_t *pixels;
  uint8_t opaqueTop;
  uint8_t opaqueBottom;
  uint8_t opaqueLeft;
  uint8_t opaqueRight;
  // Top centre of the head, where an accessory sits.
  uint8_t headX;
  uint8_t headY;
  Facing facing;
};

// Whether to mirror a frame so it faces right, or left. A frame drawn facing
// front looks the same either way round and is never mirrored.
inline bool flipToFace(const ArtFrame &frame, bool right) {
  return frame.facing != Facing::Front && (frame.facing == Facing::Right) != right;
}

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
