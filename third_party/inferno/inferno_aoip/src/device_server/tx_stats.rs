//! Virgil patch: transmit-side counters for dropout diagnostics, shared by
//! all flows. Read (and the lag maxima reset) with `take()`. Realtime-safe:
//! relaxed atomics only, no allocation.

use std::sync::atomic::{AtomicU64, Ordering};

static LATE_WAKEUPS: AtomicU64 = AtomicU64::new(0);
static DROPPED_SAMPLES: AtomicU64 = AtomicU64::new(0);
static MAX_LAG_SAMPLES: AtomicU64 = AtomicU64::new(0);
static CLOCK_JUMPS: AtomicU64 = AtomicU64::new(0);
static SEND_ERRORS: AtomicU64 = AtomicU64::new(0);
static MAX_WAKEUP_LAG_SAMPLES: AtomicU64 = AtomicU64::new(0);
static LAG_OVER_0_5MS: AtomicU64 = AtomicU64::new(0);
static LAG_OVER_1MS: AtomicU64 = AtomicU64::new(0);
static LAG_OVER_2MS: AtomicU64 = AtomicU64::new(0);
static LAG_OVER_4MS: AtomicU64 = AtomicU64::new(0);
static RUNNING_WAKEUPS: AtomicU64 = AtomicU64::new(0);
static MAX_SEND_NS: AtomicU64 = AtomicU64::new(0);
static SLOW_SENDS: AtomicU64 = AtomicU64::new(0);
static MAX_OVERSLEEP_NS: AtomicU64 = AtomicU64::new(0);
static LATE_SLEEPS: AtomicU64 = AtomicU64::new(0);

/// Audio Kolektyw patch: fine histograms of the sending thread's timing, to
/// see how small the wake margin can go on this computer. Bucket i counts
/// values below HIST_EDGES_US[i] (and at least the edge before it); the last
/// bucket counts the rest. Cumulative since start.
pub const HIST_EDGES_US: [u64; 11] = [50, 100, 150, 200, 250, 300, 400, 500, 750, 1000, 2000];
pub const HIST_BUCKETS: usize = HIST_EDGES_US.len() + 1;
#[allow(clippy::declare_interior_mutable_const)]
const ZERO: AtomicU64 = AtomicU64::new(0);
static LAG_HIST: [AtomicU64; HIST_BUCKETS] = [ZERO; HIST_BUCKETS];
static OVERSLEEP_HIST: [AtomicU64; HIST_BUCKETS] = [ZERO; HIST_BUCKETS];
static SEND_HIST: [AtomicU64; HIST_BUCKETS] = [ZERO; HIST_BUCKETS];

fn bucket_of_us(us: u64) -> usize {
  HIST_EDGES_US.iter().position(|&e| us < e).unwrap_or(HIST_EDGES_US.len())
}

fn hist_add(h: &[AtomicU64; HIST_BUCKETS], ns: u64) {
  h[bucket_of_us(ns / 1000)].fetch_add(1, Ordering::Relaxed);
}

fn hist_load(h: &[AtomicU64; HIST_BUCKETS]) -> [u64; HIST_BUCKETS] {
  let mut out = [0u64; HIST_BUCKETS];
  for (o, a) in out.iter_mut().zip(h.iter()) {
    *o = a.load(Ordering::Relaxed);
  }
  out
}

/// A send() or a sleep longer than this (beyond what was asked) is counted:
/// at the low transmit latencies one such call is enough for a dropout.
pub const SLOW_CALL_NS: u64 = 1_000_000;

#[derive(Clone, Copy, Debug, Default)]
pub struct TxStats {
  /// Times the transmit thread woke up later than the transmit latency, so
  /// the audio it should have sent by then was skipped (dropout on the
  /// network). Counted once per wakeup, however many flows were late.
  pub late_wakeups: u64,
  /// Samples (per channel) that were skipped because of late wakeups.
  pub dropped_samples: u64,
  /// Largest late-wakeup lag since the previous take(), in samples.
  pub max_lag_samples: u64,
  /// Media clock jumps (forwards or backwards) seen by a running flow.
  pub clock_jumps: u64,
  /// Packets that could not be sent (send error or short write); each one
  /// is dropped, i.e. its audio is missing at the receivers.
  pub send_errors: u64,
  /// Largest lag of any wakeup (late or not) since the previous take(), in
  /// samples: how close the thread came to dropping audio.
  pub max_wakeup_lag_samples: u64,
  /// Wakeups (of running flows) whose lag exceeded 0.5 / 1 / 2 / 4 ms. The
  /// buckets are cumulative: a 3 ms wakeup counts in the first three.
  pub lag_over_0_5ms: u64,
  pub lag_over_1ms: u64,
  pub lag_over_2ms: u64,
  pub lag_over_4ms: u64,
  /// Wakeups that measured the lag of at least one running flow (packets
  /// were going out): tells "no lag" apart from "nothing was sent".
  pub running_wakeups: u64,
  /// Longest single send() of a media packet since the previous take(), in
  /// ns: the thread was held inside the kernel's network stack that long.
  pub max_send_ns: u64,
  /// send() calls that took longer than SLOW_CALL_NS (since start).
  pub slow_sends: u64,
  /// Longest overshoot of the thread's sleep (woke up later than asked)
  /// since the previous take(), in ns: the scheduler kept it waiting.
  pub max_oversleep_ns: u64,
  /// Sleeps that overshot by more than SLOW_CALL_NS (since start).
  pub late_sleeps: u64,
  /// Histograms (bucket edges HIST_EDGES_US, cumulative since start) of the
  /// worst lag of each running wakeup, of every sleep overshoot and of every
  /// send() of a media packet.
  pub lag_hist: [u64; HIST_BUCKETS],
  pub oversleep_hist: [u64; HIST_BUCKETS],
  pub send_hist: [u64; HIST_BUCKETS],
}

