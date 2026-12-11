// Audio Kolektyw Controller (macOS, Linux): the status window, drawn the same way as the
// Windows app (header, stacked meter bridge, footer with buttons) through a
// small Canvas interface that each platform implements (Cairo, CoreGraphics).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "api.h"

namespace vc {

struct Rect {
  float l = 0, t = 0, r = 0, b = 0;
  bool contains(float x, float y) const { return x >= l && x < r && y >= t && y < b; }
};

enum class Font { Title, Sub, Label, Small, Mono, Button, Big };
enum class Align { Left, Center, Right };

// Colours as 0xRRGGBB.
namespace color {
// Audio Kolektyw neon palette: deep navy glass, cyan / violet / magenta lights.
constexpr unsigned kBg = 0x0B0B18, kPanel = 0x121329, kLine = 0x262850, kText = 0xEEF0FF, kMuted = 0x9096B8,
                   kDim = 0x5A5F84, kEmber = 0x8C52FF, kOk = 0x2EF2A0, kWarn = 0xFFC23D, kBad = 0xFF2E6E,
                   kSegOff = 0x1A1C38, kCyan = 0x00E5FF, kMagenta = 0xFF2EBE;
}

class Canvas {
 public:
  virtual ~Canvas() = default;
  virtual void fill(const Rect& r, unsigned rgb, float alpha = 1.f) = 0;
  virtual void fill_round(const Rect& r, float radius, unsigned rgb, float alpha = 1.f) = 0;
  virtual void stroke_round(const Rect& r, float radius, unsigned rgb) = 0;
  virtual void hline(float x0, float x1, float y, unsigned rgb) = 0;
  virtual void dot(float cx, float cy, float radius, unsigned rgb) = 0;
  // UTF-8 text, vertically centred in `r`, clipped to it.
  virtual void text(const std::string& s, Font f, const Rect& r, unsigned rgb, Align a) = 0;
  virtual float text_width(const std::string& s, Font f) = 0;
  virtual void logo(const Rect& r) = 0;
};

enum class Action { None, Settings, Restart, StartService, Diagnostics, Stop, Start, DesktopAudio };

class StatusView {
 public:
  // Feed the latest status (from the poll thread), with a monotonic ms clock.
  void update(const Status& s, uint64_t now_ms);
  void paint(Canvas& c, float width, float height);
  // Mouse: returns true if the view needs repainting.
  bool hover(float x, float y);
  bool press(float x, float y);
  Action release(float x, float y);
  // Pointer over a button (for the hand cursor).
  bool over_button() const { return hover_ >= 0; }

  // Natural size for the current channel counts.
  float width() const;
  float height() const;
  const Status& status() const { return status_; }
  // A "Desktop audio…" button in the footer (apps that have desktop audio).
  void set_desktop_audio(bool on) { desktop_audio_ = on; }

 private:
  struct Meter {
    float level = 0, hold = 0;
    uint64_t hold_t = 0, clip_t = 0;
  };
  struct Button {
    Rect r;
    std::string label;
    Action action = Action::None;
    bool primary = false;
    bool power = false;  // the round Start / Stop button
  };
  void update_meters(std::vector<Meter>& m, const std::vector<float>& vals, unsigned n, float dt);
  void draw_group(Canvas& c, float x, float y, const std::string& caption, unsigned n, const std::vector<Meter>& m,
                  float meter_h);
  void draw_button(Canvas& c, const Button& b, int index);
  // One row of channel lights (a glowing LED per channel); returns its height.
  float draw_lights(Canvas& c, float x, float y, float w, const std::string& caption, unsigned n,
                    const std::vector<Meter>& m, bool paint);

  Status status_;
  std::vector<Meter> mtx_, mrx_;
  uint64_t now_ = 0, last_ = 0;
  std::vector<Button> buttons_;
  int hover_ = -1, down_ = -1;
  bool desktop_audio_ = false;
};

// One-line summary for a tray tooltip.
std::string tray_tooltip(const Status& s);

}  // namespace vc
