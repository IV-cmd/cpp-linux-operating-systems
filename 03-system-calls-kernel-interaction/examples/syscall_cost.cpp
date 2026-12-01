#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fcntl.h>
#include <iomanip>
#include <iostream>
#include <string>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>

constexpr long iterations = 1'000'000;
constexpr std::size_t payloadSize = 1024 * 1024;

[[gnu::noinline]] int ordinaryFunction(int value) {
    return value + 1;
}

bool writePayload(std::size_t chunkSize, const char* label) {
    const int fd = ::open("/dev/null", O_WRONLY);
    if (fd == -1) {
        std::perror("open /dev/null");
        return false;
    }

    const std::vector<char> payload(payloadSize, 'x');
    std::size_t offset = 0;
    std::size_t calls = 0;
    const auto start = std::chrono::steady_clock::now();
    while (offset < payload.size()) {
        const auto amount = std::min(chunkSize, payload.size() - offset);
        const ssize_t result = ::write(fd, payload.data() + offset, amount);
        ++calls;
        if (result <= 0) {
            if (result == 0) {
                std::cerr << "write /dev/null returned 0\n";
            } else {
                std::perror("write /dev/null");
            }
            return false;
        }
        offset += static_cast<std::size_t>(result);
    }
    const auto end = std::chrono::steady_clock::now();
    if (::close(fd) == -1) {
        std::perror("close /dev/null");
        return false;
    }

    const auto elapsed =
        std::chrono::duration<double, std::milli>(end - start).count();
    std::cout << label << ": " << calls << " write calls, " << std::fixed
              << std::setprecision(3) << elapsed << " ms\n";
    return true;
}

int main(int argc, char* argv[]) {
    if (argc == 2 && std::string(argv[1]) == "bytes") {
        return writePayload(1, "1-byte writes") ? 0 : 1;
    }

    long long syscallChecksum = 0;
    const auto syscallStart = std::chrono::steady_clock::now();
    for (long i = 0; i < iterations; ++i) {
        const long result = ::syscall(SYS_getppid);
        if (result == -1) {
            std::perror("syscall getppid");
            return 1;
        }
        syscallChecksum += result;
    }
    const auto syscallEnd = std::chrono::steady_clock::now();

    long long functionChecksum = 0;
    const auto functionStart = std::chrono::steady_clock::now();
    for (int i = 0; i < iterations; ++i) {
        functionChecksum += ordinaryFunction(i);
    }
    const auto functionEnd = std::chrono::steady_clock::now();

    const auto syscallNs =
        std::chrono::duration<double, std::nano>(syscallEnd - syscallStart).count() /
        iterations;
    const auto functionNs =
        std::chrono::duration<double, std::nano>(functionEnd - functionStart).count() /
        iterations;
    std::cout << std::fixed << std::setprecision(2)
              << "syscall(SYS_getppid): " << syscallNs << " ns/call, checksum "
              << syscallChecksum << '\n'
              << "ordinary function: " << functionNs << " ns/call, checksum "
              << functionChecksum << '\n';

    if (!writePayload(1, "1-byte writes") ||
        !writePayload(4096, "4096-byte writes")) {
        return 1;
    }
}
