// Host stand-in for <M5Unified.h>, used only by tools/sim.
#pragma once

#include <M5GFX.h>
#include <lgfx/v1/panel/Panel_FrameBufferBase.hpp>
#include <utility/Touch_Class.hpp>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <vector>

uint32_t millis(void);
void delay(uint32_t ms);

namespace m5
{
  // Copied from M5Unified src/utility/rtc/RTC_Base.hpp (MIT, M5Stack).
  struct __attribute__((packed)) rtc_time_t
  {
    std::int8_t hours;
    std::int8_t minutes;
    std::int8_t seconds;
    rtc_time_t(std::int8_t h = -1, std::int8_t m = -1, std::int8_t s = -1) : hours{h}, minutes{m}, seconds{s} {}
    bool isValid(void) const { return (std::uint8_t)hours < 24 && (std::uint8_t)minutes < 60 && (std::uint8_t)seconds < 60; }
  };

  struct __attribute__((packed)) rtc_date_t
  {
    std::int16_t year;
    std::int8_t month;
    std::int8_t date;
    std::int8_t weekDay;
    rtc_date_t(std::int16_t y = 2000, std::int8_t m = 1, std::int8_t d = -1, std::int8_t w = -1) : year{y}, month{m}, date{d}, weekDay{w} {}
    bool isValid(void) const { return year >= 0 && (std::uint8_t)(month - 1) < 12 && (std::uint8_t)(date - 1) < 31 && (std::uint8_t)weekDay < 7; }
  };

  struct __attribute__((packed)) rtc_datetime_t
  {
    rtc_date_t date;
    rtc_time_t time;
    rtc_datetime_t() = default;
    rtc_datetime_t(const rtc_date_t &d, const rtc_time_t &t) : date{d}, time{t} {}
    bool isValid(void) const { return date.isValid() && time.isValid(); }
  };
}

namespace sim
{
  // Defined by the harness. event() adds a row to events.csv at the virtual
  // time of the call; lightSleep() stops the board until its timer or a touch.
  void event(const char *kind, const char *format = "", ...) __attribute__((format(printf, 2, 3)));
  void lightSleep(std::uint64_t micro_seconds, bool touch_wakeup);
  // The panel was sent its sleep-in command.
  void sleptIn(void);
  extern uint32_t clockMs;

  struct PanelCounters
  {
    uint64_t pixels = 0;
    uint64_t windows = 0;
  };

  struct Panel : public lgfx::Panel_FrameBufferBase
  {
    static constexpr int kW = 320;
    static constexpr int kH = 240;
    uint8_t pixels[kW * kH * 2] = {};
    uint8_t *rows[kH];
    PanelCounters count;

    Panel(void)
    {
      _cfg.panel_width = kW;
      _cfg.panel_height = kH;
      _cfg.memory_width = kW;
      _cfg.memory_height = kH;
      _write_depth = lgfx::color_depth_t::rgb565_2Byte;
      _read_depth = lgfx::color_depth_t::rgb565_2Byte;
      for (int y = 0; y < kH; ++y) { rows[y] = &pixels[y * kW * 2]; }
      _lines_buffer = rows;
    }

    bool init(bool) override
    {
      _range_mod.top = INT16_MAX;
      _range_mod.left = INT16_MAX;
      _range_mod.right = 0;
      _range_mod.bottom = 0;
      setRotation(0);
      return true;
    }

    uint16_t rgb565At(int x, int y) const
    {
      const uint8_t *p = &pixels[(y * kW + x) * 2];
      return (uint16_t)((p[0] << 8) | p[1]);
    }

    // The ILI9342C takes commands only 5 ms after sleep-out, and M5GFX's
    // wakeup() sends sleep-out without waiting. Pixels sent sooner still cross
    // the bus but never reach the panel's memory.
    static constexpr uint32_t kSleepOutMs = 5;
    bool waking = false;
    uint32_t sleepOutAt = 0;
    bool deaf(void)
    {
      if (waking && clockMs - sleepOutAt >= kSleepOutMs) { waking = false; }
      return waking;
    }

