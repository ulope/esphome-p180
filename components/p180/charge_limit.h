#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace esphome::p180 {

// One non-persistent transaction. The caller supplies only complete, CRC-checked
// tables and reserves the transport between the preflight and the readback.
class ChargeLimit {
 public:
  enum Action { NONE, READ, WRITE };

  std::string status() const { return message_; }
  bool busy() const { return state_ != IDLE && state_ != ARMED; }
  float selected() const {
    if (state_ != IDLE) return target_ / 10.0f;
    return known_ ? actual_ / 10.0f : NAN;
  }

  void stage(float percent, uint32_t now) {
    if (busy()) return;
    if (!known_ || now - sampled_ > 75000) return finish_("Wait for a recent H27 reading");
    if (!std::isfinite(percent) || percent < 60 || percent > 100 || std::round(percent) != percent)
      return finish_("Expected a whole percentage from 60 to 100");
    target_ = static_cast<uint16_t>(percent * 10);
    if (target_ == actual_) return finish_("Already set");
    baseline_ = actual_;
    state_ = ARMED;
    since_ = now;
    std::snprintf(message_, sizeof(message_), "Confirm %u%% within 60 seconds", unsigned(target_ / 10));
  }

  void confirm(uint32_t now) {
    if (state_ != ARMED) return;
    if (now - since_ >= 60000) return finish_("Confirmation expired");
    since_ = now;
    state_ = REQUEST;
    say_("Checking current limit");
  }

  void lost() {
    known_ = false;
    if (state_ != IDLE) finish_(sent_() ? "Readback unavailable. Check H27" : "Cancelled before sending");
  }

  void receive(uint16_t raw, uint32_t now) {
    if (raw < 600 || raw > 1000 || raw % 10 != 0) {
      known_ = false;
      return finish_("Unexpected H27 value");
    }
    known_ = true;
    sampled_ = now;
    actual_ = raw;
    if (state_ == VERIFY) {
      if (now - since_ >= 4000) return finish_("Late readback. Check H27");
      return finish_(raw == target_ ? "Verified" : "Readback mismatch. Check H27");
    }
    if (state_ == IDLE || state_ == SETTLE) return;
    if (raw != baseline_) return finish_("Limit changed. Cancelled");
    if (state_ == PRECHECK) {
      if (now - since_ >= 4000) return finish_("Late preflight. Cancelled");
      state_ = READY;
    }
  }

  Action next(uint32_t now, bool available) {
    const uint32_t age = now - since_;
    if (state_ == ARMED && age >= 60000) finish_("Confirmation expired");
    if (busy() && age >= 4000) lost();
    if (!available) return NONE;
    if (state_ == REQUEST) {
      state_ = PRECHECK;
      since_ = now;
      return READ;
    }
    if (state_ == READY) return WRITE;
    if (state_ == SETTLE && age >= 1500) {
      state_ = VERIFY;
      since_ = now;
      return READ;
    }
    return NONE;
  }

  // P180 V1 framing uses a one-byte register index and a two-byte count.
  // Never accept an address, register, count or function from configuration.
  bool encode(uint8_t (&buf)[9], uint32_t now, uint16_t (*crc)(const uint8_t *, uint16_t)) {
    if (state_ != READY || !known_ || actual_ != baseline_ || now - since_ >= 4000 ||
        now - sampled_ > 1000 || target_ < 600 || target_ > 1000 || target_ % 10 != 0)
      return false;
    buf[0] = 0x11;
    buf[1] = 0x06;
    buf[2] = 27;
    buf[3] = 0;
    buf[4] = 1;
    buf[5] = static_cast<uint8_t>(target_ >> 8);
    buf[6] = static_cast<uint8_t>(target_);
    const uint16_t sum = crc(buf, 7);
    buf[7] = static_cast<uint8_t>(sum >> 8);
    buf[8] = static_cast<uint8_t>(sum);
    state_ = SETTLE;
    since_ = now;
    say_("Awaiting readback");
    return true;
  }

 private:
  enum State { IDLE, ARMED, REQUEST, PRECHECK, READY, SETTLE, VERIFY };
  State state_{IDLE};
  uint32_t since_{}, sampled_{};
  uint16_t actual_{}, target_{}, baseline_{};
  bool known_{};
  char message_[72]{"Select a limit and confirm"};
  bool sent_() const { return state_ == SETTLE || state_ == VERIFY; }
  void say_(const char *message) { std::snprintf(message_, sizeof(message_), "%s", message); }
  void finish_(const char *message) {
    state_ = IDLE;
    say_(message);
  }
};

}  // namespace esphome::p180
