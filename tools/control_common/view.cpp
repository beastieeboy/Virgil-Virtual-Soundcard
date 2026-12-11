#include "view.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

namespace vc {

namespace {

using namespace color;

const float kW = 560, kHeader = 76, kFooter = 56, kMeterH = 150, kPad = 22;
// Main window, laid out like a virtual soundcard panel: power button and
// state, a grid of settings tiles, channel lights.
const float kHero = 104, kTileH = 62, kTileGap = 10, kLed = 12, kLedGap = 5;
const float kGroupH = 34 + kMeterH + 30;
const float kNoticeShrink = 44;  // per meter group, for the clock notice

std::string fmt(const char* f, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, f);
  std::vsnprintf(buf, sizeof buf, f, ap);
  va_end(ap);
  return buf;
}

// Glow: soft halos (translucent layers) around a lit element, so meters and
// status lights look like LEDs behind glass.
void glow_rect(Canvas& c, const Rect& r, unsigned rgb) {
  c.fill_round(Rect{r.l - 3.5f, r.t - 2.5f, r.r + 3.5f, r.b + 2.5f}, 3, rgb, 0.10f);
  c.fill_round(Rect{r.l - 1.5f, r.t - 1.f, r.r + 1.5f, r.b + 1.f}, 2, rgb, 0.22f);
  c.fill(r, rgb);
}

void glow_dot(Canvas& c, float cx, float cy, float radius, unsigned rgb) {
  for (float k : {3.2f, 2.2f}) {
    const float rr = radius * k;
    c.fill_round(Rect{cx - rr, cy - rr, cx + rr, cy + rr}, rr, rgb, k > 3 ? 0.10f : 0.22f);
  }
  c.dot(cx, cy, radius, rgb);
}

float strip_w(unsigned n) {
  const unsigned total = std::max(1u, n);
  if (total <= 16) return 20;
  if (total <= 32) return 12;
  if (total <= 64) return 7;
  return 4;  // up to 128: keeps the window under about 850 points wide
}
float strip_gap(float w) { return w >= 12 ? 6 : w >= 7 ? 3 : 2; }
float lin_to_pos(float lin) {
  if (!(lin > 0)) return 0;
  const float db = 20.f * std::log10(lin);
  return std::max(0.f, std::min(1.f, (db + 60.f) / 60.f));
}

struct ClockView {
  unsigned color;
  std::string line1, line2;
};
ClockView clock_view(const Status& s) {
  if (!s.reachable) return {kBad, "Service not running", ""};
  if (s.state == "error") return {kBad, "Audio engine error", s.error};
  if (s.state == "stopped") return {kDim, "Stopped", "off the Dante network"};
  if (s.state == "waiting-for-network") return {kWarn, "Waiting for network", s.iface};
  // Reloading (Apply, Restart) or going off the network (Stop): the engine
  // is briefly down, which is not a fault.
  if (s.state == "restarting") return {kDim, "Restarting…", ""};
  if (s.state == "stopping") return {kDim, "Stopping…", ""};
  if (s.state != "running") return {kWarn, "Starting…", ""};
  if (!s.dante) return {kBad, "Dante stack not running", ""};
  if (s.clock == "ptp-locked") return {kOk, "Locked to " + s.grandmaster, fmt("offset %+.1f µs", s.offset_us)};
  if (s.clock == "ptp-master") return {kEmber, "Clock leader", "no other Dante clock present"};
  if (s.clock_source == "free") return {kWarn, "Local clock only", "not in sync with Dante (Settings › Clock)"};
  const ClockNotice n = clock_notice(s);
  if (n.show) return {kWarn, n.headline, "running on the local clock"};
  return {kWarn, "Free-running", s.grandmaster.empty() ? "no Dante clock leader found" : "acquiring " + s.grandmaster};
}

}  // namespace

float StatusView::width() const { return kW; }

float lights_h(unsigned n, float w) {
  const unsigned per_row = std::max(1u, unsigned((w + kLedGap) / (kLed + kLedGap)));
  const unsigned rows = n ? (n + per_row - 1) / per_row : 1;
  return 22 + float(rows) * (kLed + kLedGap) - kLedGap;
}

float StatusView::height() const {
  const float inner = kW - 2 * kPad;
  return kHeader + kHero + 3 * kTileH + 2 * kTileGap + 22 + lights_h(status_.rx, inner) + 16 +
         lights_h(status_.tx, inner) + 22 + kFooter;
}

