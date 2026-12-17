# Band Hero song processor

Run `song_processor process` to separate a song into six audio stems. Use
`song_processor flux` separately to export candidate drum-onset times.
Chart generation is still pending. The tool builds independently of the game.

## Build the song processor

Start in `tools/song_processor`. Use CMake 3.31 or newer, Ninja and GCC 16
with C++26 `<simd>` and `<meta>` support. CMake enables `-freflection` for
C++ sources. WAV analysis runs on the CPU.

Use one `build/` directory for the executable and any enabled plugins.
For a CPU-only build, disable both plugins.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSONG_PROCESSOR_ENABLE_CUDA=OFF -DSONG_PROCESSOR_ENABLE_VULKAN=OFF
cmake --build build
```

## Copy the processor to another Linux PC

Build the processor with the plugins you want. Set up the Python environment
below and split a song once to cache the six-stem model. From
`tools/song_processor`, run the following command.

```sh
cmake --build build --target portable --parallel
```

Copy the **entire** `build/portable/` folder to the destination and preserve
executable permissions. Run from the directory where you want `Songs/` created.

```sh
/path/to/portable/song_processor process "/path/to/My Song.mp3"
```

The folder includes the executable, enabled plugins, GCC runtime, CUDA runtime
when enabled, Python interpreter, standard library, splitter dependencies and
the cached HTDemucs-6s weights. Splitting uses the bundled runtime offline.
Leave `SONG_PROCESSOR_PYTHON` unset on the destination. No repository checkout,
virtual environment activation or package installation is needed there.

Use a compatible Linux system with the same architecture and system libraries.
GPU use still requires compatible drivers and Vulkan needs the system loader.
Formats outside the bundled decoder's support may require FFmpeg. Supply MNIST
data and checkpoints separately for training or testing.

The packaging target uses the CMake cache entry `SONG_PROCESSOR_PYTHON`.
If necessary, configure again with
`cmake -S . -B build -DSONG_PROCESSOR_PYTHON="$PWD/python/.venv/bin/python"`.
Use a dedicated splitter environment because the package includes its installed
dependencies. Keep user files outside `build/portable/` as it is replaced on
each packaging run.

## Select a network backend

The executable contains the CPU implementation. Both GPU plugins are
optional and disabled by default. You can copy either plugin next to an
existing executable built from the same version. The executable loads only
the requested plugin, using its own directory even when run from elsewhere.

| Backend | Linux | Windows | Supported operations |
| --- | --- | --- | --- |
| `cpu` | Built in | Built in | Dense inference, MNIST test |
| `cuda` | `CudaNetwork.so` | `CudaNetwork.dll` | Dense inference, MNIST test and training |
| `vulkan` | `VulkanNetwork.so` | `VulkanNetwork.dll` | Dense inference, MNIST test |

For example, build both plugins on Linux with GCC 16 on PATH, CUDA 13.1,
the Vulkan development headers, loader and `glslc`. Only NVCC uses GCC 14
as its host compiler for C++20 CUDA sources. This example targets CUDA
compute capability 8.6. Choose the architecture for the deployment GPU.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=gcc \
  -DCMAKE_CXX_COMPILER=g++ -DCMAKE_CUDA_HOST_COMPILER=/usr/bin/g++-14 \
  -DCMAKE_CUDA_ARCHITECTURES=86 -DSONG_PROCESSOR_ENABLE_CUDA=ON \
  -DSONG_PROCESSOR_ENABLE_VULKAN=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/song_processor check
./build/song_processor check --backend vulkan
./build/song_processor check --backend cuda
```

The `check` command runs a small dense layer with known output. Inference
defaults to CPU. An unavailable requested backend produces an error.
CUDA needs a compatible NVIDIA driver and CUDA runtime. The Vulkan plugin
embeds its compute shader and can run on a software Vulkan implementation.
The `flux` command uses CPU audio processing independently of the plugins.

In C++, construct `NetworkRuntime runtime("vulkan")` and call
`runtime.dense(input, weights, bias, true)` to apply a dense layer with ReLU
to CPU tensors. Pass `false` for linear output. The versioned plugin interface
in `include/shared/NetworkPlugin.hpp` passes host buffers across the library
boundary. Each dense call copies data to and from the selected device.
The separate C++26 reflection factory remains a compile-time interface.

## Split a song

From the repository root on Linux, run the following command after setup.

```sh
./tools/song_processor/build/song_processor process "/path/to/My Song.mp3"
```

On Windows, run `.\tools\song_processor\build\song_processor.exe process "D:\audio\My Song.mp3"`.
The command writes `main.mp3` and the drums, bass, guitar, piano, vocals
and other WAV files under `Songs/My Song/Audio/` relative to the working
directory. Use `--output <songs-directory>` to change the parent folder.
An existing song folder is left untouched. For example, use
`--output ./Preview` to process a second copy.

### Python setup

The executable embeds the splitter source. Only `process` starts Python.
For a regular build it needs Demucs and PyTorch installed and may
download the six-stem model on first use. CMake looks in `python/.venv`
and `.venv` under `tools/song_processor` before searching the system path.

For a new environment on Linux, run these commands from `tools/song_processor`.

