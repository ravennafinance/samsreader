#include "ChallengeService.h"

#include <HalClock.h>
#include <HalStorage.h>
#include <Logging.h>
#include <TrustedTime.h>

#include <cstdio>
#include <cstring>
#include <ctime>
#include <functional>

#include "CrossPointSettings.h"

namespace challenge {

namespace {

constexpr const char* DIR = "/.crosspoint/challenge";
constexpr const char* BOOKS_DIR = "/.crosspoint/challenge/books";
constexpr const char* YEAR_PATH = "/.crosspoint/challenge/year.bin";
constexpr const char* YEAR_TMP = "/.crosspoint/challenge/year.tmp";
constexpr const char* REVIEW_PATH = "/.crosspoint/challenge/review.bin";
constexpr const char* CONTEXT_PATH = "/.crosspoint/challenge/context.bin";
constexpr uint32_t MAGIC = 0x48435253;  // "SRCH"
constexpr uint16_t VERSION = 1;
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

YearState yearState;
ReadingContext context;
bool loaded = false;
bool dirty = false;

bool readBlob(const char* path, void* data, uint16_t size) {
  HalFile file;
  if (!Storage.openFileForRead("CHL", path, file)) return false;
  FileHeader header{};
  bool ok = file.read(&header, sizeof(header)) == sizeof(header) && header.magic == MAGIC &&
            header.version == VERSION && header.size == size && file.read(data, size) == size;
  file.close();
  return ok;
}

bool writeBlob(const char* path, const char* tmpPath, const void* data, uint16_t size) {
  Storage.mkdir(DIR);
  HalFile file;
  if (!Storage.openFileForWrite("CHL", tmpPath, file)) return false;
  const FileHeader header{MAGIC, VERSION, size};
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

void ensureLoaded() {
  if (loaded) return;
  loaded = true;
  if (!readBlob(YEAR_PATH, &yearState, sizeof(yearState))) {
    yearState = YearState{};
  }
  if (!readBlob(CONTEXT_PATH, &context, sizeof(context))) context = ReadingContext{};
}

// Starts the first year, or rolls over to a new one (keeping the old for the
// Year Review). Needs a Reading Day, so only runs with a clock.
void ensureYear(const ReadingDay& today) {
  if (!yearState.active()) {
    startYear(yearState, today);
    dirty = true;
    LOG_INF("CHL", "Challenge started %d day %d", today.year, today.dayOfYear);
    return;
  }
  if (needsYearReview(yearState, today)) {
    writeBlob(REVIEW_PATH, "/.crosspoint/challenge/review.tmp", &yearState, sizeof(yearState));
    startYear(yearState, ReadingDay{today.year, 0});
    dirty = true;
  }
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
  ensureLoaded();
  LocalTime now{};
  bool live = false;
  if (localNow(now, live)) ensureYear(readingDayOf(now, SETTINGS.challengeRolloverHour));
  return yearState;
}

void creditPage(const std::string& bookPath, const PageInfo& page, const uint32_t dwellSeconds) {
  if (!enabled() || !page.valid) return;
  ensureLoaded();
  LocalTime now{};
  bool live = false;
  if (!localNow(now, live)) return;  // no clock at all: nothing to attribute to
  const ReadingDay today = readingDayOf(now, SETTINGS.challengeRolloverHour);
  ensureYear(today);

  const std::string markPath = bookMarkPath(bookPath);
  BookMark mark = loadBookMark(markPath);
  const bool beyond = !mark.started || page.spineIndex > mark.spineIndex ||
                      (page.spineIndex == mark.spineIndex && page.textOffset > mark.textOffset);
  yearState.readingSeconds += dwellSeconds < MAX_DWELL_SECONDS ? dwellSeconds : MAX_DWELL_SECONDS;
  dirty = true;
  if (!beyond) return;  // re-reading earns nothing

  addWords(yearState, today, page.words);
  mark.started = 1;
  mark.spineIndex = page.spineIndex;
  mark.textOffset = page.textOffset;
  saveBookMark(markPath, mark);
  LOG_DBG("CHL", "Credited %u words (day %d)", page.words, today.dayOfYear);
}

void markBookFinished(const std::string& bookPath) {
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
  ensureLoaded();
  strncpy(context.title, title ? title : "", sizeof(context.title) - 1);
  context.title[sizeof(context.title) - 1] = '\0';
  context.chapterRemainingWords = chapterRemainingWords;
  writeBlob(CONTEXT_PATH, "/.crosspoint/challenge/context.tmp", &context, sizeof(context));
}

const ReadingContext& readingContext() {
  ensureLoaded();
  return context;
}

bool summaryNow(Summary& out, LocalTime& now, bool& live) {
  ensureLoaded();
  if (!localNow(now, live)) return false;
  ensureYear(readingDayOf(now, SETTINGS.challengeRolloverHour));
  out = summarize(yearState, config(), now);
  return true;
}

bool readingStripText(char* buf, const size_t size) {
  if (!enabled()) return false;
  Summary s;
  LocalTime now{};
  bool live = false;
  if (!summaryNow(s, now, live)) return false;
  const Config c = config();
  if (s.todayStatus == DayStatus::Done) {
    snprintf(buf, size, "Today done!");
  } else {
    snprintf(buf, size, "Today %lu/%u", static_cast<unsigned long>(s.todayWords / c.wordsPerPage),
             c.dailyTargetPages);
  }
  return true;
}

bool takePendingYearReview(YearState& finishedYear) {
  if (!readBlob(REVIEW_PATH, &finishedYear, sizeof(finishedYear))) return false;
  Storage.remove(REVIEW_PATH);
  return true;
}

bool liveLockScreenWanted() {
  return enabled() && SETTINGS.challengeLiveLockScreen != 0 &&
         SETTINGS.sleepScreen == CrossPointSettings::SLEEP_SCREEN_MODE::CHALLENGE;
}

bool nextWakeMinutes(uint32_t& minutes) {
  ensureLoaded();
  LocalTime now{};
  bool live = false;
  if (!localNow(now, live)) return false;
  ensureYear(readingDayOf(now, SETTINGS.challengeRolloverHour));
  minutes = minutesUntilNextChange(yearState, config(), now);
  return true;
}

void flush() {
  if (!dirty) return;
  if (writeBlob(YEAR_PATH, YEAR_TMP, &yearState, sizeof(yearState))) {
    dirty = false;
  } else {
    LOG_ERR("CHL", "Failed to save challenge state");
  }
}

}  // namespace challenge