void StatusView::update(const Status& s, uint64_t now_ms) {
  status_ = s;
  now_ = now_ms;
  const float dt = last_ ? std::min(0.2f, float(now_ms - last_) / 1000.f) : 0.f;
  last_ = now_ms;
  update_meters(mtx_, s.meter_tx, s.tx, dt);
  update_meters(mrx_, s.meter_rx, s.rx, dt);
}

void StatusView::update_meters(std::vector<Meter>& m, const std::vector<float>& vals, unsigned n, float dt) {
  m.resize(n);
  for (unsigned i = 0; i < n; ++i) {
    const float v = i < vals.size() ? lin_to_pos(vals[i]) : 0;
    // Instant attack, ~26 dB/s release, 1.5 s peak hold, 2 s clip lamp.
    m[i].level = std::max(v, m[i].level - dt * 0.44f);
    if (v >= m[i].hold || now_ - m[i].hold_t > 1500) {
      m[i].hold = v;
      m[i].hold_t = now_;
    }
    if (i < vals.size() && vals[i] >= 0.989f) m[i].clip_t = now_;  // >= -0.1 dBFS
  }
}

void StatusView::draw_group(Canvas& c, float x, float y, const std::string& caption, unsigned n,
                            const std::vector<Meter>& m, float meter_h) {
  const float sw = strip_w(n), gap = strip_gap(sw), scale_w = 34;
  c.text(caption, Font::Label, Rect{x, y - 26, x + 400, y - 8}, kMuted, Align::Left);
  if (n == 0) {  // no channels this way: no placeholder meter
    c.text("None", Font::Sub, Rect{x, y, x + 400, y + 20}, kDim, Align::Left);
    return;
  }
  const float top = y, h = meter_h, x0 = x + scale_w;
  const int marks[] = {0, -6, -12, -18, -24, -36, -48, -60};
  for (int db : marks) {
    if (h < 130 && (db == -6 || db == -18)) continue;  // shortened for the clock notice
    const float yy = top + h * (1.f - (db + 60.f) / 60.f);
    c.text(db == 0 ? "0" : std::to_string(-db), Font::Mono, Rect{x, yy - 7, x + scale_w - 8, yy + 7}, kDim,
           Align::Right);
    c.hline(x + scale_w - 5, x + scale_w - 2, yy, kLine);
  }
  const int segs = 30;
  const float seg_h = h / segs;
  for (unsigned ch = 0; ch < std::max(1u, n); ++ch) {
    const float sx = x0 + float(ch) * (sw + gap);
    const Meter st = ch < m.size() ? m[ch] : Meter{};
    const int lit = int(std::ceil(st.level * segs - 0.01f));
    const int hold = int(std::ceil(st.hold * segs - 0.01f)) - 1;
    for (int k = 0; k < segs; ++k) {
      const float sy = top + h - float(k + 1) * seg_h;
      const float thr_db = -60.f + 60.f * float(k + 1) / segs;
      const unsigned on = thr_db > -6.f ? kBad : thr_db > -18.f ? kWarn : kOk;
      const Rect r{sx, sy + 1, sx + sw, sy + seg_h};
      if (k < lit) glow_rect(c, r, on);
      else if (k == hold && st.hold > 0.02f) c.fill(r, on, 0.85f);
      else c.fill(r, kSegOff);
    }
    const bool clip = st.clip_t && now_ - st.clip_t < 2000;
    if (clip) glow_rect(c, Rect{sx, top - 7, sx + sw, top - 3}, kBad);
    else c.fill(Rect{sx, top - 7, sx + sw, top - 3}, kSegOff);
    if (n <= 32 || ch % (n <= 64 ? 4 : 8) == 0)
      c.text(std::to_string(ch + 1), Font::Small, Rect{sx - 6, top + h + 4, sx + sw + 6, top + h + 18}, kMuted,
             Align::Center);
  }
}

