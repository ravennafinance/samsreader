#pragma once

#include <cstdint>

// Power policy for the Live Lock Screen (docs/adr/0002): whether a sleep arms a
// timer wake, when a timer wake resyncs the clock over Wi-Fi, and the battery
// log that measures what it costs. main.cpp owns the display/sleep sequence;
// this module only decides and records. Every "no" answer means the stock
// X4 sleep: battery power-off, power-button wake only.
namespace livelock {

struct BatterySample {
  uint16_t millivolts = 0;
  uint16_t percent = 0;
};

// Minutes to arm as a deep-sleep timer for the sleep about to start, or 0 for
// stock behaviour. `afterTimerWake` is true on the timer-wake path, where a
// missing clock schedules a bounded sync retry instead of giving up.
uint32_t planSleepMinutes(bool afterTimerWake);

// Timer wake: true when this wake should try a Wi-Fi time sync (clock not
// live, or the rollover wake with the last sync ~20 h old).
bool syncDue();

// Join the saved Wi-Fi and SNTP-sync within `budgetMs` (Wi-Fi is off again on
// return). Draws nothing. Returns true when the clock synced.
bool syncTime(uint32_t budgetMs);

BatterySample sampleBattery();

// Append `epoch,live,millivolts,percent,wakeMinutesArmed` to
// /.crosspoint/challenge/battery.csv (rotated past 64 KB).
void logBattery(const BatterySample& sample, uint32_t armedMinutes);

}  // namespace livelock
