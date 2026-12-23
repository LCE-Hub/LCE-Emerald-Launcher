#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
namespace {
#ifdef _WIN32
using socket_t = SOCKET;
constexpr socket_t kInvalidSocket = INVALID_SOCKET;
#else
using socket_t = int;
constexpr socket_t kInvalidSocket = -1;
#endif
struct Net {
  bool ok = false;
  Net() {
#ifdef _WIN32
    WSADATA data;
    ok = WSAStartup(MAKEWORD(2, 2), &data) == 0;
#else
    ok = true;
#endif
  }
  ~Net() {
#ifdef _WIN32
    if (ok) {
      WSACleanup();
    }
#endif
  }
};

void close_socket(socket_t handle) {
#ifdef _WIN32
  ::closesocket(handle);
#else
  ::close(handle);
#endif
}

bool send_all(socket_t handle, std::string_view data) {
  std::size_t sent = 0;
  while (sent < data.size()) {
#ifdef _WIN32
    const int result = ::send(handle, data.data() + sent,
                              static_cast<int>(data.size() - sent), 0);
#else
    const int result = static_cast<int>(
        ::send(handle, data.data() + sent, data.size() - sent, 0));
#endif
    if (result <= 0) {
      return false;
    }
    sent += static_cast<std::size_t>(result);
  }
  return true;
}

bool read_line(socket_t handle, std::string &out) {
  out.clear();
  char character = 0;
  while (true) {
#ifdef _WIN32
    const int result = ::recv(handle, &character, 1, 0);
#else
    const int result = static_cast<int>(::recv(handle, &character, 1, 0));
#endif
    if (result <= 0) {
      return !out.empty();
    }
    if (character == '\n') {
      if (!out.empty() && out.back() == '\r') {
        out.pop_back();
      }
      return true;
    }
    out.push_back(character);
  }
}

std::string quote_arg(const std::string &arg) {
  bool simple = !arg.empty();
  for (char character : arg) {
    if (character == ' ' || character == '\t' || character == '"' ||
        character == '\'' || character == '\\') {
      simple = false;
      break;
    }
  }
  if (simple) {
    return arg;
  }
  std::string out = "\"";
  for (char character : arg) {
    if (character == '\\' || character == '"') {
      out.push_back('\\');
    }
    out.push_back(character);
  }
  out.push_back('"');
  return out;
}

std::string join_command(const std::vector<std::string> &parts) {
  std::string line;
  for (std::size_t index = 0; index < parts.size(); ++index) {
    if (index > 0) {
      line.push_back(' ');
    }
    line += quote_arg(parts[index]);
  }
  return line;
}

bool parse_host(const std::string &value, std::string &host) {
  if (value.empty()) {
    return false;
  }
  host = value;
  return true;
}

std::string upper_ascii(std::string value) {
  for (char &character : value) {
    if (character >= 'a' && character <= 'z') {
      character = static_cast<char>(character - 'a' + 'A');
    }
  }
  return value;
}

int base64_value(char character) {
  if (character >= 'A' && character <= 'Z') {
    return character - 'A';
  }
  if (character >= 'a' && character <= 'z') {
    return character - 'a' + 26;
  }
  if (character >= '0' && character <= '9') {
    return character - '0' + 52;
  }
  if (character == '+') {
    return 62;
  }
  if (character == '/') {
    return 63;
  }
  return -1;
}

bool base64_decode(const std::string &input, std::string &output) {
  output.clear();
  int value = 0;
  int bits = -8;
  for (const unsigned char character : input) {
    if (character == '=' || character == '\n' || character == '\r' ||
        character == ' ' || character == '\t') {
      break;
    }
    const int digit = base64_value(static_cast<char>(character));
    if (digit < 0) {
      return false;
    }
    value = (value << 6) + digit;
    bits += 6;
    if (bits >= 0) {
      output.push_back(static_cast<char>((value >> bits) & 0xFF));
      bits -= 8;
    }
  }
  return true;
}

socket_t connect_to(const std::string &host, std::uint16_t port) {
  addrinfo hints{};
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_protocol = IPPROTO_TCP;
  const std::string port_text = std::to_string(port);
  addrinfo *result = nullptr;
  if (::getaddrinfo(host.c_str(), port_text.c_str(), &hints, &result) != 0) {
    return kInvalidSocket;
  }
  socket_t handle = kInvalidSocket;
  for (addrinfo *entry = result; entry != nullptr; entry = entry->ai_next) {
    handle = ::socket(entry->ai_family, entry->ai_socktype, entry->ai_protocol);
    if (handle == kInvalidSocket) {
      continue;
    }
    if (::connect(handle, entry->ai_addr,
#ifdef _WIN32
                  static_cast<int>(entry->ai_addrlen)
#else
                  entry->ai_addrlen
#endif
                  ) == 0) {
      break;
    }
    close_socket(handle);
    handle = kInvalidSocket;
  }
  ::freeaddrinfo(result);
  return handle;
}

void print_usage() {
  std::cerr << "usage: edb [--ip HOST] [--token TOKEN] [COMMAND [ARGS...]]\n";
}

bool send_command(socket_t handle, const std::string &token,
                  const std::vector<std::string> &parts) {
  if (parts.empty()) {
    return true;
  }
  const std::string line = token + ":" + join_command(parts) + "\n";
  if (!send_all(handle, line)) {
    std::cerr << "edb: failed to send command\n";
    return false;
  }
  std::string response;
  if (!read_line(handle, response)) {
    std::cerr << "edb: failed to read response\n";
    return false;
  }
  const std::string name = upper_ascii(parts[0]);
  if (name == "SCREENSHOT" && response.rfind("OK ", 0) == 0) {
    const std::string payload = response.substr(3);
    std::string png;
    if (!base64_decode(payload, png)) {
      std::cerr << "edb: failed to decode screenshot\n";
      return false;
    }
    const std::string path = "/tmp/edb-screenshot.png";
    std::ofstream file(path, std::ios::binary);
    if (!file) {
      std::cerr << "edb: failed to write screenshot\n";
      return false;
    }
    file.write(png.data(), static_cast<std::streamsize>(png.size()));
    file.close();
#ifndef _WIN32
    const int result = std::system(("kitten icat " + path).c_str());
    if (result != 0) {
      std::cout << path << "\n";
    }
#else
    std::cout << path << "\n";
#endif
    return true;
  }
  if (name == "DUMP" && response.rfind("OK ", 0) == 0) {
    const std::string payload = response.substr(3);
    std::string dump;
    if (!base64_decode(payload, dump)) {
      std::cerr << "edb: failed to decode dump\n";
      return false;
    }
    std::cout << dump;
    if (dump.empty() || dump.back() != '\n') {
      std::cout << "\n";
    }
    return true;
  }
  std::cout << response << "\n";
  return true;
}

} // namespace