float StatusView::draw_lights(Canvas& c, float x, float y, float w, const std::string& caption, unsigned n,
                              const std::vector<Meter>& m, bool paint) {
  const float h = lights_h(n, w);
  if (!paint) return h;
  c.text(caption, Font::Label, Rect{x, y, x + w, y + 16}, kMuted, Align::Left);
  if (n == 0) {
    c.text("no channels", Font::Sub, Rect{x, y + 20, x + w, y + 34}, kDim, Align::Left);
    return h;
  }
  const unsigned per_row = std::max(1u, unsigned((w + kLedGap) / (kLed + kLedGap)));
  for (unsigned ch = 0; ch < n; ++ch) {
    const float lx = x + float(ch % per_row) * (kLed + kLedGap), ly = y + 22 + float(ch / per_row) * (kLed + kLedGap);
    const float cx = lx + kLed / 2, cy = ly + kLed / 2;
    const Meter st = ch < m.size() ? m[ch] : Meter{};
    const bool clip = st.clip_t && now_ - st.clip_t < 2000;
    // Level as an LED: off below -60 dB, green, yellow from -18, red from -6.
    const float lv = st.level;
    const unsigned col = clip || lv > 0.9f ? kBad : lv > 0.7f ? kWarn : kOk;
    if (lv > 0.02f || clip) {
      const float a = clip ? 1.f : 0.35f + 0.65f * lv;
      const float rr = kLed * (0.8f + 0.35f * lv), r2 = kLed * 0.68f;
      c.fill_round(Rect{cx - rr, cy - rr, cx + rr, cy + rr}, rr, col, 0.12f * a);
      c.fill_round(Rect{cx - r2, cy - r2, cx + r2, cy + r2}, r2, col, 0.28f * a);
      c.fill_round(Rect{lx, ly, lx + kLed, ly + kLed}, kLed / 2, col, a);
      c.fill_round(Rect{cx - 2, cy - 2, cx + 2, cy + 2}, 2, 0xFFFFFF, 0.7f * a);
    } else {
      c.fill_round(Rect{lx, ly, lx + kLed, ly + kLed}, kLed / 2, kSegOff);
      c.stroke_round(Rect{lx, ly, lx + kLed, ly + kLed}, kLed / 2, kLine);
    }
  }
  return h;
}

void StatusView::draw_button(Canvas& c, const Button& b, int index) {
  const bool hov = hover_ == index, down = down_ == index;
  if (b.power) {
    // Round power button: glows cyan while running, magenta to start.
    const bool on = b.action == Action::Stop;
    const unsigned col = on ? kCyan : kMagenta;
    const float cx = (b.r.l + b.r.r) / 2, cy = (b.r.t + b.r.b) / 2, r = (b.r.r - b.r.l) / 2;
    for (float k : {1.38f, 1.22f, 1.1f})
      c.fill_round(Rect{cx - r * k, cy - r * k, cx + r * k, cy + r * k}, r * k, col,
                   (k > 1.3f ? 0.07f : k > 1.2f ? 0.13f : 0.25f) * (hov ? 1.5f : 1.f));
    c.fill_round(Rect{cx - r, cy - r, cx + r, cy + r}, r, down ? 0x1B1D3C : kPanel);
    c.fill_round(Rect{cx - r + 3, cy - r + 3, cx + r - 3, cy + r - 3}, r - 3, col, on ? 0.9f : 0.35f);
    c.fill_round(Rect{cx - r + 7, cy - r + 7, cx + r - 7, cy + r - 7}, r - 7, kBg);
    // Power symbol: an open ring and a bar.
    const float pr = r * 0.42f;
    c.fill_round(Rect{cx - pr, cy - pr + 3, cx + pr, cy + pr + 3}, pr, col);
    c.fill_round(Rect{cx - pr + 4, cy - pr + 7, cx + pr - 4, cy + pr - 1}, pr - 4, kBg);
    c.fill(Rect{cx - 7, cy - pr - 4, cx + 7, cy + 1}, kBg);
    c.fill_round(Rect{cx - 2.5f, cy - pr - 3, cx + 2.5f, cy + 2}, 2.5f, col);
    return;
  }
  const unsigned bg = b.primary ? kEmber : (down ? 0x22244A : hov ? 0x1B1D3C : kPanel);
  if (b.primary) c.fill_round(Rect{b.r.l - 3, b.r.t - 3, b.r.r + 3, b.r.b + 3}, 7, kEmber, hov ? 0.35f : 0.2f);
  c.fill_round(b.r, 4, bg);
  if (!b.primary) c.stroke_round(b.r, 4, hov ? 0x4A4E8A : 0x2E3160);
  c.text(b.label, Font::Button, b.r, b.primary ? 0xFFFFFF : kText, Align::Center);
}

