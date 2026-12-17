#pragma once
#include "json.hpp"
#include <cstdio>
#include <string>
#include <vector>

namespace sc {
using Json=nlohmann::json;
struct Config {
    std::string root="sdmc:/minecraft/.minecraft";
    std::string version;
    std::string runtime="openjdk25";
    std::string graphics="nvk";
    unsigned heap_mib=512;
};
Json read_json(const std::string &path);
void replace_regular_file(const std::string &staged_path,const std::string &target_path,
                          int (*rename_fn)(const char *,const char *)=std::rename);
void save_json_atomic(const std::string &path,const Json &value);
bool file_exists(const std::string &path);
bool safe_id(const std::string &id);
Config load_config(const std::string &path);
void save_config(const std::string &path,const Config &config);
std::vector<std::string> scan_versions(const std::string &root);
Json resolve_version(const std::string &root,const std::string &id);
Json make_plan(const Config &config,const std::string &runtime_root,
               const std::string &game_directory = {},const Json &resolved_version = Json());
std::vector<std::string> manifest_ids(const Json &manifest);
}