```sh
python3 -m venv python/.venv
python/.venv/bin/python -m pip install ./python
export SONG_PROCESSOR_PYTHON="$PWD/python/.venv/bin/python"
```

On Windows, use PowerShell in the same directory.

```powershell
python -m venv python/.venv
.\python\.venv\Scripts\python.exe -m pip install ./python
$env:SONG_PROCESSOR_PYTHON = (Resolve-Path .\python\.venv\Scripts\python.exe).Path
```

The `SONG_PROCESSOR_PYTHON` environment variable overrides the interpreter
chosen at configure time. Set it if the environment moves or you install
it after configuring. The standalone `python -m stem_splitter --name Bored`
command remains available in that environment.

On x86-64 Windows and Linux, standard CPython 3.10–3.14 installs the pinned
PyTorch CUDA wheel. Linux requires glibc 2.28 or newer. Other platforms and
Python versions use the default PyTorch dependency where available. Demucs
uses a compatible NVIDIA GPU when PyTorch detects one and otherwise runs on
the CPU. The pinned wheel includes its CUDA runtime.

## Analyze the drum stem

```powershell
.\build\song_processor.exe flux "Songs/Bored/Audio/drums.wav"
.\build\song_processor.exe flux "Songs/Bored/Audio/drums.wav" --raw --margin 5
```

On Linux, run `./build/song_processor`. If a custom GCC installation builds
the tool but launching it reports a missing `GLIBCXX` version, point the
loader at that compiler’s runtime for the invocation. Use the same `g++`
that CMake selected.

```sh
gcc_libdir=$(dirname "$(g++ -print-file-name=libstdc++.so.6)")
LD_LIBRARY_PATH="$gcc_libdir${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" ./build/song_processor flux "Songs/Bored/Audio/drums.wav"
```

The processor averages the WAV channels
to mono and analyzes complete 2048-sample Hann windows with a 512-sample hop.
The default flux uses log-compressed magnitudes. `--raw` uses linear magnitudes
and the onset margin defaults to 5. Use `--margin` to override it.

Each run replaces two files in the working directory.

| File | Contents |
| --- | --- |
| `flux.csv` | Frame index, window-start time in seconds, and spectral flux |
| `onsets.csv` | Candidate drum-onset window-center times in seconds |

Onset times add half the window (1024 samples, or 23.22 ms at 44.1 kHz).
Run the tests with `ctest --test-dir build --output-on-failure`.
For the local 16-bit `drums.wav` audit, run `python analysis/audit_onsets.py`
with NumPy installed. Results go to `artifacts/onset-audit/`.

## Run the MNIST experiment

The neural network classifies handwritten digits. The drum-onset
command uses spectral flux.

For CUDA training, build the plugin with a compatible NVCC host compiler.
The C++ targets still require GCC 16 with reflection. If CUDA is already
enabled in `build/`, skip this step. Otherwise, reconfigure the same directory
from `tools/song_processor`.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSONG_PROCESSOR_ENABLE_CUDA=ON
cmake --build build
```

Run the executable from a working directory with `mnist.lhnn` and a
`data/` folder containing the uncompressed MNIST IDX files. The `test`
command requires `t10k-images-idx3-ubyte` and `t10k-labels-idx1-ubyte`.
The `train` command also requires `train-images-idx3-ubyte` and
`train-labels-idx1-ubyte`. It resumes from the checkpoint when present
and saves back to `mnist.lhnn`.

```powershell
.\build\song_processor.exe test --backend cuda
.\build\song_processor.exe train
```

Keep local songs, generated stems and CSVs, the build directory, Python
environments, the MNIST dataset, and model checkpoints out of Git.

## Source layout

| Directory | Contents |
| --- | --- |
| `src/CPU/` and `include/CPU/` | Host tensors, math, and CPU neural network layers |
| `src/CUDA/` and `include/CUDA/` | CUDA kernels, model, and MNIST commands |
| `src/VULKAN/` | Vulkan compute shader and inference plugin |
| `src/shared/` and `include/shared/` | MNIST dataset loading and batching for CPU and CUDA |
| `src/music/` and `include/music/` | WAV decoding, FFT, spectral flux, and onset detection |
| `src/main.cpp` | Command-line entry point |
| `python/` | Demucs stem splitter |
| `third_party/` | FFT and WAV decoding dependencies |

The backend namespaces are `nn::cpu`, `nn::cuda`, and `nn::vlk`. Include
`CPU/Matmul.hpp` for `nn::cpu::matmul` or `CUDA/Matmul.cuh` for
`nn::cuda::matmul`. The compile-time registry scans `^^nn` for namespaces
containing a `Backend` type. Inside `nn::cuda`, use `std::` for the host
standard library and `::cuda::std::` for NVIDIA's libcu++.

## Third-party code

The tool builds the real FFT from KissFFT 131.2.0, upstream commit
`7bce4153c6bc8aba2db0e889e576f9d00505cbe1`. Its license is in
[`third_party/kissfft/COPYING`](third_party/kissfft/COPYING).
The WAV decoder uses [`dr_wav.h`](third_party/dr_wav/dr_wav.h), which
includes its license.