void StatusView::paint(Canvas& c, float W, float H) {
  const Status& s = status_;
  c.fill(Rect{0, 0, W, H}, kBg);

  // Header: logo, product, device name; neon strip under it.
  c.fill(Rect{0, 0, W, kHeader}, kPanel);
  c.fill(Rect{0, kHeader - 4, W / 2, kHeader}, kCyan, 0.12f);
  c.fill(Rect{W / 2, kHeader - 4, W, kHeader}, kMagenta, 0.12f);
  c.fill(Rect{0, kHeader - 1.5f, W / 2, kHeader}, kCyan, 0.9f);
  c.fill(Rect{W / 2, kHeader - 1.5f, W, kHeader}, kMagenta, 0.9f);
  c.logo(Rect{kPad, 14, kPad + 46, 60});
  const float tx = kPad + 60;
  c.text("Audio Kolektyw Controller", Font::Title, Rect{tx, 14, W - kPad, 38}, kText, Align::Left);
  c.text(s.reachable && !s.name.empty() ? "Dante device:  " + s.name : "Virtual soundcard for Dante networks",
         Font::Sub, Rect{tx, 40, W - kPad, 60}, kMuted, Align::Left);

  buttons_.clear();
  const bool running = s.reachable && s.state != "stopped" && s.state != "stopping";

  // Hero: power button and state.
  const float hy = kHeader, pr = 34, pcx = kPad + pr + 6, pcy = hy + kHero / 2;
  {
    Button pb;
    pb.r = Rect{pcx - pr, pcy - pr, pcx + pr, pcy + pr};
    pb.power = true;
    pb.action = !s.reachable ? Action::StartService : running ? Action::Stop : Action::Start;
    buttons_.push_back(pb);
  }
  const ClockView cv = clock_view(s);
  const float sx = pcx + pr + 28;
  std::string big = !s.reachable ? "Service not running"
                    : s.state == "stopped" ? "Stopped"
                    : s.state == "running" ? "Running"
                    : cv.line1;
  const unsigned big_col = !s.reachable ? kBad : s.state == "stopped" ? kMuted : kText;
  c.text(big, Font::Big, Rect{sx, pcy - 30, W - kPad, pcy - 4}, big_col, Align::Left);
  glow_dot(c, sx + 5, pcy + 14, 4, cv.color);
  const std::string state_line = !s.reachable ? "The background service is off"
                                 : cv.line1 + (cv.line2.empty() ? "" : "  ·  " + cv.line2);
  c.text(state_line, Font::Sub, Rect{sx + 18, pcy + 4, W - kPad, pcy + 24},
         kMuted, Align::Left);
  if (!s.reachable)
    c.text("Press the power button to start it.", Font::Small, Rect{sx, pcy + 26, W - kPad, pcy + 40}, kDim,
           Align::Left);

  // Settings tiles, 3 rows x 2 columns.
  const float gy = hy + kHero, tw = (W - 2 * kPad - kTileGap) / 2;
  auto tile = [&](int i, const std::string& label, const std::string& value, const std::string& small) {
    const float x = kPad + float(i % 2) * (tw + kTileGap), y = gy + float(i / 2) * (kTileH + kTileGap);
    const Rect r{x, y, x + tw, y + kTileH};
    c.fill_round(r, 8, kPanel);
    c.stroke_round(r, 8, kLine);
    c.fill(Rect{x + 1, y + 10, x + 3, y + kTileH - 10}, i % 2 ? kMagenta : kCyan, 0.8f);
    c.text(label, Font::Small, Rect{x + 14, y + 8, x + tw - 10, y + 22}, kMuted, Align::Left);
    c.text(value, Font::Label, Rect{x + 14, y + 23, x + tw - 10, y + 41}, s.reachable ? kText : kDim, Align::Left);
    if (!small.empty())
      c.text(small, Font::Small, Rect{x + 14, y + 41, x + tw - 10, y + 55}, kDim, Align::Left);
  };
  const bool known = s.reachable;
  tile(0, "CHANNELS", known ? fmt("%u in  ×  %u out", s.rx, s.tx) : "—", known ? "from / to the Dante network" : "");
  tile(1, "SAMPLE RATE", known ? fmt("%g kHz", s.rate / 1000.0) : "—", "");
  tile(2, "LATENCY", known ? fmt("%g ms", s.latency_us / 1000.0) : "—",
       known && s.tx_latency_us ? fmt("receive · transmit %g ms", s.tx_latency_us / 1000.0) : known ? "receive" : "");
  tile(3, "NETWORK", known && !s.address.empty() ? s.address : "—", known ? s.iface : "");
  tile(4, "CLOCK", known ? cv.line1 : "—", known ? cv.line2 : "");
  std::string apps;
  unsigned playing = 0;
  for (const auto& cl : s.clients) {
    if (!apps.empty()) apps += ", ";
    apps += cl.name;
    playing += cl.active;
  }
  tile(5, "APPS", known ? (apps.empty() ? "None connected" : apps) : "—",
       known && playing ? fmt("%u playing", playing) : "");

  // Channel lights.
  float ly = gy + 3 * kTileH + 2 * kTileGap + 22;
  const float lw = W - 2 * kPad;
  // No clock leader: the hints take the lights' place until a clock is found.
  const ClockNotice notice = clock_notice(s);
  if (notice.show) {
    const float bottom = H - kFooter - 16;
    const Rect box{kPad, ly - 6, W - kPad, bottom};
    c.fill_round(box, 8, kPanel);
    c.stroke_round(box, 8, kWarn);
    glow_dot(c, kPad + 16, ly + 10, 4, kWarn);
    c.text(notice.title, Font::Label, Rect{kPad + 30, ly, W - kPad - 10, ly + 20}, kText, Align::Left);
    float y = ly + 24;
    for (const std::string& h : notice.hints) {
      c.text(h, Font::Small, Rect{kPad + 30, y, W - kPad - 10, y + 15}, kMuted, Align::Left);
      y += 16;
    }
  }
  // Stopped: the lights stay, dark.
  static const std::vector<Meter> dark;
  if (!notice.show) {
    ly += draw_lights(c, kPad, ly, lw, fmt("FROM NETWORK  ·  %u", s.rx), s.rx, running ? mrx_ : dark, true) + 16;
    draw_lights(c, kPad, ly, lw, fmt("TO NETWORK  ·  %u", s.tx), s.tx, running ? mtx_ : dark, true);
  }
  if (s.reachable && !s.error.empty())
    c.text(s.error, Font::Sub, Rect{kPad, H - kFooter - 20, W - kPad, H - kFooter - 4}, kBad, Align::Left);

  // Footer: version, dropouts, buttons.
  c.fill(Rect{0, H - kFooter, W, H}, kPanel);
  c.hline(0, W, H - kFooter + 0.5f, kLine);
  struct B {
    const char* label;
    Action a;
  };
  std::vector<B> right;
  if (s.reachable) {
    if (running) right.push_back({"Restart", Action::Restart});
    right.push_back({"Settings…", Action::Settings});
    if (desktop_audio_) right.push_back({"Desktop audio…", Action::DesktopAudio});
  }
  float bx = W - kPad;
  for (const B& b : right) {
    const float w = std::max(64.f, c.text_width(b.label, Font::Button) + 28);
    buttons_.push_back({Rect{bx - w, H - kFooter + 12, bx, H - 12}, b.label, b.a, b.a == Action::Settings});
    bx -= w + 8;
  }
  const float text_r = bx - 6;
  c.text("Audio Kolektyw " + (s.version.empty() ? std::string() : s.version), Font::Sub,
         Rect{kPad, H - kFooter + 8, text_r, H - kFooter / 2}, kDim, Align::Left);
  if (s.reachable) {
    const unsigned long long n = s.dropouts_last_hour;
    c.text(n ? fmt("%llu dropout%s in the last hour", n, n == 1 ? "" : "s") : "no dropouts", Font::Sub,
           Rect{kPad, H - kFooter / 2, text_r, H - 8}, n ? kWarn : kDim, Align::Left);
  }
  for (size_t i = 0; i < buttons_.size(); ++i) draw_button(c, buttons_[i], int(i));
}

