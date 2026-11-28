#pragma once

#include "activities/Activity.h"

// Reading Challenge Stats Screen: recent days as bars plus the year's figures.
// Read-only; Back closes it.
class ChallengeStatsActivity final : public Activity {
 public:
  explicit ChallengeStatsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("ChallengeStats", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
};
