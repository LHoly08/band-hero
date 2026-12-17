# Band Hero song processor

Use the Python stem splitter to produce `drums.wav`, then run the C++ song
processor to export candidate drum-onset times. The C++ tool builds
independently of the game.

## Build the song processor

Start in `tools/song_processor`. Use CMake 3.31 or newer, Ninja and GCC 16
with C++26 `<simd>` and `<meta>` support. CMake enables `-freflection` for
C++ sources. WAV analysis runs on the CPU.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSONG_PROCESSOR_ENABLE_CUDA=OFF
cmake --build build
```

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
cmake -S . -B build-cuda -G Ninja -DCMAKE_C_COMPILER=gcc \
  -DCMAKE_CXX_COMPILER=g++ -DCMAKE_CUDA_HOST_COMPILER=/usr/bin/g++-14 \
  -DCMAKE_CUDA_ARCHITECTURES=86 -DSONG_PROCESSOR_ENABLE_CUDA=ON \
  -DSONG_PROCESSOR_ENABLE_VULKAN=ON
cmake --build build-cuda --parallel
ctest --test-dir build-cuda --output-on-failure
./build-cuda/song_processor check
./build-cuda/song_processor check --backend vulkan
./build-cuda/song_processor check --backend cuda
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

Skip this step if you already have a drum WAV. From `tools/song_processor`,
install the splitter in a virtual environment and pass the song name without
its extension. The default input extension is `mp3`.

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install ./python
.\.venv\Scripts\python.exe -m stem_splitter --path "D:\audio" --name "Bored"
```

This reads `D:\audio\Bored.mp3` and writes the stems under
`Songs/Bored/Audio/` in the working directory. For a different input
extension, pass `--ftype wav` or `--ftype flac`. On Linux, use
`.venv/bin/python` for the virtual environment commands.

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
The C++ targets still require GCC 16 with reflection. From
`tools/song_processor`, use a separate build directory.

```powershell
cmake -S . -B build-cuda -G Ninja -DCMAKE_BUILD_TYPE=Release -DSONG_PROCESSOR_ENABLE_CUDA=ON
cmake --build build-cuda
```

Run the executable from a working directory with `mnist.lhnn` and a
`data/` folder containing the uncompressed MNIST IDX files. The `test`
command requires `t10k-images-idx3-ubyte` and `t10k-labels-idx1-ubyte`.
The `train` command also requires `train-images-idx3-ubyte` and
`train-labels-idx1-ubyte`. It resumes from the checkpoint when present
and saves back to `mnist.lhnn`.

```powershell
.\build-cuda\song_processor.exe test --backend cuda
.\build-cuda\song_processor.exe train
```

Keep local songs, generated stems and CSVs, build directories, Python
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
