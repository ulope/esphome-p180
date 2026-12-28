#include "../components/p180/ble_health.h"
#include <cassert>

int main() {
  esphome::p180::BleHealth h;
  assert(!h.fresh(0, 20000) && std::isnan(h.age_seconds(0)));
  h.poll(5);
  h.poll(5005);
  assert(h.missed == 1);
  h.status(5105);
  assert(h.missed == 0 && h.latency_ms == 100 && h.reconnects == 0);
  assert(h.fresh(25104, 20000) && !h.fresh(25105, 20000));
  h.status(26000);
  assert(h.age_seconds(27000) == 1 && h.reconnects == 0);
  h.disconnect();
  assert(!h.fresh(27000, 20000) && std::isnan(h.latency_ms));
  h.poll(0xfffffff0u);
  h.status(16);
  assert(h.latency_ms == 32 && h.reconnects == 1);
  h.tick(0xfffffff0u);
  assert(!h.fresh(20, 20000));
  h.status(30);
  assert(h.fresh(35, 20000));
}