int main(int argc, char **argv) {
  Net net;
  if (!net.ok) {
    std::cerr << "edb: failed to initialize networking\n";
    return 1;
  }

  std::string host = "127.0.0.1";
  std::uint16_t port = 42069;
  std::string token;
  std::vector<std::string> command;
  for (int index = 1; index < argc; ++index) {
    const std::string arg = argv[index];
    if (arg == "--help" || arg == "-h") {
      print_usage();
      return 0;
    }
    if (arg == "--ip") {
      if (index + 1 >= argc) {
        std::cerr << "edb: --ip requires a value\n";
        return 1;
      }
      ++index;
      if (!parse_host(argv[index], host)) {
        std::cerr << "edb: invalid --ip value\n";
        return 1;
      }
      continue;
    }
    if (arg.rfind("--ip=", 0) == 0) {
      if (!parse_host(arg.substr(5), host)) {
        std::cerr << "edb: invalid --ip value\n";
        return 1;
      }
      continue;
    }
    if (arg == "--token") {
      if (index + 1 >= argc) {
        std::cerr << "edb: --token requires a value\n";
        return 1;
      }
      ++index;
      token = argv[index];
      continue;
    }
    if (arg.rfind("--token=", 0) == 0) {
      token = arg.substr(8);
      continue;
    }
    if (arg == "--") {
      for (int rest = index + 1; rest < argc; ++rest) {
        command.emplace_back(argv[rest]);
      }
      break;
    }
    if (!arg.empty() && arg[0] == '-') {
      std::cerr << "edb: unknown option: " + arg + "\n";
      print_usage();
      return 1;
    }
    for (int rest = index; rest < argc; ++rest) {
      command.emplace_back(argv[rest]);
    }
    break;
  }

  const socket_t handle = connect_to(host, port);
  if (handle == kInvalidSocket) {
    std::cerr << "edb: failed to connect to " << host << ":" << port << "\n";
    return 1;
  }

  int exit_code = 0;
  if (!command.empty()) {
    if (!send_command(handle, token, command)) {
      exit_code = 1;
    }
  } else {
    std::string line;
    while (std::getline(std::cin, line)) {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      if (line.empty()) {
        continue;
      }
      std::vector<std::string> parts;
      std::string current;
      bool in_quote = false;
      char quote = 0;
      for (std::size_t index = 0; index < line.size(); ++index) {
        const char character = line[index];
        if (in_quote) {
          if (character == '\\' && index + 1 < line.size()) {
            current.push_back(line[++index]);
            continue;
          }
          if (character == quote) {
            in_quote = false;
            continue;
          }
          current.push_back(character);
          continue;
        }
        if (character == '"' || character == '\'') {
          in_quote = true;
          quote = character;
          continue;
        }
        if (character == ' ' || character == '\t') {
          if (!current.empty()) {
            parts.push_back(current);
            current.clear();
          }
          continue;
        }
        current.push_back(character);
      }
      if (in_quote) {
        std::cerr << "edb: unterminated quote\n";
        exit_code = 1;
        continue;
      }
      if (!current.empty()) {
        parts.push_back(current);
      }
      if (parts.empty()) {
        continue;
      }
      if (!send_command(handle, token, parts)) {
        exit_code = 1;
        break;
      }
    }
  }

  close_socket(handle);
  return exit_code;
}
