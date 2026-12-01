#include <cstdio>
#include <fcntl.h>
#include <iostream>
#include <sys/syscall.h>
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
    std::cout << "SYS_openat: " << SYS_openat << '\n'
              << "SYS_read: " << SYS_read << '\n'
              << "SYS_write: " << SYS_write << '\n'
              << "SYS_close: " << SYS_close << '\n'
              << std::flush;

    const long fd = ::syscall(SYS_openat, AT_FDCWD, "eos-data.txt", O_RDONLY, 0);
    if (fd == -1) {
        std::perror("syscall openat");
        return 1;
    }

    char buffer[100];
    const long bytesRead = ::syscall(SYS_read, fd, buffer, sizeof(buffer));
    if (bytesRead == -1) {
        std::perror("syscall read");
        return 1;
    }
    std::cout << "bytes read: " << bytesRead << '\n' << std::flush;

    const long written = ::syscall(SYS_write, STDOUT_FILENO, buffer, bytesRead);
    if (written == -1) {
        std::perror("syscall write");
        return 1;
    }
    if (written != bytesRead) {
        std::cerr << "short syscall write\n";
        return 1;
    }

    if (::syscall(SYS_close, fd) == -1) {
        std::perror("syscall close");
        return 1;
    }
    if (::unlink("eos-data.txt") == -1) {
        std::perror("unlink eos-data.txt");
        return 1;
    }
}
