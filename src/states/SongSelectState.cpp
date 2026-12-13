#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <ranges>

#include "states/SongSelectState.hpp"

#include "raylib.h"

#include "core/ResourceManager.hpp"
#include "core/StateStack.hpp"

#include "states/MainMenuState.hpp"
#include "states/PlayerSelectState.hpp"

#include "ui/Button.hpp"
#include "ui/Theme.hpp"

#include "ui/settings/Controls.hpp"

namespace bh {

namespace {
constexpr std::size_t VisibleFiles = 8;
constexpr ::Rectangle CancelButton{1170, 800, 230, 60};

::Rectangle fileRow(std::size_t index) {
  return {520, 296 + 60.f * index, 880, 56};
}

bool isAudioFile(const std::filesystem::path &path) {
  auto extension = path.extension().string();
  std::ranges::transform(extension, extension.begin(),
                         [](unsigned char ch) { return std::tolower(ch); });
  return extension == ".mp3" || extension == ".wav";
}
} // namespace

void SongSelectState::browseFolder(const std::filesystem::path &folder) {
  std::error_code error;
  std::filesystem::directory_iterator it(folder, error), end;
  std::vector<FileEntry> files;

  while (!error && it != end) {
    std::error_code entryError;
    const bool directory = it->is_directory(entryError);
    if (directory ||
        (isAudioFile(it->path()) && it->is_regular_file(entryError)))
      files.push_back({it->path(), directory});
    it.increment(error);
  }
  if (error) {
    m_pickerError = "Cannot open folder: " + error.message();
    return;
  }
  std::ranges::sort(files, [](const FileEntry &a, const FileEntry &b) {
    if (a.directory != b.directory)
      return a.directory;
    return a.path < b.path;
  });
  m_folder = folder;
  m_files = std::move(files);
  m_firstFile = 0;
  m_pickerError.clear();
}

void SongSelectState::drawFilePicker() const {
  namespace ui = bh::settings_ui;
  ui::panel({0, 0, 1920, 1080}, {0, 0, 0, 180});
  ui::card({480, 160, 960, 760});
  ui::text("Choose an MP3 or WAV", {520, 184}, 40);
  ui::fittedText(m_folder.string(), {520, 248, 880, 38}, 28, theme::MutedText);
  const std::size_t firstRow = m_folder.has_relative_path() ? 1 : 0;
  if (firstRow) {
    ui::choice(fileRow(0), "../");
  }

  for (auto &&[i, entry] : m_files | std::ranges::views::drop(m_firstFile) | std::ranges::views::take(VisibleFiles - firstRow) | std::ranges::views::enumerate | std::ranges::views::as_const) {
    auto label = entry.path.filename().string();
    if (entry.directory){
      label += "/";}
    ui::choice(fileRow(firstRow + i), label);
  }
  if (m_files.empty() && m_pickerError.empty()){
    ui::text("No folders or audio files here", {536, fileRow(firstRow).y + 14});}
  ui::choice(CancelButton, "Cancel");
  if (!m_pickerError.empty()) {
    ui::fittedText(m_pickerError, {520, 868, 880, 36}, 26, theme::Text);}
  else if (m_files.size() > VisibleFiles - firstRow){
    ui::text("Scroll or use arrow keys", {520, 868}, 26);}
}

void SongSelectState::handleFilePicker() {
  namespace ui = bh::settings_ui;
  if (ui::clicked(CancelButton) || ::IsKeyPressed(KEY_ESCAPE)) {
    m_pickerOpen = false;
    return;
  }
  const std::size_t firstRow = m_folder.has_relative_path() ? 1 : 0;
  if (firstRow && (ui::clicked(fileRow(0)) || ::IsKeyPressed(KEY_BACKSPACE))) {
    browseFolder(m_folder.parent_path());
    return;
  }
  const auto wheel = ::GetMouseWheelMove();
  if ((wheel < 0 || ::IsKeyPressed(KEY_DOWN)) &&
      m_firstFile + (VisibleFiles - firstRow) < m_files.size())
    ++m_firstFile;
  else if ((wheel > 0 || ::IsKeyPressed(KEY_UP)) && m_firstFile > 0)
    --m_firstFile;
  for (auto &&[i, entry] : m_files | std::ranges::views::drop(m_firstFile) |
                             std::ranges::views::take(VisibleFiles - firstRow) |
                             std::ranges::views::enumerate |
                             std::ranges::views::as_const) {
    if (!ui::clicked(fileRow(firstRow + i)))
      continue;
    if (entry.directory) {
      browseFolder(entry.path);
    } else {
      std::error_code error;
      if (!std::filesystem::is_regular_file(entry.path, error)) {
        m_pickerError = "File is no longer available";
        return;
      }
      m_selectedAudioFile = entry.path;
      m_pickerOpen = false;
    }
    return;
  }
}

bh::SongSelectState::SongSelectState(bh::StateStack &stack) noexcept
    : bh::State(stack) {

  std::error_code error;
  std::filesystem::directory_iterator songs(s_SongsDir, error);
  const std::filesystem::directory_iterator end;

  while (!error && songs != end) {
    if (songs->is_directory(error)) {
      m_songNames.push_back(songs->path().filename().string());
    }
    if (!error) {
      songs.increment(error);
    }
  }
  std::ranges::sort(m_songNames);

  const auto visibleCount =
      std::min(m_songNames.size(), m_songOptions.capacity());

  for (auto &&[i, songName] :
       m_songNames | std::ranges::views::take(visibleCount) |
           std::ranges::views::enumerate | std::ranges::views::as_const) {
    m_songOptions.emplace_back(
        ::Vector2{.x = 30, .y = 110.f * i + 30},
        ::Rectangle{.x = 0, .y = 0, .width = 360, .height = 100}, songName);
  }
}

void bh::SongSelectState::refreshSongButtons() noexcept {
  // Scrolling changes only the viewport. Keep the selected song and its stream
  // alive; release button presses so a recycled row cannot select another song.
  for (auto &&[i, songOption] : std::ranges::views::enumerate(m_songOptions)) {
    songOption.changeText(m_songNames[m_firstVisibleSong + i]);
    songOption.resetInteraction();
  }
}

void bh::SongSelectState::draw() const noexcept {
  m_background.draw();

  m_mainMenuButton.draw<WHITE, true, 40, bh::TextAlign::Center>();
  m_addSongButton.draw<WHITE, true, 40, bh::TextAlign::Center>();
  {
    for (auto &&[i, name] : std::ranges::views::enumerate(m_selectedSongs) |
                              std::ranges::views::as_const) {

      const ::Rectangle row{1530, (110.f * i) + 140.f, 360, 100};
      bh::ResourceManager::drawSettingsSkin<bh::Textures::UI::Panel>(
          {0, 0, 768, 384}, row);

      const std::uint8_t difficulty =
          (m_selectedDifficulties >> (i * 2)) & 0b11;
      bh::ResourceManager::drawImage<bh::Textures::SongInfo::Difficulty>(
          {((difficulty - 1) * 100.f), 0, 100, 100}, {row.x - 100.f, row.y});

      // Match the song buttons' padding, vertical alignment and text fitting.
      constexpr float padding = 20.f;
      float fontSize = 40.f;
      const float textWidth =
          bh::ResourceManager::measureText<bh::Fonts_t::Buttons>(name,
                                                                 fontSize);
      const float availableWidth = row.width - 2.f * padding;
      if (textWidth > availableWidth) {
        fontSize *= availableWidth / textWidth;
      }
      bh::ResourceManager::drawText<bh::Fonts_t::Buttons>(
          name, {row.x + padding, row.y + (row.height - fontSize) / 2.f},
          fontSize, bh::theme::Text);
    }
  }
  for (auto &&[i, songOption] : std::ranges::views::enumerate(m_songOptions) |
                                  std::ranges::views::as_const) {
    if (m_firstVisibleSong + i == m_selectedSong) {
      songOption.draw<bh::theme::Highlight, true>();
    } else {
      songOption.draw<WHITE, true>();
    }
  }

  if (!m_setList.empty()) {
    m_startButton.draw<WHITE, true, 40, bh::TextAlign::Center>();
    m_removeButton.draw<WHITE, false>();
  }

  if (m_triedInserting) {
    const float positionY = m_fade * 7.5f;
    const ::Color color = {
        255, 255, 255,
        static_cast<std::uint8_t>(255 - ((m_fade / TextScreenTime) * 255))};
    const float x =
        960 - (bh::ResourceManager::measureText<bh::Fonts_t::Buttons>(
                   "Setlist already full!", 40) /
               2);
    bh::ResourceManager::drawText<bh::Fonts_t::Buttons>(
        "Setlist already full!", {.x = x, .y = 700 + positionY}, 40, color);
  }

  if (!m_selectedAudioFile.empty()) {
    bh::settings_ui::fittedText("Selected file: " +
                                    m_selectedAudioFile.string(),
                                {420, 856, 980, 48}, 30, theme::Text);
  }

  if (m_selectedSong != NoSong) {
    m_hardSongButton.draw<WHITE, true, 40, bh::TextAlign::Center>();
    m_mediumSongButton.draw<WHITE, true, 40, bh::TextAlign::Center>();
    m_easySongButton.draw<WHITE, true, 40, bh::TextAlign::Center>();
  }
  if (m_pickerOpen)
    drawFilePicker();
}

void bh::SongSelectState::update(float dt) noexcept {
  m_fade += dt;

  if (m_fade >= TextScreenTime) {
    m_fade = 0;
    m_triedInserting = false;
  }

  m_background.update(dt);

  if (::IsMusicValid(m_song)) {
    ::UpdateMusicStream(m_song);
  }
}

void bh::SongSelectState::events() noexcept {

  if (m_pickerOpen) {
    handleFilePicker();
    return;
  }
  const ::Vector2 MousePos{::GetMousePosition()};
  const bool enabled = m_selectedSong != NoSong;

  const bool mainMenuClicked = m_mainMenuButton.updateInput(MousePos);
  const bool addSongClicked = m_addSongButton.updateInput(MousePos);
  const bool startClicked =
      m_startButton.updateInput(MousePos, !m_setList.empty());
  const bool removeClicked =
      m_removeButton.updateInput(MousePos, !m_setList.empty());
  const bool hardClicked = m_hardSongButton.updateInput(MousePos, enabled);
  const bool mediumClicked = m_mediumSongButton.updateInput(MousePos, enabled);
  const bool easyClicked = m_easySongButton.updateInput(MousePos, enabled);

  if (mainMenuClicked) [[unlikely]] {
    m_stack.reset<bh::MainMenuState>();

  } else if (addSongClicked) [[unlikely]] {
    std::error_code error;
    const auto folder =
        m_folder.empty() ? std::filesystem::current_path(error) : m_folder;
    browseFolder(folder);
    m_pickerOpen = true;
    return;
  } else if (startClicked) [[unlikely]] {
    m_stack.push<bh::PlayerSelectState>(m_setList.clone());
  } else if (removeClicked) [[unlikely]] {
    m_setList.pop_back();
    m_selectedSongs.pop_back();
    m_selectedDifficulties &= ((1 << (m_selectedSongs.size() * 2)) - 1);
  }

  if (enabled) {

    std::string path = s_SongsDir;
    path.append(m_songNames[m_selectedSong]);

    constexpr auto getButtonDifficulty =
        [](std::meta::info metaIdentifier) consteval -> auto {
      const std::string_view identifier =
          std::meta::identifier_of(metaIdentifier);
      std::string difficulty{'/'};

      for (auto it = identifier.begin();
           it != identifier.end() && !(*it >= 'A' && *it <= 'Z'); ++it) {
        difficulty += *it;
      }
      difficulty.at(1) = difficulty.at(1) - 32;
      difficulty += '/';

      return std::define_static_string(difficulty);
    };
    std::string audios = path;
    audios.append("/Audio/");

    const std::uint8_t shift = m_selectedSongs.size() * 2;
    const bool full = m_selectedSongs.size() == m_selectedSongs.capacity();

    if (hardClicked) [[unlikely]] {
      if (full) [[unlikely]] {
        m_triedInserting = true;
        m_fade = 0;

      } else {
        path.append(getButtonDifficulty(^^hardClicked));
        std::puts(path.c_str());

        m_selectedDifficulties |= 0b11 << shift;
        m_selectedSongs.push_back(m_songNames[m_selectedSong]);
        m_setList.add(std::move(audios), std::move(path));
      }

    } else if (mediumClicked) [[unlikely]] {
      if (full) [[unlikely]] {
        m_triedInserting = true;
        m_fade = 0;

      } else {
        path.append(getButtonDifficulty(^^mediumClicked));
        std::puts(path.c_str());

        m_selectedDifficulties |= 0b10 << shift;
        m_selectedSongs.push_back(m_songNames[m_selectedSong]);
        m_setList.add(std::move(audios), std::move(path));
      }
    } else if (easyClicked) [[unlikely]] {
      if (full) [[unlikely]] {
        m_triedInserting = true;
        m_fade = 0;

      } else {
        path.append(getButtonDifficulty(^^easyClicked));
        std::puts(path.c_str());

        m_selectedDifficulties |= 0b01 << shift;
        m_selectedSongs.push_back(m_songNames[m_selectedSong]);
        m_setList.add(std::move(audios), std::move(path));
      }
    }
  }

  const float wheel = ::GetMouseWheelMove();
  const bool scrollDown = ::IsKeyPressed(::KEY_DOWN) || wheel < 0.f;
  const bool scrollUp = ::IsKeyPressed(::KEY_UP) || wheel > 0.f;
  const auto lastFirstSong = m_songNames.size() - m_songOptions.size();

  if (scrollDown && !scrollUp && m_firstVisibleSong < lastFirstSong) {
    ++m_firstVisibleSong;
    refreshSongButtons();
  } else if (scrollUp && !scrollDown && m_firstVisibleSong > 0) {
    --m_firstVisibleSong;
    refreshSongButtons();
  }

  for (auto &&[i, songOptionButton] :
       std::ranges::views::enumerate(m_songOptions)) {
    const bool clickedOption = songOptionButton.updateInput(MousePos);

    if (clickedOption) [[unlikely]] {

      const auto songIndex = m_firstVisibleSong + i;
      if (m_selectedSong != songIndex) [[likely]] {
        m_selectedSong = songIndex;

        if (::IsMusicValid(m_song)) [[likely]] {
          ::StopMusicStream(m_song);
          ::UnloadMusicStream(m_song);
        }

        m_song = ::LoadMusicStream(
            (s_SongsDir + m_songNames[m_selectedSong] + "/Audio/main.mp3")
                .c_str());

        ::PlayMusicStream(m_song);
      }
    }
  }
}

void bh::SongSelectState::onEnter() noexcept {
  m_selectedSong = NoSong;
  m_triedInserting = false;
}

void bh::SongSelectState::onExit() noexcept {
  if (::IsMusicValid(m_song)) {
    ::StopMusicStream(m_song);
    ::UnloadMusicStream(m_song);
    m_song = {};
  }

  m_mainMenuButton.resetInteraction();
  m_addSongButton.resetInteraction();
  m_startButton.resetInteraction();
  m_easySongButton.resetInteraction();
  m_mediumSongButton.resetInteraction();
  m_hardSongButton.resetInteraction();
  m_removeButton.resetInteraction();

  for (auto &songOptionButton : m_songOptions) {
    songOptionButton.resetInteraction();
  }
}

} // namespace bh
