#include "EDB/Commands.hpp"
#include "Core/Json.hpp"
#include "Core/Log.hpp"
#include "Net/LceOnline.hpp"
#include "lazuli/Notifications.hpp"
#include "lazuli/UiSystem.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <future>
#include <memory>
namespace emerald::edb {
namespace {
std::string lowercase(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(),
                 [](unsigned char character) {
                   return static_cast<char>(std::tolower(character));
                 });
  return value;
}
} // namespace

void register_commands(Server &server, lazuli::UiSystem &ui, emerald::lce::LceOnlineService &lce) {
  server.bind("LIST",
              [server = &server](const Command &command,
                                 std::vector<Task> &) -> Reply {
                if (!command.args.empty()) {
                  return {false, "usage: LIST"};
                }
                std::string names;
                for (const auto &[name, handler] : server->commands()) {
                  (void)handler;
                  if (!names.empty()) {
                    names += " ";
                  }
                  names += name;
                }
                return {true, names};
              });
  server.bind("CURRENT",
              [ui = &ui](const Command &command,
                         std::vector<Task> &) -> Reply {
                if (!command.args.empty()) {
                  return {false, "usage: CURRENT"};
                }
                const std::string view = ui->current_view();
                return {true, view.empty() ? "<none>" : view};
              });
  server.bind("REFRESH",
              [ui = &ui](const Command &command,
                         std::vector<Task> &tasks) -> Reply {
                if (!command.args.empty()) {
                  return {false, "usage: REFRESH"};
                }
                tasks.emplace_back([ui] {
                  const std::string view = ui->current_view();
                  if (!view.empty()) {
                    ui->navigate(view);
                  }
                  ui->invalidate();
                  core::info(":: edb(REFRESH): " +
                             (view.empty() ? std::string{"<none>"} : view));
                });
                return {true, "queued"};
              });
  server.bind("NOTIF",
              [ui = &ui](const Command &command,
                         std::vector<Task> &tasks) -> Reply {
                if (command.args.size() < 2 || command.args.size() > 3) {
                  return {false, "usage: NOTIF <title> <message> [error|update|steam]"};
                }
                lazuli::ToastVariant variant = lazuli::ToastVariant::Error;
                if (command.args.size() == 3) {
                  const std::string name = lowercase(command.args[2]);
                  if (name == "error") {
                    variant = lazuli::ToastVariant::Error;
                  } else if (name == "update") {
                    variant = lazuli::ToastVariant::Update;
                  } else if (name == "steam") {
                    variant = lazuli::ToastVariant::Steam;
                  } else {
                    return {false, "unknown variant: " + command.args[2]};
                  }
                }
                tasks.emplace_back([ui, title = command.args[0],
                                    message = command.args[1], variant] {
                  ui->push_toast(title, message, variant);
                  core::info(":: edb(NOTIF): " + title);
                });
                return {true, "queued"};
              });
  server.bind("LANG",
              [ui = &ui](const Command &command,
                         std::vector<Task> &tasks) -> Reply {
                if (command.args.size() != 1) {
                  return {false, "usage: LANG <language>"};
                }
                if (command.args[0].empty()) {
                  return {false, "language cannot be empty"};
                }
                tasks.emplace_back([ui, language = command.args[0]] {
                  ui->set_language(language);
                  core::info(":: edb(LANG): " + language);
                });
                return {true, "queued"};
              });
  server.bind("FOCUS",
              [ui = &ui](const Command &command,
                         std::vector<Task> &tasks) -> Reply {
                if (command.args.size() > 1) {
                  return {false, "usage: FOCUS [id]"};
                }
                const std::string id =
                    command.args.empty() ? std::string{} : command.args[0];
                tasks.emplace_back([ui, id] {
                  if (id.empty()) {
                    ui->reset_focus();
                    core::info(":: edb(FOCUS): reset");
                  } else {
                    ui->focus_element(id);
                    core::info(":: edb(FOCUS): " + id);
                  }
                });
                return {true, "queued"};
              });
  server.bind("ACTION",
              [ui = &ui](const Command &command,
                         std::vector<Task> &tasks) -> Reply {
                if (command.args.size() != 1) {
                  return {false, "usage: ACTION <handler>"};
                }
                if (command.args[0].empty()) {
                  return {false, "handler cannot be empty"};
                }
                tasks.emplace_back([ui, handler = command.args[0]] {
                  ui->dispatch_action(handler);
                  core::info(":: edb(ACTION): " + handler);
                });
                return {true, "queued"};
              });
  server.bind("LOADXML",
              [ui = &ui](const Command &command,
                         std::vector<Task> &tasks) -> Reply {
                if (command.args.size() != 2) {
                  return {false, "usage: LOADXML <path> <view>"};
                }
                std::error_code error;
                std::filesystem::path path =
                    std::filesystem::absolute(command.args[0], error);
                if (error) {
                  path = command.args[0];
                }
                if (!std::filesystem::is_regular_file(path, error)) {
                  return {false, "file not found: " + path.string()};
                }
                const std::string view = command.args[1];
                if (view.empty()) {
                  return {false, "view id cannot be empty"};
                }
                tasks.emplace_back(
                    [ui, path = std::move(path), view] {
                      std::string message;
                      if (!ui->load_view_xml(view, path, &message)) {
                        core::warn(":: edb(LOADXML): " + path.string() + " -> " +
                                   view + ": " + message);
                      } else {
                        ui->navigate(view);
                        core::info(":: edb(LOADXML): " + path.string() + " -> " +
                                   view);
                      }
                    });
                return {true, "queued"};
              });
  server.bind("NAV",
              [ui = &ui](const Command &command,
                         std::vector<Task> &tasks) -> Reply {
                if (command.args.size() != 1) {
                  return {false, "usage: NAV <view>"};
                }
                const std::string view = command.args[0];
                if (view.empty()) {
                  return {false, "view id cannot be empty"};
                }
                tasks.emplace_back(
                    [ui, view] {
                        ui->navigate(view);
                        core::info(":: edb(NAV): " + view);
                      });
                return {true, "done"};
              });
  server.bind("DUMP",
              [&server, ui = &ui](const Command &command,
                                  std::vector<Task> &) -> Reply {
                if (!command.args.empty()) {
                  return {false, "usage: DUMP"};
                }
                auto promise = std::make_shared<std::promise<std::string>>();
                auto future = promise->get_future();
                server.enqueue([ui, promise] {
                  try {
                    promise->set_value(ui->dump_ui());
                  } catch (...) {
                    promise->set_value("ERR dump failed");
                  }
                });
                if (future.wait_for(std::chrono::seconds(5)) !=
                    std::future_status::ready) {
                  return {false, "timeout"};
                }
                std::string dump = future.get();
                if (dump.rfind("ERR ", 0) == 0) {
                  return {false, dump.substr(4)};
                }
                std::string encoded;
                static constexpr char table[] =
                    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
                const auto *data =
                    reinterpret_cast<const std::uint8_t *>(dump.data());
                const std::size_t size = dump.size();
                encoded.reserve(((size + 2) / 3) * 4);
                std::size_t i = 0;
                while (i + 2 < size) {
                  const std::uint32_t value =
                      (static_cast<std::uint32_t>(data[i]) << 16) |
                      (static_cast<std::uint32_t>(data[i + 1]) << 8) |
                      static_cast<std::uint32_t>(data[i + 2]);
                  encoded.push_back(table[(value >> 18) & 0x3F]);
                  encoded.push_back(table[(value >> 12) & 0x3F]);
                  encoded.push_back(table[(value >> 6) & 0x3F]);
                  encoded.push_back(table[value & 0x3F]);
                  i += 3;
                }
                if (i < size) {
                  const std::uint32_t value =
                      static_cast<std::uint32_t>(data[i]) << 16 |
                      (i + 1 < size
                           ? static_cast<std::uint32_t>(data[i + 1]) << 8
                           : 0);
                  encoded.push_back(table[(value >> 18) & 0x3F]);
                  encoded.push_back(table[(value >> 12) & 0x3F]);
                  encoded.push_back(i + 1 < size ? table[(value >> 6) & 0x3F]
                                                 : '=');
                  encoded.push_back('=');
                }
                return {true, encoded};
              });
  server.bind("SCREENSHOT",
              [&server, ui = &ui](const Command &command,
                                  std::vector<Task> &) -> Reply {
                if (!command.args.empty()) {
                  return {false, "usage: SCREENSHOT"};
                }
                auto promise = std::make_shared<std::promise<std::string>>();
                auto future = promise->get_future();
                server.enqueue([ui, promise] {
                  ui->request_screenshot(promise);
                });
                if (future.wait_for(std::chrono::seconds(5)) !=
                    std::future_status::ready) {
                  return {false, "timeout"};
                }
                const std::string result = future.get();
                if (result.rfind("ERR ", 0) == 0) {
                  return {false, result.substr(4)};
                }
                return {true, result};
              });
  server.bind("KEYPRESS",
              [&server, ui = &ui](const Command &command,
                                  std::vector<Task> &) -> Reply {
                if (command.args.empty()) {
                  return {false,
                          "usage: KEYPRESS <KEY|TEXT|MOUSE|MOUSEMOVE|SCROLL|PAD|name> ..."};
                }
                auto promise = std::make_shared<std::promise<std::string>>();
                auto future = promise->get_future();
                server.enqueue([ui, promise, args = command.args] {
                  std::string error;
                  if (!ui->emulate_input(args, error)) {
                    promise->set_value("ERR " + error);
                    return;
                  }
                  promise->set_value("OK");
                });
                if (future.wait_for(std::chrono::seconds(5)) !=
                    std::future_status::ready) {
                  return {false, "timeout"};
                }
                const std::string result = future.get();
                if (result.rfind("ERR ", 0) == 0) {
                  return {false, result.substr(4)};
                }
                return {true, "ok"};
              });
  server.bind("MP_HOST",
              [&lce](const Command &command, std::vector<Task> &) -> Reply {
                if (!command.args.empty()) {
                  return {false, "usage: MP_HOST"};
                }
                const auto snap = lce.snapshot();
                if (!snap.signed_in) {
                  return {false, "not signed in"};
                }
                lce.start_hosting();
                return {true, "ok"};
              });
  server.bind("MP_STOPHOST",
              [&lce](const Command &command, std::vector<Task> &) -> Reply {
                if (!command.args.empty()) {
                  return {false, "usage: MP_STOPHOST"};
                }
                lce.stop_hosting();
                return {true, "ok"};
              });
  server.bind("MP_INVITE",
              [&lce](const Command &command, std::vector<Task> &) -> Reply {
                if (command.args.size() != 1) {
                  return {false, "usage: MP_INVITE <username>"};
                }
                const auto snap = lce.snapshot();
                if (!snap.signed_in) {
                  return {false, "not signed in"};
                }
                lce.send_invite(command.args[0]);
                return {true, "queued"};
              });
  server.bind("MP_JOIN",
              [&lce](const Command &command, std::vector<Task> &) -> Reply {
                if (command.args.size() < 1 || command.args.size() > 2) {
                  return {false, "usage: MP_JOIN <from> [inviteid]"};
                }
                const auto snap = lce.snapshot();
                if (!snap.signed_in) {
                  return {false, "not signed in"};
                }
                const std::string &from = command.args[0];
                std::string invite_id =
                    command.args.size() == 2 ? command.args[1] : std::string{};
                if (invite_id.empty()) {
                  for (const auto &invite : snap.invites) {
                    if (invite.from_username == from) {
                      invite_id = invite.id;
                      break;
                    }
                  }
                }
                if (invite_id.empty()) {
                  return {false, "invite not found"};
                }
                lce.accept_invite(from, invite_id);
                return {true, "queued"};
              });
  server.bind("MP_FRIENDSLIST",
              [&lce](const Command &command, std::vector<Task> &) -> Reply {
                if (!command.args.empty()) {
                  return {false, "usage: MP_FRIENDSLIST"};
                }
                const auto snap = lce.snapshot();
                nlohmann::json names = nlohmann::json::array();
                for (const auto &friend_entry : snap.friends) {
                  names.push_back(friend_entry.username);
                }
                return {true, names.dump()};
              });
  server.bind("MP_INVITELIST",
              [&lce](const Command &command, std::vector<Task> &) -> Reply {
                if (!command.args.empty()) {
                  return {false, "usage: MP_INVITELIST"};
                }
                const auto snap = lce.snapshot();
                nlohmann::json names = nlohmann::json::array();
                for (const auto &invite : snap.invites) {
                  names.push_back(invite.from_username);
                }
                return {true, names.dump()};
              });
  server.bind("MP_USERNAME",
              [&lce](const Command &command, std::vector<Task> &) -> Reply {
                if (!command.args.empty()) {
                  return {false, "usage: MP_USERNAME"};
                }
                const auto snap = lce.snapshot();
                return {true, snap.username};
              });
}
} // namespace emerald::edb
