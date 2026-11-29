#include "ChallengeStatsActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include "MappedInputManager.h"
#include "challenge/ChallengeScreen.h"
#include "challenge/ChallengeService.h"
#include "components/UITheme.h"

void ChallengeStatsActivity::onEnter() {
  Activity::onEnter();
  requestUpdate();
}

void ChallengeStatsActivity::loop() {
  int x = 0;
  int y = 0;
  // Close on release: the parent list acts on releases and must not see this one.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(x, y)) {
    finish();
  }
}

void ChallengeStatsActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_CHALLENGE_STATS));
  const challenge::ScreenModel model = challenge::currentModel();
  challenge::drawStats(renderer, model, challenge::state(), metrics.topPadding + metrics.headerHeight + 20);
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
