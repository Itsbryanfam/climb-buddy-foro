// sim --check-frames draws each rock frame, buttons' and panels' for every
// climber and the limestone one, alone around boxes from the smallest to more
// than twice as long as its strips each way, and checks that it covers the
// box's border and nothing else. Built with SIM_SANITIZE=1, as
// tools/qa.sh builds it, a frame that reads past its strip art stops the
// check. Each miss prints one line, and the exit status is the number of
// misses.

namespace frames
{
  int check(void)
  {
    struct Kind
    {
      std::string name;
      RockStrips strips;
    };
    std::vector<Kind> kinds;
    for (int theme = 0; theme < kCharacterCount; ++theme)
    {
      kinds.push_back({std::string(kCharacters[theme].name) + " button", stripsFor(theme, false)});
      kinds.push_back({std::string(kCharacters[theme].name) + " panel", stripsFor(theme, true)});
    }
    kinds.push_back({"limestone", limeFrame()});

    const int canvasW = 640, canvasH = 480;
    static M5Canvas canvas(&M5.Display);
    if (canvas.width() == 0)
    {
      canvas.setColorDepth(16);
      canvas.createSprite(canvasW, canvasH);
    }
    const uint16_t *screen = (const uint16_t *)canvas.getBuffer();
    canvas.fillScreen(TFT_BLUE);
    const uint16_t blank = screen[0];

    int misses = 0;
    int drawn = 0;
    for (const Kind &kind : kinds)
    {
      const RockStrips &s = kind.strips;
      const int t = s.thick;
      const std::pair<const uint16_t *, int> art[] = {
        {s.top, s.hlen * t}, {s.bottom, s.hlen * t}, {s.left, t * s.vlen}, {s.right, t * s.vlen}, {s.corners, 4 * t * t},
      };
      for (const auto &[pixels, count] : art)
      {
        if (std::count(pixels, pixels + count, blank) > 0)
        {
          printf("%s has the blank color in its art\n", kind.name.c_str());
          return misses + 1;
        }
      }
      for (int across : {1, s.hlen - 1, s.hlen, s.hlen + 1, 2 * s.hlen + 1})
      {
        for (int down : {1, s.vlen - 1, s.vlen, s.vlen + 1, 2 * s.vlen + 1})
        {
          for (int at : {0, 17})
          {
            const int x = at, y = at, w = across + 2 * t, h = down + 2 * t;
            if (x + w > canvasW || y + h > canvasH)
            {
              printf("%s: a %dx%d box does not fit the %dx%d check canvas\n", kind.name.c_str(), w, h, canvasW, canvasH);
              return misses + 1;
            }
            canvas.fillScreen(TFT_BLUE);
            drawStripFrame(canvas, s, x, y, w, h);
            drawn += 1;
            int stray = 0, bare = 0;
            for (int py = 0; py < canvasH; ++py)
            {
              for (int px = 0; px < canvasW; ++px)
              {
                bool inBox = px >= x && px < x + w && py >= y && py < y + h;
                bool border = inBox && (px < x + t || px >= x + w - t || py < y + t || py >= y + h - t);
                bool painted = screen[py * canvasW + px] != blank;
                stray += painted && !border;
                bare += border && !painted;
              }
            }
            if (stray == 0 && bare == 0) { continue; }
            misses += 1;
            printf("%s around a %dx%d box at %d,%d: %d border pixels left bare, %d pixels painted off the border\n",
                   kind.name.c_str(), w, h, x, y, bare, stray);
          }
        }
      }
    }
    if (misses == 0) { printf("%d frames covered their borders\n", drawn); }
    return misses;
  }
}
