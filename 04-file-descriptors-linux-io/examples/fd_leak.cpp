#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <sys/resource.h>
#include <unistd.h>
#include <vector>

bool writeSample() {
    const int fd = ::open("eos-data.txt", O_CREAT | O_TRUNC | O_WRONLY, 0600);
    if (fd == -1) {
        std::perror("open eos-data.txt");
        return false;
    }
    constexpr char sample[] = "HELLO EOS STORAGE\n";
    const ssize_t count = ::write(fd, sample, sizeof(sample) - 1);
    if (count == -1) {
        std::perror("write eos-data.txt");
        return false;
    }
    if (count != static_cast<ssize_t>(sizeof(sample) - 1)) {
        std::cerr << "short write eos-data.txt\n";
        return false;
    }
    if (::close(fd) == -1) {
        std::perror("close eos-data.txt");
        return false;
    }
    return true;
}

class File {
public:
    File() : fd_(::open("eos-data.txt", O_RDONLY)) {}

    ~File() {
        if (fd_ != -1 && ::close(fd_) == -1) {
            std::perror("close");
        }
    }

    File(const File&) = delete;
    File& operator=(const File&) = delete;

    int fd() const {
        return fd_;
    }

private:
    int fd_;
};

int main() {
    if (!writeSample()) {
        return 1;
    }

    {
        std::ifstream limits("/proc/self/limits");
        if (!limits) {
            std::cerr << "open /proc/self/limits failed\n";
            return 1;
        }
        std::string line;
        while (std::getline(limits, line)) {
            if (line.rfind("Max open files", 0) == 0) {
                std::cout << line << '\n';
                break;
            }
        }
    }

    struct rlimit limit {};
    if (::getrlimit(RLIMIT_NOFILE, &limit) == -1) {
        std::perror("getrlimit");
        return 1;
    }
    limit.rlim_cur = 64;
    if (::setrlimit(RLIMIT_NOFILE, &limit) == -1) {
        std::perror("setrlimit");
        return 1;
    }

    std::vector<int> leaked;
    std::size_t request = 0;
    while (true) {
        ++request;
        const int fd = ::open("eos-data.txt", O_RDONLY);
        if (fd == -1) {
            const int error = errno;
            std::cout << "request " << request << ": open failed: "
                      << std::strerror(error) << '\n';
            if (error != EMFILE) {
                return 1;
            }
            break;
        }
        leaked.push_back(fd);
    }
    if (leaked.empty()) {
        std::cerr << "no leaked descriptors\n";
        return 1;
    }
    std::cout << "leaked fds: " << leaked.front() << ".." << leaked.back() << " ("
              << leaked.size() << " of them)\n";

    for (const int fd : leaked) {
        if (::close(fd) == -1) {
            std::perror("close leaked fd");
            return 1;
        }
    }

    int highestFd = -1;
    for (int i = 0; i < 10000; ++i) {
        File file;
        if (file.fd() == -1) {
            std::perror("open RAII file");
            return 1;
        }
        highestFd = std::max(highestFd, file.fd());
    }
    std::cout << "RAII requests succeeded: 10000; highest fd: " << highestFd << '\n';

    if (::unlink("eos-data.txt") == -1) {
        std::perror("unlink eos-data.txt");
        return 1;
    }
}
