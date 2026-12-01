#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <pthread.h>
#include <signal.h>
#include <sys/time.h>
#include <thread>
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

void alarmHandler(int) {}

bool writeAll(int fd, const char* buffer, std::size_t size, std::size_t& calls,
              std::vector<ssize_t>& results) {
    std::size_t totalWritten = 0;
    while (totalWritten < size) {
        ssize_t n = ::write(fd, buffer + totalWritten, size - totalWritten);
        ++calls;
        results.push_back(n);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (n == 0) {
            return false;
        }
        totalWritten += static_cast<std::size_t>(n);
    }
    return true;
}

int main() {
    if (!writeSample()) {
        return 1;
    }

    const int fileFd = ::open("eos-data.txt", O_RDONLY);
    if (fileFd == -1) {
        std::perror("open eos-data.txt");
        return 1;
    }
    char fileBuffer[100];
    const ssize_t fileCount = ::read(fileFd, fileBuffer, sizeof(fileBuffer));
    if (fileCount == -1) {
        std::perror("read eos-data.txt");
        return 1;
    }
    std::cout << "(a) file read: " << fileCount << " bytes\n";
    if (::close(fileFd) == -1) {
        std::perror("close eos-data.txt");
        return 1;
    }

    int pipeFds[2];
    if (::pipe(pipeFds) == -1) {
        std::perror("pipe");
        return 1;
    }
    char payload[100]{};
    const ssize_t pipeWritten = ::write(pipeFds[1], payload, sizeof(payload));
    if (pipeWritten == -1) {
        std::perror("write pipe");
        return 1;
    }
    if (::close(pipeFds[1]) == -1) {
        std::perror("close pipe writer");
        return 1;
    }
    char pipeBuffer[1000];
    const ssize_t pipeRead = ::read(pipeFds[0], pipeBuffer, sizeof(pipeBuffer));
    if (pipeRead == -1) {
        std::perror("read pipe");
        return 1;
    }
    std::cout << "(b) pipe read: " << pipeRead << " bytes\n";
    if (::close(pipeFds[0]) == -1) {
        std::perror("close pipe reader");
        return 1;
    }

    int nonblockingPipe[2];
    if (::pipe2(nonblockingPipe, O_NONBLOCK) == -1) {
        std::perror("pipe2");
        return 1;
    }
    const int capacity = ::fcntl(nonblockingPipe[0], F_GETPIPE_SZ);
    if (capacity == -1) {
        std::perror("fcntl F_GETPIPE_SZ");
        return 1;
    }
    std::vector<char> largePayload(1024 * 1024, 'P');
    const ssize_t nonblockingWritten =
        ::write(nonblockingPipe[1], largePayload.data(), largePayload.size());
    if (nonblockingWritten == -1) {
        std::perror("write nonblocking pipe");
        return 1;
    }
    std::cout << "(c) nonblocking pipe write: " << nonblockingWritten << " of "
              << largePayload.size() << " bytes; capacity " << capacity << '\n';
    if (::close(nonblockingPipe[0]) == -1 || ::close(nonblockingPipe[1]) == -1) {
        std::perror("close nonblocking pipe");
        return 1;
    }

    struct sigaction action {};
    action.sa_handler = alarmHandler;
    if (::sigemptyset(&action.sa_mask) == -1 ||
        ::sigaction(SIGALRM, &action, nullptr) == -1) {
        std::perror("sigaction");
        return 1;
    }

    int blockingPipe[2];
    if (::pipe(blockingPipe) == -1) {
        std::perror("pipe");
        return 1;
    }

    std::atomic<bool> readerReady{false};
    std::atomic<int> readerError{0};
    std::size_t received = 0;
    std::thread reader([&] {
        sigset_t alarmSet;
        ::sigemptyset(&alarmSet);
        ::sigaddset(&alarmSet, SIGALRM);
        const int maskResult = ::pthread_sigmask(SIG_BLOCK, &alarmSet, nullptr);
        if (maskResult != 0) {
            readerError.store(maskResult);
            readerReady.store(true);
            return;
        }
        readerReady.store(true);
        char buffer[4096];
        while (true) {
            const ssize_t count = ::read(blockingPipe[0], buffer, sizeof(buffer));
            if (count == -1) {
                readerError.store(errno);
                return;
            }
            if (count == 0) {
                return;
            }
            received += static_cast<std::size_t>(count);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });

    while (!readerReady.load()) {
        std::this_thread::yield();
    }
    if (readerError.load() != 0) {
        reader.join();
        std::cerr << "pthread_sigmask failed\n";
        return 1;
    }

    itimerval timer {};
    timer.it_value.tv_usec = 1000;
    timer.it_interval.tv_usec = 1000;
    bool timerStarted = true;
    if (::setitimer(ITIMER_REAL, &timer, nullptr) == -1) {
        std::perror("setitimer start");
        timerStarted = false;
    }

    std::vector<char> blockingPayload(1024 * 1024, 'W');
    std::vector<ssize_t> results;
    std::size_t calls = 0;
    const bool wroteAll =
        writeAll(blockingPipe[1], blockingPayload.data(), blockingPayload.size(), calls,
                 results);

    itimerval stoppedTimer {};
    const bool timerStopped = ::setitimer(ITIMER_REAL, &stoppedTimer, nullptr) == 0;
    if (!timerStopped) {
        std::perror("setitimer stop");
    }
    if (::close(blockingPipe[1]) == -1) {
        std::perror("close blocking pipe writer");
    }
    reader.join();
    if (::close(blockingPipe[0]) == -1) {
        std::perror("close blocking pipe reader");
    }

    std::cout << "(d) writeAll calls: " << calls << "\nfirst write results:";
    for (std::size_t i = 0; i < std::min<std::size_t>(5, results.size()); ++i) {
        std::cout << ' ' << results[i];
    }
    const auto interrupted =
        std::count(results.begin(), results.end(), static_cast<ssize_t>(-1));
    std::cout << "\nwrite calls returning -1/EINTR: " << interrupted
              << "\nbytes received: " << received << '\n';

    if (!timerStarted || !timerStopped || !wroteAll || readerError.load() != 0 ||
        received != blockingPayload.size()) {
        if (readerError.load() != 0) {
            std::cerr << "reader failed: " << std::strerror(readerError.load()) << '\n';
        }
        return 1;
    }
    if (::unlink("eos-data.txt") == -1) {
        std::perror("unlink eos-data.txt");
        return 1;
    }
}
