#pragma once
#include <string>

namespace sc::ui {

enum class Lang { ZhCN = 0, EnUS = 1 };

inline const char *tr(Lang lang, const char *zh_cn, const char *en_us) {
    return lang == Lang::ZhCN ? zh_cn : en_us;
}

inline std::string trs(Lang lang, const std::string &zh_cn, const std::string &en_us) {
    return lang == Lang::ZhCN ? zh_cn : en_us;
}

} // namespace sc::ui
