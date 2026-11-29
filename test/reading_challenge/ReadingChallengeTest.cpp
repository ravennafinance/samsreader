#include "ChallengeCore.h"

#include <gtest/gtest.h>
#include <limits>

using namespace challenge;

namespace {
LocalTime at(int year, int month, int day, int hour, int minute = 0) {
  return {static_cast<int16_t>(year), static_cast<uint8_t>(month), static_cast<uint8_t>(day),
          static_cast<uint8_t>(hour), static_cast<uint8_t>(minute)};
}

ReadingDay rd(int year, int dayOfYear) { return {static_cast<int16_t>(year), static_cast<int16_t>(dayOfYear)}; }

const Config kConfig{};
const uint32_t T = kConfig.dailyTargetWords();  // 5000 words = 20 pages
const uint32_t C = kConfig.creditCapWords();    // 10000 words = 40 pages

// A 2026 challenge started on 1 January with the given words for days 0, 1, 2, ...
YearState yearWith(std::initializer_list<uint32_t> words) {
  YearState s;
  startYear(s, rd(2026, 0));
  int d = 0;
  for (const uint32_t w : words) addWords(s, rd(2026, d++), w);
  return s;
}

// Noon on the Reading Day with the given 0-based index in January 2026.
LocalTime janNoon(int dayOfYear, int hour = 12, int minute = 0) { return at(2026, 1, dayOfYear + 1, hour, minute); }
}  // namespace

// --- Calendar ---------------------------------------------------------------

TEST(ReadingChallengeCalendar, LeapYears) {
  EXPECT_TRUE(isLeapYear(2024));
  EXPECT_TRUE(isLeapYear(2000));
  EXPECT_FALSE(isLeapYear(1900));
  EXPECT_FALSE(isLeapYear(2026));
  EXPECT_EQ(daysInYear(2024), 366);
  EXPECT_EQ(daysInYear(2026), 365);
}

TEST(ReadingChallengeCalendar, DayOfYearIsZeroBased) {
  EXPECT_EQ(readingDayOf(at(2026, 1, 1, 12), 4).dayOfYear, 0);
  EXPECT_EQ(readingDayOf(at(2026, 3, 1, 12), 4).dayOfYear, 59);
  EXPECT_EQ(readingDayOf(at(2024, 3, 1, 12), 4).dayOfYear, 60);
  EXPECT_EQ(readingDayOf(at(2026, 12, 31, 12), 4).dayOfYear, 364);
  EXPECT_EQ(readingDayOf(at(2024, 12, 31, 12), 4).dayOfYear, 365);
  EXPECT_EQ(readingDayOf(at(2026, 11, 28, 12), 4).dayOfYear, 331);
}

TEST(ReadingChallengeCalendar, RolloverAt0359Vs0400) {
  const ReadingDay before = readingDayOf(at(2026, 3, 10, 3, 59), 4);
  const ReadingDay after = readingDayOf(at(2026, 3, 10, 4, 0), 4);
  EXPECT_EQ(before.year, 2026);
  EXPECT_EQ(before.dayOfYear, 67);  // 9 March
  EXPECT_EQ(after.dayOfYear, 68);   // 10 March
}

TEST(ReadingChallengeCalendar, NewYearRolloverBelongsToPreviousYear) {
  const ReadingDay d = readingDayOf(at(2027, 1, 1, 3, 59), 4);
  EXPECT_EQ(d.year, 2026);
  EXPECT_EQ(d.dayOfYear, 364);
  const ReadingDay leap = readingDayOf(at(2025, 1, 1, 0, 30), 4);
  EXPECT_EQ(leap.year, 2024);
  EXPECT_EQ(leap.dayOfYear, 365);
  const ReadingDay first = readingDayOf(at(2027, 1, 1, 4, 0), 4);
  EXPECT_EQ(first.year, 2027);
  EXPECT_EQ(first.dayOfYear, 0);
}

TEST(ReadingChallengeCalendar, MarchFirstEarlyMorningInLeapYearIsFeb29) {
  const ReadingDay d = readingDayOf(at(2024, 3, 1, 1), 4);
  EXPECT_EQ(d.dayOfYear, 59);  // 29 February
}

TEST(ReadingChallengeCalendar, RolloverHourZeroMeansMidnight) {
  EXPECT_EQ(readingDayOf(at(2026, 1, 2, 0, 0), 0).dayOfYear, 1);
}

// --- State ------------------------------------------------------------------

TEST(ReadingChallengeState, AddWordsStartsYearWhenInactive) {
  YearState s;
  EXPECT_FALSE(s.active());
  addWords(s, rd(2026, 331), 1234);
  EXPECT_TRUE(s.active());
  EXPECT_EQ(s.year, 2026);
  EXPECT_EQ(s.startDayOfYear, 331);
  EXPECT_EQ(s.wordsByDay[331], 1234u);
}

