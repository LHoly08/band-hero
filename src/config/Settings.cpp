#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ostream>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "config/Settings.hpp"
#include "serial/serialib.h"

#if defined(_WIN32)
#include <windows.h>
#endif

namespace bh {

namespace {

std::vector<std::string> serialPortCandidates() {
  std::vector<std::string> ports;

#if defined(_WIN32)
  for (unsigned int number = 1; number <= 256; ++number) {
    const std::string name = "COM" + std::to_string(number);
    std::array<char, 1024> target{};
    if (QueryDosDeviceA(name.c_str(), target.data(), target.size()) != 0) {
      // The device namespace form also works for COM ports numbered above 9.
      ports.emplace_back("\\\\.\\" + name);
    }
  }
#elif defined(__linux__) || defined(__APPLE__)
  std::error_code error;
  for (const auto &entry : std::filesystem::directory_iterator{"/dev", error}) {
    const std::string name = entry.path().filename().string();
#if defined(__APPLE__)
    const bool isSerialPort = name.starts_with("cu.");
#else
    constexpr std::array Prefixes{"ttyACM", "ttyUSB", "ttyS",
                                  "ttyAMA", "ttyTHS", "rfcomm"};
    const bool isSerialPort =
        std::ranges::any_of(Prefixes, [&name](std::string_view prefix) {
          return name.starts_with(prefix);
        });
#endif
    if (isSerialPort) {
      ports.push_back(entry.path().string());
    }
  }
#endif

  std::ranges::sort(ports);
  return ports;
}

} // namespace

bh::Settings::Settings() { iLoadSettings(); }

void bh::Settings::setMasterVolume(int percent) noexcept {
  get().m_masterVolume = static_cast<std::uint8_t>(std::clamp(percent, 0, 100));
  if (::IsAudioDeviceReady()) {
    ::SetMasterVolume(get().m_masterVolume / 100.f);
  }
}

std::vector<std::string> bh::Settings::getAvailableSerialPorts() {
  return serialPortCandidates();
}

void bh::Settings::iDefaultSettings() noexcept {
  m_guitarBassColors = {RED, ORANGE, YELLOW, GREEN, BLUE, PURPLE};
  m_serialPort.clear();
  m_serialBaudRate = 115200;
  m_masterVolume = 100;
  if (::IsAudioDeviceReady()) {
    ::SetMasterVolume(1.f);
  }
  iSaveSettings();
}

void bh::Settings::iLoadSettings() noexcept {
  // settings.bin layout: six RGBA colors (24 bytes), uint16 LE port-name byte
  // length, port bytes, uint32 LE baud rate, then optional uint8 volume
  // percent. Decode integers explicitly so this format does not depend on
  // struct padding.
  m_masterVolume = 100;
  if (::IsAudioDeviceReady()) {
    ::SetMasterVolume(1.f);
  }
  std::ifstream file{FileName.data(), std::ios::binary};

  if (!file) {
    iDefaultSettings();
    iDetectSerialPort();
    iSaveSettings();
    return;
  }

  for (::Color &color : m_guitarBassColors) {
    std::array<unsigned char, 4> rgba{};
    if (!file.read(reinterpret_cast<char *>(rgba.data()), rgba.size())) {
      iDefaultSettings();
      iDetectSerialPort();
      iSaveSettings();
      return;
    }
    color = {rgba[0], rgba[1], rgba[2], rgba[3]};
  }

  std::array<unsigned char, 2> encodedLength{};
  if (file.read(reinterpret_cast<char *>(encodedLength.data()),
                encodedLength.size())) {
    const std::size_t length =
        encodedLength[0] | (static_cast<std::size_t>(encodedLength[1]) << 8);
    m_serialPort.resize(length);
    if (!file.read(m_serialPort.data(), static_cast<std::streamsize>(length))) {
      m_serialPort.clear();
    }
  }

  std::array<unsigned char, 4> encodedBaudRate{};
  if (file.read(reinterpret_cast<char *>(encodedBaudRate.data()),
                encodedBaudRate.size())) {
    const std::uint32_t baudRate =
        encodedBaudRate[0] |
        (static_cast<std::uint32_t>(encodedBaudRate[1]) << 8) |
        (static_cast<std::uint32_t>(encodedBaudRate[2]) << 16) |
        (static_cast<std::uint32_t>(encodedBaudRate[3]) << 24);
    iSetSerialBaudRate(baudRate);
  }

  // Older files end after the baud rate; keep their volume at 100%.
  std::uint8_t encodedVolume{};
  if (file.read(reinterpret_cast<char *>(&encodedVolume), 1) &&
      encodedVolume <= 100) {
    m_masterVolume = encodedVolume;
  }
  if (::IsAudioDeviceReady()) {
    ::SetMasterVolume(m_masterVolume / 100.f);
  }
}

bool bh::Settings::iSaveSettings() noexcept {
  std::ofstream file{FileName.data(), std::ios::binary | std::ios::trunc};
  if (!file) {
    return false;
  }

  for (const ::Color color : m_guitarBassColors) {
    const std::array<unsigned char, 4> rgba{color.r, color.g, color.b, color.a};
    file.write(reinterpret_cast<const char *>(rgba.data()), rgba.size());
  }

  const std::size_t length = std::min<std::size_t>(m_serialPort.size(), 0xffff);
  const std::array<unsigned char, 2> encodedLength{
      static_cast<unsigned char>(length & 0xff),
      static_cast<unsigned char>((length >> 8) & 0xff)};
  file.write(reinterpret_cast<const char *>(encodedLength.data()),
             encodedLength.size());
  file.write(m_serialPort.data(), static_cast<std::streamsize>(length));

  const std::array<unsigned char, 4> encodedBaudRate{
      static_cast<unsigned char>(m_serialBaudRate & 0xff),
      static_cast<unsigned char>((m_serialBaudRate >> 8) & 0xff),
      static_cast<unsigned char>((m_serialBaudRate >> 16) & 0xff),
      static_cast<unsigned char>((m_serialBaudRate >> 24) & 0xff)};
  file.write(reinterpret_cast<const char *>(encodedBaudRate.data()),
             encodedBaudRate.size());
  file.write(reinterpret_cast<const char *>(&m_masterVolume), 1);
  file.close();
  return !file.fail();
}

bool bh::Settings::iDetectSerialPort() noexcept {
  // This probes whether a port opens, not whether a BandHero controller
  // answers. Explicit port selection in General can override the first openable
  // device.
  try {
    m_serialPort.clear();
    for (const std::string &candidate : serialPortCandidates()) {
      ::serialib device;
      if (device.openDevice(candidate.c_str(), m_serialBaudRate) == 1) {
        m_serialPort = candidate;
        device.closeDevice();
        return true;
      }
    }
  } catch (...) {
    m_serialPort.clear();
  }
  return false;
}

bool bh::Settings::iSetSerialBaudRate(std::uint32_t baudRate) noexcept {
  if (!std::ranges::contains(supportedBaudRates, baudRate)) {
    return false;
  }
  m_serialBaudRate = baudRate;
  return true;
}

void bh::Settings::iDefaultStartupSettings() noexcept {
  std::ofstream file(startupFile, std::ios::binary | std::ios::trunc);

  constexpr std::uint16_t DefaultFPS = 60;
  file.write(reinterpret_cast<const char *>(&DefaultFPS), sizeof(DefaultFPS));

  file.close();
}

} // namespace bh