/// A running flow woke `lag_samples` late and skipped `dropped_samples`.
/// `first_in_wakeup` is false for further flows late in the same wakeup:
/// they only update the maximum.
pub(crate) fn late_wakeup(lag_samples: u64, dropped_samples: u64, first_in_wakeup: bool) {
  if first_in_wakeup {
    LATE_WAKEUPS.fetch_add(1, Ordering::Relaxed);
    DROPPED_SAMPLES.fetch_add(dropped_samples, Ordering::Relaxed);
  }
  MAX_LAG_SAMPLES.fetch_max(lag_samples, Ordering::Relaxed);
}

pub(crate) fn clock_jump() {
  CLOCK_JUMPS.fetch_add(1, Ordering::Relaxed);
}

pub(crate) fn send_error() {
  SEND_ERRORS.fetch_add(1, Ordering::Relaxed);
}

/// The worst lag of the running flows in one wakeup (call once per wakeup).
pub(crate) fn wakeup_lag(lag_samples: u64, sample_rate: u32) {
  MAX_WAKEUP_LAG_SAMPLES.fetch_max(lag_samples, Ordering::Relaxed);
  // lag in ms > x  <=>  lag * 2000 > x * 2 * sample_rate
  let half_ms = lag_samples.saturating_mul(2000);
  let sr = sample_rate as u64;
  for (threshold_half_ms, counter) in
    [(1u64, &LAG_OVER_0_5MS), (2, &LAG_OVER_1MS), (4, &LAG_OVER_2MS), (8, &LAG_OVER_4MS)]
  {
    if half_ms > threshold_half_ms * sr {
      counter.fetch_add(1, Ordering::Relaxed);
    } else {
      break;
    }
  }
}

/// The worst lag of the running flows in a wakeup that measured one (call
/// once per such wakeup): the fine histogram.
pub(crate) fn running_wakeup_lag(lag_samples: u64, sample_rate: u32) {
  if sample_rate > 0 {
    hist_add(&LAG_HIST, lag_samples.saturating_mul(1_000_000_000) / sample_rate as u64);
  }
}

/// A wakeup measured the lag of at least one running flow (call once per
/// wakeup, after wakeup_lag).
pub(crate) fn running_wakeup() {
  RUNNING_WAKEUPS.fetch_add(1, Ordering::Relaxed);
}

/// One send() of a media packet took `ns` (call for every packet).
pub(crate) fn send_duration(ns: u64) {
  hist_add(&SEND_HIST, ns);
  MAX_SEND_NS.fetch_max(ns, Ordering::Relaxed);
  if ns > SLOW_CALL_NS {
    SLOW_SENDS.fetch_add(1, Ordering::Relaxed);
  }
}

/// The thread woke up `ns` later than it asked to (call after every sleep).
pub(crate) fn oversleep(ns: u64) {
  hist_add(&OVERSLEEP_HIST, ns);
  MAX_OVERSLEEP_NS.fetch_max(ns, Ordering::Relaxed);
  if ns > SLOW_CALL_NS {
    LATE_SLEEPS.fetch_add(1, Ordering::Relaxed);
  }
}

/// Totals since start; the `max_*` fields since the previous call.
pub fn take() -> TxStats {
  TxStats {
    late_wakeups: LATE_WAKEUPS.load(Ordering::Relaxed),
    dropped_samples: DROPPED_SAMPLES.load(Ordering::Relaxed),
    max_lag_samples: MAX_LAG_SAMPLES.swap(0, Ordering::Relaxed),
    clock_jumps: CLOCK_JUMPS.load(Ordering::Relaxed),
    send_errors: SEND_ERRORS.load(Ordering::Relaxed),
    max_wakeup_lag_samples: MAX_WAKEUP_LAG_SAMPLES.swap(0, Ordering::Relaxed),
    lag_over_0_5ms: LAG_OVER_0_5MS.load(Ordering::Relaxed),
    lag_over_1ms: LAG_OVER_1MS.load(Ordering::Relaxed),
    lag_over_2ms: LAG_OVER_2MS.load(Ordering::Relaxed),
    lag_over_4ms: LAG_OVER_4MS.load(Ordering::Relaxed),
    running_wakeups: RUNNING_WAKEUPS.load(Ordering::Relaxed),
    max_send_ns: MAX_SEND_NS.swap(0, Ordering::Relaxed),
    slow_sends: SLOW_SENDS.load(Ordering::Relaxed),
    max_oversleep_ns: MAX_OVERSLEEP_NS.swap(0, Ordering::Relaxed),
    late_sleeps: LATE_SLEEPS.load(Ordering::Relaxed),
    lag_hist: hist_load(&LAG_HIST),
    oversleep_hist: hist_load(&OVERSLEEP_HIST),
    send_hist: hist_load(&SEND_HIST),
  }
}

