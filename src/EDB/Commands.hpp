#pragma once
#include "EDB/EdbServer.hpp"
namespace lazuli {
class UiSystem;
}
namespace emerald::lce {class LceOnlineService;}
namespace emerald::edb {
void register_commands(Server &server, lazuli::UiSystem &ui, emerald::lce::LceOnlineService &lce);
}
