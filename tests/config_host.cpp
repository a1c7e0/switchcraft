#include "metadata.hpp"
#include <cerrno>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <sys/stat.h>

namespace {
int g_fail_stage = 0;

int horizon_like_rename(const char *src, const char *dst) {
    if (g_fail_stage == 2 && std::string(dst).find(".scbak.") == std::string::npos) {
        errno = EACCES;
        return -1;
    }
    struct stat st{};
    if (::lstat(dst, &st) == 0) {
        errno = EEXIST;
        return -1;
    }
    return std::rename(src, dst);
}

std::string read_all(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read " + path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

int test_replace_regular(const std::string &dir) {
    const std::string staged = dir + "/staged.tmp";
    const std::string target = dir + "/target.cfg";
    { std::ofstream(target, std::ios::binary) << "old-content"; }
    { std::ofstream(staged, std::ios::binary) << "new-content"; }
    g_fail_stage = 0;
    sc::replace_regular_file(staged, target, horizon_like_rename);
    if (read_all(target) != "new-content" || sc::file_exists(target + ".scbak.0"))
        throw std::runtime_error("EEXIST replacement did not update target cleanly");

    { std::ofstream(staged, std::ios::binary) << "bad-content"; }
    g_fail_stage = 2;
    bool threw = false;
    try {
        sc::replace_regular_file(staged, target, horizon_like_rename);
    } catch (const std::exception &) {
        threw = true;
    }
    if (!threw || read_all(target) != "new-content")
        throw std::runtime_error("Rollback did not preserve previous regular target");
    std::remove(staged.c_str());
    return 0;
}
} // namespace

int main(int argc,char**argv){try{if(argc==3&&std::string(argv[1])=="--test-replace-regular-file")return test_replace_regular(argv[2]);if(argc!=2)return 2;auto config=sc::load_config(argv[1]);config.heap_mib=512;sc::save_config(argv[1],config);return 0;}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
