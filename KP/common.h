#ifndef COMMON_H
#define COMMON_H

#include <cstdint>
#include <ctime>
#include <climits>
#include <csignal>
#include <cerrno>
#include <cstring>
#include <string>
#include <sys/types.h>
#include <unistd.h>

constexpr const char* SERVER_FIFO = "./server.fifo";
constexpr const char* HISTORY_FILE = "./history.dat";
constexpr int MAX_CLIENTS = 20;
constexpr int MAX_LOGIN = 32;
constexpr int MAX_TEXT = 512;
constexpr int MAX_QUEUE = 64;
constexpr int MAX_HISTORY = 50;

enum PacketType : uint32_t {
    LOGIN = 1, SEND, HISTORY, SEARCH, USERS, OK, ERROR, MESSAGE
};

struct Packet {
    PacketType type;
    pid_t pid;
    time_t timestamp;
    char sender[MAX_LOGIN];
    char receiver[MAX_LOGIN];
    char text[MAX_TEXT];
};

static_assert(sizeof(Packet) <= PIPE_BUF, "Packet exceeds PIPE_BUF");

inline std::string client_fifo(pid_t pid) {
    return "./client_" + std::to_string(pid) + ".fifo";
}

inline volatile sig_atomic_t running = 1;

inline void handle_stop(int) {
    running = 0;
}

inline bool setup_signals() {
    struct sigaction sa{};
    sa.sa_handler = handle_stop;
    sigemptyset(&sa.sa_mask);
    if (sigaction(SIGINT, &sa, nullptr) == -1) return false;
    if (sigaction(SIGTERM, &sa, nullptr) == -1) return false;
    sa.sa_handler = SIG_IGN;
    return sigaction(SIGPIPE, &sa, nullptr) != -1;
}

enum class IOResult { SUCCESS, AGAIN, CLOSED, ERROR };

inline IOResult write_packet(int fd, const Packet& packet) {
    while (true) {
        ssize_t n = write(fd, &packet, sizeof(packet));
        if (n == static_cast<ssize_t>(sizeof(packet))) return IOResult::SUCCESS;
        if (n == -1) {
            if (errno == EINTR && running) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) return IOResult::AGAIN;
            if (errno == EPIPE) return IOResult::CLOSED;
        }
        return IOResult::ERROR;
    }
}

inline IOResult read_packet(int fd, Packet& packet, size_t& received) {
    while (received < sizeof(packet)) {
        ssize_t n = read(fd, reinterpret_cast<char*>(&packet) + received,
                         sizeof(packet) - received);
        if (n > 0) received += n;
        else if (n == 0) return IOResult::CLOSED;
        else if (errno == EINTR && running) continue;
        else if (errno == EAGAIN || errno == EWOULDBLOCK) return IOResult::AGAIN;
        else return IOResult::ERROR;
    }
    received = 0;
    return IOResult::SUCCESS;
}

inline bool valid_login(const std::string& login) {
    return !login.empty() && login.size() < MAX_LOGIN &&
           login.find_first_of(" \t\r\n") == std::string::npos;
}

template <size_t N>
inline void set_field(char (&dest)[N], const std::string& value) {
    std::strncpy(dest, value.c_str(), N - 1);
    dest[N - 1] = '\0';
}

inline bool valid_packet(const Packet& packet) {
    return std::memchr(packet.sender, '\0', MAX_LOGIN) &&
           std::memchr(packet.receiver, '\0', MAX_LOGIN) &&
           std::memchr(packet.text, '\0', MAX_TEXT);
}

#endif
