#include "ChallengeService.h"

#include <HalClock.h>
#include <HalStorage.h>
#include <Logging.h>
#include <TrustedTime.h>

#include <cstdio>
#include <cstring>
#include <ctime>
#include <functional>
#include <memory>
#include <mutex>
#include <new>

#include "CrossPointSettings.h"

namespace challenge {

namespace {

constexpr const char* DIR = "/.crosspoint/challenge";
constexpr const char* BOOKS_DIR = "/.crosspoint/challenge/books";
constexpr const char* YEAR_PATH = "/.crosspoint/challenge/year.bin";
constexpr const char* YEAR_TMP = "/.crosspoint/challenge/year.tmp";
constexpr const char* CONTEXT_PATH = "/.crosspoint/challenge/context.bin";
constexpr uint32_t MAGIC = 0x48435253;  // "SRCH"
constexpr uint16_t VERSION = 2;       // book marks, context (layout unchanged)
constexpr uint16_t YEAR_VERSION = 3;  // YearState gained settings periods (appended)
constexpr uint32_t MAX_DWELL_SECONDS = 1800;

struct FileHeader {
  uint32_t magic;
  uint16_t version;
  uint16_t size;
};

struct BookMark {
  uint16_t spineIndex = 0;
  uint32_t textOffset = 0;
  uint8_t started = 0;
  uint8_t finished = 0;
};

// The reader (render task) credits pages while the main loop sleeps, syncs or
// shows stats: every public entry point takes this lock (recursive: entry
// points call each other).
std::recursive_mutex serviceLock;

YearState yearState;
ReadingContext context;
bool loaded = false;
bool dirty = false;

bool readBlob(const char* path, void* data, uint16_t size) {
  HalFile file;
  if (!Storage.openFileForRead("CHL", path, file)) return false;
  FileHeader header{};
  // Newer fields are only ever appended, so an older, shorter record is read
  // into the start of `data` and the rest keeps its defaults.
  bool ok = file.read(&header, sizeof(header)) == sizeof(header) && header.magic == MAGIC && header.version >= 2 &&
            header.version <= YEAR_VERSION && header.size <= size && header.size > 0 &&
            file.read(data, header.size) == header.size;
  file.close();
  return ok;
}

bool writeBlob(const char* path, const char* tmpPath, const void* data, uint16_t size,
               const uint16_t version = VERSION) {
  Storage.mkdir(DIR);
  HalFile file;
  if (!Storage.openFileForWrite("CHL", tmpPath, file)) return false;
  const FileHeader header{MAGIC, version, size};
  bool ok = file.write(&header, sizeof(header)) == sizeof(header) &&
            file.write(static_cast<const uint8_t*>(data), size) == size;
  file.flush();
  file.close();
  if (!ok) {
    Storage.remove(tmpPath);
    return false;
  }
  return Storage.replaceFile(tmpPath, path);
}

std::string bookMarkPath(const std::string& bookPath) {
  return std::string(BOOKS_DIR) + "/" + std::to_string(std::hash<std::string>{}(bookPath)) + ".bin";
}

BookMark loadBookMark(const std::string& path) {
  BookMark mark;
  if (!readBlob(path.c_str(), &mark, sizeof(mark))) mark = BookMark{};
  return mark;
}

void saveBookMark(const std::string& path, const BookMark& mark) {
  Storage.mkdir(BOOKS_DIR);
  const std::string tmp = path + ".tmp";
  if (!writeBlob(path.c_str(), tmp.c_str(), &mark, sizeof(mark))) LOG_ERR("CHL", "Failed to save book mark");
}

uint16_t wordsPerPageSetting() {
  static constexpr uint16_t VALUES[] = {200, 250, 300, 350};
  const uint8_t i = SETTINGS.challengeWordsPerPage;
  return VALUES[i < 4 ? i : 1];
}

// Cut a string that was truncated to fit `size` back to a whole UTF-8 character.
void trimUtf8(char* s, const size_t size) {
  size_t len = strlen(s);
  if (len < size - 1) return;
  while (len > 0 && (static_cast<uint8_t>(s[len - 1]) & 0xC0) == 0x80) --len;
  if (len > 0 && (static_cast<uint8_t>(s[len - 1]) & 0xC0) == 0xC0) --len;
  s[len] = '\0';
}

std::string bookSpansPath(const int year) {
  return std::string(DIR) + "/books-" + std::to_string(year) + ".bin";
}

// Book Timeline: one fixed-size record per book per year. The file is small
// (at most MAX_BOOK_SPANS records, ~3 KB), so it's rewritten whole via a temp
// file; the buffer lives only for this call.
void recordBookSpan(const std::string& bookPath, const char* title, const ReadingDay& day, const uint32_t words) {
  std::unique_ptr<BookSpan[]> spans(new (std::nothrow) BookSpan[MAX_BOOK_SPANS]);
  if (!spans) return;
  const int count = loadBookSpans(day.year, spans.get(), MAX_BOOK_SPANS);
  const uint32_t key = static_cast<uint32_t>(std::hash<std::string>{}(bookPath));
  int index = 0;
  while (index < count && spans[index].key != key) ++index;
  if (index == count) {
    if (count == MAX_BOOK_SPANS) return;  // a very busy year: later books aren't charted
    spans[index] = BookSpan{};
    spans[index].key = key;
    spans[index].firstDay = day.dayOfYear;
    spans[index].lastDay = -1;
    strncpy(spans[index].title, title ? title : "", sizeof(spans[index].title) - 1);
    trimUtf8(spans[index].title, sizeof(spans[index].title));
  }
  BookSpan& span = spans[index];
  if (span.lastDay != day.dayOfYear) span.days++;
  span.lastDay = day.dayOfYear;
  span.words += words;
  const int newCount = index == count ? count + 1 : count;

  Storage.mkdir(DIR);
  const std::string path = bookSpansPath(day.year);
  const std::string tmp = path + ".tmp";
  HalFile file;
  if (!Storage.openFileForWrite("CHL", tmp.c_str(), file)) return;
  const size_t bytes = static_cast<size_t>(newCount) * sizeof(BookSpan);
  const bool ok = file.write(reinterpret_cast<const uint8_t*>(spans.get()), bytes) == bytes;
  file.flush();
  file.close();
  if (ok) {
    Storage.replaceFile(tmp.c_str(), path.c_str());
  } else {
    Storage.remove(tmp.c_str());
  }
}

void ensureLoaded() {
  if (loaded) return;
  loaded = true;
  if (!readBlob(YEAR_PATH, &yearState, sizeof(yearState)) && !readBlob(YEAR_TMP, &yearState, sizeof(yearState))) {
    yearState = YearState{};
    // Never overwrite a year we failed to read: keep it aside for recovery.
    if (Storage.exists(YEAR_PATH)) {
      LOG_ERR("CHL", "Unreadable challenge state, moved to year.bad");
      Storage.remove("/.crosspoint/challenge/year.bad");
      Storage.rename(YEAR_PATH, "/.crosspoint/challenge/year.bad");
    }
  }
  if (!readBlob(CONTEXT_PATH, &context, sizeof(context))) context = ReadingContext{};
}

// Starts the first year, or rolls over to a new one (keeping the old for the
// Year Review). Needs a Reading Day, so only runs with a clock.
void ensureYear(const ReadingDay& today, const bool live) {
  // A lagging clock (X4 after a power-off) must not start a year or pick a day.
  if (!live) return;
  if (yearState.unattributedWords > 0 && yearState.active() && !needsYearReview(yearState, today)) {
    addWords(yearState, today, yearState.unattributedWords);
    yearState.unattributedWords = 0;
    dirty = true;
  }
  if (!yearState.active()) {
    const uint32_t pending = yearState.unattributedWords;
    startYear(yearState, today);
    if (pending > 0) addWords(yearState, today, pending);
    applySettings(yearState, config(), today);
    dirty = true;
    LOG_INF("CHL", "Challenge started %d day %d", today.year, today.dayOfYear);
    return;
  }
  if (needsYearReview(yearState, today)) {
    const uint32_t pending = yearState.unattributedWords;
    yearState.unattributedWords = 0;
    char archive[64];
    char archiveTmp[64];
    snprintf(archive, sizeof(archive), "%s/year-%d.bin", DIR, yearState.year);
    snprintf(archiveTmp, sizeof(archiveTmp), "%s/year-%d.tmp", DIR, yearState.year);
    if (!writeBlob(archive, archiveTmp, &yearState, sizeof(yearState), YEAR_VERSION)) {
      // Never drop a year we couldn't archive; retry on the next call.
      yearState.unattributedWords = pending;
      LOG_ERR("CHL", "Year archive failed; rollover postponed");
      return;
    }
    startYear(yearState, ReadingDay{today.year, 0});
    if (pending > 0) addWords(yearState, today, pending);
    dirty = true;
  }
  // ADR 0003: settings changes apply from today on.
  if (applySettings(yearState, config(), today)) dirty = true;
}

}  // namespace

bool enabled() { return SETTINGS.challengeEnabled != 0; }

Config config() {
  Config c;
  c.dailyTargetPages = SETTINGS.challengeDailyPages ? SETTINGS.challengeDailyPages : 20;
  c.wordsPerPage = wordsPerPageSetting();
  c.creditCapPages = static_cast<uint16_t>(c.dailyTargetPages * SETTINGS.challengeCreditCapDays);
  c.rolloverHour = SETTINGS.challengeRolloverHour;
  c.tiredHour = SETTINGS.challengeTiredHour;
  c.urgentHour = SETTINGS.challengeUrgentHour;
  return c;
}

bool localNow(LocalTime& out, bool& live) {
  const int64_t epoch = trustedtime::trustedNow();
  live = trustedtime::isLive() || halClock.isAvailable();
  if (epoch <= 0) return false;
  const time_t t = static_cast<time_t>(epoch);
  struct tm tmLocal {};
  localtime_r(&t, &tmLocal);
  out.year = static_cast<int16_t>(tmLocal.tm_year + 1900);
  out.month = static_cast<uint8_t>(tmLocal.tm_mon + 1);
  out.day = static_cast<uint8_t>(tmLocal.tm_mday);
  out.hour = static_cast<uint8_t>(tmLocal.tm_hour);
  out.minute = static_cast<uint8_t>(tmLocal.tm_min);
  return true;
}

const YearState& state() {
  std::lock_guard<std::recursive_mutex> guard(serviceLock);
  ensureLoaded();
  LocalTime now{};
  bool live = false;
  if (localNow(now, live)) ensureYear(readingDayOf(now, SETTINGS.challengeRolloverHour), live);
  return yearState;
}

void creditPage(const std::string& bookPath, const char* title, const PageInfo& page, const uint32_t dwellSeconds) {
  std::lock_guard<std::recursive_mutex> guard(serviceLock);
  if (!enabled() || !page.valid) return;
  ensureLoaded();
  LocalTime now{};
  bool live = false;
  if (!localNow(now, live)) return;  // no clock at all: nothing to attribute to
  const ReadingDay today = readingDayOf(now, SETTINGS.challengeRolloverHour);
  ensureYear(today, live);

  const std::string markPath = bookMarkPath(bookPath);
  BookMark mark = loadBookMark(markPath);
  const bool beyond = !mark.started || page.spineIndex > mark.spineIndex ||
                      (page.spineIndex == mark.spineIndex && page.textOffset > mark.textOffset);
  yearState.readingSeconds += dwellSeconds < MAX_DWELL_SECONDS ? dwellSeconds : MAX_DWELL_SECONDS;
  dirty = true;
  if (!beyond) return;  // re-reading earns nothing

  if (live && yearState.active() && yearState.year == today.year) {
    addWords(yearState, today, page.words);
    recordBookSpan(bookPath, title, today, page.words);
  } else {
    yearState.unattributedWords += page.words;
  }
  // Year first, then the mark: a crash between them can only re-credit a page,
  // never lose one.
  flush();
  mark.started = 1;
  mark.spineIndex = page.spineIndex;
  mark.textOffset = page.textOffset;
  saveBookMark(markPath, mark);
  LOG_DBG("CHL", "Credited %u words (day %d)", page.words, today.dayOfYear);
}

void markBookFinished(const std::string& bookPath) {
  std::lock_guard<std::recursive_mutex> guard(serviceLock);
  if (!enabled()) return;
  ensureLoaded();
  const std::string markPath = bookMarkPath(bookPath);
  BookMark mark = loadBookMark(markPath);
  if (mark.finished) return;
  mark.finished = 1;
  saveBookMark(markPath, mark);
  if (yearState.active()) {
    yearState.booksFinished++;
    dirty = true;
  }
}

void setReadingContext(const char* title, const uint32_t chapterRemainingWords) {
  std::lock_guard<std::recursive_mutex> guard(serviceLock);
  ensureLoaded();
  strncpy(context.title, title ? title : "", sizeof(context.title) - 1);
  context.title[sizeof(context.title) - 1] = '\0';
  // Don't leave half a UTF-8 character at the cut.
  size_t len = strlen(context.title);
  if (len == sizeof(context.title) - 1) {
    while (len > 0 && (static_cast<uint8_t>(context.title[len - 1]) & 0xC0) == 0x80) --len;
    if (len > 0 && (static_cast<uint8_t>(context.title[len - 1]) & 0xC0) == 0xC0) --len;
    context.title[len] = '\0';
  }
  context.chapterRemainingWords = chapterRemainingWords;
  writeBlob(CONTEXT_PATH, "/.crosspoint/challenge/context.tmp", &context, sizeof(context));
}

const ReadingContext& readingContext() {
  std::lock_guard<std::recursive_mutex> guard(serviceLock);
  ensureLoaded();
  return context;
}

bool summaryNow(Summary& out, LocalTime& now, bool& live) {
  std::lock_guard<std::recursive_mutex> guard(serviceLock);
  ensureLoaded();
  if (!localNow(now, live)) return false;
  ensureYear(readingDayOf(now, SETTINGS.challengeRolloverHour), live);
  if (!yearState.active()) return false;  // nothing to show before the first real clock
  out = summarize(yearState, config(), now);
  if (!live) {
    // The hour may be stale: no Escalation, and no evening/sad nagging.
    out.escalation = Escalation::Calm;
    if (out.mood == Mood::Tired) out.mood = Mood::Waiting;
  }
  return true;
}

bool readingStripText(char* buf, const size_t size) {
  std::lock_guard<std::recursive_mutex> guard(serviceLock);
  if (!enabled()) return false;
  Summary s;
  LocalTime now{};
  bool live = false;
  if (!summaryNow(s, now, live)) return false;
  const Config c = config();
  const unsigned long read = static_cast<unsigned long>(s.todayWords / c.wordsPerPage);
  if (s.todayStatus == DayStatus::Done || s.todayStatus == DayStatus::Refilled) {
    // Past the target: how far to a full credit (the most a day can give).
    const int64_t toFull = static_cast<int64_t>(s.todayCapWords) - s.balanceNowWords;
    if (toFull > 0) {
      snprintf(buf, size, "Today %lu, %lu to full", read,
               static_cast<unsigned long>(toPagesCeil(static_cast<uint32_t>(toFull), c)));
    } else {
      snprintf(buf, size, "Today %lu, full", read);
    }
  } else {
    snprintf(buf, size, "Today %lu/%u", static_cast<unsigned long>(s.todayWords / c.wordsPerPage),
             c.dailyTargetPages);
  }
  return true;
}

bool loadYear(const int year, YearState& out) {
  std::lock_guard<std::recursive_mutex> guard(serviceLock);
  ensureLoaded();
  if (yearState.active() && yearState.year == year) {
    out = yearState;
    return true;
  }
  char path[64];
  snprintf(path, sizeof(path), "%s/year-%d.bin", DIR, year);
  out = YearState{};
  char tmp[64];
  snprintf(tmp, sizeof(tmp), "%s/year-%d.tmp", DIR, year);
  // review.bin: where older firmware put a finished year.
  if (!readBlob(path, &out, sizeof(out)) && !readBlob(tmp, &out, sizeof(out))) {
    out = YearState{};
    if (!readBlob("/.crosspoint/challenge/review.bin", &out, sizeof(out))) return false;
  }
  // Before archives existed, the finished year went to review.bin.
  return out.year == year;
}

int loadBookSpans(const int year, BookSpan* out, const int max) {
  std::lock_guard<std::recursive_mutex> guard(serviceLock);
  HalFile file;
  const std::string path = bookSpansPath(year);
  // After a power cut mid-replace only the temp file may exist.
  if (!Storage.openFileForRead("CHL", path.c_str(), file) &&
      !Storage.openFileForRead("CHL", (path + ".tmp").c_str(), file)) {
    return 0;
  }
  int n = 0;
  while (n < max && file.read(&out[n], sizeof(BookSpan)) == sizeof(BookSpan)) ++n;
  file.close();
  return n;
}

bool liveLockScreenWanted() {
  return enabled() && SETTINGS.challengeLiveLockScreen != 0 &&
         SETTINGS.sleepScreen == CrossPointSettings::SLEEP_SCREEN_MODE::CHALLENGE;
}

bool nextWakeMinutes(uint32_t& minutes) {
  std::lock_guard<std::recursive_mutex> guard(serviceLock);
  ensureLoaded();
  LocalTime now{};
  bool live = false;
  if (!localNow(now, live)) return false;
  ensureYear(readingDayOf(now, SETTINGS.challengeRolloverHour), live);
  minutes = minutesUntilNextChange(yearState, config(), now);
  return true;
}

void flush() {
  std::lock_guard<std::recursive_mutex> guard(serviceLock);
  if (!dirty) return;
  if (writeBlob(YEAR_PATH, YEAR_TMP, &yearState, sizeof(yearState), YEAR_VERSION)) {
    dirty = false;
  } else {
    LOG_ERR("CHL", "Failed to save challenge state");
  }
}

}  // namespace challenge

namespace challenge {

bool approxClockText(char* buf, const size_t size) {
  LocalTime now{};
  bool live = false;
  if (!localNow(now, live) || !live) return false;
  // Nearest half hour: the RC clock drifts a few minutes a day on the X4.
  int minutes = now.hour * 60 + now.minute + 15;
  minutes = (minutes / 30) * 30 % (24 * 60);
  snprintf(buf, size, "~%d:%02d", minutes / 60, minutes % 60);
  return true;
}

}  // namespace challenge
