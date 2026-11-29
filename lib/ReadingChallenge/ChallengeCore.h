#pragma once

// Reading Challenge domain logic (see GLOSSARY.md). Pure C++: no Arduino, no
// I/O, no heap. Everything is computed in words; Standard Pages are only a
// display unit (words / wordsPerPage).

#include <cstdint>

namespace challenge {

constexpr int MAX_DAYS = 366;

struct Config {
  uint16_t dailyTargetPages = 20;
  uint16_t wordsPerPage = 250;
  uint16_t creditCapPages = 40;
  uint8_t rolloverHour = 4;  // a Reading Day runs from rolloverHour to rolloverHour next day
  uint8_t tiredHour = 17;    // Escalation: calm -> tired
  uint8_t urgentHour = 21;   // Escalation: tired -> urgent

  uint32_t dailyTargetWords() const { return static_cast<uint32_t>(dailyTargetPages) * wordsPerPage; }
  uint32_t creditCapWords() const { return static_cast<uint32_t>(creditCapPages) * wordsPerPage; }
};

// Wall-clock local time, already converted from UTC with the device timezone.
struct LocalTime {
  int16_t year;    // e.g. 2026
  uint8_t month;   // 1..12
  uint8_t day;     // 1..31
  uint8_t hour;    // 0..23
  uint8_t minute;  // 0..59
};

// A Reading Day as (year, zero-based day of year). The Reading Day of a
// moment before rolloverHour is the previous calendar day.
struct ReadingDay {
  int16_t year;
  int16_t dayOfYear;  // 0-based; 365 only in leap years
};

ReadingDay readingDayOf(const LocalTime& t, uint8_t rolloverHour);
bool isLeapYear(int year);
int daysInYear(int year);

// Settings valid from a Reading Day on (ADR 0003: changes apply forward).
struct SettingsPeriod {
  int16_t fromDay = 0;  // dayOfYear the period starts
  uint16_t dailyTargetPages = 20;
  uint16_t wordsPerPage = 250;
  uint16_t creditCapPages = 40;
};
constexpr int MAX_SETTINGS_PERIODS = 16;

// Persistent state of one Challenge Year. Plain data, safe to write to disk
// as-is (the store adds a header with magic/version).
struct YearState {
  int16_t year = 0;            // 0 = no challenge yet
  int16_t startDayOfYear = 0;  // first Reading Day counted (joined partway -> prorated)
  uint32_t wordsByDay[MAX_DAYS] = {};
  uint16_t booksFinished = 0;
  uint32_t readingSeconds = 0;  // total active reading time this year
  // Read Pages (words) earned while the clock was not trustworthy; credited
  // to the Reading Day of the next time sync.
  uint32_t unattributedWords = 0;
  // Settings history, sorted by fromDay. Empty = use the current Config for
  // every day (older files / host tests).
  SettingsPeriod periods[MAX_SETTINGS_PERIODS] = {};
  uint8_t periodCount = 0;

