#pragma once

#include <elden-x/utils/modutils.hpp>
#include <spdlog/spdlog.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef WIN32_LEAN_AND_MEAN

#include <cstdio>
#include <stdexcept>
#include <string>

namespace hookutils {
/**
 * Same as modutils::hook, but names the hook in the error message and logs the resolved address
 * so signature failures on new game versions are easy to identify in the log.
 *
 * If file_rva is given and the scan fails, the bytes at that RVA in the live image are dumped.
 * They can be compared against the on-disk .exe to detect runtime patches from other mods.
 */
template <typename F>
inline void hook(const char *name, const modutils::scanopts &opts, F &detour, F *&trampoline,
                 uint64_t file_rva = 0) {
    auto function = modutils::scan<F>(opts);
    if (function == nullptr) {
        std::string message = std::string("Failed to find original function address for ") + name;
        auto base = reinterpret_cast<unsigned char *>(GetModuleHandleA("eldenring.exe"));
        if (base && file_rva) {
            message += " (bytes at file RVA ";
            message += std::to_string(file_rva);
            message += ": ";
            for (int i = 0; i < 48; i++) {
                char buf[4];
                snprintf(buf, sizeof(buf), "%02x ", base[file_rva + i]);
                message += buf;
            }
            message += ")";
        }
        throw std::runtime_error(message);
    }
    SPDLOG_INFO("Found {} at {}", name, static_cast<const void *>(function));
    modutils::impl::hook(reinterpret_cast<void *>(function), reinterpret_cast<void *>(&detour),
                          reinterpret_cast<void **>(&trampoline));
}
}