bool StatusView::hover(float x, float y) {
  int h = -1;
  for (size_t i = 0; i < buttons_.size(); ++i)
    if (buttons_[i].r.contains(x, y)) h = int(i);
  if (h == hover_) return false;
  hover_ = h;
  return true;
}

bool StatusView::press(float x, float y) {
  hover(x, y);
  down_ = hover_;
  return down_ >= 0;
}

Action StatusView::release(float x, float y) {
  const int d = down_;
  down_ = -1;
  hover(x, y);
  if (d >= 0 && d == hover_ && size_t(d) < buttons_.size()) return buttons_[size_t(d)].action;
  return Action::None;
}

std::string tray_tooltip(const Status& s) {
  if (!s.reachable) return "Audio Kolektyw: service not running";
  // The same state as the window's header.
  const ClockNotice notice = clock_notice(s);
  std::string t = "Audio Kolektyw — " + s.name + "\n" + (notice.show ? notice.title : clock_view(s).line1);
  unsigned playing = 0;
  for (const auto& c : s.clients) playing += c.active;
  if (playing) t += fmt("\n%u app%s playing", playing, playing == 1 ? "" : "s");
  if (s.dropouts_last_hour)
    t += fmt("\n%llu dropout%s in the last hour", s.dropouts_last_hour, s.dropouts_last_hour == 1 ? "" : "s");
  return t;
}

}  // namespace vc
