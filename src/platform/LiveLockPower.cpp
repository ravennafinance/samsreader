#include "LiveLockPower.h"

#include <Arduino.h>
#include <BoardConfig.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <Logging.h>
#include <TrustedTime.h>
#include <WiFi.h>

#include <cinttypes>
#include <cstdio>
#include <optional>

#include "CrossPointSettings.h"
#include "WifiCredentialStore.h"
#include "challenge/ChallengeService.h"

namespace livelock {

namespace {

// Below this the stock power-off is safer than keeping the chip alive.
constexpr uint16_t MIN_TIMER_BATTERY_PERCENT = 10;
// Same floor the sleep-entry plugin Wi-Fi join uses (main.cpp).
constexpr uint16_t MIN_WIFI_BATTERY_PERCENT = 20;
// Land just after the boundary: the deep-sleep timer and the system clock run
// off the same RC oscillator, so drift moves both together and a late landing
// by a minute or so is harmless.
constexpr uint32_t WAKE_MARGIN_MINUTES = 1;
// Unsynced-clock retry backoff: 60, 120, 240, then 360 minutes for good.
constexpr uint32_t RETRY_MIN_MINUTES = 60;
constexpr uint32_t RETRY_MAX_MINUTES = 360;
// Resync once a day: at the rollover wake once the last sync is this old, or at
// any timer wake once it is very old (a rollover wake was missed).
constexpr int64_t DAILY_SYNC_AGE_SECS = 20LL * 3600;
constexpr int64_t OVERDUE_SYNC_AGE_SECS = 30LL * 3600;
// Wake-loop guard: after this many timer arms in a row shorter than
// SHORT_ARM_MINUTES, the next arm is at least RETRY_MIN_MINUTES.
constexpr uint32_t SHORT_ARM_MINUTES = 15;
constexpr uint8_t MAX_SHORT_ARMS = 3;

constexpr const char* LOG_DIR = "/.crosspoint/challenge";
constexpr const char* LOG_PATH = "/.crosspoint/challenge/battery.csv";
constexpr const char* LOG_OLD_PATH = "/.crosspoint/challenge/battery.1.csv";
constexpr size_t LOG_MAX_BYTES = 64 * 1024;

// RTC memory: survives deep sleep, zeroed by a power-off (which also ends the
// live clock and any timer chain, so a fresh start is correct).
RTC_DATA_ATTR uint8_t retryStep = 0;
RTC_DATA_ATTR uint8_t shortArms = 0;

uint32_t nextRetryMinutes() {
  uint32_t minutes = RETRY_MIN_MINUTES << (retryStep < 3 ? retryStep : 3);
  if (minutes > RETRY_MAX_MINUTES) minutes = RETRY_MAX_MINUTES;
  if (retryStep < 3) retryStep++;
  return minutes;
}

std::optional<WifiCredential> savedCredential() {
  WIFI_STORE.loadFromFile();
  if (auto cred = WIFI_STORE.findCredential(WIFI_STORE.getLastConnectedSsid())) return cred;
  return WIFI_STORE.getCredentialAt(0);
}

}  // namespace

uint32_t planSleepMinutes(const bool afterTimerWake) {
  // Only the X4 is known to keep its latch and deep-sleep on battery (the HAL
  // holds GPIO13 HIGH for an armed timer only there).
  if (BoardConfig::ACTIVE.board != BoardConfig::Board::XteinkX4) return 0;
  // No SD card: settings never loaded, nothing to show; never keep waking.
  if (!Storage.ready()) return 0;
  if (!challenge::liveLockScreenWanted()) return 0;
  const uint16_t percent = powerManager.getBatteryPercentage();
  if (percent < MIN_TIMER_BATTERY_PERCENT) {
    LOG_INF("LLS", "Battery %u%%: no timer wake", percent);
    return 0;
  }

  uint32_t minutes = 0;
  const bool haveClock = challenge::nextWakeMinutes(minutes);
  // Sleep entry without any clock: nothing to schedule against (stock).
  if (!haveClock && !afterTimerWake) return 0;

  if (!haveClock || !trustedtime::isLive()) {
    // The clock may lag (after a power-off) or is missing: the screen cannot
    // be scheduled, so only wake to retry the Wi-Fi sync, with backoff. With no
    // saved network that could never succeed: fall back to stock.
    if (!savedCredential()) return 0;
    minutes = nextRetryMinutes();
    LOG_INF("LLS", "Clock not live: sync retry in %" PRIu32 " min", minutes);
    return minutes;
  }

  retryStep = 0;
  minutes += WAKE_MARGIN_MINUTES;
  if (minutes < SHORT_ARM_MINUTES) {
    if (++shortArms > MAX_SHORT_ARMS) {
      LOG_ERR("LLS", "Repeated short timer wakes; backing off");
      minutes = RETRY_MIN_MINUTES;
      shortArms = 0;
    }
  } else {
    shortArms = 0;
  }
  LOG_INF("LLS", "Timer wake armed in %" PRIu32 " min", minutes);
  return minutes;
}

bool syncDue() {
  if (!trustedtime::isLive()) return true;
  const int64_t last = trustedtime::lastSyncEpoch();
  const int64_t now = trustedtime::trustedNow();
  if (now <= 0) return true;
  const int64_t age = last > 0 ? now - last : OVERDUE_SYNC_AGE_SECS;
  if (age >= OVERDUE_SYNC_AGE_SECS) return true;
  if (age < DAILY_SYNC_AGE_SECS) return false;
  challenge::LocalTime local{};
  bool live = false;
  if (!challenge::localNow(local, live)) return true;
  return local.hour == SETTINGS.challengeRolloverHour % 24;
}

bool syncTime(const uint32_t budgetMs) {
  if (powerManager.getBatteryPercentage() < MIN_WIFI_BATTERY_PERCENT) return false;
  const auto cred = savedCredential();
  if (!cred) return false;

  const unsigned long start = millis();
  WiFi.mode(WIFI_STA);
  WiFi.begin(cred->ssid.c_str(), cred->password.c_str());
  // Leave at least 3 s of the budget for SNTP.
  const unsigned long joinBudget = budgetMs > 3000 ? budgetMs - 3000 : budgetMs;
  while (WiFi.status() != WL_CONNECTED && millis() - start < joinBudget) {
    delay(100);
  }
  bool synced = false;
  if (WiFi.status() == WL_CONNECTED) {
    const unsigned long elapsed = millis() - start;
    uint32_t remaining = elapsed < budgetMs ? budgetMs - elapsed : 0;
    if (remaining > 5000) remaining = 5000;
    if (remaining >= 500) synced = trustedtime::syncNow(remaining);
  }
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  LOG_INF("LLS", "Time sync %s after %lu ms", synced ? "ok" : "failed", millis() - start);
  return synced;
}

BatterySample sampleBattery() {
  BatterySample s;
  s.millivolts = powerManager.getBatteryMillivolts();
  s.percent = powerManager.getBatteryPercentage();
  return s;
}

void logBattery(const BatterySample& sample, const uint32_t armedMinutes) {
  Storage.mkdir(LOG_DIR);
  HalFile file = Storage.open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND);
  if (!file || !file.isOpen()) {
    LOG_ERR("LLS", "battery.csv open failed");
    return;
  }
  if (file.fileSize() > LOG_MAX_BYTES) {
    // Keep one previous generation; the older one is dropped.
    file.close();  // explicit: rename follows on the same path
    Storage.remove(LOG_OLD_PATH);
    Storage.rename(LOG_PATH, LOG_OLD_PATH);
    file = Storage.open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND);
    if (!file || !file.isOpen()) return;
  }
  char line[96];
  int n = 0;
  if (file.fileSize() == 0) {
    n = snprintf(line, sizeof(line), "epoch,live,millivolts,percent,wakeMinutesArmed\n");
    file.write(line, static_cast<size_t>(n));
  }
  n = snprintf(line, sizeof(line), "%" PRId64 ",%d,%u,%u,%" PRIu32 "\n", trustedtime::trustedNow(),
               trustedtime::isLive() ? 1 : 0, sample.millivolts, sample.percent, armedMinutes);
  if (n > 0) file.write(line, static_cast<size_t>(n));
  file.flush();
}

}  // namespace livelock
