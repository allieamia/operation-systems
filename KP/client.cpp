#include "common.h"
#include <iostream>
#include <sstream>
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#include <poll.h>

int server_fd = -1, client_fd = -1;
std::string fifo_path;

bool init_client() {
    server_fd = open(SERVER_FIFO, O_WRONLY | O_NONBLOCK);
    if (server_fd == -1) {
        perror("Cannot connect to server");
        return false;
    }
    std::string path = client_fifo(getpid());
    if (mkfifo(path.c_str(), 0600) == -1) {
        perror("mkfifo client");
        return false;
    }
    fifo_path = path;
    client_fd = open(fifo_path.c_str(), O_RDONLY | O_NONBLOCK);
    if (client_fd == -1) perror("open client FIFO");
    return client_fd != -1;
}

void cleanup_client() {
    if (client_fd != -1) close(client_fd);
    if (server_fd != -1) close(server_fd);
    if (!fifo_path.empty()) unlink(fifo_path.c_str());
}

bool register_client(const std::string& login) {
    Packet packet{};
    packet.type = LOGIN;
    packet.pid = getpid();
    set_field(packet.sender, login);
    if (write_packet(server_fd, packet) != IOResult::SUCCESS) {
        std::cerr << "Cannot send LOGIN. Try again.\n";
        return false;
    }

    size_t received = 0;
    while (running) {
        pollfd fd{client_fd, POLLIN, 0};
        int ready = poll(&fd, 1, 5000);
        if (ready == -1 && errno == EINTR) continue;
        if (ready <= 0 || !(fd.revents & (POLLIN | POLLHUP))) break;
        IOResult result = read_packet(client_fd, packet, received);
        if (result == IOResult::AGAIN) continue;
        if (result != IOResult::SUCCESS || !valid_packet(packet)) break;
        if (packet.type == OK) return true;
        std::cerr << "Registration failed: " << packet.text << '\n';
        return false;
    }
    std::cerr << "Registration failed or timed out\n";
    return false;
}

void print_help() {
    std::cout << "Commands: msg <login> <text> | history | search <keyword>\n"
              << "          users | help | quit\n";
}

void print_response(const Packet& packet) {
    if (packet.type == MESSAGE) {
        char date[32]{};
        std::tm* tm = std::localtime(&packet.timestamp);
        if (tm) std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", tm);
        std::cout << '[' << date << "] " << packet.sender << " -> "
                  << packet.receiver << ": " << packet.text << '\n';
    } else {
        if (packet.type == ERROR) std::cout << "Error: ";
        std::cout << packet.text << '\n';
    }
}

bool handle_command(const std::string& line, const std::string& login) {
    Packet packet{};
    packet.pid = getpid();
    set_field(packet.sender, login);

    std::istringstream stream(line);
    std::string command, target, text;
    stream >> command;
    if (command.empty()) return true;
    if (command == "quit") {
        running = 0;
        return true;
    }
    if (command == "help") {
        print_help();
        return true;
    }

    if (command == "history") packet.type = HISTORY;
    else if (command == "users") packet.type = USERS;
    else if (command == "msg" || command == "search") {
        if (command == "msg") stream >> target;
        std::getline(stream >> std::ws, text);
        if ((command == "msg" && !valid_login(target)) ||
            text.empty() || text.size() >= MAX_TEXT) {
            std::cout << "Invalid command arguments. Type help.\n";
            return true;
        }
        packet.type = command == "msg" ? SEND : SEARCH;
        set_field(packet.receiver, target);
        set_field(packet.text, text);
    } else {
        std::cout << "Unknown command. Type help.\n";
        return true;
    }

    IOResult result = write_packet(server_fd, packet);
    if (result == IOResult::AGAIN) std::cout << "Server is busy. Try again.\n";
    else if (result != IOResult::SUCCESS) {
        std::cerr << "Cannot send request\n";
        running = 0;
        return false;
    }
    return true;
}

int main(int argc, char** argv) {
    if (argc != 2 || !valid_login(argv[1])) {
        std::cerr << "Usage: " << argv[0] << " <login, max 31 bytes, no spaces>\n";
        return 1;
    }
    std::string login = argv[1];
    if (!setup_signals()) {
        perror("sigaction");
        return 1;
    }
    if (!init_client() || !register_client(login)) {
        cleanup_client();
        return 1;
    }

    std::cout << std::unitbuf << "Registered as '" << login << "'\n";
    print_help();
    std::cout << "> ";
    Packet incoming{};
    size_t received = 0;
    std::string input;
    int status = 0;

    while (running) {
        pollfd fds[2] = {{client_fd, POLLIN, 0}, {STDIN_FILENO, POLLIN, 0}};
        if (poll(fds, 2, 1000) == -1) {
            if (errno == EINTR) continue;
            perror("poll");
            status = 1;
            break;
        }
        if (!running) break;

        if (fds[0].revents & (POLLIN | POLLHUP)) {
            std::cout << '\n';
            while (running) {
                IOResult result = read_packet(client_fd, incoming, received);
                if (result == IOResult::AGAIN) break;
                if (result != IOResult::SUCCESS || !valid_packet(incoming)) {
                    std::cerr << "Server disconnected or invalid response\n";
                    status = 1;
                    running = 0;
                    break;
                }
                print_response(incoming);
            }
            if (running) std::cout << "> ";
        }
        if (!running) break;
        if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            std::cerr << "\nServer disconnected\n";
            status = 1;
            break;
        }

        if (fds[1].revents & (POLLIN | POLLHUP)) {
            char buffer[4096];
            ssize_t n = read(STDIN_FILENO, buffer, sizeof(buffer));
            if (n <= 0) {
                if (n == -1 && errno == EINTR) continue;
                if (n == -1) { perror("read stdin"); status = 1; }
                break;
            }
            input.append(buffer, n);
            size_t end;
            while (running && (end = input.find('\n')) != std::string::npos) {
                if (!handle_command(input.substr(0, end), login)) status = 1;
                input.erase(0, end + 1);
                if (running) std::cout << "> ";
            }
        }
        if (fds[1].revents & (POLLERR | POLLNVAL)) {
            status = 1;
            break;
        }
    }

    cleanup_client();
    std::cout << "\nDisconnected.\n";
    return status;
}
