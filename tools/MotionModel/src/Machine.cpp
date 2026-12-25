#include "Machine.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <string>
#include <thread>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/resource.h>
#endif

namespace MakersDozen::Tools::MotionModel {

std::optional<std::uint64_t> freeMemory() {
    std::ifstream information("/proc/meminfo");
    std::string name;
    std::uint64_t kilobytes = 0;
    std::string unit;
    while (information >> name >> kilobytes) {
        if (name == "MemAvailable:") {
            return kilobytes * 1024;
        }
        std::getline(information, unit);
    }
    return std::nullopt;
}

std::optional<std::uint64_t> peakMemory() {
#if defined(__unix__) || defined(__APPLE__)
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) == 0) {
#ifdef __APPLE__
        return static_cast<std::uint64_t>(usage.ru_maxrss);
#else
        return static_cast<std::uint64_t>(usage.ru_maxrss) * 1024;
#endif
    }
#endif
    return std::nullopt;
}

std::uint32_t freeCores() {
    const std::uint32_t cores = std::max(1u, std::thread::hardware_concurrency());
    std::ifstream information("/proc/loadavg");
    double load = 0.0;
    if (!(information >> load)) {
        return cores;
    }
    return static_cast<std::uint32_t>(std::clamp(std::round(cores - load), 1.0, static_cast<double>(cores)));
}

}  // namespace MakersDozen::Tools::MotionModel
