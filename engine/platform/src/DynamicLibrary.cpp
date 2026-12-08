#include "forge/platform/DynamicLibrary.hpp"

#include <SDL3/SDL_loadso.h>

#include <csignal>
#include <fstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace forge::platform {

struct DynamicLibrary::Impl {
    SDL_SharedObject* handle{nullptr};

    ~Impl() {
        if (handle != nullptr) {
            SDL_UnloadObject(handle);
            handle = nullptr;
        }
    }
};

DynamicLibrary::DynamicLibrary() = default;

DynamicLibrary::DynamicLibrary(const std::filesystem::path& path)
    : m_impl(std::make_unique<Impl>()) {
    const std::string pathStr = path.string();
    m_impl->handle = SDL_LoadObject(pathStr.c_str());
}

DynamicLibrary::~DynamicLibrary() = default;
DynamicLibrary::DynamicLibrary(DynamicLibrary&& other) noexcept = default;
DynamicLibrary& DynamicLibrary::operator=(DynamicLibrary&& other) noexcept = default;

bool DynamicLibrary::IsLoaded() const {
    return m_impl != nullptr && m_impl->handle != nullptr;
}

void* DynamicLibrary::GetRawSymbol(const std::string& name) const {
    if (!IsLoaded()) {
        return nullptr;
    }
    return reinterpret_cast<void*>(SDL_LoadFunction(m_impl->handle, name.c_str()));
}

namespace {

std::filesystem::path g_crashDir;

void WriteCrashMarker(const char* reason) {
    if (g_crashDir.empty()) {
        return;
    }
    std::error_code ec;
    std::filesystem::create_directories(g_crashDir, ec);
    std::ofstream out(g_crashDir / "forge_crash.log", std::ios::app);
    if (out.is_open()) {
        out << "FORGE CRASH: " << reason << "\n";
        out.flush();
    }
}

void SignalHandler(int sig) {
    WriteCrashMarker(sig == SIGSEGV ? "SIGSEGV" : "SIGNAL");
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}

#ifdef _WIN32
LONG WINAPI WinUnhandledExceptionFilter(EXCEPTION_POINTERS* /*info*/) {
    WriteCrashMarker("Windows Unhandled Exception");
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

} // namespace

void InstallCrashHandler(const std::filesystem::path& crashLogDir) {
    g_crashDir = crashLogDir;
    std::signal(SIGSEGV, SignalHandler);
    std::signal(SIGABRT, SignalHandler);
#ifdef _WIN32
    SetUnhandledExceptionFilter(WinUnhandledExceptionFilter);
#endif
}

} // namespace forge::platform