TEST(ReadingChallengeState, AddWordsIgnoresDaysBeforeStartAndEarlierYears) {
  YearState s;
  startYear(s, rd(2026, 100));
  addWords(s, rd(2026, 99), 500);
  addWords(s, rd(2025, 200), 500);
  EXPECT_EQ(s.wordsByDay[99], 0u);
  EXPECT_EQ(s.wordsByDay[200], 0u);
  EXPECT_EQ(s.year, 2026);
}

TEST(ReadingChallengeState, AddWordsSaturates) {
  YearState s = yearWith({});
  addWords(s, rd(2026, 0), std::numeric_limits<uint32_t>::max());
  addWords(s, rd(2026, 0), 10);
  addWords(s, rd(2026, 1), std::numeric_limits<uint32_t>::max());
  EXPECT_EQ(s.wordsByDay[0], std::numeric_limits<uint32_t>::max());
  const Summary sum = summarize(s, kConfig, janNoon(1));
  EXPECT_EQ(sum.yearWords, std::numeric_limits<uint32_t>::max());
  EXPECT_EQ(sum.balanceBeforeTodayWords, static_cast<int32_t>(C));
}

TEST(ReadingChallengeState, YearReviewAndLaterYearRestart) {
  YearState s = yearWith({T, T});
  EXPECT_FALSE(needsYearReview(s, rd(2026, 364)));
  EXPECT_TRUE(needsYearReview(s, rd(2027, 0)));
  EXPECT_FALSE(needsYearReview(YearState{}, rd(2027, 0)));

  addWords(s, rd(2027, 3), 700);
  EXPECT_EQ(s.year, 2027);
  EXPECT_EQ(s.startDayOfYear, 0);
  EXPECT_EQ(s.wordsByDay[0], 0u);
  EXPECT_EQ(s.wordsByDay[3], 700u);
}

TEST(ReadingChallengeState, SummaryForOtherYearOrInactiveIsZero) {
  const YearState s = yearWith({T, T, T});
  for (const Summary& sum : {summarize(s, kConfig, at(2027, 1, 5, 12)), summarize(YearState{}, kConfig, janNoon(2))}) {
    EXPECT_EQ(sum.todayStatus, DayStatus::Pending);
    EXPECT_EQ(sum.mood, Mood::Waiting);
    EXPECT_EQ(sum.escalation, Escalation::Calm);
    EXPECT_EQ(sum.yearWords, 0u);
    EXPECT_EQ(sum.streak, 0);
    EXPECT_EQ(sum.daysElapsed, 0);
  }
}

// --- Balance and day status --------------------------------------------------

TEST(ReadingChallengeBalance, CapsAtFortyPages) {
  const YearState s = yearWith({3 * T, 3 * T, 3 * T, 3 * T, 3 * T});
  const Summary sum = summarize(s, kConfig, janNoon(4));
  EXPECT_EQ(sum.balanceBeforeTodayWords, static_cast<int32_t>(C));
  EXPECT_EQ(toPages(sum.balanceBeforeTodayWords, kConfig), 40);
  EXPECT_EQ(sum.balanceNowWords, static_cast<int32_t>(C));
  // Words beyond the cap still count in stats.
  EXPECT_EQ(sum.yearWords, 15 * T);
  EXPECT_EQ(sum.mood, Mood::Thriving);
}

TEST(ReadingChallengeBalance, CapIsAppliedPerDayNotAtTheEnd) {
  // Day 0: +3T capped to 2T; day 1: 0 words -> T (not 2T).
  const YearState s = yearWith({4 * T, 0});
  EXPECT_EQ(summarize(s, kConfig, janNoon(2)).balanceBeforeTodayWords, static_cast<int32_t>(T));
}

TEST(ReadingChallengeBalance, CoveredAndMissedDays) {
  const YearState s = yearWith({2 * T, 0, 0, T / 2});
  EXPECT_EQ(statusOfDay(s, kConfig, 0), DayStatus::Done);
  EXPECT_EQ(statusOfDay(s, kConfig, 1), DayStatus::Covered);  // balance T -> 0
  EXPECT_EQ(statusOfDay(s, kConfig, 2), DayStatus::Missed);   // balance 0 -> -T
  EXPECT_EQ(statusOfDay(s, kConfig, 3), DayStatus::Missed);
  const Summary sum = summarize(s, kConfig, janNoon(4));
  EXPECT_EQ(sum.balanceBeforeTodayWords, -static_cast<int32_t>(T + T / 2));
}

TEST(ReadingChallengeBalance, StatusOfDayOutsideChallengeIsPending) {
  YearState s;
  startYear(s, rd(2026, 10));
  addWords(s, rd(2026, 10), T);
  EXPECT_EQ(statusOfDay(s, kConfig, 9), DayStatus::Pending);
  EXPECT_EQ(statusOfDay(s, kConfig, 365), DayStatus::Pending);
  EXPECT_EQ(statusOfDay(s, kConfig, 10), DayStatus::Done);
  EXPECT_EQ(statusOfDay(YearState{}, kConfig, 0), DayStatus::Pending);
}

