#include "ChallengeCore.h"

#include <cstdint>
#include <initializer_list>
#include <limits>

namespace challenge {

namespace {

constexpr int MINUTES_PER_DAY = 24 * 60;

constexpr int CUMULATIVE_DAYS[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};

int32_t clampToInt32(int64_t v) {
  if (v > std::numeric_limits<int32_t>::max()) return std::numeric_limits<int32_t>::max();
  if (v < std::numeric_limits<int32_t>::min()) return std::numeric_limits<int32_t>::min();
  return static_cast<int32_t>(v);
}

uint32_t clampToUint32(uint64_t v) {
  return v > std::numeric_limits<uint32_t>::max() ? std::numeric_limits<uint32_t>::max() : static_cast<uint32_t>(v);
}

// One step of the Balance fold: add a day's reading, subtract the Daily Target, cap at the Credit Cap.
int32_t foldDay(int32_t balance, uint32_t words, const Config& c) {
  const int64_t next = static_cast<int64_t>(balance) + words - static_cast<int64_t>(c.dailyTargetWords());
  const int64_t cap = c.creditCapWords();
  return clampToInt32(next < cap ? next : cap);
}

// Status of a day whose target was read, given the Balance before and after
// it. Refilled only when the extra pages actually filled the credit up.
DayStatus doneStatus(uint32_t words, int32_t balanceBefore, int32_t balanceAfter, const Config& c) {
  const uint32_t cap = c.creditCapWords();
  const bool refilled = words > c.dailyTargetWords() && cap > 0 && static_cast<int64_t>(balanceAfter) == cap &&
                        static_cast<int64_t>(balanceBefore) < cap;
  return refilled ? DayStatus::Refilled : DayStatus::Done;
}

// Status of a completed day given its words and the Balance after it.
DayStatus completedStatus(uint32_t words, int32_t balanceBefore, int32_t balanceAfter, const Config& c) {
  if (words >= c.dailyTargetWords()) return doneStatus(words, balanceBefore, balanceAfter, c);
  return balanceAfter >= 0 ? DayStatus::Covered : DayStatus::Missed;
}

// Status of today as if it ended now; Pending instead of Missed while still open.
DayStatus openDayStatus(uint32_t words, int32_t balanceBefore, int32_t balanceNow, const Config& c) {
  if (words >= c.dailyTargetWords()) return doneStatus(words, balanceBefore, balanceNow, c);
  return balanceNow >= 0 ? DayStatus::Covered : DayStatus::Pending;
}

bool isDone(DayStatus d) { return d == DayStatus::Done || d == DayStatus::Refilled; }

bool onTrack(DayStatus d) { return isDone(d) || d == DayStatus::Covered; }

void applyPeriod(Config& c, const SettingsPeriod& p) {
  c.dailyTargetPages = p.dailyTargetPages;
  c.wordsPerPage = p.wordsPerPage;
  c.creditCapPages = p.creditCapPages;
}

bool samePageSettings(const SettingsPeriod& p, const Config& c) {
  return p.dailyTargetPages == c.dailyTargetPages && p.wordsPerPage == c.wordsPerPage &&
         p.creditCapPages == c.creditCapPages;
}

SettingsPeriod periodFrom(const Config& c, int16_t fromDay) {
  SettingsPeriod p;
  p.fromDay = fromDay;
  p.dailyTargetPages = c.dailyTargetPages;
  p.wordsPerPage = c.wordsPerPage;
  p.creditCapPages = c.creditCapPages;
  return p;
}

// configForDay() for days visited in increasing order, without rescanning the history each day.
class DayConfigs {
 public:
  DayConfigs(const YearState& s, const Config& current) : s_(s), config_(current) {}

  const Config& at(int dayOfYear) {
    while (next_ < s_.periodCount && next_ < MAX_SETTINGS_PERIODS && s_.periods[next_].fromDay <= dayOfYear) {
      applyPeriod(config_, s_.periods[next_++]);
    }
    return config_;
  }

