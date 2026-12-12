#pragma once
#include <windows.h>
#include <filesystem>
#include <map>
#include <string>
#include <vector>
namespace fm::menu {
enum class Tier { regular, advanced, ini };

struct Field {
    std::string key, label, group, def, kind, choices;
    double low, high;
    bool restart;
    Tier tier = Tier::regular;
    std::string description, note{};
};
const std::vector<Field> &fields();
const Field *field(const std::string &);
bool valid(const Field &, const std::string &);
std::map<std::string, std::string> values(const std::string &);
std::string edited(const std::string &, const std::string &, const std::string &);
std::string link_url(const std::string &);
// Empty for unsupported URL shapes. Identities never replace what is stored in youtube.txt.
std::string youtube_identity(const std::string &url);
std::string without_link(const std::string &, const std::string &);
bool read_file(const std::filesystem::path &, std::string &);
bool replace_file(const std::filesystem::path &, const std::string &expected, const std::string &desired,
                  std::string &error);
} // namespace fm::menu