TEST(ReadingChallengeBalance, TodayCoveredByCredit) {
  const YearState s = yearWith({2 * T});
  const Summary sum = summarize(s, kConfig, janNoon(1));
  EXPECT_EQ(sum.balanceBeforeTodayWords, static_cast<int32_t>(T));
  EXPECT_TRUE(sum.todayCoveredByCredit);
  EXPECT_EQ(sum.todayStatus, DayStatus::Covered);
  EXPECT_EQ(sum.balanceNowWords, 0);
  EXPECT_EQ(sum.todayRemainingWords, T);  // reading to hit target ignores credit
  EXPECT_EQ(sum.mood, Mood::Happy);
  EXPECT_EQ(sum.escalation, Escalation::Calm);
}

TEST(ReadingChallengeBalance, TodayCoveredByPartialReadingPlusCredit) {
  YearState s = yearWith({T + T / 2});
  addWords(s, rd(2026, 1), T / 2);
  const Summary sum = summarize(s, kConfig, janNoon(1, 22));
  EXPECT_FALSE(sum.todayCoveredByCredit);
  EXPECT_EQ(sum.todayStatus, DayStatus::Covered);
  EXPECT_EQ(sum.balanceNowWords, 0);
  EXPECT_EQ(sum.todayRemainingWords, T / 2);
  EXPECT_EQ(sum.escalation, Escalation::Calm);  // not Pending, so no escalation
  EXPECT_EQ(sum.mood, Mood::Happy);
}

TEST(ReadingChallengeBalance, TodayPendingWhenNotCovered) {
  YearState s = yearWith({T});
  addWords(s, rd(2026, 1), T - 1);
  const Summary sum = summarize(s, kConfig, janNoon(1));
  EXPECT_EQ(sum.todayStatus, DayStatus::Pending);
  EXPECT_EQ(sum.balanceNowWords, -1);
  EXPECT_EQ(sum.todayRemainingWords, 1u);
  EXPECT_EQ(toPagesCeil(sum.todayRemainingWords, kConfig), 1u);
}

// --- Streak -----------------------------------------------------------------

TEST(ReadingChallengeStreak, CountsDoneAndCoveredDaysPlusToday) {
  YearState s = yearWith({2 * T, 0, T});                   // Done, Covered, Done
  EXPECT_EQ(summarize(s, kConfig, janNoon(3)).streak, 3);  // today pending: not counted, not broken
  addWords(s, rd(2026, 3), T);
  const Summary sum = summarize(s, kConfig, janNoon(3));
  EXPECT_EQ(sum.streak, 4);
  EXPECT_EQ(sum.bestStreak, 4);
}

TEST(ReadingChallengeStreak, MissedDayBreaksStreakAndCatchUpDoesNotRestoreIt) {
  // Done, Done, Missed, catch-up Done (balance back to 0).
  const YearState s = yearWith({T, T, 0, 2 * T});
  EXPECT_EQ(statusOfDay(s, kConfig, 2), DayStatus::Missed);
  const Summary sum = summarize(s, kConfig, janNoon(4));
  EXPECT_EQ(sum.balanceBeforeTodayWords, 0);
  EXPECT_EQ(sum.streak, 1);
  EXPECT_EQ(sum.bestStreak, 2);
  EXPECT_EQ(sum.todayStatus, DayStatus::Pending);
  EXPECT_EQ(sum.mood, Mood::Waiting);
}

TEST(ReadingChallengeStreak, ReadingTargetWhileBehindCountsAsDone) {
  const YearState s = yearWith({0, T, T});
  EXPECT_EQ(statusOfDay(s, kConfig, 0), DayStatus::Missed);
  EXPECT_EQ(statusOfDay(s, kConfig, 1), DayStatus::Done);
  EXPECT_EQ(statusOfDay(s, kConfig, 2), DayStatus::Done);
  const Summary sum = summarize(s, kConfig, janNoon(3));
  EXPECT_EQ(sum.balanceBeforeTodayWords, -static_cast<int32_t>(T));
  EXPECT_EQ(sum.streak, 2);
  EXPECT_EQ(sum.mood, Mood::Sad);
}

TEST(ReadingChallengeStreak, BestStreakIncludesEarlierRun) {
  const YearState s = yearWith({T, T, T, T, 0, T});
  const Summary sum = summarize(s, kConfig, janNoon(6));
  EXPECT_EQ(sum.streak, 1);
  EXPECT_EQ(sum.bestStreak, 4);
}

TEST(ReadingChallengeStreak, StopsAtStartDay) {
  YearState s;
  startYear(s, rd(2026, 5));
  addWords(s, rd(2026, 5), T);
  addWords(s, rd(2026, 6), T);
  const Summary sum = summarize(s, kConfig, janNoon(6));
  EXPECT_EQ(sum.streak, 2);
  EXPECT_EQ(sum.daysElapsed, 2);
}

// --- Year -------------------------------------------------------------------

