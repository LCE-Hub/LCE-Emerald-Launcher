#include "Ui/Markdown.hpp"
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>
namespace emerald::ui {
namespace {
std::string trim(const std::string &value) {
  std::size_t begin = 0;
  while (begin < value.size() &&
         std::isspace(static_cast<unsigned char>(value[begin]))) {
    ++begin;
  }
  std::size_t end = value.size();
  while (end > begin &&
         std::isspace(static_cast<unsigned char>(value[end - 1]))) {
    --end;
  }
  return value.substr(begin, end - begin);
}

std::vector<std::string> split_lines(const std::string &source) {
  std::vector<std::string> lines;
  std::string line;
  for (const char character : source) {
    if (character == '\n') {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      lines.push_back(std::move(line));
      line.clear();
    } else {
      line.push_back(character);
    }
  }
  if (!line.empty() && line.back() == '\r') {
    line.pop_back();
  }
  if (!line.empty() || !lines.empty()) {
    lines.push_back(std::move(line));
  }
  return lines;
}

bool is_blank(const std::string &line) { return trim(line).empty(); }

bool has_prefix(const std::string &line, const char *prefix) {
  return line.rfind(prefix, 0) == 0;
}

bool is_alpha_num(const char character) {
  return std::isalnum(static_cast<unsigned char>(character)) != 0;
}

bool is_http_url(const std::string &url) {
  return has_prefix(url, "https://") || has_prefix(url, "http://");
}

bool parse_link(const std::string &text, std::size_t open, std::string &label,
                std::string &url, std::size_t &end_position) {
  if (open >= text.size() || text[open] != '[') {
    return false;
  }
  const std::size_t close = text.find(']', open + 1);
  if (close == std::string::npos || close + 1 >= text.size() ||
      text[close + 1] != '(') {
    return false;
  }
  const std::size_t end = text.find(')', close + 2);
  if (end == std::string::npos) {
    return false;
  }
  label = text.substr(open + 1, close - open - 1);
  url = trim(text.substr(close + 2, end - close - 2));
  const std::size_t space = url.find_first_of(" \t");
  if (space != std::string::npos) {
    url = trim(url.substr(0, space));
  }
  end_position = end + 1;
  return true;
}

std::string inline_text(const std::string &text) {
  std::string out;
  out.reserve(text.size());
  for (std::size_t i = 0; i < text.size();) {
    const char character = text[i];
    if (character == '\\' && i + 1 < text.size() &&
        std::ispunct(static_cast<unsigned char>(text[i + 1]))) {
      out.push_back(text[i + 1]);
      i += 2;
      continue;
    }
    if (character == '!' && i + 1 < text.size() && text[i + 1] == '[') {
      std::string label;
      std::string url;
      std::size_t end = 0;
      if (parse_link(text, i + 1, label, url, end)) {
        out += inline_text(label);
        i = end;
        continue;
      }
    }
    if (character == '[') {
      std::string label;
      std::string url;
      std::size_t end = 0;
      if (parse_link(text, i, label, url, end)) {
        out += inline_text(label);
        i = end;
        continue;
      }
    }
    if (character == '`') {
      const std::size_t end = text.find('`', i + 1);
      if (end != std::string::npos) {
        out.append(text, i + 1, end - i - 1);
        i = end + 1;
        continue;
      }
    }
    if ((character == '*' || character == '_') && i + 1 < text.size() &&
        text[i + 1] == character) {
      i += 2;
      continue;
    }
    if (character == '*' || character == '_') {
      const bool intraword =
          character == '_' && i > 0 && i + 1 < text.size() &&
          is_alpha_num(text[i - 1]) && is_alpha_num(text[i + 1]);
      if (!intraword) {
        ++i;
        continue;
      }
    }
    out.push_back(character);
    ++i;
  }
  return trim(out);
}

int heading_level(const std::string &line, std::string &content) {
  std::size_t hashes = 0;
  while (hashes < line.size() && line[hashes] == '#') {
    ++hashes;
  }
  if (hashes < 1 || hashes > 6 || hashes >= line.size() ||
      line[hashes] != ' ') {
    return 0;
  }
  content = trim(line.substr(hashes + 1));
  while (!content.empty() && content.back() == '#') {
    content.pop_back();
  }
  content = trim(content);
  return static_cast<int>(hashes);
}

bool is_horizontal_rule(const std::string &line) {
  const std::string value = trim(line);
  if (value.size() < 3) {
    return false;
  }
  const char marker = value[0];
  if (marker != '-' && marker != '*' && marker != '_') {
    return false;
  }
  int count = 0;
  for (const char character : value) {
    if (character == marker) {
      ++count;
    } else if (character != ' ' && character != '\t') {
      return false;
    }
  }
  return count >= 3;
}

bool fence_marker(const std::string &line, char &marker, std::size_t &length) {
  const std::string value = trim(line);
  if (value.size() < 3) {
    return false;
  }
  marker = value[0];
  if (marker != '`' && marker != '~') {
    return false;
  }
  std::size_t count = 0;
  while (count < value.size() && value[count] == marker) {
    ++count;
  }
  if (count < 3) {
    return false;
  }
  length = count;
  return true;
}

bool is_list_item(const std::string &line, bool &ordered,
                  std::string &content) {
  const std::string value = trim(line);
  if (value.size() >= 2 &&
      (value[0] == '-' || value[0] == '*' || value[0] == '+') &&
      std::isspace(static_cast<unsigned char>(value[1]))) {
    ordered = false;
    content = trim(value.substr(2));
    return true;
  }
  std::size_t digits = 0;
  while (digits < value.size() &&
         std::isdigit(static_cast<unsigned char>(value[digits]))) {
    ++digits;
  }
  if (digits > 0 && digits <= 3 && digits < value.size() &&
      (value[digits] == '.' || value[digits] == ')') &&
      (digits + 1 >= value.size() ||
       std::isspace(static_cast<unsigned char>(value[digits + 1])))) {
    ordered = true;
    content = trim(value.substr(digits + 1));
    return true;
  }
  return false;
}

bool standalone_image(const std::string &line, std::string &alt,
                      std::string &url) {
  const std::string value = trim(line);
  if (!has_prefix(value, "!")) {
    return false;
  }
  std::string label;
  std::size_t end = 0;
  if (!parse_link(value, 1, label, url, end)) {
    return false;
  }
  alt = inline_text(label);
  return end == value.size();
}

bool standalone_link(const std::string &text, std::string &label,
                     std::string &url) {
  const std::string value = trim(text);
  std::string link_label;
  std::string link_url;
  std::size_t end = 0;
  if (parse_link(value, 0, link_label, link_url, end) &&
      end == value.size() && is_http_url(link_url)) {
    label = inline_text(link_label);
    url = link_url;
    return true;
  }
  if (is_http_url(value)) {
    const std::size_t space = value.find_first_of(" \t");
    url = space == std::string::npos ? value : value.substr(0, space);
    while (!url.empty() &&
           (url.back() == '.' || url.back() == ',' || url.back() == ')' ||
            url.back() == '"')) {
      url.pop_back();
    }
    if (space == std::string::npos || is_blank(value.substr(space))) {
      label = url;
      return true;
    }
  }
  return false;
}

bool is_emphasized_block(const std::string &text) {
  const std::string value = trim(text);
  for (const char *marker : {"**", "__", "*", "_"}) {
    const std::size_t length = std::string(marker).size();
    if (value.size() <= length * 2 || !has_prefix(value, marker) ||
        value.compare(value.size() - length, length, marker) != 0) {
      continue;
    }
    const std::string inner =
        trim(value.substr(length, value.size() - length * 2));
    if (!inner.empty() && inner.find(marker) == std::string::npos) {
      return true;
    }
  }
  return false;
}

bool is_block_start(const std::string &line) {
  std::string ignored;
  char marker = 0;
  std::size_t length = 0;
  bool ordered = false;
  std::string content;
  std::string ignored_alt;
  std::string ignored_url;
  return heading_level(line, ignored) > 0 || is_horizontal_rule(line) ||
         fence_marker(line, marker, length) || has_prefix(trim(line), ">") ||
         is_list_item(line, ordered, content) ||
         standalone_image(line, ignored_alt, ignored_url);
}

Json text_block(const std::string &text, const std::string &cls) {
  Json block = Json::object();
  block["kind"] = "text";
  block["isText"] = true;
  block["cls"] = cls;
  block["text"] = text;
  return block;
}

void push_list_item(Json &blocks, const std::string &content, bool ordered,
                    int number) {
  std::string body = content;
  std::string prefix = ordered ? std::to_string(number) + ". " : "- ";
  if (body.size() >= 3 && body[0] == '[' &&
      (body[1] == ' ' || body[1] == 'x' || body[1] == 'X') &&
      body[2] == ']') {
    prefix += body[1] == ' ' ? "[ ] " : "[x] ";
    body = trim(body.substr(3));
  }
  const std::string text = inline_text(body);
  if (text.empty()) {
    return;
  }
  blocks.push_back(text_block(prefix + text, "ws-md-li"));
}
} // namespace

Json markdown_blocks(const std::string &source) {
  Json blocks = Json::array();
  const std::vector<std::string> lines = split_lines(source);
  std::size_t index = 0;
  bool need_gap = false;
  const auto push_gap = [&]() {
    if (need_gap && !blocks.empty()) {
      Json block = Json::object();
      block["kind"] = "gap";
      block["isGap"] = true;
      blocks.push_back(std::move(block));
    }
    need_gap = false;
  };
  while (index < lines.size()) {
    const std::string &line = lines[index];
    if (is_blank(line)) {
      if (!blocks.empty()) {
        need_gap = true;
      }
      ++index;
      continue;
    }

    char marker = 0;
    std::size_t fence_length = 0;
    if (fence_marker(line, marker, fence_length)) {
      push_gap();
      ++index;
      std::string code;
      while (index < lines.size()) {
        const std::string value = trim(lines[index]);
        if (value.size() >= fence_length &&
            value.compare(0, fence_length,
                          std::string(fence_length, marker)) == 0 &&
            trim(value.substr(fence_length)).empty()) {
          ++index;
          break;
        }
        if (!code.empty()) {
          code += '\n';
        }
        code += lines[index];
        ++index;
      }
      std::size_t line_start = 0;
      while (line_start <= code.size()) {
        const std::size_t line_end = code.find('\n', line_start);
        const std::string code_line =
            line_end == std::string::npos
                ? code.substr(line_start)
                : code.substr(line_start, line_end - line_start);
        blocks.push_back(text_block(code_line.empty() ? " " : code_line,
                                    "ws-md-code"));
        if (line_end == std::string::npos) {
          break;
        }
        line_start = line_end + 1;
      }
      need_gap = true;
      continue;
    }

    if (is_horizontal_rule(line)) {
      push_gap();
      Json block = Json::object();
      block["kind"] = "hr";
      block["isHr"] = true;
      blocks.push_back(std::move(block));
      ++index;
      need_gap = true;
      continue;
    }

    std::string heading;
    const int level = heading_level(line, heading);
    if (level > 0) {
      push_gap();
      const std::string cls = level <= 2 ? "ws-md-h" + std::to_string(level)
                                         : std::string("ws-md-h3");
      const std::string text = inline_text(heading);
      if (!text.empty()) {
        blocks.push_back(text_block(text, cls));
      }
      ++index;
      need_gap = true;
      continue;
    }

    if (has_prefix(trim(line), ">")) {
      push_gap();
      while (index < lines.size() && has_prefix(trim(lines[index]), ">")) {
        std::string value = trim(lines[index]);
        value = trim(value.substr(1));
        const std::string text = inline_text(value);
        if (!text.empty()) {
          blocks.push_back(text_block(text, "ws-md-quote"));
        }
        ++index;
      }
      need_gap = true;
      continue;
    }

    std::string alt;
    std::string url;
    if (standalone_image(line, alt, url)) {
      push_gap();
      Json block = Json::object();
      block["kind"] = "img";
      block["isImg"] = true;
      block["url"] = url;
      block["alt"] = alt;
      blocks.push_back(std::move(block));
      ++index;
      need_gap = true;
      continue;
    }

    bool ordered = false;
    std::string list_content;
    if (is_list_item(line, ordered, list_content)) {
      push_gap();
      int number = 1;
      while (index < lines.size()) {
        bool item_ordered = false;
        std::string item_content;
        if (!is_list_item(lines[index], item_ordered, item_content) ||
            item_ordered != ordered) {
          break;
        }
        push_list_item(blocks, item_content, ordered, number);
        ++number;
        ++index;
      }
      need_gap = true;
      continue;
    }

    push_gap();
    while (index < lines.size() && !is_blank(lines[index]) &&
           !is_block_start(lines[index])) {
      const std::string raw = lines[index];
      const std::string text = inline_text(raw);
      if (!text.empty()) {
        std::string label;
        std::string link_url;
        if (standalone_link(raw, label, link_url)) {
          Json block = Json::object();
          block["kind"] = "link";
          block["isLink"] = true;
          block["text"] = label;
          block["url"] = link_url;
          block["action"] = "workshop.link:" + link_url;
          blocks.push_back(std::move(block));
        } else {
          blocks.push_back(text_block(
              text, is_emphasized_block(trim(raw)) ? "ws-md-p ws-md-bold"
                                                 : "ws-md-p"));
        }
      }
      ++index;
    }
    need_gap = true;
  }
  return blocks;
}
} // namespace emerald::ui
