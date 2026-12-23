#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
namespace emerald::edb {
struct Command {
  std::string name;
  std::vector<std::string> args;
};

struct Reply {
  bool ok = true;
  std::string message;
};

using Task = std::function<void()>;
class Server {
public:
  using Handler = std::function<Reply(const Command &, std::vector<Task> &)>;
  Server();
  ~Server();
  Server(const Server &) = delete;
  Server &operator=(const Server &) = delete;
  void bind(std::string name, Handler handler);
  std::map<std::string, Handler> commands();
  const std::string &token() const { return token_; }
  bool start(std::uint16_t port = 42069);
  void stop();
  void drain();
  void enqueue(Task task);

private:
  void loop();
  std::string execute(const std::string &line);
  std::map<std::string, Handler> commands_;
  std::string token_;
  std::mutex queue_mutex_;
  std::vector<Task> queue_;
  std::thread thread_;
  std::atomic<bool> running_{false};
  std::intptr_t listener_ = -1;
};
} // namespace emerald::edb