TEST(ReadingChallengeYear, FullYearTarget) {
  const YearState s = yearWith({});
  EXPECT_EQ(summarize(s, kConfig, janNoon(0)).yearTargetWords, 365 * T);
  EXPECT_EQ(toPages(static_cast<int32_t>(365 * T), kConfig), 7300);
  YearState leap;
  startYear(leap, rd(2024, 0));
  const Summary sum = summarize(leap, kConfig, at(2024, 12, 31, 12));
  EXPECT_EQ(sum.yearTargetWords, 366 * T);
  EXPECT_EQ(sum.daysElapsed, 366);
}

TEST(ReadingChallengeYear, ProratedStartOnNov28) {
  YearState s;
  addWords(s, readingDayOf(at(2026, 11, 28, 20), kConfig.rolloverHour), 3 * T);
  EXPECT_EQ(s.startDayOfYear, 331);
  Summary sum = summarize(s, kConfig, at(2026, 11, 28, 21));
  EXPECT_EQ(sum.yearTargetWords, 34 * T);
  EXPECT_EQ(sum.daysElapsed, 1);
  EXPECT_EQ(sum.forecastYearWords, 34 * 3 * T);

  // Next day, nothing read yet: forecast 3T * 34 / 2.
  sum = summarize(s, kConfig, at(2026, 11, 29, 9));
  EXPECT_EQ(sum.daysElapsed, 2);
  EXPECT_EQ(sum.forecastYearWords, 51 * T);
  EXPECT_EQ(sum.balanceBeforeTodayWords, static_cast<int32_t>(C));
}

TEST(ReadingChallengeYear, Forecast) {
  const YearState s = yearWith({T, T, T, T, T, T, T, T, T, T});
  const Summary sum = summarize(s, kConfig, janNoon(9));
  EXPECT_EQ(sum.yearWords, 10 * T);
  EXPECT_EQ(sum.daysElapsed, 10);
  EXPECT_EQ(sum.forecastYearWords, 365 * T);
}

TEST(ReadingChallengeYear, LateNightReadingCountsForEvening) {
  YearState s = yearWith({});
  addWords(s, readingDayOf(at(2026, 1, 2, 2, 30), kConfig.rolloverHour), T);
  EXPECT_EQ(s.wordsByDay[0], T);
  EXPECT_EQ(summarize(s, kConfig, at(2026, 1, 2, 3, 59)).todayStatus, DayStatus::Done);
  EXPECT_EQ(summarize(s, kConfig, at(2026, 1, 2, 4, 0)).todayStatus, DayStatus::Pending);
}

// --- Mood and escalation ------------------------------------------------------

TEST(ReadingChallengeMood, DoneMoods) {
  EXPECT_EQ(summarize(yearWith({T}), kConfig, janNoon(0)).mood, Mood::Happy);
  EXPECT_EQ(summarize(yearWith({2 * T, T}), kConfig, janNoon(1)).mood, Mood::Thriving);
  EXPECT_EQ(summarize(yearWith({2 * T}), kConfig, janNoon(0)).mood, Mood::Thriving);
}

TEST(ReadingChallengeMood, PendingMoodsFollowEscalation) {
  const YearState s = yearWith({T});
  Summary sum = summarize(s, kConfig, janNoon(1, 10));
  EXPECT_EQ(sum.escalation, Escalation::Calm);
  EXPECT_EQ(sum.mood, Mood::Waiting);
  sum = summarize(s, kConfig, janNoon(1, 18));
  EXPECT_EQ(sum.escalation, Escalation::Tired);
  EXPECT_EQ(sum.mood, Mood::Tired);
  sum = summarize(s, kConfig, janNoon(1, 22));
  EXPECT_EQ(sum.escalation, Escalation::Urgent);
  EXPECT_EQ(sum.mood, Mood::Tired);
  sum = summarize(s, kConfig, at(2026, 1, 3, 1));  // still Reading Day 1
  EXPECT_EQ(sum.escalation, Escalation::Urgent);
  EXPECT_EQ(sum.daysElapsed, 2);
}

TEST(ReadingChallengeEscalation, DefaultPhases) {
  EXPECT_EQ(escalationAt(kConfig, 4), Escalation::Calm);
  EXPECT_EQ(escalationAt(kConfig, 16), Escalation::Calm);
  EXPECT_EQ(escalationAt(kConfig, 17), Escalation::Tired);
  EXPECT_EQ(escalationAt(kConfig, 20), Escalation::Tired);
  EXPECT_EQ(escalationAt(kConfig, 21), Escalation::Urgent);
  EXPECT_EQ(escalationAt(kConfig, 0), Escalation::Urgent);
  EXPECT_EQ(escalationAt(kConfig, 3), Escalation::Urgent);
}

TEST(ReadingChallengeEscalation, WrapsAroundMidnight) {
  Config c;
  c.rolloverHour = 6;
  c.tiredHour = 23;
  c.urgentHour = 2;
  EXPECT_EQ(escalationAt(c, 6), Escalation::Calm);
  EXPECT_EQ(escalationAt(c, 22), Escalation::Calm);
  EXPECT_EQ(escalationAt(c, 23), Escalation::Tired);
  EXPECT_EQ(escalationAt(c, 0), Escalation::Tired);
  EXPECT_EQ(escalationAt(c, 1), Escalation::Tired);
  EXPECT_EQ(escalationAt(c, 2), Escalation::Urgent);
  EXPECT_EQ(escalationAt(c, 5), Escalation::Urgent);
}

