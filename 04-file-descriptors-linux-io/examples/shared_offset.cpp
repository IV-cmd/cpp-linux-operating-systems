#include <cstdio>
#include <fcntl.h>
#include <iostream>
#include <sys/wait.h>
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
    const int duplicate = ::dup(fd);
    if (duplicate == -1) {
        std::perror("dup");
        return 1;
    }

    char buffer[10];
    const ssize_t firstCount = ::read(fd, buffer, 5);
    if (firstCount == -1) {
        std::perror("read");
        return 1;
    }
    std::cout << "first read: ";
    std::cout.write(buffer, firstCount);
    std::cout << '\n';

    const off_t duplicateOffset = ::lseek(duplicate, 0, SEEK_CUR);
    if (duplicateOffset == -1) {
        std::perror("lseek duplicate");
        return 1;
    }
    std::cout << "duplicate offset after first read: " << duplicateOffset << '\n'
              << std::flush;

    const pid_t child = ::fork();
    if (child == -1) {
        std::perror("fork");
        return 1;
    }
    if (child == 0) {
        const ssize_t childCount = ::read(fd, buffer, 4);
        if (childCount == -1) {
            std::perror("child read");
            ::_exit(1);
        }
        std::cout << "child read: ";
        std::cout.write(buffer, childCount);
        std::cout << '\n' << std::flush;
        ::_exit(0);
    }

    int status = 0;
    if (::waitpid(child, &status, 0) == -1) {
        std::perror("waitpid");
        return 1;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        std::cerr << "child read failed\n";
        return 1;
    }
    const off_t parentOffset = ::lseek(duplicate, 0, SEEK_CUR);
    if (parentOffset == -1) {
        std::perror("lseek parent offset");
        return 1;
    }
    std::cout << "parent offset after child read: " << parentOffset << '\n';

    const int separate = ::open("eos-data.txt", O_RDONLY);
    if (separate == -1) {
        std::perror("open second description");
        return 1;
    }
    const off_t separateOffset = ::lseek(separate, 0, SEEK_CUR);
    if (separateOffset == -1) {
        std::perror("lseek separate offset");
        return 1;
    }
    std::cout << "separate open offset: " << separateOffset << '\n';

    if (::close(separate) == -1 || ::close(duplicate) == -1 || ::close(fd) == -1) {
        std::perror("close");
        return 1;
    }
    if (::unlink("eos-data.txt") == -1) {
        std::perror("unlink eos-data.txt");
        return 1;
    }
}
