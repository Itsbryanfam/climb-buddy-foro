// sim --check-anchors draws a 3x3 marker with drawAccessory on a few poses, as
// drawn and mirrored, and checks that it lands inside a head box read off the
// art by eye rather than by tools/convert_art.py's rule. Each miss prints one
// line, and the exit status is the number of misses.

namespace anchors
{
  struct Pose
  {
    const char *name;
    const ArtFrame &frame;
    // The top of the head in the stored 80x80 drawing, clear of arms and horns.
    Rect head;
    Facing facing;
  };

  int check(void)
  {
    const Pose poses[] = {
      {"kip happy", kip_fr_happy[0], {38, 52, 10, 7}, Facing::Right},
      {"dusty happy", dusty_fr_happy[0], {42, 21, 13, 6}, Facing::Right},
      {"dusty cling_reach_l", dusty_fr_cling_reach_l[0], {30, 16, 13, 6}, Facing::Left},
      {"craggy happy", craggy_fr_happy[0], {34, 25, 13, 6}, Facing::Front},
      {"momo hang_reach_r, a fist above the head", momo_fr_hang_reach_r[0], {36, 14, 13, 6}, Facing::Front},
#ifndef CLIMB_BUDDY_NO_NIGHT
      // The frames the climbers sleep in at night, in their gear.
      {"dusty asleep", dusty_fr_sleep[0], {39, 22, 13, 6}, Facing::Right},
      {"kip asleep, lying down", kip_fr_sleep[0], {39, 61, 10, 7}, Facing::Right},
      {"craggy asleep", craggy_fr_sleep[0], {32, 26, 13, 6}, Facing::Front},
      {"momo asleep", momo_fr_sleep[0], {37, 25, 13, 6}, Facing::Right},
#endif
    };
    // Byte-swapped like the art arrays and the canvas.
    const uint16_t ink = 0x1F00;
    const uint16_t marker[9] = {ink, ink, ink, ink, ink, ink, ink, ink, ink};
    static M5Canvas canvas(&M5.Display);
    if (canvas.width() == 0)
    {
      canvas.setColorDepth(16);
      canvas.createSprite(kScreenW, kScreenH);
    }
    const uint16_t *screen = (const uint16_t *)canvas.getBuffer();
    int misses = 0;
    int drawn = 0;
    for (const Pose &pose : poses)
    {
      for (bool flip : {false, true})
      {
        canvas.fillScreen(kInk);
        Actor actor = placeActor(pose.frame, kScreenW / 2, 150, flip, false);
        blitSprite(canvas, pose.frame.pixels, actor.x, actor.y, flip);
        if (std::count(screen, screen + kScreenW * kScreenH, ink) > 0)
        {
          printf("%s has the marker's color in its art\n", pose.name);
          return misses + 1;
        }
        drawAccessory(canvas, {marker, 3, 3}, actor, {1, 1});
        int count = 0, left = kScreenW, top = kScreenH, right = -1, bottom = -1;
        for (int y = 0; y < kScreenH; ++y)
        {
          for (int x = 0; x < kScreenW; ++x)
          {
            if (screen[y * kScreenW + x] != ink) { continue; }
            count += 1;
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::min(top, y);
            bottom = std::max(bottom, y);
          }
        }
        Rect head = pose.head;
        if (flip) { head.x = kSpriteW - head.x - head.w; }
        int cx = (left + right) / 2 - actor.x;
        int cy = (top + bottom) / 2 - actor.y;
        bool square = count == 9 && right - left == 2 && bottom - top == 2;
        bool onHead = cx >= head.x && cx < head.x + head.w && cy >= head.y && cy < head.y + head.h;
        Facing want = flip ? (Facing)(-(int)pose.facing) : pose.facing;
        drawn += 1;
        if (square && onHead && shownFacing(actor) == want) { continue; }
        misses += 1;
        printf("%s%s: %d marker pixels centred at %d,%d in the sprite, want a 3x3 square inside {%d, %d, %d, %d}, facing %d, want %d\n",
               pose.name, flip ? ", mirrored" : "", count, cx, cy, head.x, head.y, head.w, head.h, (int)shownFacing(actor), (int)want);
      }
    }
    if (misses == 0) { printf("%d markers landed on the head\n", drawn); }
    return misses;
  }
}
