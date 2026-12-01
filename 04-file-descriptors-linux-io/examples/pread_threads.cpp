#include <atomic>
#include <cstdio>
#include <fcntl.h>
#include <functional>
#include <iostream>
#include <thread>
#include <unistd.h>

constexpr std::size_t blockSize = 100;
constexpr int iterations = 100'000;

void readWithSeek(int fd, off_t offset, char expected, std::atomic<std::size_t>& wrong,
                  std::atomic<bool>& failed) {
    char buffer[blockSize];
    for (int i = 0; i < iterations; ++i) {
        if (::lseek(fd, offset, SEEK_SET) == -1) {
            failed.store(true);
            return;
        }
        const ssize_t count = ::read(fd, buffer, sizeof(buffer));
        if (count == -1) {
            failed.store(true);
            return;
        }
        if (count != static_cast<ssize_t>(sizeof(buffer)) || buffer[0] != expected) {
            ++wrong;
        }
    }
}

void readWithPread(int fd, off_t offset, char expected, std::atomic<std::size_t>& wrong,
                   std::atomic<bool>& failed) {
    char buffer[blockSize];
    for (int i = 0; i < iterations; ++i) {
        const ssize_t count = ::pread(fd, buffer, sizeof(buffer), offset);
        if (count == -1) {
            failed.store(true);
            return;
        }
        if (count != static_cast<ssize_t>(sizeof(buffer)) || buffer[0] != expected) {
            ++wrong;
        }
    }
}

int main() {
    const int fd = ::open("blocks.dat", O_CREAT | O_TRUNC | O_RDWR, 0600);
    if (fd == -1) {
        std::perror("open blocks.dat");
        return 1;
    }

    char blocks[10 * blockSize];
    for (int block = 0; block < 10; ++block) {
        for (std::size_t i = 0; i < blockSize; ++i) {
            blocks[static_cast<std::size_t>(block) * blockSize + i] =
                static_cast<char>('A' + block);
        }
    }
    const ssize_t written = ::write(fd, blocks, sizeof(blocks));
    if (written == -1) {
        std::perror("write blocks.dat");
        return 1;
    }
    if (written != static_cast<ssize_t>(sizeof(blocks))) {
        std::cerr << "short write blocks.dat\n";
        return 1;
    }

    std::atomic<std::size_t> seekWrong{0};
    std::atomic<bool> failed{false};
    std::thread seekA(readWithSeek, fd, 0, 'A', std::ref(seekWrong), std::ref(failed));
    std::thread seekB(readWithSeek, fd, 5 * blockSize, 'F', std::ref(seekWrong),
                      std::ref(failed));
    seekA.join();
    seekB.join();
    if (failed.load()) {
        std::cerr << "lseek/read failed\n";
        return 1;
    }
    std::cout << "lseek + read wrong reads: " << seekWrong.load() << '\n';

    std::atomic<std::size_t> preadWrong{0};
    failed.store(false);
    std::thread preadA(readWithPread, fd, 0, 'A', std::ref(preadWrong),
                       std::ref(failed));
    std::thread preadB(readWithPread, fd, 5 * blockSize, 'F', std::ref(preadWrong),
                       std::ref(failed));
    preadA.join();
    preadB.join();
    if (failed.load()) {
        std::cerr << "pread failed\n";
        return 1;
    }
    std::cout << "pread wrong reads: " << preadWrong.load() << '\n';

    if (::lseek(fd, 17, SEEK_SET) == -1) {
        std::perror("lseek before pread");
        return 1;
    }
    const off_t before = ::lseek(fd, 0, SEEK_CUR);
    if (before == -1) {
        std::perror("lseek current offset");
        return 1;
    }
    char buffer[blockSize];
    if (::pread(fd, buffer, sizeof(buffer), 5 * blockSize) == -1) {
        std::perror("pread sample");
        return 1;
    }
    const off_t after = ::lseek(fd, 0, SEEK_CUR);
    if (after == -1) {
        std::perror("lseek current offset");
        return 1;
    }
    std::cout << "offset before one pread: " << before << '\n'
              << "offset after one pread: " << after << '\n';

    if (::close(fd) == -1) {
        std::perror("close blocks.dat");
        return 1;
    }
    if (::unlink("blocks.dat") == -1) {
        std::perror("unlink blocks.dat");
        return 1;
    }
}