    void setWindow(uint_fast16_t xs, uint_fast16_t ys, uint_fast16_t xe, uint_fast16_t ye) override
    {
      count.windows += 1;
      Panel_FrameBufferBase::setWindow(xs, ys, xe, ye);
    }
    void drawPixelPreclipped(uint_fast16_t x, uint_fast16_t y, uint32_t raw) override
    {
      count.windows += 1;
      count.pixels += 1;
      if (deaf()) { return; }
      Panel_FrameBufferBase::drawPixelPreclipped(x, y, raw);
    }
    void writeFillRectPreclipped(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h, uint32_t raw) override
    {
      count.windows += 1;
      count.pixels += (uint64_t)w * h;
      if (deaf()) { return; }
      Panel_FrameBufferBase::writeFillRectPreclipped(x, y, w, h, raw);
    }
    void writeBlock(uint32_t raw, uint32_t length) override
    {
      count.pixels += length;
      if (deaf()) { return; }
      Panel_FrameBufferBase::writeBlock(raw, length);
    }
    void writeImage(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h, lgfx::pixelcopy_t *param, bool dma) override
    {
      count.windows += 1;
      count.pixels += (uint64_t)w * h;
      if (deaf()) { return; }
      Panel_FrameBufferBase::writeImage(x, y, w, h, param, dma);
    }
    void writeImageARGB(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h, lgfx::pixelcopy_t *param) override
    {
      count.windows += 1;
      count.pixels += (uint64_t)w * h;
      if (deaf()) { return; }
      Panel_FrameBufferBase::writeImageARGB(x, y, w, h, param);
    }
    void writePixels(lgfx::pixelcopy_t *param, uint32_t len, bool dma) override
    {
      count.pixels += len;
      if (deaf()) { return; }
      Panel_FrameBufferBase::writePixels(param, len, dma);
    }

    // The Core2's backlight, which M5GFX drives through the AXP192. Display.sleep()
    // sets it to 0 before the panel sleeps; wakeup() restores the last setBrightness().
    uint8_t brightness = 0;
    bool asleep = false;
    bool powerSave = false;
    void setBrightness(uint8_t level) override
    {
      if (level == brightness) { return; }
      brightness = level;
      event("backlight", "%d", level);
    }
    // M5GFX sends sleep-in or sleep-out on every call, asleep or not.
    void setSleep(bool flg) override
    {
      if (flg) { sleptIn(); }
      if (flg == asleep) { return; }
      asleep = flg;
      waking = !flg;
      sleepOutAt = clockMs;
      event("display-sleep", "%d", flg ? 1 : 0);
    }
    void setPowerSave(bool flg) override
    {
      if (flg == powerSave) { return; }
      powerSave = flg;
      event("power-save", "%d", flg ? 1 : 0);
    }
  };

  // The Core2's FT6336U as M5GFX's Touch_FT5x06 reads it. The chip tracks two
  // fingers and gives each the touch ID 0 or 1, which it keeps until it lifts.
  // The driver reads only the first TD_STATUS point slots, so the fingers down
  // fill the first slots: when one of two lifts, the other moves to the first.
  struct Touch : public lgfx::ITouch
  {
    static constexpr size_t kFingers = 2;
    std::vector<lgfx::touch_point_t> slots;
    // Which of two fingers the chip reports in its first slot is not documented.
    bool newerFirst = false;

    Touch(void)
    {
      _cfg.x_min = 0;
      _cfg.x_max = Panel::kW - 1;
      _cfg.y_min = 0;
      _cfg.y_max = 279;
    }
    bool init(void) override { return true; }
    void wakeup(void) override {}
    void sleep(void) override {}

    uint16_t land(int16_t x, int16_t y)
    {
      lgfx::touch_point_t p;
      p.x = x;
      p.y = y;
      p.size = 1;
      while (find(p.id) != slots.end()) { p.id += 1; }
      slots.insert(newerFirst ? slots.begin() : slots.end(), p);
      event("touch", "%d %d %d", x, y, p.id);
      return p.id;
    }
    void move(uint16_t id, int16_t x, int16_t y)
    {
      auto p = find(id);
      p->x = x;
      p->y = y;
      event("move", "%d %d %d", x, y, id);
    }
    void lift(uint16_t id)
    {
      auto p = find(id);
      event("release", "%d %d %d", p->x, p->y, id);
      slots.erase(p);
    }

    uint_fast8_t getTouchRaw(lgfx::touch_point_t *tp, uint_fast8_t count) override
    {
      uint_fast8_t n = std::min<size_t>(count, slots.size());
      std::copy_n(slots.begin(), n, tp);
      return n;
    }

