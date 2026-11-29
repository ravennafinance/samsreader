#include "ChallengeHubActivity.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include "ChallengeYearActivity.h"
#include "MappedInputManager.h"
#include "activities/settings/ChallengeStatsActivity.h"
#include "activities/settings/ClockSyncActivity.h"
#include "activities/settings/SettingsActivity.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

ChallengeHubActivity::ChallengeHubActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("ChallengeHub", renderer, mappedInput) {}

const char* ChallengeHubActivity::headerTitle() const { return tr(STR_CHALLENGE); }

void ChallengeHubActivity::onEnter() {
  UiListActivity::onEnter();
  static constexpr StrId LABELS[ITEM_COUNT] = {StrId::STR_CHALLENGE_YEAR, StrId::STR_CHALLENGE_STATS,
                                               StrId::STR_CHALLENGE_SETTINGS, StrId::STR_CLOCK_SYNC};
  for (int i = 0; i < ITEM_COUNT; i++) {
    rowItems_[i].label = I18N.get(LABELS[i]);
    rowItems_[i].actionValue = static_cast<int16_t>(i);
  }
}

void ChallengeHubActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = rowItems_;
  props.count = ITEM_COUNT;
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  syncListViewport(screen, props);
  screen.list(props);
}

void ChallengeHubActivity::activateIndex(const int index) {
  // The next screen replaces this one; a lingering flash would gray an
  // unrelated element on return.
  app.clearTapFlash();
  std::unique_ptr<Activity> activity;
  switch (index) {
    case ITEM_YEAR:
      activity = makeUniqueNoThrow<ChallengeYearActivity>(renderer, mappedInput);
      break;
    case ITEM_STATS:
      activity = makeUniqueNoThrow<ChallengeStatsActivity>(renderer, mappedInput);
      break;
    case ITEM_SETTINGS:
      activity = makeUniqueNoThrow<SettingsActivity>(renderer, mappedInput, SettingsSection::Challenge);
      break;
    case ITEM_SYNC_CLOCK:
      activity = makeUniqueNoThrow<ClockSyncActivity>(renderer, mappedInput);
      break;
    default:
      return;
  }
  if (!activity) {
    LOG_ERR("CHALLENGE", "OOM: hub item %d", index);
    return;
  }
  startActivityForResult(std::move(activity), [this](const ActivityResult&) { requestUpdate(); });
}