#[cfg(test)]
mod tests {
  use super::*;
  use std::sync::Mutex;

  // The counters are process-wide; tests that check them must not overlap.
  static SERIAL: Mutex<()> = Mutex::new(());

  #[test]
  fn late_wakeups_count_once_per_wakeup() {
    let _g = SERIAL.lock().unwrap_or_else(|e| e.into_inner());
    let before = take();
    late_wakeup(500, 512, true);
    late_wakeup(700, 768, false); // another flow, same wakeup
    late_wakeup(300, 320, true);
    clock_jump();
    send_error();
    running_wakeup();
    let after = take();
    assert_eq!(after.late_wakeups - before.late_wakeups, 2);
    assert_eq!(after.dropped_samples - before.dropped_samples, 512 + 320);
    assert_eq!(after.max_lag_samples, 700);
    assert_eq!(after.clock_jumps - before.clock_jumps, 1);
    assert_eq!(after.send_errors - before.send_errors, 1);
    assert_eq!(after.running_wakeups - before.running_wakeups, 1);
    assert_eq!(take().max_lag_samples, 0); // reset by take()
  }

  #[test]
  fn histograms() {
    let _g = SERIAL.lock().unwrap_or_else(|e| e.into_inner());
    assert_eq!(bucket_of_us(0), 0);
    assert_eq!(bucket_of_us(49), 0);
    assert_eq!(bucket_of_us(50), 1);
    assert_eq!(bucket_of_us(299), 5);
    assert_eq!(bucket_of_us(2000), HIST_BUCKETS - 1);
    let before = take();
    running_wakeup_lag(12, 48000); // 250 us
    oversleep(30_000);
    send_duration(5_000_000);
    let after = take();
    assert_eq!(after.lag_hist[5] - before.lag_hist[5], 1);
    assert_eq!(after.oversleep_hist[0] - before.oversleep_hist[0], 1);
    assert_eq!(after.send_hist[HIST_BUCKETS - 1] - before.send_hist[HIST_BUCKETS - 1], 1);
  }

  #[test]
  fn slow_sends_and_sleeps() {
    let _g = SERIAL.lock().unwrap_or_else(|e| e.into_inner());
    let before = take();
    send_duration(20_000);
    send_duration(SLOW_CALL_NS); // exactly the limit: not slow
    send_duration(6_500_000);
    oversleep(0);
    oversleep(1_500_000);
    let after = take();
    assert_eq!(after.slow_sends - before.slow_sends, 1);
    assert_eq!(after.max_send_ns, 6_500_000);
    assert_eq!(after.late_sleeps - before.late_sleeps, 1);
    assert_eq!(after.max_oversleep_ns, 1_500_000);
    let again = take(); // maxima reset by take()
    assert_eq!((again.max_send_ns, again.max_oversleep_ns), (0, 0));
  }

  #[test]
  fn wakeup_lag_buckets() {
    let _g = SERIAL.lock().unwrap_or_else(|e| e.into_inner());
    let before = take();
    // 48 kHz: 0.5 ms = 24, 1 ms = 48, 2 ms = 96, 4 ms = 192 samples
    wakeup_lag(0, 48000);
    wakeup_lag(24, 48000); // exactly 0.5 ms: not over
    wakeup_lag(25, 48000); // > 0.5
    wakeup_lag(49, 48000); // > 0.5, > 1
    wakeup_lag(100, 48000); // > 0.5, > 1, > 2
    wakeup_lag(193, 48000); // all four
    let after = take();
    assert_eq!(after.lag_over_0_5ms - before.lag_over_0_5ms, 4);
    assert_eq!(after.lag_over_1ms - before.lag_over_1ms, 3);
    assert_eq!(after.lag_over_2ms - before.lag_over_2ms, 2);
    assert_eq!(after.lag_over_4ms - before.lag_over_4ms, 1);
    assert_eq!(after.max_wakeup_lag_samples, 193);
    assert_eq!(take().max_wakeup_lag_samples, 0); // reset by take()
    // 44.1 kHz: 1 ms = 44.1 samples, so 45 is over 1 ms and 44 is not
    let before = take();
    wakeup_lag(44, 44100);
    wakeup_lag(45, 44100);
    let after = take();
    assert_eq!(after.lag_over_1ms - before.lag_over_1ms, 1);
  }
}