// --- Live Lock Screen timing --------------------------------------------------

TEST(ReadingChallengeWake, PendingWakesAtEscalationBoundaries) {
  const YearState s = yearWith({T});
  EXPECT_EQ(minutesUntilNextChange(s, kConfig, janNoon(1, 10, 30)), 390u);  // -> 17:00
  EXPECT_EQ(minutesUntilNextChange(s, kConfig, janNoon(1, 4, 0)), 780u);    // -> 17:00
  EXPECT_EQ(minutesUntilNextChange(s, kConfig, janNoon(1, 18, 15)), 165u);  // -> 21:00
  EXPECT_EQ(minutesUntilNextChange(s, kConfig, janNoon(1, 22, 0)), 360u);   // -> 04:00
  EXPECT_EQ(minutesUntilNextChange(s, kConfig, at(2026, 1, 3, 2, 0)), 120u);
  EXPECT_EQ(minutesUntilNextChange(s, kConfig, at(2026, 1, 3, 3, 59)), 1u);
}

TEST(ReadingChallengeWake, DoneWakesOnlyAtRollover) {
  const YearState s = yearWith({T, T});
  EXPECT_EQ(minutesUntilNextChange(s, kConfig, janNoon(1, 10, 30)), 1050u);
  EXPECT_EQ(minutesUntilNextChange(s, kConfig, janNoon(1, 4, 0)), 1440u);
  EXPECT_EQ(minutesUntilNextChange(s, kConfig, at(2026, 1, 3, 3, 59)), 1u);
}

TEST(ReadingChallengeWake, InactiveStateIsSafe) {
  EXPECT_EQ(minutesUntilNextChange(YearState{}, kConfig, janNoon(0, 10, 30)), 390u);
}

// --- Suggested Stop -----------------------------------------------------------

TEST(ReadingChallengeSuggestedStop, Cases) {
  SuggestedStop st = suggestedStop(0, 1000);
  EXPECT_EQ(st.words, 0u);
  EXPECT_FALSE(st.isChapterEnd);

  st = suggestedStop(1000, 1500);  // exactly 1.5x
  EXPECT_EQ(st.words, 1500u);
  EXPECT_TRUE(st.isChapterEnd);

  st = suggestedStop(1000, 1000);
  EXPECT_EQ(st.words, 1000u);
  EXPECT_TRUE(st.isChapterEnd);

  st = suggestedStop(1000, 1501);  // too far
  EXPECT_EQ(st.words, 1000u);
  EXPECT_FALSE(st.isChapterEnd);

  st = suggestedStop(1000, 400);  // chapter ends before target
  EXPECT_EQ(st.words, 1000u);
  EXPECT_FALSE(st.isChapterEnd);

  st = suggestedStop(std::numeric_limits<uint32_t>::max(), std::numeric_limits<uint32_t>::max());
  EXPECT_TRUE(st.isChapterEnd);
}

// --- Display helpers ----------------------------------------------------------

TEST(ReadingChallengeDisplay, ToPagesRounding) {
  EXPECT_EQ(toPages(0, kConfig), 0);
  EXPECT_EQ(toPages(124, kConfig), 0);
  EXPECT_EQ(toPages(125, kConfig), 1);
  EXPECT_EQ(toPages(-124, kConfig), 0);
  EXPECT_EQ(toPages(-125, kConfig), -1);
  EXPECT_EQ(toPages(-5000, kConfig), -20);
  EXPECT_EQ(toPagesCeil(0, kConfig), 0u);
  EXPECT_EQ(toPagesCeil(1, kConfig), 1u);
  EXPECT_EQ(toPagesCeil(250, kConfig), 1u);
  EXPECT_EQ(toPagesCeil(251, kConfig), 2u);
}

// --- Settings history (ADR 0003) -----------------------------------------------

namespace {
Config withPages(uint16_t target, uint16_t cap = 40, uint16_t wordsPerPage = 250) {
  Config c;
  c.dailyTargetPages = target;
  c.creditCapPages = cap;
  c.wordsPerPage = wordsPerPage;
  return c;
}

// Records kConfig from the start, then `next` from `changeDay` on.
YearState withChange(std::initializer_list<uint32_t> words, int changeDay, const Config& next) {
  YearState s = yearWith(words);
  EXPECT_TRUE(applySettings(s, kConfig, rd(2026, 0)));
  EXPECT_TRUE(applySettings(s, next, rd(2026, changeDay)));
  return s;
}
}  // namespace

TEST(ReadingChallengeSettings, NoHistoryUsesCurrentConfig) {
  const YearState s = yearWith({T});
  const Config c30 = withPages(30, 50, 300);
  const Config got = configForDay(s, c30, 0);
  EXPECT_EQ(got.dailyTargetPages, 30);
  EXPECT_EQ(got.creditCapPages, 50);
  EXPECT_EQ(got.wordsPerPage, 300);
}

