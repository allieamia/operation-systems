#include "common.h"
#include <iostream>
#include <deque>
#include <algorithm>
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#include <poll.h>

struct Client {
    pid_t pid = 0;
    int fd = -1;
    std::string login;
    std::deque<Packet> outgoing;
};

Client clients[MAX_CLIENTS];
int server_fd = -1, keep_fd = -1;

Client* find_by_login(const std::string& login) {
    for (Client& client : clients)
        if (client.fd != -1 && client.login == login) return &client;
    return nullptr;
}

Client* find_by_pid(pid_t pid) {
    for (Client& client : clients)
        if (client.fd != -1 && client.pid == pid) return &client;
    return nullptr;
}

Client* find_free_slot() {
    for (Client& client : clients)
        if (client.fd == -1) return &client;
    return nullptr;
}

void disconnect_client(Client& client) {
    if (client.fd == -1) return;
    std::cout << "Disconnected: " << client.login << '\n';
    close(client.fd);
    unlink(client_fifo(client.pid).c_str());
    client = Client{};
}

bool enqueue_packet(Client& client, const Packet& packet) {
    if (client.outgoing.size() >= MAX_QUEUE) return false;
    client.outgoing.push_back(packet);
    return true;
}

Packet status_packet(PacketType type, const std::string& text) {
    Packet packet{};
    packet.type = type;
    set_field(packet.text, text);
    return packet;
}

void send_status(Client& client, PacketType type, const std::string& text) {
    if (!enqueue_packet(client, status_packet(type, text)))
        disconnect_client(client);
}

void flush_queue(Client& client) {
    while (running && !client.outgoing.empty()) {
        IOResult result = write_packet(client.fd, client.outgoing.front());
        if (result == IOResult::SUCCESS) client.outgoing.pop_front();
        else if (result == IOResult::AGAIN) return;
        else {
            disconnect_client(client);
            return;
        }
    }
}

void handle_login(const Packet& packet) {
    if (packet.pid <= 0 || find_by_pid(packet.pid)) return;
    int fd = open(client_fifo(packet.pid).c_str(), O_WRONLY | O_NONBLOCK);
    if (fd == -1) return;

    Client* slot = find_free_slot();
    const char* error = nullptr;
    if (!valid_login(packet.sender)) error = "Invalid login";
    else if (find_by_login(packet.sender)) error = "Login already taken";
    else if (!slot) error = "Server is full";

    if (error) {
        write_packet(fd, status_packet(ERROR, error));
        close(fd);
        return;
    }

    slot->pid = packet.pid;
    slot->fd = fd;
    slot->login = packet.sender;
    send_status(*slot, OK, "Registered");
    std::cout << "Connected: " << slot->login << " (PID: " << slot->pid << ")\n";
}

bool save_message(const Packet& packet) {
    int fd = open(HISTORY_FILE, O_WRONLY | O_CREAT | O_APPEND, 0600);
    if (fd == -1) return false;
    off_t size = lseek(fd, 0, SEEK_END);
    bool ok = size >= 0 && size % sizeof(Packet) == 0 &&
              write_packet(fd, packet) == IOResult::SUCCESS;
    return close(fd) == 0 && ok;
}

void handle_send(Client& sender, const Packet& request) {
    Client* receiver = find_by_login(request.receiver);
    if (!receiver || request.text[0] == '\0') {
        send_status(sender, ERROR, "Recipient offline or empty message");
        return;
    }
    if (receiver->outgoing.size() + (receiver == &sender ? 2 : 1) > MAX_QUEUE) {
        send_status(sender, ERROR, "Recipient queue is full");
        return;
    }
    if (sender.outgoing.size() >= MAX_QUEUE) {
        disconnect_client(sender);
        return;
    }

    Packet message = request;
    message.type = MESSAGE;
    message.pid = 0;
    message.timestamp = std::time(nullptr);

    if (!save_message(message)) {
        send_status(sender, ERROR, "Cannot save history");
        return;
    }
    enqueue_packet(*receiver, message);
    send_status(sender, OK, "Message accepted");
}

