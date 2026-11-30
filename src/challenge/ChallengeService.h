#pragma once

// Device side of the Reading Challenge: owns the persisted YearState, maps the
// system clock to Reading Days, and credits Read Pages from the EPUB reader.
// Domain rules live in lib/ReadingChallenge (host-tested); this file only does
// time, storage and settings.

#include <ChallengeCore.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace challenge {

// One Screen Page the reader showed, as a creditable unit.
struct PageInfo {
  uint16_t spineIndex = 0;
  uint32_t textOffset = 0;  // visible-codepoint offset of the page start in its chapter
  uint16_t words = 0;
  uint32_t chapterRemainingWords = 0;  // estimate of words after this page in its chapter
  bool valid = false;
};

// What the lock screen needs about the book being read.
struct ReadingContext {
  char title[64] = {};
  uint32_t chapterRemainingWords = 0;
};

bool enabled();
Config config();

// Local wall-clock time. `live` is false when the clock may lag (X4 after a
// power-off without a time sync since). Returns false when there is no usable
// time at all (never synced).
bool localNow(LocalTime& out, bool& live);

// Loaded on first use; starts a Challenge Year on the first day with a clock.
const YearState& state();

// Credit a page the reader left with a forward turn after `dwellSeconds`.
// Only pages past the book's high-water mark earn Read Pages.
void creditPage(const std::string& bookPath, const char* title, const PageInfo& page, uint32_t dwellSeconds);

// Mark a book finished once (counts toward Books Finished).
void markBookFinished(const std::string& bookPath);

// Remember what the lock screen should suggest for the open book.
void setReadingContext(const char* title, uint32_t chapterRemainingWords);
const ReadingContext& readingContext();

// Summary for "now"; `live` mirrors localNow. Returns false without a clock.
bool summaryNow(Summary& out, LocalTime& now, bool& live);

// Reading Strip text, e.g. "Today 12/20" or "Today done". False when the
// challenge is off or there is no clock.
bool readingStripText(char* buf, size_t size);

// The time rounded to the nearest half hour ("~19:30"), only while the
// clock is real time. For the reader's status bar.
bool approxClockText(char* buf, size_t size);

// A Challenge Year: the current one, or an archived one (year-YYYY.bin).
bool loadYear(int year, YearState& out);

// Book Timeline: per book, the Reading Days it earned Read Pages on.
struct BookSpan {
  uint32_t key = 0;  // hash of the book path
  int16_t firstDay = 0;
  int16_t lastDay = 0;
  uint32_t words = 0;
  uint16_t days = 0;  // distinct Reading Days with Read Pages
  uint16_t reserved = 0;
  char title[48] = {};
};
constexpr int MAX_BOOK_SPANS = 48;
int loadBookSpans(int year, BookSpan* out, int max);

// Live Lock Screen: wanted when the challenge is on, the lock screen shows it
// and the setting is enabled.
bool liveLockScreenWanted();
// Minutes until the Challenge Screen would next look different (rollover or
// an Escalation step). False when there is no clock to schedule against.
bool nextWakeMinutes(uint32_t& minutes);

// Persist dirty state (cheap when clean). Called on sleep and reader exit.
void flush();

}  // namespace challenge
