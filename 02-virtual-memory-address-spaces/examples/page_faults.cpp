#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <sys/mman.h>
#include <sys/resource.h>
#include <unistd.h>

struct Snapshot {
    long vmSize = 0;
    long vmRss = 0;
    long minorFaults = 0;
    long majorFaults = 0;
};

bool takeSnapshot(Snapshot& snapshot) {
    std::ifstream status("/proc/self/status");
    if (!status) {
        std::perror("open /proc/self/status");
        return false;
    }
    std::string line;
    while (std::getline(status, line)) {
        std::istringstream input(line);
        std::string name;
        long value = 0;
        input >> name >> value;
        if (name == "VmSize:") {
            snapshot.vmSize = value;
        } else if (name == "VmRSS:") {
            snapshot.vmRss = value;
        }
    }

    struct rusage usage {};
    if (::getrusage(RUSAGE_SELF, &usage) == -1) {
        std::perror("getrusage");
        return false;
    }
    snapshot.minorFaults = usage.ru_minflt;
    snapshot.majorFaults = usage.ru_majflt;
    return true;
}

void printSnapshot(const char* label, const Snapshot& snapshot) {
    std::cout << label << ": VmSize " << snapshot.vmSize << " kB, VmRSS "
              << snapshot.vmRss << " kB, minor faults " << snapshot.minorFaults
              << ", major faults " << snapshot.majorFaults << '\n';
}

void printDelta(const char* label, const Snapshot& before, const Snapshot& after) {
    std::cout << label << " delta: VmSize " << after.vmSize - before.vmSize
              << " kB, VmRSS " << after.vmRss - before.vmRss
              << " kB, minor faults " << after.minorFaults - before.minorFaults
              << ", major faults " << after.majorFaults - before.majorFaults << '\n';
}

int main() {
    constexpr std::size_t mappingSize = 64ULL * 1024 * 1024;
    const long pageSize = ::sysconf(_SC_PAGESIZE);
    if (pageSize <= 0) {
        std::perror("sysconf");
        return 1;
    }

    Snapshot start;
    if (!takeSnapshot(start)) {
        return 1;
    }
    printSnapshot("start", start);

    void* mapping = ::mmap(nullptr, mappingSize, PROT_READ | PROT_WRITE,
                           MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mapping == MAP_FAILED) {
        std::perror("mmap");
        return 1;
    }
    Snapshot mapped;
    if (!takeSnapshot(mapped)) {
        return 1;
    }
    printSnapshot("after mmap", mapped);
    printDelta("after mmap", start, mapped);

    auto* bytes = static_cast<volatile unsigned char*>(mapping);
    for (std::size_t offset = 0; offset < mappingSize;
         offset += static_cast<std::size_t>(pageSize)) {
        bytes[offset] = 1;
    }

    Snapshot touched;
    if (!takeSnapshot(touched)) {
        return 1;
    }
    printSnapshot("after touch", touched);
    printDelta("after touch", mapped, touched);

    if (::munmap(mapping, mappingSize) == -1) {
        std::perror("munmap");
        return 1;
    }
}