 private:
  const YearState& s_;
  Config config_;
  int next_ = 0;
};

// Hours since the rollover, so phases compare in Reading Day order.
int hoursSinceRollover(uint8_t hour, uint8_t rolloverHour) { return ((hour - rolloverHour) % 24 + 24) % 24; }

// True when `today` is a Reading Day this state can summarize.
bool inChallenge(const YearState& s, const ReadingDay& today) {
  return s.active() && today.year == s.year && today.dayOfYear >= s.startDayOfYear &&
         today.dayOfYear < daysInYear(s.year);
}

}  // namespace

bool isLeapYear(int year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

int daysInYear(int year) { return isLeapYear(year) ? 366 : 365; }

ReadingDay readingDayOf(const LocalTime& t, uint8_t rolloverHour) {
  const int monthIdx = (t.month >= 1 && t.month <= 12) ? t.month - 1 : 0;
  int doy = CUMULATIVE_DAYS[monthIdx] + (t.day >= 1 ? t.day - 1 : 0);
  if (monthIdx >= 2 && isLeapYear(t.year)) doy++;
  int year = t.year;
  if (t.hour < rolloverHour) {
    doy--;
    if (doy < 0) {
      year--;
      doy = daysInYear(year) - 1;
    }
  }
  return {static_cast<int16_t>(year), static_cast<int16_t>(doy)};
}

void startYear(YearState& s, const ReadingDay& today) {
  s = YearState{};
  s.year = today.year;
  s.startDayOfYear = today.dayOfYear;
}

void addWords(YearState& s, const ReadingDay& day, uint32_t words) {
  if (!s.active()) {
    startYear(s, day);
  } else if (day.year > s.year) {
    // The caller should have shown the Year Review first; stay safe regardless.
    startYear(s, {day.year, 0});
  }
  if (day.year != s.year || day.dayOfYear < s.startDayOfYear || day.dayOfYear >= daysInYear(s.year)) return;
  uint32_t& slot = s.wordsByDay[day.dayOfYear];
  slot = clampToUint32(static_cast<uint64_t>(slot) + words);
}

bool needsYearReview(const YearState& s, const ReadingDay& today) { return s.active() && today.year > s.year; }

Summary summarize(const YearState& s, const Config& c, const LocalTime& now) {
  Summary out;
  const ReadingDay today = readingDayOf(now, c.rolloverHour);
  if (!inChallenge(s, today)) return out;

  const int todayIdx = today.dayOfYear;
  const int yearDays = daysInYear(s.year);
  DayConfigs configs(s, c);

  // Fold completed days: Balance, streak runs.
  int32_t balance = 0;
  uint16_t run = 0;
  uint16_t best = 0;
  uint64_t yearTarget = 0;
  for (int d = s.startDayOfYear; d < todayIdx; d++) {
    const Config& dc = configs.at(d);
    yearTarget += dc.dailyTargetWords();
    const int32_t before = balance;
    balance = foldDay(balance, s.wordsByDay[d], dc);
    if (onTrack(completedStatus(s.wordsByDay[d], before, balance, dc))) {
      run++;
      if (run > best) best = run;
    } else {
      run = 0;
    }
  }

  const Config todayConfig = configs.at(todayIdx);
  const uint32_t target = todayConfig.dailyTargetWords();
  const uint32_t todayWords = s.wordsByDay[todayIdx];
  out.todayWords = todayWords;
  out.todayTargetWords = target;
  out.todayCapWords = todayConfig.creditCapWords();
  out.todayRemainingWords = todayWords >= target ? 0 : target - todayWords;
  out.balanceBeforeTodayWords = balance;
  out.balanceNowWords = foldDay(balance, todayWords, todayConfig);
  out.todayCoveredByCredit = static_cast<int64_t>(balance) >= static_cast<int64_t>(target);
  out.todayStatus = openDayStatus(todayWords, balance, out.balanceNowWords, todayConfig);

  if (onTrack(out.todayStatus)) {
    run++;
    if (run > best) best = run;
  }
  out.streak = run;
  out.bestStreak = best;

  uint64_t yearWords = 0;
  for (int d = s.startDayOfYear; d < yearDays; d++) yearWords += s.wordsByDay[d];
  out.yearWords = clampToUint32(yearWords);

  // Future days use the settings in force today (the last period).
  for (int d = todayIdx; d < yearDays; d++) yearTarget += configs.at(d).dailyTargetWords();
  out.yearTargetWords = clampToUint32(yearTarget);

  const int challengeDays = yearDays - s.startDayOfYear;
  out.daysElapsed = static_cast<int16_t>(todayIdx - s.startDayOfYear + 1);
  out.forecastYearWords = clampToUint32(yearWords * static_cast<uint64_t>(challengeDays) / out.daysElapsed);

  if (out.todayStatus == DayStatus::Pending) {
    out.escalation = escalationAt(c, now.hour);
  }

  if (isDone(out.todayStatus)) {
    out.mood = out.balanceNowWords >= static_cast<int64_t>(target) ? Mood::Thriving : Mood::Happy;
  } else if (out.todayStatus == DayStatus::Covered) {
    out.mood = Mood::Happy;
  } else if (balance < 0) {
    out.mood = Mood::Sad;
  } else {
    out.mood = out.escalation == Escalation::Calm ? Mood::Waiting : Mood::Tired;
  }
  return out;
}

bool applySettings(YearState& s, const Config& c, const ReadingDay& today) {
  if (!s.active() || today.year != s.year) return false;

  if (s.periodCount == 0) {
    // First record: the settings in force now are taken to have held since the start.
    s.periods[0] = periodFrom(c, s.startDayOfYear);
    s.periodCount = 1;
    return true;
  }
  if (s.periodCount > MAX_SETTINGS_PERIODS) s.periodCount = MAX_SETTINGS_PERIODS;

  SettingsPeriod& last = s.periods[s.periodCount - 1];
  if (samePageSettings(last, c)) return false;

  if (today.dayOfYear <= last.fromDay) {
    // Second change on the same day (or the clock went back): it replaces the last period.
    const int16_t fromDay = last.fromDay;
    last = periodFrom(c, fromDay);
    if (s.periodCount > 1 && samePageSettings(s.periods[s.periodCount - 2], c)) s.periodCount--;
    return true;
  }

  if (s.periodCount == MAX_SETTINGS_PERIODS) {
    // History full: the oldest period takes the settings of the second one. This
    // approximation repaints only the oldest days; recent outcomes stay exact.
    s.periods[1].fromDay = s.periods[0].fromDay;
    for (int i = 1; i < MAX_SETTINGS_PERIODS; i++) s.periods[i - 1] = s.periods[i];
    s.periodCount--;
  }
  s.periods[s.periodCount++] = periodFrom(c, today.dayOfYear);
  return true;
}

Config configForDay(const YearState& s, const Config& current, int16_t dayOfYear) {
  Config out = current;
  const int count = s.periodCount < MAX_SETTINGS_PERIODS ? s.periodCount : MAX_SETTINGS_PERIODS;
  for (int i = 0; i < count && s.periods[i].fromDay <= dayOfYear; i++) applyPeriod(out, s.periods[i]);
  return out;
}

void dayStatuses(const YearState& s, const Config& current, const LocalTime& now, DayStatus* out) {
  for (int d = 0; d < MAX_DAYS; d++) out[d] = DayStatus::Pending;
  const ReadingDay today = readingDayOf(now, current.rolloverHour);
  if (!inChallenge(s, today)) return;

  DayConfigs configs(s, current);
  int32_t balance = 0;
  for (int d = s.startDayOfYear; d < today.dayOfYear; d++) {
    const Config& dc = configs.at(d);
    const int32_t before = balance;
    balance = foldDay(balance, s.wordsByDay[d], dc);
    out[d] = completedStatus(s.wordsByDay[d], before, balance, dc);
  }
  const Config& tc = configs.at(today.dayOfYear);
  const uint32_t words = s.wordsByDay[today.dayOfYear];
  out[today.dayOfYear] = openDayStatus(words, balance, foldDay(balance, words, tc), tc);
}

DayStatus statusOfDay(const YearState& s, const Config& c, int16_t dayOfYear) {
  if (!s.active() || dayOfYear < s.startDayOfYear || dayOfYear >= daysInYear(s.year)) return DayStatus::Pending;
  DayConfigs configs(s, c);
  int32_t balance = 0;
  int32_t before = 0;
  for (int d = s.startDayOfYear; d <= dayOfYear; d++) {
    before = balance;
    balance = foldDay(balance, s.wordsByDay[d], configs.at(d));
  }
  return completedStatus(s.wordsByDay[dayOfYear], before, balance, configs.at(dayOfYear));
}

Escalation escalationAt(const Config& c, uint8_t hour) {
  const int h = hoursSinceRollover(hour, c.rolloverHour);
  if (h < hoursSinceRollover(c.tiredHour, c.rolloverHour)) return Escalation::Calm;
  if (h < hoursSinceRollover(c.urgentHour, c.rolloverHour)) return Escalation::Tired;
  return Escalation::Urgent;
}

uint32_t minutesUntilNextChange(const YearState& s, const Config& c, const LocalTime& now) {
  const int nowMin = (now.hour % 24) * 60 + (now.minute % 60);
  const auto minutesUntil = [nowMin](uint8_t hour) {
    const int delta = ((hour % 24) * 60 - nowMin + MINUTES_PER_DAY) % MINUTES_PER_DAY;
    return delta == 0 ? MINUTES_PER_DAY : delta;
  };

  int best = minutesUntil(c.rolloverHour);
  if (summarize(s, c, now).todayStatus == DayStatus::Pending) {
    for (const uint8_t h : {c.tiredHour, c.urgentHour}) {
      const int m = minutesUntil(h);
      if (m < best) best = m;  // ahead of the next rollover == still within this Reading Day
    }
  }
  if (best < 1) best = 1;
  if (best > MINUTES_PER_DAY) best = MINUTES_PER_DAY;
  return static_cast<uint32_t>(best);
}

SuggestedStop suggestedStop(uint32_t remainingTargetWords, uint32_t chapterRemainingWords) {
  if (remainingTargetWords == 0) return {0, false};
  if (chapterRemainingWords >= remainingTargetWords &&
      static_cast<uint64_t>(chapterRemainingWords) * 2 <= static_cast<uint64_t>(remainingTargetWords) * 3) {
    return {chapterRemainingWords, true};
  }
  return {remainingTargetWords, false};
}

}  // namespace challenge
