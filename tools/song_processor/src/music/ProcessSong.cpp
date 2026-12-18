#include <cstdlib>
#include <filesystem>
#include <print>
#include <stdexcept>
#include <string>
#include <system_error>

#ifdef _WIN32
#include <process.h>
#else
#include <cerrno>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "music/ProcessSong.hpp"
#include "shared/ExecutableDirectory.hpp"

namespace {
namespace fs = std::filesystem;

constexpr char Splitter[]{
#embed "../../python/stem_splitter/splitter.py" suffix(,)
    '\0'};

void split(const fs::path& input, const fs::path& audio) {
    const char* overridePath = std::getenv("SONG_PROCESSOR_PYTHON");
    const bool overridden = overridePath && *overridePath;
    fs::path python = overridden ? overridePath : SONG_PROCESSOR_PYTHON;

    // Keep PyTorch and its native dependencies out of the C++ process.
    // Pass paths separately so filenames are never interpreted as code.
    const auto runtime = executableDirectory() / "runtime";
#ifdef _WIN32
    const bool bundled = !overridden && fs::is_regular_file(runtime / "python.exe");
    if (bundled) python = runtime / "python.exe";

    const auto quote = [](const std::wstring& value) {
        std::wstring result = L"\"";
        for (const auto c : value) {
            if (c == L'"') result += L'\\';
            result += c;
        }
        return result + L'"';
    };
    const auto interpreter = python.wstring();
    const auto code = quote(std::wstring(Splitter, Splitter + sizeof(Splitter) - 1));
    const auto status = _wspawnlp(_P_WAIT, interpreter.c_str(), quote(interpreter).c_str(),
                                 L"-I", L"-c", code.c_str(), quote(input.wstring()).c_str(),
                                 quote(audio.wstring()).c_str(),
                                 bundled ? quote(runtime.wstring()).c_str() : nullptr, nullptr);
    if (status == 0) return;
#else
    const bool bundled = !overridden && fs::is_directory(runtime);
    if (bundled) python = runtime / "bin/python3";

    const auto child = fork();
    if (child == -1) throw std::system_error(errno, std::generic_category(), "fork");
    if (child == 0) {
        if (bundled) {
            execl(python.c_str(), python.c_str(), "-I", "-B", "-S", "-c", Splitter,
                  input.c_str(), audio.c_str(), runtime.c_str(), static_cast<char*>(nullptr));
        } else {
            execlp(python.c_str(), python.c_str(), "-I", "-c", Splitter, input.c_str(),
                   audio.c_str(), static_cast<char*>(nullptr));
        }
        _exit(127);
    }
    int status{};
    while (waitpid(child, &status, 0) == -1) {
        if (errno != EINTR) throw std::system_error(errno, std::generic_category(), "waitpid");
    }
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) return;
#endif
    throw std::runtime_error(std::string("Stem separation failed using ") + python.string() +
                             ". Check SONG_PROCESSOR_PYTHON and the Demucs installation.");
}
} // namespace

void processSong(const fs::path& input, const fs::path& songs) {
    if (!fs::is_regular_file(input) || input.stem() == "." || input.stem() == "..") {
        throw std::invalid_argument("Expected an audio file: " + input.string());
    }
    const auto song = songs / input.stem();
    fs::create_directories(songs);
    if (!fs::create_directory(song)) {
        throw std::runtime_error("Song folder already exists: " + song.string());
    }
    try {
        const auto audio = fs::absolute(song / "Audio");
        split(fs::absolute(input), audio);
        for (const auto* name : {"main.mp3", "drums.wav", "bass.wav", "guitar.wav",
                                 "piano.wav", "vocals.wav", "other.wav"}) {
            const auto file = audio / name;
            if (!fs::is_regular_file(file) || fs::file_size(file) == 0) {
                throw std::runtime_error("Missing or empty output: " + file.string());
            }
        }
    } catch (...) {
        std::error_code error;
        fs::remove_all(song, error);
        throw;
    }
    std::println("Saved {}", song.string());
}
