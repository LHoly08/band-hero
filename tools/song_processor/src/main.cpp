#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <print>
#include <stdexcept>
#include <string_view>
#include <vector>

#include "music/Audio.hpp"
#include "music/DetectOnsets.hpp"
#include "music/ProcessSong.hpp"
#include "music/Spectrogram.hpp"
#include "music/SpectralFlux.hpp"
#include "CPU/Tensor.hpp"
#include "shared/NetworkRuntime.hpp"

namespace {

void fluxTest(const std::filesystem::path& wavPath, bool useLogCompression, float margin) {
    const Audio audio = loadWav(wavPath);
    if (audio.sampleRate == 0) {
        throw std::runtime_error{"WAV sample rate must be positive"};
    }

    const nn::cpu::Tensor spectrogram = stft(audio);
    const auto flux = spectralFlux(spectrogram, useLogCompression);
    const auto onsets = detectOnsets(flux, audio.sampleRate, margin);
    const auto frameTime = [&audio](std::size_t frame) {
        // Window-start time, not an exact drum-hit time.
        return static_cast<double>(frame) * STFTHopSize / audio.sampleRate;
    };

    std::ofstream csv{"flux.csv"};
    if (!csv) {
        throw std::runtime_error{"Could not open flux.csv for writing"};
    }
    csv.imbue(std::locale::classic());
    csv << std::setprecision(std::numeric_limits<double>::max_digits10);
    csv << "frame,time_seconds,flux\n";
    for (std::size_t frame{}; frame < flux.size(); ++frame) {
        csv << frame << ',' << frameTime(frame) << ',' << flux[frame] << '\n';
    }
    csv.close();
    if (!csv) {
        throw std::runtime_error{"Could not finish writing flux.csv"};
    }

    std::ofstream onsetCsv{"onsets.csv"};
    if (!onsetCsv) {
        throw std::runtime_error{"Could not open onsets.csv for writing"};
    }
    onsetCsv.imbue(std::locale::classic());
    onsetCsv << std::setprecision(std::numeric_limits<double>::max_digits10);
    onsetCsv << "time_seconds\n";
    for (const double time : onsets) {
        onsetCsv << time << '\n';
    }
    onsetCsv.close();
    if (!onsetCsv) {
        throw std::runtime_error{"Could not finish writing onsets.csv"};
    }

    const auto maximum = std::max_element(flux.begin(), flux.end());
    const auto maxFrame = static_cast<std::size_t>(maximum - flux.begin());
    std::println("Frames: {}", spectrogram.rows());
    std::println("Frequency bins: {}", spectrogram.cols());
    std::println("Sample rate: {} Hz", audio.sampleRate);
    std::println("Audio duration: {:.2f}s",
                 static_cast<double>(audio.samples.size()) / audio.sampleRate);
    std::println("Flux magnitudes: {}", useLogCompression ? "log1p" : "raw");
    std::println("Maximum flux: {:.6f}, frame: {}, window-start time: {:.6f}s", *maximum, maxFrame,
                 frameTime(maxFrame));
    std::println("Saved flux.csv (maximum flux is a diagnostic, not a detected hit).");
    std::println("Candidate onsets: {} (margin: {})", onsets.size(), margin);
    std::println("First {} candidate window-center times:",
                 std::min(onsets.size(), std::size_t{20}));
    for (std::size_t i{}; i < std::min(onsets.size(), std::size_t{20}); ++i) {
        std::println("  {:.6f}s", onsets[i]);
    }
    std::println("Saved all candidates to onsets.csv.");
}

void printUsage() {
    std::println("Usage:\n"
                 "  song_processor process <audio-file> [--output <songs-directory>]\n"
                 "  song_processor train [--backend cuda]\n"
                 "  song_processor test [--backend cpu|cuda|vulkan]\n"
                 "  song_processor check [--backend cpu|cuda|vulkan]\n"
                 "  song_processor flux <wav-path> [--raw] [--margin <nonnegative-number>]\n"
                 "  Default margin: {}", DefaultOnsetMargin);
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        if (argc >= 2) {
            const std::string_view mode{argv[1]};
            if (mode == "process" &&
                (argc == 3 || (argc == 5 && std::string_view(argv[3]) == "--output"))) {
                processSong(argv[2], argc == 5 ? argv[4] : "Songs");
                return 0;
            }
            if (mode == "train" || mode == "test" || mode == "check") {
                std::string_view backend = mode == "train" ? "cuda" : "cpu";
                if (argc == 4 && std::string_view(argv[2]) == "--backend") {
                    backend = argv[3];
                } else if (argc != 2) {
                    printUsage();
                    return 1;
                }
                NetworkRuntime network(backend);
                if (mode == "check") {
                    nn::cpu::Tensor x(2, 2), w(2, 1), bias(1, 1);
                    x(0, 0) = 2;
                    x(0, 1) = 3;
                    x(1, 0) = -2;
                    x(1, 1) = -3;
                    w(0, 0) = 4;
                    w(1, 0) = 5;
                    bias(0, 0) = -1;
                    auto y = network.dense(x, w, bias, true);
                    if (y(0, 0) != 22 || y(1, 0) != 0)
                        throw std::runtime_error("Incorrect dense layer result");
                    std::println("{} network check passed", backend);
                } else {
                    network.mnist(mode == "train");
                }
                return 0;
            }
            if (mode == "flux" && argc >= 3) {
                bool useLogCompression = true;
                float margin = DefaultOnsetMargin;
                for (int i = 3; i < argc; ++i) {
                    const std::string_view option{argv[i]};
                    if (option == "--raw") {
                        useLogCompression = false;
                    } else if (option == "--margin" && i + 1 < argc) {
                        const std::string_view value{argv[++i]};
                        const auto parsed =
                            std::from_chars(value.data(), value.data() + value.size(), margin);
                        if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() ||
                            !std::isfinite(margin) || margin < 0.0f) {
                            throw std::invalid_argument{
                                "Margin must be a finite nonnegative number"};
                        }
                    } else {
                        printUsage();
                        return 1;
                    }
                }
                fluxTest(argv[2], useLogCompression, margin);
                return 0;
            }
        }
        printUsage();
        return 1;
    } catch (const std::exception& error) {
        std::println(stderr, "Error: {}", error.what());
        return 1;
    }
}