TEST(ReadingChallengeSettings, ConfigForDayPicksPeriodButHoursFromCurrent) {
  Config c30 = withPages(30);
  c30.rolloverHour = 6;
  c30.tiredHour = 19;
  const YearState s = withChange({}, 10, c30);
  Config current = c30;
  current.rolloverHour = 3;
  EXPECT_EQ(configForDay(s, current, 9).dailyTargetPages, 20);
  EXPECT_EQ(configForDay(s, current, 10).dailyTargetPages, 30);
  EXPECT_EQ(configForDay(s, current, 200).dailyTargetPages, 30);
  EXPECT_EQ(configForDay(s, current, 9).rolloverHour, 3);
  EXPECT_EQ(configForDay(s, current, 9).tiredHour, 19);
}

TEST(ReadingChallengeSettings, ConfigForDayBeforeFirstPeriodUsesCurrent) {
  YearState s;
  startYear(s, rd(2026, 50));
  ASSERT_TRUE(applySettings(s, kConfig, rd(2026, 60)));
  EXPECT_EQ(s.periods[0].fromDay, 50);  // first record covers the past from the start
  const Config c30 = withPages(30);
  EXPECT_EQ(configForDay(s, c30, 49).dailyTargetPages, 30);
  EXPECT_EQ(configForDay(s, c30, 50).dailyTargetPages, 20);
}

TEST(ReadingChallengeSettings, TargetRaiseKeepsPastDaysDone) {
  const uint32_t p25 = 25 * 250;
  const Config c30 = withPages(30);
  const YearState s = withChange({p25, p25}, 2, c30);
  EXPECT_EQ(statusOfDay(s, c30, 0), DayStatus::Done);
  EXPECT_EQ(statusOfDay(s, c30, 1), DayStatus::Done);

  const Summary sum = summarize(s, c30, janNoon(2));
  EXPECT_EQ(sum.todayTargetWords, 30u * 250);
  EXPECT_EQ(sum.todayCapWords, 40u * 250);
  EXPECT_EQ(sum.todayRemainingWords, 30u * 250);
  EXPECT_EQ(sum.balanceBeforeTodayWords, static_cast<int32_t>(2 * (p25 - T)));
  EXPECT_EQ(sum.streak, 2);
  EXPECT_EQ(sum.yearTargetWords, 2 * T + 363u * 30 * 250);

  // Without history the new target repaints the past.
  const YearState plain = yearWith({p25, p25});
  EXPECT_EQ(statusOfDay(plain, c30, 0), DayStatus::Missed);
}

TEST(ReadingChallengeSettings, TodayNeedsNewTargetAfterRaise) {
  const Config c30 = withPages(30);
  YearState s = withChange({T}, 1, c30);
  addWords(s, rd(2026, 1), T);  // 20 pages: enough yesterday, not today
  const Summary sum = summarize(s, c30, janNoon(1, 18));
  EXPECT_EQ(sum.todayStatus, DayStatus::Pending);
  EXPECT_EQ(sum.todayRemainingWords, 10u * 250);
  EXPECT_EQ(sum.escalation, Escalation::Tired);
  EXPECT_EQ(minutesUntilNextChange(s, c30, janNoon(1, 18, 0)), 180u);  // -> 21:00
}

TEST(ReadingChallengeSettings, CapChangeAppliesFromItsDay) {
  const Config smallCap = withPages(20, 10);  // cap 2500 words
  const YearState s = withChange({3 * T, 0, 2 * T}, 1, smallCap);
  EXPECT_EQ(statusOfDay(s, smallCap, 0), DayStatus::Refilled);  // balance at the old cap
  EXPECT_EQ(statusOfDay(s, smallCap, 1), DayStatus::Covered);   // 10000 - 5000, clipped to 2500
  EXPECT_EQ(statusOfDay(s, smallCap, 2), DayStatus::Done);  // credit was already full: nothing refilled
  const Summary sum = summarize(s, smallCap, janNoon(3));
  EXPECT_EQ(sum.balanceBeforeTodayWords, 2500);
  EXPECT_EQ(sum.todayCapWords, 2500u);
  EXPECT_FALSE(sum.todayCoveredByCredit);
}

TEST(ReadingChallengeSettings, WordsPerPageChangeAppliesFromItsDay) {
  const Config c300 = withPages(20, 40, 300);  // target 6000 words
  const YearState s = withChange({T, 5500}, 1, c300);
  EXPECT_EQ(statusOfDay(s, c300, 0), DayStatus::Done);
  EXPECT_EQ(statusOfDay(s, c300, 1), DayStatus::Missed);
  const Summary sum = summarize(s, c300, janNoon(2));
  EXPECT_EQ(sum.balanceBeforeTodayWords, -500);
  EXPECT_EQ(sum.todayTargetWords, 6000u);
  EXPECT_EQ(sum.todayCapWords, 12000u);
  EXPECT_EQ(sum.yearTargetWords, T + 364u * 6000);
}

