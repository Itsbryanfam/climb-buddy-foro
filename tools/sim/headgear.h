// sim --check-headgear stages each climber at every stage the way the scene
// does, every kTickMs, in each case where something is drawn by its head: a
// try and a climb wearing the headlamp, asleep at night and resting under a
// Zzz, tired, with the sweat drop and the REST? bubble, and waving under the
// call's bubble. Each moment is drawn with drawPlay three times: the climber
// bare, in its gear, and in its gear with what the case adds. Every pixel the
// gear drew must still be the gear's. With the headlamp on, the lens must
// also show unless it is off the scene (a climber topping out can put its
// head under the status bar), and the lamp's lowest row must cross the
// climber. A case with any miss prints one line counting its misses, and the
// exit status is the number of such lines.

namespace headgear
{
  struct Case
  {
    const char *name;
    bool shown;
    int act;
    bool tired;
    bool calling;
  };

  // What the scene draws under the climber, and the climber.
  PlayScene under(const PlayScene &staged)
  {
    PlayScene play = {};
    play.who = staged.who;
    play.backdrop = staged.backdrop;
    play.ambience = staged.ambience;
    play.shadow = staged.shadow;
    play.actor = staged.actor;
    return play;
  }

  int check(void)
  {
    static M5Canvas canvas(&M5.Display);
    if (canvas.width() == 0)
    {
      canvas.setColorDepth(16);
      canvas.createSprite(kScreenW, kScreenH);
      // As setup() sets the sketch's canvas.
      canvas.setTextWrap(false);
    }
    const uint16_t *screen = (const uint16_t *)canvas.getBuffer();
    std::vector<uint16_t> bare(kScreenW * kScreenH), dressed(kScreenW * kScreenH);
    const Rect scene = {0, kSceneTop, kScreenW, kButtonY - kSceneTop};
    const Case cases[] = {
      {"trying in the headlamp", kHeadlamp, kActTry, false, false},
      {"climbing in the headlamp", kHeadlamp, kActClimb, false, false},
      {"asleep at night", kNight, kActIdle, false, false},
      {"resting", true, kActRest, false, false},
      {"tired", kEnergy, kActIdle, true, false},
      {"calling", kCalls, kActIdle, false, true},
    };
    const uint32_t start = 100000, span = 12000;
    int failed = 0, moments = 0;
    for (const Case &c : cases)
    {
      if (!c.shown) { continue; }
      bool lamp = c.act == kActTry || c.act == kActClimb;
      bool asleep = !lamp && !c.tired && !c.calling && c.act == kActIdle;
      for (int who = 0; who < kCharacterCount; ++who)
      {
        for (int stage = 0; stage < kStageCount; ++stage)
        {
          gAct = c.act;
          gActStart = start;
          int count = 0, covering = 0, hidden = 0, off = 0, mostCovered = 0;
          for (uint32_t now = start; now < start + span; now += kTickMs)
          {
            PlayScene staged = {};
            staged.who = who;
            staged.gear = gearFor(who, stage);
            stageClimber(staged, who, 100, now, c.tired);
            if (gAct != c.act) { break; }
            if (asleep) { sleepAtHome(staged, now); }
            if (c.tired) { stageTired(staged, now); }
            if (c.calling)
            {
              callAt = start;
              callAtHome(staged, now);
            }
            PlayScene play = under(staged);
            Rect around = actorRect(play.actor);
            Rect clip = clipRect({around.x - 24, around.y - 24, around.w + 48, around.h + 48}, scene);
            canvas.setClipRect(clip.x, clip.y, clip.w, clip.h);
            drawPlay(canvas, play);
            std::copy(screen, screen + kScreenW * kScreenH, bare.begin());
            play.gear = staged.gear;
            drawPlay(canvas, play);
            std::copy(screen, screen + kScreenW * kScreenH, dressed.begin());
            play.lamp = {lamp};
            play.zzz = staged.zzz;
            play.sweat = staged.sweat;
            play.bubble = staged.bubble;
            play.call = staged.call;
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
            if (!lamp) { continue; }
            const LampPicture &picture = wornLamp(play.actor);
            int lensX, lensY;
            lampLens(play.actor, lensX, lensY);
            uint16_t lens = picture.art.pixels[picture.lensY * picture.art.w + picture.lensX];
            bool lensOn = lensX >= 0 && lensX < kScreenW && lensY >= kSceneTop && lensY < kButtonY;
            hidden += lensOn && screen[lensY * kScreenW + lensX] != lens;
            Rect worn = lampRect(play.lamp, play.actor);
            int strapX = worn.x + worn.w / 2 - play.actor.x, strapY = worn.y + worn.h - 1 - play.actor.y;
            const ArtFrame &frame = *play.actor.frame;
            bool onSprite = strapX >= 0 && strapX < kSpriteW && strapY >= 0 && strapY < kSpriteH;
            int drawnX = play.actor.flip ? kSpriteW - 1 - strapX : strapX;
            off += !onSprite || frame.pixels[strapY * kSpriteW + drawnX] == kClear;
          }
          if (covering + hidden + off > 0)
          {
            failed += 1;
            printf("%s at stage %d %s: of %d moments the gear is covered in %d (up to %d px), the lens hidden in %d, and the strap off the climber in %d\n",
                   kCharacters[who].name, stage, c.name, count, covering, mostCovered, hidden, off);
          }
        }
      }
    }
    gAct = kActIdle;
    if (failed == 0) { printf("%d moments showed the gear whole\n", moments); }
    return failed;
  }
}
