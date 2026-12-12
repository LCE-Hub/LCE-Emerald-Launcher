#include "EDB/EdbServer.hpp"
#include "Core/Log.hpp"
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstring>
#include <iterator>
#include <random>
#include <string_view>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
namespace emerald::edb {
namespace {
#ifdef _WIN32
using socket_t = SOCKET;
constexpr socket_t kInvalidSocket = INVALID_SOCKET;
#else
using socket_t = int;
constexpr socket_t kInvalidSocket = -1;
#endif
struct Client {
  socket_t handle = kInvalidSocket;
  std::string buffer;
};

void net_init() {
#ifdef _WIN32
  static const bool initialized = [] {
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
  }();
  (void)initialized;
#endif
}

void close_socket(socket_t handle) {
#ifdef _WIN32
  ::closesocket(handle);
#else
  ::close(handle);
#endif
}

std::string socket_error() {
#ifdef _WIN32
  return "winsock error " + std::to_string(WSAGetLastError());
#else
  return std::strerror(errno);
#endif
}

int recv_socket(socket_t handle, char *data, int size) {
#ifdef _WIN32
  return ::recv(handle, data, size, 0);
#else
  return static_cast<int>(
      ::recv(handle, data, static_cast<std::size_t>(size), 0));
#endif
}

bool send_socket(socket_t handle, std::string_view text) {
  std::size_t sent = 0;
  while (sent < text.size()) {
#ifdef _WIN32
    const int result =
        ::send(handle, text.data() + sent,
               static_cast<int>(text.size() - sent), 0);
#else
    const int result =
        static_cast<int>(::send(handle, text.data() + sent,
                                text.size() - sent, 0));
#endif
    if (result <= 0) {
      return false;
    }
    sent += static_cast<std::size_t>(result);
  }
  return true;
}

std::string uppercase(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(),
                 [](unsigned char character) {
                   return static_cast<char>(std::toupper(character));
                 });
  return value;
}

std::string generate_token() {
  static constexpr char digits[] = "0123456789abcdef";
  std::random_device device;
  std::string token;
  token.reserve(32);
  for (int index = 0; index < 32; ++index) {
    token.push_back(digits[device() & 0x0F]);
  }
  return token;
}

bool is_space(char character) {
  return character == ' ' || character == '\t' || character == '\r';
}

bool parse_command(std::string_view line, Command &command,
                   std::string &error) {
  std::size_t index = 0;
  const auto skip = [&] {
    while (index < line.size() && is_space(line[index])) {
      ++index;
    }
  };
  skip();
  if (index >= line.size()) {
    error = "empty command";
    return false;
  }
  const std::size_t name_begin = index;
  while (index < line.size() && !is_space(line[index])) {
    ++index;
  }
  command.name = uppercase(std::string(line.substr(name_begin, index - name_begin)));
  while (true) {
    skip();
    if (index >= line.size()) {
      break;
    }
    std::string argument;
    const char quote = line[index];
    if (quote == '"' || quote == '\'') {
      ++index;
      bool closed = false;
      while (index < line.size()) {
        const char character = line[index++];
        if (character == '\\' && index < line.size()) {
          argument.push_back(line[index++]);
          continue;
        }
        if (character == quote) {
          closed = true;
          break;
        }
        argument.push_back(character);
      }
      if (!closed) {
        error = "unterminated quote";
        return false;
      }
    } else {
      const std::size_t begin = index;
      while (index < line.size() && !is_space(line[index])) {
        ++index;
      }
      argument.assign(line.substr(begin, index - begin));
    }
    command.args.push_back(std::move(argument));
  }
  return true;
}
} // namespace

Server::Server() : token_(generate_token()) {}
Server::~Server() { stop(); }
void Server::bind(std::string name, Handler handler) {
  commands_[uppercase(std::move(name))] = std::move(handler);
}

std::map<std::string, Server::Handler> Server::commands() {
  return commands_;
}