TEST(ReadingChallengeSettings, YearTargetSumsEachPeriod) {
  YearState s;
  startYear(s, rd(2026, 300));
  ASSERT_TRUE(applySettings(s, kConfig, rd(2026, 300)));
  ASSERT_TRUE(applySettings(s, withPages(10), rd(2026, 310)));
  const Config c40 = withPages(40);
  ASSERT_TRUE(applySettings(s, c40, rd(2026, 320)));
  const Summary sum = summarize(s, c40, at(2026, 11, 20, 12));  // day 323
  EXPECT_EQ(sum.yearTargetWords, 10 * T + 10u * 2500 + 45u * 10000);
}

TEST(ReadingChallengeSettings, ApplySettingsIgnoresInactiveAndOtherYear) {
  YearState none;
  EXPECT_FALSE(applySettings(none, kConfig, rd(2026, 0)));
  EXPECT_EQ(none.periodCount, 0);
  YearState s = yearWith({});
  EXPECT_FALSE(applySettings(s, kConfig, rd(2027, 0)));
  EXPECT_FALSE(applySettings(s, kConfig, rd(2025, 0)));
  EXPECT_EQ(s.periodCount, 0);
}

TEST(ReadingChallengeSettings, ApplySettingsIsIdempotent) {
  YearState s;
  startYear(s, rd(2026, 5));
  EXPECT_TRUE(applySettings(s, kConfig, rd(2026, 8)));
  EXPECT_EQ(s.periodCount, 1);
  EXPECT_EQ(s.periods[0].fromDay, 5);
  EXPECT_FALSE(applySettings(s, kConfig, rd(2026, 8)));
  EXPECT_FALSE(applySettings(s, kConfig, rd(2026, 9)));
  Config hoursOnly = kConfig;
  hoursOnly.tiredHour = 18;
  EXPECT_FALSE(applySettings(s, hoursOnly, rd(2026, 9)));  // hours are not history
  EXPECT_EQ(s.periodCount, 1);
}

TEST(ReadingChallengeSettings, SameDayChangeOverwritesLastPeriod) {
  YearState s = yearWith({});
  ASSERT_TRUE(applySettings(s, kConfig, rd(2026, 0)));
  ASSERT_TRUE(applySettings(s, withPages(30), rd(2026, 5)));
  ASSERT_EQ(s.periodCount, 2);
  EXPECT_TRUE(applySettings(s, withPages(25), rd(2026, 5)));
  ASSERT_EQ(s.periodCount, 2);
  EXPECT_EQ(s.periods[1].fromDay, 5);
  EXPECT_EQ(s.periods[1].dailyTargetPages, 25);
  // Changing back the same day removes the now-redundant period.
  EXPECT_TRUE(applySettings(s, kConfig, rd(2026, 5)));
  EXPECT_EQ(s.periodCount, 1);
  EXPECT_EQ(configForDay(s, withPages(99), 5).dailyTargetPages, 20);
}

TEST(ReadingChallengeSettings, FullHistoryMergesOldestPeriods) {
  YearState s = yearWith({});
  ASSERT_TRUE(applySettings(s, kConfig, rd(2026, 0)));
  for (int d = 1; d < MAX_SETTINGS_PERIODS; d++) ASSERT_TRUE(applySettings(s, withPages(20 + d), rd(2026, d)));
  ASSERT_EQ(s.periodCount, MAX_SETTINGS_PERIODS);

  const Config last = withPages(99);
  EXPECT_TRUE(applySettings(s, last, rd(2026, 40)));
  ASSERT_EQ(s.periodCount, MAX_SETTINGS_PERIODS);
  EXPECT_EQ(s.periods[0].fromDay, 0);
  EXPECT_EQ(s.periods[0].dailyTargetPages, 21);  // day 0 now uses the second period's values
  EXPECT_EQ(s.periods[1].fromDay, 2);
  EXPECT_EQ(s.periods[MAX_SETTINGS_PERIODS - 1].fromDay, 40);
  EXPECT_EQ(configForDay(s, last, 39).dailyTargetPages, 20 + MAX_SETTINGS_PERIODS - 1);
  EXPECT_EQ(configForDay(s, last, 40).dailyTargetPages, 99);
  for (int i = 1; i < s.periodCount; i++) EXPECT_LT(s.periods[i - 1].fromDay, s.periods[i].fromDay);
}

// --- Refilled ------------------------------------------------------------------

TEST(ReadingChallengeRefilled, ExtraPagesReachingCap) {
  const YearState s = yearWith({3 * T, T, T + 1, 2 * T, T + T / 2});
  EXPECT_EQ(statusOfDay(s, kConfig, 0), DayStatus::Refilled);  // 0 -> cap
  EXPECT_EQ(statusOfDay(s, kConfig, 1), DayStatus::Done);      // exactly target, balance stays at cap
  EXPECT_EQ(statusOfDay(s, kConfig, 2), DayStatus::Done);  // extra while already at cap: nothing refilled
  EXPECT_EQ(statusOfDay(s, kConfig, 3), DayStatus::Done);
  EXPECT_EQ(statusOfDay(yearWith({3 * T, 0, 2 * T}), kConfig, 2), DayStatus::Refilled);  // used credit, then refilled
  EXPECT_EQ(statusOfDay(yearWith({T + T / 2}), kConfig, 0), DayStatus::Done);  // extra, but below cap
}

