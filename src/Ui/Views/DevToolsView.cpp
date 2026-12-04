#include "Ui/Views/DevToolsView.hpp"
namespace emerald::ui {
namespace {
std::string text(const UiServices &services, const std::string &key,
                 const std::string &fallback) {
  return services.i18n != nullptr ? services.i18n->translate(key, fallback)
                                  : fallback;
}
}

Json DevToolsView::data(const UiServices &services) const {
  Json data = Json::object();
  data["title"] = text(services, "home.developerTools", "Developer Tools");
  const std::pair<std::string, std::string> defs[] = {
      {"guides", "guides"}, {"pck", "pck-editor"},
      {"arc", "arc-editor"}, {"loc", "loc-editor"},
      {"grf", "grf-editor"}, {"col", "col-editor"},
      {"options", "options-editor"},
  };
  Json tools = Json::array();
  for (const auto &def : defs) {
    Json tool = Json::object();
    tool["id"] = def.first;
    tool["name"] = text(services, "devtools.tools." + def.first, def.first);
    tool["action"] = "devtools.open:" + def.second;
    tool["icon"] = "/images/tools/" + def.first + ".png";
    tool["rowClass"] = "dt-row dt-row-ready";
    tool["iconClass"] = "dt-icon";
    tool["nameClass"] = "dt-name";
    tools.push_back(std::move(tool));
  }
  data["tools"] = std::move(tools);
  return data;
}

bool DevToolsView::action(std::string_view name, UiServices &services) {
  const std::string action_name(name);
  const std::size_t colon = action_name.find(':');
  const std::string verb =
      colon == std::string::npos ? action_name : action_name.substr(0, colon);
  const std::string argument =
      colon == std::string::npos ? std::string() : action_name.substr(colon + 1);
  if (verb == "devtools.back") {
    if (services.navigate) {
      services.navigate("home");
    }
    return true;
  }
  if (verb == "devtools.open") {
      if (services.navigate) {
        services.navigate(argument);
      }
    return true;
  }
  return false;
}

bool DevToolsView::on_escape(UiServices &services) {
  if (services.navigate) {
    services.navigate("home");
  }
  return true;
}
}
