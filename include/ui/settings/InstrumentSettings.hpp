#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "config/CustomInstrumentStore.hpp"
#include "ui/settings/Controls.hpp"
#include "ui/settings/ScriptEditor.hpp"

namespace bh {
class InstrumentSettings {
public:
  void onEnter();
  void draw() const;
  void events();
  bool canLeave();
  // Reload saved definitions and retain the selected file when it still exists.
  // Unlike reset(), this removes drafts; reset() only releases input focus.
  void discard();
  bool deletionPending() const { return m_confirmDelete; }
  void reset();

private:
  void select(int index);
  bool save();
  std::vector<bh::InstrumentDefinition> m_instruments;
  bh::settings_ui::TextField m_name{{1020, 310, 710, 60}};
  bh::settings_ui::ScriptEditor m_script{{1020, 495, 710, 220}};
  int m_selected{-1};
  int m_page{};
  std::uint8_t m_function{};
  std::uint8_t m_newType{};
  bh::SourceStem m_newStem{bh::SourceStem::Guitar};
  bool m_creating{};
  bool m_dirty{};
  bool m_saved{};
  bool m_confirmDelete{};
  std::string m_error;
};
} // namespace bh
