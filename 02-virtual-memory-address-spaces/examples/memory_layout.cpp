#include <array>
#include <cstdio>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <sys/mman.h>

int globalCount = 100;
int uninitialisedCount;

struct Region {
    const char* name;
    const void* address;
};

bool printMapping(const Region& region) {
    std::ifstream maps("/proc/self/maps");
    if (!maps) {
        std::perror("open /proc/self/maps");
        return false;
    }

    const auto address = reinterpret_cast<std::uintptr_t>(region.address);
    std::string line;
    while (std::getline(maps, line)) {
        std::istringstream input(line);
        std::string range;
        input >> range;
        const auto separator = range.find('-');
        if (separator == std::string::npos) {
            continue;
        }
        const auto start = std::stoull(range.substr(0, separator), nullptr, 16);
        const auto end = std::stoull(range.substr(separator + 1), nullptr, 16);
        if (address >= start && address < end) {
            std::cout << region.name << " mapping: " << line << '\n';
            return true;
        }
    }
    std::cerr << region.name << " mapping not found\n";
    return false;
}

int main() {
    int requestId = 42;
    int* buffer = new int[1000];
    constexpr std::size_t mmapSize = 1024 * 1024;
    void* mapped = ::mmap(nullptr, mmapSize, PROT_READ | PROT_WRITE,
                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mapped == MAP_FAILED) {
        std::perror("mmap");
        return 1;
    }

    const std::array regions{
        Region{"text", reinterpret_cast<const void*>(&main)},
        Region{"data", &globalCount},
        Region{"bss", &uninitialisedCount},
        Region{"heap", buffer},
        Region{"stack requestId", &requestId},
        Region{"stack buffer pointer", &buffer},
        Region{"shared library", reinterpret_cast<const void*>(&std::puts)},
        Region{"mmap", mapped},
    };

    for (const auto& region : regions) {
        std::cout << region.name << " address: " << region.address << '\n';
    }
    bool mappingsFound = true;
    for (const auto& region : regions) {
        mappingsFound = printMapping(region) && mappingsFound;
    }

    delete[] buffer;
    if (::munmap(mapped, mmapSize) == -1) {
        std::perror("munmap");
        return 1;
    }
    return mappingsFound ? 0 : 1;
}
