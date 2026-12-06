// sim --check-lamps stages each climber at every stage the way the scene
// does, every kTickMs through a try and a climb, and draws each moment with
// drawPlay three times: bare, in its gear, and in its gear with the headlamp
// on. With the lamp on, every pixel the gear drew must still be the gear's,
// the lens must show unless it is off the scene (a climber topping out can
// put its head under the status bar), and the lamp's lowest row must cross
// the climber. A try or a climb with any miss prints one line counting its
// misses, and the exit status is the number of such lines.

namespace lamps
{
  int check(void)
  {
    if (!kHeadlamp)
    {
      printf("this build wears no headlamp\n");
      return 0;
    }
    static M5Canvas canvas(&M5.Display);
    if (canvas.width() == 0)
    {
      canvas.setColorDepth(16);
      canvas.createSprite(kScreenW, kScreenH);
    }
    const uint16_t *screen = (const uint16_t *)canvas.getBuffer();
    std::vector<uint16_t> bare(kScreenW * kScreenH), dressed(kScreenW * kScreenH);
    const Rect scene = {0, kSceneTop, kScreenW, kButtonY - kSceneTop};
    const int acts[] = {kActTry, kActClimb};
    const uint32_t start = 100000, span = 12000;
    int failed = 0, moments = 0;
    for (int who = 0; who < kCharacterCount; ++who)
    {
      for (int stage = 0; stage < kStageCount; ++stage)
      {
        for (int act : acts)
        {
          gAct = act;
          gActStart = start;
          int count = 0, covering = 0, hidden = 0, off = 0, mostCovered = 0;
          for (uint32_t now = start; now < start + span; now += kTickMs)
          {
            PlayScene staged = {};
            staged.who = who;
            stageClimber(staged, who, 100, now);
            if (gAct != act) { break; }
            // Only what draws under the climber, so confetti falling past the lens is no miss.
            PlayScene play = {};
            play.who = who;
            play.backdrop = staged.backdrop;
            play.ambience = staged.ambience;
            play.shadow = staged.shadow;
            play.actor = staged.actor;
            Rect around = actorRect(play.actor);
            Rect clip = clipRect({around.x - 24, around.y - 24, around.w + 48, around.h + 48}, scene);
            canvas.setClipRect(clip.x, clip.y, clip.w, clip.h);
            drawPlay(canvas, play);
            std::copy(screen, screen + kScreenW * kScreenH, bare.begin());
            play.gear = gearFor(who, stage);
            drawPlay(canvas, play);
            std::copy(screen, screen + kScreenW * kScreenH, dressed.begin());
            play.lamp = {true};
            drawPlay(canvas, play);
            canvas.clearClipRect();
            moments += 1;
            count += 1;
            int covered = 0;
            for (int y = clip.y; y < clip.y + clip.h; ++y)
            {
              for (int x = clip.x; x < clip.x + clip.w; ++x)
              {
                int i = y * kScreenW + x;
                covered += dressed[i] != bare[i] && screen[i] != dressed[i];
              }
            }
            covering += covered > 0;
            mostCovered = std::max(mostCovered, covered);
            const LampPicture &picture = wornLamp(play.actor);
            int lensX, lensY;
            lampLens(play.actor, lensX, lensY);
            uint16_t lens = picture.art.pixels[picture.lensY * picture.art.w + picture.lensX];
            bool lensOn = lensX >= 0 && lensX < kScreenW && lensY >= kSceneTop && lensY < kButtonY;
            hidden += lensOn && screen[lensY * kScreenW + lensX] != lens;
            Rect lamp = lampRect(play.lamp, play.actor);
            int strapX = lamp.x + lamp.w / 2 - play.actor.x, strapY = lamp.y + lamp.h - 1 - play.actor.y;
            const ArtFrame &frame = *play.actor.frame;
            bool onSprite = strapX >= 0 && strapX < kSpriteW && strapY >= 0 && strapY < kSpriteH;
            int drawnX = play.actor.flip ? kSpriteW - 1 - strapX : strapX;
            off += !onSprite || frame.pixels[strapY * kSpriteW + drawnX] == kClear;
          }
          if (covering + hidden + off > 0)
          {
            failed += 1;
            printf("%s at stage %d, %s: of %d moments the lamp covers the gear in %d (up to %d px), hides its lens in %d, and misses the climber in %d\n",
                   kCharacters[who].name, stage, act == kActTry ? "trying" : "climbing", count, covering, mostCovered, hidden, off);
          }
        }
      }
    }
    gAct = kActIdle;
    if (failed == 0) { printf("%d moments showed the gear whole and the lamp lit\n", moments); }
    return failed;
  }
}
