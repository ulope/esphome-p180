#include "../components/p180/charge_limit.h"
#include <cassert>

using Limit = esphome::p180::ChargeLimit;

// The component supplies its existing CRC routine. Use a fixed result to
// check the encoder's coverage and byte order independently of that routine.
static uint16_t test_crc(const uint8_t *data, uint16_t len) {
  assert(len == 7 && data[0] == 0x11 && data[1] == 6);
  assert(data[2] == 27 && data[3] == 0 && data[4] == 1);
  return 0xabcd;
}

int main() {
  uint8_t frame[9]{};
  for (int percent = 60; percent <= 100; ++percent) {
    Limit l;
    const int initial = percent == 100 ? 800 : 1000;
    l.receive(initial, 0);
    l.stage(percent, 10);
    assert(l.next(20, true) == Limit::NONE);
    l.confirm(30);
    l.confirm(40);
    assert(l.next(50, false) == Limit::NONE);
    assert(l.next(60, true) == Limit::READ);
    assert(!l.encode(frame, 70, test_crc));
    l.receive(initial, 200);
    assert(l.next(600, true) == Limit::WRITE);
    assert(l.encode(frame, 600, test_crc));
    assert(!l.encode(frame, 601, test_crc));
    assert(frame[5] * 256 + frame[6] == percent * 10);
    assert(frame[7] == 0xab && frame[8] == 0xcd);
    l.stage(75, 650);
    assert(l.next(2099, true) == Limit::NONE);
    assert(l.next(2100, true) == Limit::READ);
    auto mismatch = l;
    mismatch.receive(initial, 2250);
    assert(mismatch.status() != "Verified" && mismatch.selected() == initial / 10);
    auto timeout = l;
    assert(timeout.next(6100, true) == Limit::NONE && !timeout.busy());
    timeout.receive(percent * 10, 6200);
    assert(timeout.status() != "Verified");
    l.receive(percent * 10, 2250);
    assert(l.status() == "Verified" && l.selected() == percent);
    l.confirm(2300);
    assert(l.next(2400, true) == Limit::NONE);
  }

  for (float v : {59.f, 101.f, 60.5f, NAN, INFINITY, 100.f}) {
    Limit l;
    l.receive(1000, 0);
    l.stage(v, 1);
    l.confirm(2);
    assert(l.next(3, true) == Limit::NONE);
  }

  Limit l;
  l.stage(80, 0);
  l.confirm(1);
  assert(l.next(2, true) == Limit::NONE);
  l.receive(1000, 10);
  l.stage(80, 20);
  auto expired = l;
  expired.confirm(60020);
  assert(expired.next(60021, true) == Limit::NONE);
  l.confirm(30);
  assert(l.next(40, true) == Limit::READ);
  for (int raw : {900, 0, 1001, 799}) {
    auto changed = l;
    changed.receive(raw, 50);
    assert(changed.next(600, true) == Limit::NONE && !changed.busy());
  }
  l.receive(1000, 80);
  auto stale = l;
  assert(!stale.encode(frame, 1081, test_crc));
  l.lost();
  l.receive(1000, 90);
  assert(l.next(600, true) == Limit::NONE && !l.encode(frame, 600, test_crc));
}
