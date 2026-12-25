#include "Memory.h"

#include <fstream>
#include <string>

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

}  // namespace MakersDozen::Tools::MotionModel
