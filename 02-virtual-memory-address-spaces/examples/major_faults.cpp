#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <sys/mman.h>
#include <sys/resource.h>
#include <unistd.h>
#include <vector>

bool getUsage(struct rusage& usage) {
    if (::getrusage(RUSAGE_SELF, &usage) == -1) {
        std::perror("getrusage");
        return false;
    }
    return true;
}

int main() {
    constexpr std::size_t fileSize = 16ULL * 1024 * 1024;
    constexpr std::size_t chunkSize = 1024 * 1024;
    const char* path = "pagecache-test.dat";
    const int fd = ::open(path, O_CREAT | O_TRUNC | O_RDWR, 0600);
    if (fd == -1) {
        std::perror("open pagecache-test.dat");
        return 1;
    }

    const std::vector<char> chunk(chunkSize, 'E');
    std::size_t written = 0;
    while (written < fileSize) {
        const auto amount = std::min(chunk.size(), fileSize - written);
        const ssize_t result = ::write(fd, chunk.data(), amount);
        if (result <= 0) {
            if (result == -1) {
                std::perror("write pagecache-test.dat");
            } else {
                std::cerr << "write pagecache-test.dat returned 0\n";
            }
            return 1;
        }
        written += static_cast<std::size_t>(result);
    }
    if (::fsync(fd) == -1) {
        std::perror("fsync");
        return 1;
    }

    const int advice = ::posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED);
    if (advice != 0) {
        std::cerr << "posix_fadvise: " << std::strerror(advice) << '\n';
        return 1;
    }

    void* mapping = ::mmap(nullptr, fileSize, PROT_READ, MAP_PRIVATE, fd, 0);
    if (mapping == MAP_FAILED) {
        std::perror("mmap pagecache-test.dat");
        return 1;
    }
    if (::close(fd) == -1) {
        std::perror("close pagecache-test.dat");
        return 1;
    }

    const long pageSize = ::sysconf(_SC_PAGESIZE);
    if (pageSize <= 0) {
        std::perror("sysconf");
        return 1;
    }
    const auto* bytes = static_cast<const unsigned char*>(mapping);
    for (int pass = 1; pass <= 2; ++pass) {
        struct rusage before {};
        struct rusage after {};
        if (!getUsage(before)) {
            return 1;
        }
        unsigned long long checksum = 0;
        for (std::size_t offset = 0; offset < fileSize;
             offset += static_cast<std::size_t>(pageSize)) {
            checksum += bytes[offset];
        }
        if (!getUsage(after)) {
            return 1;
        }
        std::cout << "pass " << pass << ": major faults "
                  << after.ru_majflt - before.ru_majflt << ", minor faults "
                  << after.ru_minflt - before.ru_minflt << ", checksum " << checksum
                  << '\n';
    }

    if (::munmap(mapping, fileSize) == -1) {
        std::perror("munmap");
        return 1;
    }
    if (std::remove(path) != 0) {
        std::perror("remove pagecache-test.dat");
        return 1;
    }
}