  private:
    std::vector<lgfx::touch_point_t>::iterator find(uint16_t id)
    {
      return std::find_if(slots.begin(), slots.end(), [id](const lgfx::touch_point_t &p) { return p.id == id; });
    }
  };

  extern bool nvsCut;
  extern int nvsWritesBeforeCut;
  // The next RTC write arms a cut at the flash write after it.
  extern bool cutAfterClockWrite;

  // The Core2's BM8563 keeps time across resets. A cleared chip reads 2000-01-01.
  // Its voltage-low flag stays set until the time is written.
  struct Rtc
  {
    time_t base = 946684800;
    uint32_t baseMs = 0;
    bool voltLow = false;

    time_t now(void) const { return base + (time_t)((millis() - baseMs) / 1000); }

    m5::rtc_datetime_t getDateTime(void) const
    {
      time_t t = now();
      struct tm v;
      gmtime_r(&t, &v);
      return m5::rtc_datetime_t(m5::rtc_date_t(v.tm_year + 1900, v.tm_mon + 1, v.tm_mday, v.tm_wday),
                                m5::rtc_time_t(v.tm_hour, v.tm_min, v.tm_sec));
    }
    // The chip's next second starts now.
    void turnSecond(void)
    {
      base = now() + 1;
      baseMs = millis();
    }
    m5::rtc_date_t getDate(void) const { return getDateTime().date; }
    m5::rtc_time_t getTime(void) const { return getDateTime().time; }
    bool getVoltLow(void) const { return voltLow; }

    void setDateTime(const m5::rtc_date_t *date, const m5::rtc_time_t *time)
    {
      // After a power cut the sketch runs on to the end of its loop in the sim,
      // but on the board nothing writes once the power is gone.
      if (nvsCut) { return; }
      struct tm v = {};
      v.tm_year = date->year - 1900;
      v.tm_mon = date->month - 1;
      v.tm_mday = date->date;
      v.tm_hour = time->hours;
      v.tm_min = time->minutes;
      v.tm_sec = time->seconds;
      time_t was = now();
      base = timegm(&v);
      baseMs = millis();
      voltLow = false;
      event("clock", "%lld %lld", (long long)was, (long long)base);
      if (cutAfterClockWrite)
      {
        cutAfterClockWrite = false;
        nvsWritesBeforeCut = 0;
      }
    }
  };

  // M5Unified's Speaker_Class as the sketch calls it, with its 8 channels. Nothing
  // sounds: each call is logged at the virtual time it came. Playback starts the
  // speaker, which on the Core2 switches its NS4168 amplifier on until end().
  struct Speaker
  {
    static constexpr size_t kChannels = 8;
    bool running = false;
    uint8_t volume = 64;
    uint8_t channelVolume[kChannels] = {255, 255, 255, 255, 255, 255, 255, 255};
    // When each channel's tone ends, in millis(); UINT32_MAX plays until stop().
    uint32_t until[kChannels] = {};
    bool endless[kChannels] = {};
    uint32_t tones = 0;
    // M5Unified mixes tones into 8 DMA buffers of 256 samples at 48 kHz, so a
    // tone is heard about 43 ms after it is queued, and end() turns the
    // amplifier off on whatever still waits in those buffers.
    static constexpr uint32_t kHeardLagMs = 43;
    uint32_t heardUntil = 0;
    uint32_t cuts = 0;

