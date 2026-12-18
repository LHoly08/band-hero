#include "shared/ExecutableDirectory.hpp"

#include <cstdint>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

std::filesystem::path executableDirectory() {
    namespace fs = std::filesystem;
#ifdef _WIN32
    std::wstring path(32768, L'\0');
    auto count = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!count || count >= path.size())
        throw std::runtime_error("Cannot locate executable");
    path.resize(count);
    return fs::path(path).parent_path();
#elif defined(__APPLE__)
    std::uint32_t size{};
    _NSGetExecutablePath(nullptr, &size);
    std::string path(size, '\0');
    if (_NSGetExecutablePath(path.data(), &size) != 0)
        throw std::runtime_error("Cannot locate executable");
    return fs::canonical(path.c_str()).parent_path();
#else
    return fs::read_symlink("/proc/self/exe").parent_path();
#endif
}