  bool active() const { return year != 0; }
};

// Start a Challenge Year on `today` (prorated Year Target from that day).
void startYear(YearState& s, const ReadingDay& today);

// Credit Read Pages (in words) to the given Reading Day. Starts a new year
// when `day` is in a later year than `s` (caller archives the old one first,
// see needsYearReview). Words for days before startDayOfYear are ignored.
void addWords(YearState& s, const ReadingDay& day, uint32_t words);

// True when `today` is in a later year than the stored state: show the Year
// Review for `s`, then call startYear(s, {today.year, 0}).
bool needsYearReview(const YearState& s, const ReadingDay& today);

enum class DayStatus : uint8_t {
  Refilled, // Done, and the extra pages brought the Balance up to the Credit Cap
  Done,     // Daily Target read that day
  Covered,  // short of target, but Balance ended >= 0
  Missed,   // short of target and Balance ended < 0
  Pending,  // today, target not yet read and not (yet) covered
};

enum class Mood : uint8_t { Thriving, Happy, Waiting, Tired, Sad };

enum class Escalation : uint8_t { Calm, Tired, Urgent };

struct Summary {
  // today
  uint32_t todayWords = 0;
  uint32_t todayRemainingWords = 0;  // to reach Daily Target by reading (0 when done)
  DayStatus todayStatus = DayStatus::Pending;
  // Balance in words: before today (completed days only) and including today
  // as if it ended now. Both capped at Credit Cap.
  int32_t balanceBeforeTodayWords = 0;
  int32_t balanceNowWords = 0;
  uint32_t todayTargetWords = 0;  // today's Daily Target in words (settings history)
  uint32_t todayCapWords = 0;     // today's Credit Cap in words
  bool todayCoveredByCredit = false;  // balanceBeforeToday alone covers the target
  // streak: consecutive Done/Refilled/Covered days ending yesterday, plus today if Done/Covered
  uint16_t streak = 0;
  uint16_t bestStreak = 0;
  // year
  uint32_t yearWords = 0;
  uint32_t yearTargetWords = 0;
  uint32_t forecastYearWords = 0;  // at the average pace so far
  int16_t daysElapsed = 0;         // Reading Days counted so far including today
  Mood mood = Mood::Waiting;
  Escalation escalation = Escalation::Calm;
};

// Everything the Challenge Screen, Reading Strip and Stats Screen need. When
// now's Reading Day is not part of `s` (no challenge, another year, or before
// startDayOfYear) this returns a zero Summary (Pending, Waiting, Calm).
Summary summarize(const YearState& s, const Config& c, const LocalTime& now);

// Record the current settings as valid from `today` on (no-op when they
// equal the period in force; replaces a period that also started today).
// With no history yet, the settings are recorded from startDayOfYear, so call
// this before changing them. Keeps at most MAX_SETTINGS_PERIODS by merging the
// two oldest. Ignores another year. Returns true when the state changed.
bool applySettings(YearState& s, const Config& c, const ReadingDay& today);

// The Config in force on `dayOfYear`: the matching period's target, page size
// and cap; hours and anything else come from `current`.
Config configForDay(const YearState& s, const Config& current, int16_t dayOfYear);

// Status of every day of the year in one pass (for the Year Grid). Days
// outside the challenge or after `today` get Pending. `out` has MAX_DAYS.
void dayStatuses(const YearState& s, const Config& current, const LocalTime& now, DayStatus* out);

// Status of a past day (dayOfYear < today). Used for bars/heatmap. Returns
// Pending for days that are not part of the challenge (before startDayOfYear,
// outside the year, or no active challenge).
DayStatus statusOfDay(const YearState& s, const Config& c, int16_t dayOfYear);

// Escalation phase for a given local hour.
Escalation escalationAt(const Config& c, uint8_t hour);

// Minutes from `now` until the Challenge Screen would next look different:
// the next rollover, or (only while today is Pending) the next tired/urgent
// boundary. Always > 0 and <= 24h.
uint32_t minutesUntilNextChange(const YearState& s, const Config& c, const LocalTime& now);

// Suggested Stop: if the rest of the current chapter is within 1.5x the
// remaining target, suggest the chapter end. Returns words to read tonight.
struct SuggestedStop {
  uint32_t words;
  bool isChapterEnd;
};
SuggestedStop suggestedStop(uint32_t remainingTargetWords, uint32_t chapterRemainingWords);

// Display helpers: words -> Standard Pages.
inline int32_t toPages(int32_t words, const Config& c) {
  // round half away from zero so the screen doesn't show "-0"
  const int32_t w = c.wordsPerPage;
  return words >= 0 ? (words + w / 2) / w : -((-words + w / 2) / w);
}
// Remaining pages round up so "0 to go" only appears when truly done.
inline uint32_t toPagesCeil(uint32_t words, const Config& c) { return (words + c.wordsPerPage - 1) / c.wordsPerPage; }

}  // namespace challenge