    bool begin(void)
    {
      if (!running)
      {
        running = true;
        heardUntil = clockMs;
        event("speaker", "1");
      }
      return true;
    }
    void end(void)
    {
      if (running && (int32_t)(heardUntil - clockMs) > 0) { cuts += 1; }
      stop();
      if (running)
      {
        running = false;
        event("speaker", "0");
      }
    }
    bool isRunning(void) const { return running; }
    bool isEnabled(void) const { return true; }
    size_t isPlaying(uint8_t channel) const { return channel < kChannels && (endless[channel] || (int32_t)(until[channel] - millis()) > 0); }
    bool isPlaying(void) const { return getPlayingChannels() > 0; }
    size_t getPlayingChannels(void) const
    {
      size_t n = 0;
      for (uint8_t ch = 0; ch < kChannels; ++ch) { n += isPlaying(ch) ? 1 : 0; }
      return n;
    }
    void setVolume(uint8_t master_volume)
    {
      if (master_volume != volume) { event("volume", "%d", master_volume); }
      volume = master_volume;
    }
    uint8_t getVolume(void) const { return volume; }
    void setAllChannelVolume(uint8_t v) { std::fill(channelVolume, channelVolume + kChannels, v); }
    void setChannelVolume(uint8_t channel, uint8_t v) { if (channel < kChannels) { channelVolume[channel] = v; } }
    uint8_t getChannelVolume(uint8_t channel) const { return channel < kChannels ? channelVolume[channel] : 0; }
    void stop(void)
    {
      for (uint8_t ch = 0; ch < kChannels; ++ch) { stop(ch); }
    }
    void stop(uint8_t channel)
    {
      if (channel >= kChannels || !isPlaying(channel)) { return; }
      endless[channel] = false;
      until[channel] = millis();
      event("tone-stop", "%d", channel);
    }
    bool tone(float frequency, uint32_t duration = UINT32_MAX, int channel = -1, bool stop_current_sound = true)
    {
      if (channel < 0)
      {
        channel = 0;
        while (channel < (int)kChannels - 1 && isPlaying(channel)) { channel += 1; }
      }
      if (channel >= (int)kChannels) { return false; }
      begin();
      if (stop_current_sound) { stop((uint8_t)channel); }
      endless[channel] = duration == UINT32_MAX;
      until[channel] = millis() + (endless[channel] ? 0 : duration);
      uint32_t heard = clockMs + kHeardLagMs + (endless[channel] ? 0 : duration);
      if (!endless[channel] && (int32_t)(heard - heardUntil) > 0) { heardUntil = heard; }
      // The loudness the amplifier gets: master volume times channel volume, out of 255.
      int loudness = volume * channelVolume[channel] / 255;
      tones += loudness > 0 ? 1 : 0;
      event("tone", "%.0f %d %d %d", frequency, endless[channel] ? -1 : (int)duration, channel, loudness);
      return true;
    }
  };

  // M5Unified's Power_Class, the parts the sketch can reach on a Core2.
  struct Power
  {
    static constexpr std::uint64_t sleep_no_timer = ~0ull;
    uint8_t vibration = 0;
    uint32_t buzzes = 0;

    // Without a timer and without touch wakeup only a reboot ends it, as on the board.
    void lightSleep(std::uint64_t micro_seconds = sleep_no_timer, bool touch_wakeup = true) { sim::lightSleep(micro_seconds, touch_wakeup); }
    // Level 0 stops the motor. Otherwise it runs on the AXP192's LDO3 at
    // 480 + 12 * level mV, held between 1800 and 3300 mV.
    bool setVibration(uint8_t level)
    {
      if (level == vibration) { return true; }
      buzzes += (vibration == 0) ? 1 : 0;
      vibration = level;
      event("vibration", "%d", level);
      return true;
    }
  };

  // M5Unified's IMU_Class reading the Core2's MPU6886, in g, with the chip's own
  // axes: x toward the screen's right edge, y toward its top, z out of the glass.
  // The chip reads the push that holds the board up, so lying face up reads 0, 0, 1.
  struct Imu
  {
    float accel[3] = {0, 0, 1};
    // The scripts give how the board leans, in thousandths of g: x below 0
    // toward its left edge, y below 0 toward its top, z 1000 face up. Leaning
    // left, the push holding it up points right, so the chip reads x above 0.
    void lean(int x, int y, int z)
    {
      accel[0] = -x / 1000.0f;
      accel[1] = y / 1000.0f;
      accel[2] = z / 1000.0f;
    }
    bool isEnabled(void) const { return true; }
    bool getAccel(float *ax, float *ay, float *az)
    {
      *ax = accel[0];
      *ay = accel[1];
      *az = accel[2];
      return true;
    }
    bool getGyro(float *gx, float *gy, float *gz)
    {
      *gx = *gy = *gz = 0;
      return true;
    }
  };

  struct Display : public lgfx::LGFX_Device
  {
    Panel panel;
    Touch touch;
    Display(void)
    {
      panel.setTouch(&touch);
      float affine[6] = {1, 0, 0, 0, 1, 0};
      panel.setCalibrateAffine(affine);
      setPanel(&panel);
    }
  };
}

struct SimM5
{
  sim::Display Display;
  m5::Touch_Class Touch;
  sim::Rtc Rtc;
  sim::Speaker Speaker;
  sim::Power Power;
  sim::Imu Imu;

  void begin(void)
  {
    Display.init();
    Touch.begin(&Display);
  }
  void update(void) { Touch.update(millis()); }
};

extern SimM5 M5;
