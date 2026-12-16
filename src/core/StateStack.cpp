#include <utility>

#include "core/StateStack.hpp"

namespace bh {

bh::StateStack::StateStack() { m_stack.reserve(3); }

void bh::StateStack::clear() noexcept {
  if (!m_stack.empty()) {
    m_stack.back()->onExit();
  }
  m_stack.clear();
  // Destroy pending states too, releasing their construction-time resources.
  while (!m_actions.empty()) {
    m_actions.pop();
  }
}

void bh::StateStack::act() noexcept {

  while (!m_actions.empty()) {
    Action action = std::move(m_actions.front());
    m_actions.pop();

    switch (action.type) {

    case ActionType::Push: {
      if (!m_stack.empty()) {
        m_stack.back()->onExit();
      }
      m_stack.push_back(std::move(action.state));
      m_stack.back()->onEnter();
      break;
    }
    case ActionType::Pop: {
      if (m_stack.size() > 1) {
        m_stack.back()->onExit();
        m_stack.pop_back();
        m_stack.back()->onEnter();
      }
      break;
    }
    case ActionType::Replace: {
      if (!m_stack.empty()) {
        m_stack.back()->onExit();
        m_stack.pop_back();
      }
      m_stack.push_back(std::move(action.state));
      m_stack.back()->onEnter();
      break;
    }
    case ActionType::Reset: {
      if (!m_stack.empty()) {
        m_stack.back()->onExit();
      }
      m_stack.clear();
      m_stack.push_back(std::move(action.state));
      m_stack.back()->onEnter();
      break;
    }
    case ActionType::None: {
      break;
    }
    }
  }
}

} // namespace bh
