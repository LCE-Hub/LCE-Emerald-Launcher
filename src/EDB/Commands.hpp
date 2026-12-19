#pragma once
#include "EDB/EdbServer.hpp"
namespace lazuli {
class UiSystem;
}
namespace emerald::edb {
void register_commands(Server &server, lazuli::UiSystem &ui);
}
