#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>

#include "raylib.h"

#include "core/Scale.hpp"
#include "config/Settings.hpp"
#include "gameplay/instruments/Instrument.hpp"

namespace bh {

template <bh::Difficulty Dif> struct BassComposition;

template <> struct BassComposition<bh::Difficulty::Easy> {
  static constexpr std::uint8_t FretBits = 5;
  static constexpr std::uint8_t Strings = 4;
};

template <> struct BassComposition<bh::Difficulty::Hard> {
  static constexpr std::uint8_t FretBits = 5;
  static constexpr std::uint8_t Strings = 4;
};

template <bh::Difficulty Dif>
class Bass final : public bh::Instrument<bh::InstrumentType::Bass, Dif> {
public:
  using Base = bh::Instrument<bh::InstrumentType::Bass, Dif>;

  inline explicit Bass(std::uint32_t &noteCount, std::string filename)
      : Base(noteCount, std::move(filename)) {}
  ~Bass() override = default;

  inline bool getPlay(std::uint32_t playedNote) noexcept override {

    playedNote &= [] consteval {
      constexpr std::uint8_t BassBits = std::min(
          BassComposition<Dif>::FretBits * BassComposition<Dif>::Strings, 30);

      return ((1 << BassBits) - 1);
    }();

    return Base::getPlay(playedNote, {BassComposition<Dif>::Strings,
                                      BassComposition<Dif>::FretBits});
  }

  void draw(std::uint32_t startingPositionX) const noexcept override;

private:
};

template <bh::Difficulty Dif>
void Bass<Dif>::draw(std::uint32_t startingPositionX) const noexcept {

  for (const auto &note : this->m_activeBuffer) {
    if (note.timeStamp - this->m_time > 2.f) {
      break;
    }
    for (std::uint8_t i{}; i < BassComposition<Dif>::Strings; ++i) {

      std::uint8_t fretVal =
          (note.note >> (i * BassComposition<Dif>::FretBits)) &
          ((1u << BassComposition<Dif>::FretBits) - 1u);

      if (fretVal) [[unlikely]] {
        const float posY = (note.timeStamp - this->m_time) * 5 +
                           (bh::OriginalWindowSize.y - 30);

        this->drawNote(
            {.x = static_cast<float>(startingPositionX + fretVal * 50),
             .y = posY},
            bh::Settings::getNoteTint(i), note.shape);
      }
    }
  }
}

} // namespace bh
