#pragma once

#include <cmath>
#include <cstdint>

namespace esphome::p180 {

// A push and a reply look identical. Latency measures time to the next valid
// status frame, which can be shorter than the actual round trip.
struct BleHealth {
  uint32_t crc_errors{}, incomplete{}, reconnects{}, missed{};
  float latency_ms{NAN};

  void poll(uint32_t now) {
    if (waiting_) ++missed;
    sent_ = now;
    waiting_ = true;
  }

  void status(uint32_t now) {
    if (waiting_) latency_ms = static_cast<float>(now - sent_);
    if (!session_ && seen_) ++reconnects;
    waiting_ = expired_ = false;
    seen_ = session_ = true;
    missed = 0;
    last_ = now;
  }

  void disconnect() {
    session_ = waiting_ = false;
    missed = 0;
    latency_ms = NAN;
  }

  // Latch extremely old samples before millis() wraps back to their timestamp.
  void tick(uint32_t now) {
    if (seen_ && now - last_ >= 0xFFFF0000u) expired_ = true;
  }

  bool fresh(uint32_t now, uint32_t timeout_ms) const {
    return session_ && !expired_ && now - last_ < timeout_ms;
  }

  float age_seconds(uint32_t now) const {
    return seen_ && !expired_ ? (now - last_) / 1000.0f : NAN;
  }

 private:
  uint32_t last_{}, sent_{};
  bool seen_{}, session_{}, waiting_{}, expired_{};
};

}  // namespace esphome::p180
