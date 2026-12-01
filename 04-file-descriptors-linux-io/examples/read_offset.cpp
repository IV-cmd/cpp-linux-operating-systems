#include <cstddef>
#include <cstdio>
#include <fcntl.h>
#include <iostream>
#include <unistd.h>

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

bool readAndPrint(int fd, const char* label, std::size_t amount) {
    char buffer[100];
    const ssize_t count = ::read(fd, buffer, amount);
    if (count == -1) {
        std::perror("read");
        return false;
    }
    const off_t offset = ::lseek(fd, 0, SEEK_CUR);
    if (offset == -1) {
        std::perror("lseek");
        return false;
    }
    std::cout << label << ": n = " << count << ", offset = " << offset << ", data = ";
    std::cout.write(buffer, count);
    std::cout << '\n';
    return true;
}

int main() {
    if (!writeSample()) {
        return 1;
    }
    const int fd = ::open("eos-data.txt", O_RDONLY);
    if (fd == -1) {
        std::perror("open eos-data.txt");
        return 1;
    }

    if (!readAndPrint(fd, "first read", 5) || !readAndPrint(fd, "second read", 4)) {
        return 1;
    }
    if (::lseek(fd, 10, SEEK_SET) == -1) {
        std::perror("lseek to 10");
        return 1;
    }
    if (!readAndPrint(fd, "read after seek", 100) ||
        !readAndPrint(fd, "read at EOF", 100)) {
        return 1;
    }
    if (::close(fd) == -1) {
        std::perror("close");
        return 1;
    }
    if (::unlink("eos-data.txt") == -1) {
        std::perror("unlink eos-data.txt");
        return 1;
    }
}
