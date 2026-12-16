#pragma once

#include <vector>

#include "core/StateStack.hpp"
#include "states/State.hpp"
#include "ui/Button.hpp"

namespace bh {

class PauseMenuState final : public bh::State {
public:
  inline PauseMenuState(bh::StateStack &stack) noexcept : bh::State(stack) {}
  ~PauseMenuState() override = default;

  void draw() const noexcept override;
  void update(float dt) noexcept override;
  void events() noexcept override;
  void onEnter() noexcept override;
  void onExit() noexcept override;

private:
  std::vector<bh::ResourceManager::TextureHandle> m_textures =
      bh::ResourceManager::acquireTextures<bh::Textures::UI>();
  bh::Button m_continueButton{{.x = 590, .y = 430},
                              {.x = 0, .y = 300, .width = 740, .height = 100},
                              "Continue"};
  bh::Button m_mainMenuButton{{.x = 590, .y = 550},
                              {.x = 0, .y = 0, .width = 360, .height = 100},
                              "Main Menu"};
  bh::Button m_quitButton{{.x = 970, .y = 550},
                          {.x = 0, .y = 0, .width = 360, .height = 100},
                          "Quit"};

  float m_delay{};
  bool m_clicked{false};
};

} // namespace bh
