#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace bh {

class SetList {
public:
  SetList() = default;
  SetList(const SetList &) = delete;
  void operator=(const SetList &) = delete;
  SetList(SetList &&other)
      : m_start(std::exchange(other.m_start, nullptr)),
        m_end(std::exchange(other.m_end, nullptr)) {}

  SetList &operator=(SetList &&other) {
    if (this != &other) {
      m_start = std::exchange(other.m_start, nullptr);
      m_end = std::exchange(other.m_end, nullptr);
    }
    return *this;
  }
  ~SetList() = default;

  // Playback can consume its own queue while the song menu keeps its selection.
  [[nodiscard]] SetList clone() const {
    SetList result;
    for (const auto *node = m_start.get(); node; node = node->next.get()) {
      result.add(std::string{node->audio}, std::string{node->charts});
    }
    return result;
  }

  inline void add(std::string &&audio, std::string &&charts) {
    auto node = std::make_unique<SetListNode>(std::move(audio),
                                              std::move(charts), nullptr);
    if (m_end) {
      m_end->next = std::move(node);
      m_end = m_end->next.get();
    } else {
      m_start = std::move(node);
      m_end = m_start.get();
    }
  }

  inline std::string getAudio() {
    if (!m_start) {
      return {};
    }
    return m_start->audio;
  }

  inline char *getData() {
    if (!m_start) {
      return nullptr;
    }
    return m_start->charts.data();
  }

  inline std::string getCharts() {
    if (!m_start) {
      return {};
    }
    return m_start->charts;
  }

  inline void pop() {
    if (!m_start) {
      return;
    }
    m_start = std::move(m_start->next);

    if (!m_start) {
      m_end = nullptr;
    }
  }

  inline void pop_back() noexcept {
    if (!m_start) {
      return;
    }
    if (m_start.get() == m_end) {
      reset();
      return;
    }

    auto *previous = m_start.get();
    while (previous->next.get() != m_end) {
      previous = previous->next.get();
    }
    m_end = previous;
    m_end->next.reset();
  }

  [[nodiscard]] bool empty() const noexcept { return m_start == nullptr; }

  inline void reset() {
    m_start = nullptr;
    m_end = nullptr;
  }

private:
  struct SetListNode {
    std::string audio{};
    std::string charts{};
    std::unique_ptr<SetListNode> next{nullptr};
  };

  std::unique_ptr<SetListNode> m_start{nullptr};
  SetListNode *m_end{nullptr};
};

} // namespace bh