TEST(ReadingChallengeRefilled, ZeroCapIsNeverRefilled) {
  const Config noCap = withPages(20, 0);
  EXPECT_EQ(statusOfDay(yearWith({2 * T}), noCap, 0), DayStatus::Done);
}

TEST(ReadingChallengeRefilled, TodayRefilledCountsAsDone) {
  const YearState s = yearWith({2 * T, 2 * T});
  const Summary sum = summarize(s, kConfig, janNoon(1, 22));
  EXPECT_EQ(sum.todayStatus, DayStatus::Refilled);
  EXPECT_EQ(sum.balanceNowWords, static_cast<int32_t>(C));
  EXPECT_EQ(sum.streak, 2);
  EXPECT_EQ(sum.mood, Mood::Thriving);
  EXPECT_EQ(sum.escalation, Escalation::Calm);
  EXPECT_EQ(sum.todayRemainingWords, 0u);
  EXPECT_EQ(minutesUntilNextChange(s, kConfig, janNoon(1, 10, 30)), 1050u);  // rollover only
}

TEST(ReadingChallengeRefilled, StreakCountsRefilledDays) {
  const YearState s = yearWith({3 * T, 3 * T, 0, 3 * T});
  EXPECT_EQ(statusOfDay(s, kConfig, 2), DayStatus::Covered);
  EXPECT_EQ(summarize(s, kConfig, janNoon(4)).streak, 5);  // today Covered by the full Balance
}

// --- dayStatuses ---------------------------------------------------------------

namespace {
void expectGridMatches(const YearState& s, const Config& c, const LocalTime& now) {
  DayStatus grid[MAX_DAYS];
  dayStatuses(s, c, now, grid);
  const ReadingDay today = readingDayOf(now, c.rolloverHour);
  for (int d = 0; d < MAX_DAYS; d++) {
    if (d < s.startDayOfYear || d > today.dayOfYear || d >= daysInYear(s.year)) {
      EXPECT_EQ(grid[d], DayStatus::Pending) << "day " << d;
    } else if (d < today.dayOfYear) {
      EXPECT_EQ(grid[d], statusOfDay(s, c, static_cast<int16_t>(d))) << "day " << d;
    } else {
      EXPECT_EQ(grid[d], summarize(s, c, now).todayStatus) << "today";
    }
  }
}
}  // namespace

TEST(ReadingChallengeGrid, MatchesStatusOfDayEveryDay) {
  YearState s;
  startYear(s, rd(2026, 3));
  ASSERT_TRUE(applySettings(s, kConfig, rd(2026, 3)));
  const uint32_t pattern[] = {0, T, 3 * T, T / 2, 2 * T, 0, 0, T + 1, 4 * T, 7000};
  for (int d = 3; d < 40; d++) addWords(s, rd(2026, d), pattern[d % 10]);
  ASSERT_TRUE(applySettings(s, withPages(25, 30), rd(2026, 12)));
  const Config current = withPages(15, 45, 300);
  ASSERT_TRUE(applySettings(s, current, rd(2026, 25)));

  expectGridMatches(s, current, janNoon(30));
  expectGridMatches(s, current, janNoon(39));  // today with words
  expectGridMatches(s, current, janNoon(3));   // first day
  expectGridMatches(yearWith({T, 0, 0, 3 * T}), kConfig, janNoon(4));
}

TEST(ReadingChallengeGrid, TodayMatchesSummaryStatus) {
  YearState s = yearWith({2 * T});
  addWords(s, rd(2026, 1), 2 * T);
  DayStatus grid[MAX_DAYS];
  dayStatuses(s, kConfig, janNoon(1), grid);
  EXPECT_EQ(grid[1], DayStatus::Refilled);
  dayStatuses(yearWith({T}), kConfig, janNoon(1), grid);
  EXPECT_EQ(grid[0], DayStatus::Done);
  EXPECT_EQ(grid[1], DayStatus::Pending);
}

TEST(ReadingChallengeGrid, AllPendingOutsideChallenge) {
  DayStatus grid[MAX_DAYS];
  const YearState s = yearWith({T, T});
  for (const LocalTime& now : {at(2027, 1, 5, 12), at(2025, 6, 1, 12)}) {
    dayStatuses(s, kConfig, now, grid);
    for (int d = 0; d < MAX_DAYS; d++) EXPECT_EQ(grid[d], DayStatus::Pending);
  }
  dayStatuses(YearState{}, kConfig, janNoon(2), grid);
  for (int d = 0; d < MAX_DAYS; d++) EXPECT_EQ(grid[d], DayStatus::Pending);
}