bool Server::start(std::uint16_t port) {
  if (running_.load()) {
    return true;
  }
  net_init();
  const socket_t handle = ::socket(AF_INET, SOCK_STREAM, 0);
  if (handle == kInvalidSocket) {
    core::warn("edb: failed to create socket: " + socket_error());
    return false;
  }
  int reuse = 1;
  ::setsockopt(handle, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char *>(&reuse), sizeof(reuse));
  sockaddr_in address{};
  address.sin_family = AF_INET;
#if defined(__ANDROID__)
  const char *host = "0.0.0.0"; //neo: why? because YOU WANT TO DEBUG YOUR ANDROID BUILD ON YOUR PC NOT THE OPPOSITE
  address.sin_addr.s_addr = htonl(INADDR_ANY);
#else
  const char *host = "127.0.0.1";
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
#endif
  address.sin_port = htons(port);
  if (::bind(handle, reinterpret_cast<const sockaddr *>(&address),
             sizeof(address)) != 0 ||
      ::listen(handle, 8) != 0) {
    core::warn("edb: failed to bind port " + std::to_string(port) + ": " + socket_error());
    close_socket(handle);
    return false;
  }
  listener_ = static_cast<std::intptr_t>(handle);
  running_.store(true);
  thread_ = std::thread(&Server::loop, this);
  core::info(":: edb: listening on " + std::string(host) + ":" + std::to_string(port));
  core::info(":: edb: token: " + token_);
  return true;
}

void Server::stop() {
  if (!running_.exchange(false)) {
    return;
  }
  if (thread_.joinable()) {
    thread_.join();
  }
}

void Server::drain() {
  std::vector<Task> tasks;
  {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    tasks.swap(queue_);
  }
  for (const Task &task : tasks) {
    task();
  }
}

void Server::enqueue(Task task) {
  std::lock_guard<std::mutex> lock(queue_mutex_);
  queue_.push_back(std::move(task));
}

void Server::loop() {
  std::vector<Client> clients;
  while (running_.load()) {
    fd_set readable;
    FD_ZERO(&readable);
    const socket_t listener = static_cast<socket_t>(listener_);
    FD_SET(listener, &readable);
    socket_t highest = listener;
    for (const Client &client : clients) {
      FD_SET(client.handle, &readable);
      if (client.handle > highest) {
        highest = client.handle;
      }
    }
    timeval timeout{0, 100000};
#ifdef _WIN32
    const int ready = ::select(0, &readable, nullptr, nullptr, &timeout);
#else
    const int ready = ::select(static_cast<int>(highest) + 1, &readable,
                               nullptr, nullptr, &timeout);
#endif
    if (ready <= 0) {
      continue;
    }
    if (FD_ISSET(listener, &readable)) {
      const socket_t client = ::accept(listener, nullptr, nullptr);
      if (client != kInvalidSocket) {
        clients.push_back(Client{client, {}});
      }
    }
    for (auto iterator = clients.begin(); iterator != clients.end();) {
      if (!FD_ISSET(iterator->handle, &readable)) {
        ++iterator;
        continue;
      }
      char buffer[4096];
      const int received = recv_socket(iterator->handle, buffer,
                                       static_cast<int>(sizeof(buffer)));
      if (received <= 0) {
        close_socket(iterator->handle);
        iterator = clients.erase(iterator);
        continue;
      }
      iterator->buffer.append(buffer, static_cast<std::size_t>(received));
      while (true) {
        const std::size_t newline = iterator->buffer.find('\n');
        if (newline == std::string::npos) {
          break;
        }
        std::string line = iterator->buffer.substr(0, newline);
        iterator->buffer.erase(0, newline + 1);
        if (!line.empty() && line.back() == '\r') {
          line.pop_back();
        }
        const std::string response = execute(line);
        send_socket(iterator->handle, response + "\n");
      }
      ++iterator;
    }
  }
  for (const Client &client : clients) {
    close_socket(client.handle);
  }
  close_socket(static_cast<socket_t>(listener_));
  listener_ = -1;
}

std::string Server::execute(const std::string &line) {
  const std::size_t separator = line.find(':');
  if (separator == std::string::npos) {
    return "ERR missing token";
  }
  const std::string token = line.substr(0, separator);
  Command command;
  std::string error;
  if (!parse_command(std::string_view(line).substr(separator + 1), command,
                     error)) {
    return "ERR " + error;
  }
  if (command.name != "LIST" && token != token_) {
    return "ERR unauthorized";
  }
  const auto found = commands_.find(command.name);
  if (found == commands_.end()) {
    return "ERR unknown command: " + command.name;
  }
  std::vector<Task> tasks;
  const Reply reply = found->second(command, tasks);
  if (!tasks.empty()) {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    std::move(tasks.begin(), tasks.end(), std::back_inserter(queue_));
  }
  if (!reply.ok) {
    return "ERR " + reply.message;
  }
  return reply.message.empty() ? "OK" : "OK " + reply.message;
}
} // namespace emerald::edb
