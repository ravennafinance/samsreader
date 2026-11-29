#pragma once

#include "activities/UiListActivity.h"

// Challenge Hub: the Reading Challenge entry from Home. Lists the Year
// screen, the Stats Screen, the challenge settings and a clock sync.
class ChallengeHubActivity final : public UiListActivity {
 public:
  explicit ChallengeHubActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;

 private:
  enum Item { ITEM_YEAR = 0, ITEM_STATS, ITEM_SETTINGS, ITEM_SYNC_CLOCK, ITEM_COUNT };

  int listCount() const override { return ITEM_COUNT; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override { onGoHome(); }
  const char* headerTitle() const override;

  freeink::ui::ListItem rowItems_[ITEM_COUNT]{};
};
