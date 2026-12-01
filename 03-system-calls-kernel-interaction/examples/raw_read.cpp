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

int main() {
    if (!writeSample()) {
        return 1;
    }
    const int fd = ::open("eos-data.txt", O_RDONLY);
    if (fd == -1) {
        std::perror("open eos-data.txt");
        return 1;
    }

    char buffer[100];
    const ssize_t bytesRead = ::read(fd, buffer, sizeof(buffer));
    if (bytesRead == -1) {
        std::perror("read");
        return 1;
    }
    std::cout << "bytes read: " << bytesRead << '\n';
    std::cout.write(buffer, bytesRead);
    if (bytesRead == 0 || buffer[bytesRead - 1] != '\n') {
        std::cout << '\n';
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
