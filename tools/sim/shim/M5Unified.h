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

    void setWindow(uint_fast16_t xs, uint_fast16_t ys, uint_fast16_t xe, uint_fast16_t ye) override
    {
      count.windows += 1;
      Panel_FrameBufferBase::setWindow(xs, ys, xe, ye);
    }
    void drawPixelPreclipped(uint_fast16_t x, uint_fast16_t y, uint32_t raw) override
    {
      count.windows += 1;
      count.pixels += 1;
      Panel_FrameBufferBase::drawPixelPreclipped(x, y, raw);
    }
    void writeFillRectPreclipped(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h, uint32_t raw) override
    {
      count.windows += 1;
      count.pixels += (uint64_t)w * h;
      Panel_FrameBufferBase::writeFillRectPreclipped(x, y, w, h, raw);
    }
    void writeBlock(uint32_t raw, uint32_t length) override
    {
      count.pixels += length;
      Panel_FrameBufferBase::writeBlock(raw, length);
    }
    void writeImage(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h, lgfx::pixelcopy_t *param, bool dma) override
    {
      count.windows += 1;
      count.pixels += (uint64_t)w * h;
      Panel_FrameBufferBase::writeImage(x, y, w, h, param, dma);
    }
    void writeImageARGB(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h, lgfx::pixelcopy_t *param) override
    {
      count.windows += 1;
      count.pixels += (uint64_t)w * h;
      Panel_FrameBufferBase::writeImageARGB(x, y, w, h, param);
    }
    void writePixels(lgfx::pixelcopy_t *param, uint32_t len, bool dma) override
    {
      count.pixels += len;
      Panel_FrameBufferBase::writePixels(param, len, dma);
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
      return p.id;
    }
    void move(uint16_t id, int16_t x, int16_t y)
    {
      auto p = find(id);
      p->x = x;
      p->y = y;
    }
    void lift(uint16_t id) { slots.erase(find(id)); }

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
      base = timegm(&v);
      baseMs = millis();
      voltLow = false;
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

  void begin(void)
  {
    Display.init();
    Touch.begin(&Display);
  }
  void update(void) { Touch.update(millis()); }
};

extern SimM5 M5;