void handle_history(Client& client, const Packet& request) {
    if (client.outgoing.size() >= MAX_QUEUE - 1) {
        send_status(client, ERROR, "Queue is busy");
        return;
    }
    size_t limit = std::min<size_t>(MAX_HISTORY, MAX_QUEUE - 1 - client.outgoing.size());
    int fd = open(HISTORY_FILE, O_RDONLY);
    if (fd == -1) {
        if (errno == ENOENT) send_status(client, OK, "History: 0 of 0");
        else send_status(client, ERROR, "Cannot open history");
        return;
    }

    std::deque<Packet> matches;
    Packet record{};
    size_t bytes = 0, total = 0;
    IOResult result;
    while ((result = read_packet(fd, record, bytes)) == IOResult::SUCCESS) {
        if (record.type != MESSAGE || !valid_packet(record)) {
            result = IOResult::ERROR;
            break;
        }
        if (client.login != record.sender && client.login != record.receiver) continue;
        if (request.type == SEARCH && !std::strstr(record.text, request.text)) continue;
        if (matches.size() == limit) matches.pop_front();
        matches.push_back(record);
        ++total;
    }
    close(fd);
    if (result != IOResult::CLOSED || bytes != 0) {
        send_status(client, ERROR, "Invalid or incomplete history file");
        return;
    }
    for (const Packet& message : matches) enqueue_packet(client, message);
    send_status(client, OK, "History: " + std::to_string(matches.size()) +
                           " of " + std::to_string(total) + " (latest matches)");
}

void handle_users(Client& client) {
    if (client.outgoing.size() + MAX_CLIENTS + 1 > MAX_QUEUE) {
        send_status(client, ERROR, "Queue is busy");
        return;
    }
    for (const Client& other : clients)
        if (other.fd != -1) enqueue_packet(client, status_packet(USERS, other.login));
    send_status(client, OK, "End of users");
}

void handle_request(const Packet& packet) {
    if (!valid_packet(packet)) return;
    if (packet.type == LOGIN) {
        handle_login(packet);
        return;
    }
    Client* client = find_by_pid(packet.pid);
    if (!client || client->login != packet.sender) return;
    switch (packet.type) {
        case SEND: handle_send(*client, packet); break;
        case HISTORY:
        case SEARCH: handle_history(*client, packet); break;
        case USERS: handle_users(*client); break;
        default: send_status(*client, ERROR, "Unknown request");
    }
}

bool init_server() {
    if (mkfifo(SERVER_FIFO, 0600) == -1) {
        perror("mkfifo server.fifo");
        return false;
    }
    server_fd = open(SERVER_FIFO, O_RDONLY | O_NONBLOCK);
    if (server_fd != -1) keep_fd = open(SERVER_FIFO, O_WRONLY | O_NONBLOCK);
    if (server_fd != -1 && keep_fd != -1) return true;
    perror("open server FIFO");
    if (server_fd != -1) close(server_fd);
    unlink(SERVER_FIFO);
    return false;
}

int main() {
    if (!setup_signals()) {
        perror("sigaction");
        return 1;
    }
    if (!init_server()) return 1;
    std::cout << std::unitbuf << "Server started. PID: " << getpid() << '\n';

    Packet incoming{};
    size_t received = 0;
    int status = 0;
    while (running) {
        pollfd fds[MAX_CLIENTS + 1]{};
        fds[0] = {server_fd, POLLIN, 0};
        for (int i = 0; i < MAX_CLIENTS; ++i) {
            fds[i + 1].fd = clients[i].fd;
            if (!clients[i].outgoing.empty()) fds[i + 1].events = POLLOUT;
        }
        if (poll(fds, MAX_CLIENTS + 1, 1000) == -1) {
            if (errno == EINTR) continue;
            perror("poll");
            status = 1;
            break;
        }
        if (!running) break;

        for (int i = 0; i < MAX_CLIENTS; ++i) {
            short events = fds[i + 1].revents;
            if (events & (POLLERR | POLLHUP | POLLNVAL)) disconnect_client(clients[i]);
            else if (events & POLLOUT) flush_queue(clients[i]);
        }
        if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            status = 1;
            break;
        }
        if (fds[0].revents & POLLIN) {
            IOResult result = read_packet(server_fd, incoming, received);
            if (result == IOResult::SUCCESS) handle_request(incoming);
            else if (result != IOResult::AGAIN) {
                status = 1;
                break;
            }
        }
    }

    for (Client& client : clients) disconnect_client(client);
    close(keep_fd);
    close(server_fd);
    unlink(SERVER_FIFO);
    std::cout << "Server stopped.\n";
    return status;
}
