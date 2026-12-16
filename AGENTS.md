# BandHero agent notes

## Project layout

- `src/` and `include/` contain the C++ game code.
- `assets/` contains game assets, which CMake copies beside the built executable.
- `tools/song_processor/python/` contains the installable Python stem splitter.

## Build and run

- Use CMake 3.31 or newer and a C++26 compiler that supports `-freflection`.
- Build with `cmake --build build --parallel` after configuring the build directory.
- Run `./build/BandHero` from the repository root in a graphical session.
- Do not edit generated files in `build/`.

## Validation

- Build `BandHero` after changing C++ code or CMake files.
- For Python changes, work from `tools/song_processor/python/` and run the splitter
  as a package (`python -m stem_splitter`) or through its installed
  `stem-splitter` command.

## Editing

- Check `git status` before editing and preserve existing work in progress.
- Keep asset paths in code consistent with the files under `assets/`.
- Prefer changing the assets instead of coding them into the game.

## C++ coding style

Follow this guide for first-party C++ and CUDA code. Match the surrounding
file when conventions differ. Keep unrelated formatting, public names, and
third-party sources intact.

### Layout and names

- Use two spaces for new game code. Keep the existing four-space indentation
  in song processor files that use it. Put opening braces on the same line
  and align wrapped arguments. Aim for 80 columns in game code.
- Write `const Tensor &input`, `float *data`, and `auto &&[i, note]` in game
  code. Preserve local spacing such as `const Tensor& input` in the processor.
- Use `PascalCase` for types, concepts, enum values, template parameters, and
  named constants. Use `lowerCamelCase` for functions, arguments, locals, and
  plain data fields. Prefix private instance data with `m_`, as in
  `m_activeBuffer`. Follow existing `s_` names for static data where used.
- Keep game types in `namespace bh`. Qualify standard names with `std::` and
  raylib names with `::`, as in `::Vector2` and `::GetMousePosition()`.
  Avoid file-wide `using namespace` directives.
- Use `#pragma once` and include what the file uses. Group standard headers,
  external headers, and project headers with blank lines. Use paths relative
  to the include root, such as `"core/StateStack.hpp"`.
- Pair `include/<area>/Name.hpp` with `src/<area>/Name.cpp`. Keep template
  definitions visible in headers. Put non-template implementation details in
  source files, using an anonymous namespace for file-local helpers.

### Types and interfaces

- Default-initialize members with braces, such as `bool m_dirty{};` and
  `Section m_section{Section::General};`. Use constructor initializer lists
  in declaration order. Use designated initializers for named aggregate
  fields when the meaning of positional values would be unclear.
- Use the smallest fixed-width unsigned integer that covers the full range
  of a nonnegative value. For example, use `std::uint8_t` for 0 through 255.
  Include sentinels and the final loop increment when checking the range.
  Use `std::size_t` for general sizes and indices, and signed types when
  negatives are meaningful. Validate external values before narrowing.
  Preserve widths required by file formats, controller packets and APIs.
- Always use `enum class` with the smallest suitable explicit underlying
  type. Assign the first enumerator its numeric value explicitly, as in
  `enum class Mode : std::uint8_t { Easy = 0, Hard };`. Preserve existing
  values, including nonzero starts. Prefer `std::to_underlying(value)`.
- Use `float` literals such as `16.f` for raylib coordinates.
- Prefer `const` for values that stay fixed. Use `auto` when the initializer
  makes the type clear. Spell out types when width, ownership, or a numeric
  conversion matters.
- Pass small values by value, read-only objects by `const T &`, and mutable
  objects by `T &`. Use `std::string_view` and `std::span` for borrowed input.
  Store an owning value if the source can expire.
- Always write the access specifier for each section of a `class`, including
  an initial `private:` section. Omit redundant `public:` on a `struct`.
  Put the public interface first. Use `struct` for plain data and `class` for
  objects that maintain invariants. Use `explicit` for constructors that
  should not convert implicitly, `override` for overrides, and `= default` or
  `= delete` to express lifetime and ownership rules.
- Mark read-only methods `const`. Use `noexcept` only when the function can
  honor it. Use `[[nodiscard]]` when discarding a result would be a mistake.

### Loops and compile-time code

- Prefer range-based loops and structured bindings. Use `std::views::enumerate`
  when both index and value matter, `std::views::zip` for paired ranges, and
  `std::views::as_const` before enumeration for read-only access. Keep explicit
  indices for bit operations, matrix kernels, and other offset-based work.
- Use named concepts and `requires` for template interfaces. Use `if constexpr`
  for type-specific branches, `constexpr` for constants, and `consteval` for
  work that must finish during compilation.
- Use C++26 reflection when existing declarations already supply the
  information. Check whether reflected entities have identifiers before
  reading them. Keep reflected identifiers stable when they determine asset
  paths or persisted names.
- Target the project's GCC 16 C++26 toolchain with `-freflection`. Use
  `<simd>` directly. Avoid compatibility branches for older compilers.
  Keep CUDA kernels in C++20 `.cu` files and reflection in host C++.

For example, when advancing a set list, read each current player and write
the replacement into the corresponding destination slot.

```cpp
std::array<std::unique_ptr<bh::PlayerBase>, PlayerCount> newPlayers;
for (auto &&[player, newPlayer] : std::views::zip(m_players, newPlayers)) {
  newPlayer = player->changeSong(nextSong);
}
```

### Ownership, errors, and validation

- Prefer values, RAII handles, and `std::unique_ptr` for exclusive ownership.
  Use the existing resource manager for textures and the state stack for
  queued transitions. Keep owners alive while callbacks or workers borrow
  their data.
- Use early returns for invalid or empty input. Validate files, serial data,
  and user input at runtime. Reserve `contract_assert` for internal invariants
  in the game. Release builds can ignore contracts, so keep side effects out
  of predicates.
- Put song processor backends in `nn::cpu`, `nn::cuda`, and `nn::vlk`.
  Keep the global `cuda` namespace available to NVIDIA. Use `std::` for
  host code and `::cuda::std::` for libcu++ inside `nn::cuda`, as in
  `::cuda::std::max(0.0f, input[index])`.
- Discover compile-time backends by reflecting `^^nn`. Keep CPU execution
  independent of optional GPU libraries and preserve the plugin entry points.
- Comment on reasoning, ownership, data layout, and assumptions that a reader
  cannot infer from the code. Keep comments close to the relevant operation.
- Follow the validation steps above. For song processor changes, also build
  the affected configuration and run `ctest --test-dir <build-dir> --output-on-failure`.
  Report skipped hardware checks separately from passing tests.

### Examples in this repository

- [StateStack.hpp](include/core/StateStack.hpp) shows constrained templates,
  queued ownership transfers, and contracts.
- [Instrument.hpp](include/gameplay/instruments/Instrument.hpp) shows enum
  reflection, constrained specializations, and indexed range loops.
- [SettingsState.hpp](include/states/SettingsState.hpp) shows state interfaces,
  resource handles, and member initialization.
- [Matmul.cpp](tools/song_processor/src/CPU/Matmul.cpp) shows SIMD packs,
  row partitioning, and worker lifetimes.
