#include <array>
#include <string_view>
#include <utility>

#include "raylib.h"

#include "states/GuidesState.hpp"

#include "core/StateStack.hpp"
#include "states/MainMenuState.hpp"
#include "ui/Button.hpp"

namespace bh {

void bh::GuidesState::draw() const noexcept {
  m_background.draw();
  m_mainMenuButton.draw<WHITE, true, 40, bh::TextAlign::Center>();
  m_firstGuideButton.draw<WHITE, true, 40, bh::TextAlign::Center>();
  m_secondGuideButton.draw<WHITE, true, 40, bh::TextAlign::Center>();
  m_thirdGuideButton.draw<WHITE, true, 40, bh::TextAlign::Center>();
}

void bh::GuidesState::update(float dt) noexcept { m_background.update(dt); }

void bh::GuidesState::events() noexcept {
  const ::Vector2 mousePos = ::GetMousePosition();

  const bool mainMenuClicked = m_mainMenuButton.updateInput(mousePos);
  const bool firstClicked = m_firstGuideButton.updateInput(mousePos);
  const bool secondClicked = m_secondGuideButton.updateInput(mousePos);
  const bool thirdClicked = m_thirdGuideButton.updateInput(mousePos);

  if (mainMenuClicked) [[unlikely]] {
    m_stack.pop();
    return;
  }

  if (firstClicked) [[unlikely]] {
    changeGuide(m_buttonGuides[0]);

  } else if (secondClicked) [[unlikely]] {
    changeGuide(m_buttonGuides[1]);

  } else if (thirdClicked) [[unlikely]] {
    changeGuide(m_buttonGuides[2]);
  }
}

void bh::GuidesState::changeGuide(Guide newGuide) noexcept {
  constexpr std::array Guides{Guide::Bass, Guide::Drums, Guide::Guitar,
                              Guide::Hub};

  constexpr std::array<std::string_view, 4> Names{"Bass Guide", "Drums Guide",
                                                  "Guitar Guide", "Hub Guide"};
  const std::array buttons{&m_firstGuideButton, &m_secondGuideButton,
                           &m_thirdGuideButton};

  m_currentGuide = newGuide;
  std::size_t buttonIndex = 0;
  for (const Guide guide : Guides) {
    if (guide == m_currentGuide) {
      continue;
    }

    m_buttonGuides[buttonIndex] = guide;
    buttons[buttonIndex]->changeText(Names[std::to_underlying(guide)]);
    buttons[buttonIndex]->resetInteraction();
    ++buttonIndex;
  }
}

void bh::GuidesState::onEnter() noexcept {}

void bh::GuidesState::onExit() noexcept {

  m_mainMenuButton.resetInteraction();
  m_firstGuideButton.resetInteraction();
  m_secondGuideButton.resetInteraction();
  m_thirdGuideButton.resetInteraction();
}

} // namespace bh
