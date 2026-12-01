#include <cstdio>
#include <filesystem>
#include <fcntl.h>
#include <iostream>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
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

bool printTarget(const char* label, int fd) {
    std::error_code error;
    const auto target =
        std::filesystem::read_symlink("/proc/self/fd/" + std::to_string(fd), error);
    if (error) {
        std::cerr << "readlink fd " << fd << ": " << error.message() << '\n';
        return false;
    }
    std::cout << label << " fd " << fd << " -> " << target.string() << '\n';
    return true;
}

int main() {
    if (!writeSample()) {
        return 1;
    }
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator("/proc/self/fd", error)) {
        const auto fd = entry.path().filename().string();
        const auto target = std::filesystem::read_symlink(entry.path(), error);
        if (error) {
            std::cerr << "readlink " << entry.path() << ": " << error.message() << '\n';
            return 1;
        }
        std::cout << "fd " << fd << " -> " << target.string() << '\n';
    }
    if (error) {
        std::cerr << "open /proc/self/fd: " << error.message() << '\n';
        return 1;
    }

    const int fileFd = ::open("eos-data.txt", O_RDONLY);
    if (fileFd == -1) {
        std::perror("open eos-data.txt");
        return 1;
    }
    if (!printTarget("file", fileFd)) {
        return 1;
    }

    int pipeFds[2];
    if (::pipe(pipeFds) == -1) {
        std::perror("pipe");
        return 1;
    }
    if (!printTarget("pipe read", pipeFds[0]) ||
        !printTarget("pipe write", pipeFds[1])) {
        return 1;
    }

    const int socketFd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (socketFd == -1) {
        std::perror("socket");
        return 1;
    }
    if (!printTarget("socket", socketFd)) {
        return 1;
    }

    if (::close(fileFd) == -1) {
        std::perror("close file fd");
        return 1;
    }
    const int reopenedFd = ::open("eos-data.txt", O_RDONLY);
    if (reopenedFd == -1) {
        std::perror("reopen eos-data.txt");
        return 1;
    }
    std::cout << "reopened file fd: " << reopenedFd << '\n';

    if (::close(reopenedFd) == -1 || ::close(pipeFds[0]) == -1 ||
        ::close(pipeFds[1]) == -1 || ::close(socketFd) == -1) {
        std::perror("close");
        return 1;
    }
    if (::unlink("eos-data.txt") == -1) {
        std::perror("unlink eos-data.txt");
        return 1;
    }
}
