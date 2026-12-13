#include "support_notice.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>

namespace numlang::support {
namespace {

constexpr long long kFirstRunDelay = 14LL * 24 * 60 * 60;
constexpr long long kRepeatInterval = 180LL * 24 * 60 * 60;
constexpr const char *kOptOutEnv = "NUMLANG_NO_SUPPORT_NOTICE";

constexpr const char *kSupportText =
    "Enjoying numlang? Support its development: "
    "https://ko-fi.com/ewancroft · https://github.com/sponsors/ewanc26 "
    "(set NUMLANG_NO_SUPPORT_NOTICE=1 to hide this hint)\n";

std::optional<long long> parseInt(const std::string &value) {
    try {
        size_t used = 0;
        long long parsed = std::stoll(value, &used);
        if (used != value.size()) return std::nullopt;
        return parsed;
    } catch (...) {
        return std::nullopt;
    }
}

}  // namespace

NoticeState parseState(const std::string &text) {
    NoticeState state;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        std::string value = line.substr(eq + 1);
        if (key == "first_seen") {
            state.first_seen = parseInt(value);
        } else if (key == "last_shown") {
            state.last_shown = parseInt(value);
        } else if (key == "opted_out") {
            state.opted_out = (value == "1");
        }
    }
    return state;
}

std::string serializeState(const NoticeState &state) {
    std::ostringstream out;
    if (state.first_seen) out << "first_seen=" << *state.first_seen << "\n";
    if (state.last_shown) out << "last_shown=" << *state.last_shown << "\n";
    if (state.opted_out) out << "opted_out=1\n";
    return out.str();
}

bool isDue(const NoticeState &state, long long now) {
    if (state.opted_out || !state.first_seen) return false;
    if (now - *state.first_seen < kFirstRunDelay) return false;
    if (state.last_shown && now - *state.last_shown < kRepeatInterval) return false;
    return true;
}

bool maybeShowSupportHint(std::ostream &out, bool interactive,
                          const std::filesystem::path &statePath, long long now) {
    if (const char *optOut = std::getenv(kOptOutEnv); optOut && *optOut) return false;
    if (!interactive || statePath.empty()) return false;

    NoticeState state;
    {
        std::ifstream in(statePath);
        if (in) {
            std::ostringstream buf;
            buf << in.rdbuf();
            state = parseState(buf.str());
        }
    }

    auto save = [&]() {
        std::error_code ec;
        std::filesystem::create_directories(statePath.parent_path(), ec);
        std::ofstream file(statePath, std::ios::trunc);
        if (file) file << serializeState(state);
    };

    if (!state.first_seen) {
        state.first_seen = now;
        save();
        return false;
    }
    if (!isDue(state, now)) return false;

    out << kSupportText;
    state.last_shown = now;
    save();
    return true;
}

std::filesystem::path defaultStatePath() {
    const char *home = std::getenv("HOME");
    if (!home || !*home) return {};
    return std::filesystem::path(home) / ".ewanc26" / "numlang" / "support-notice";
}

}  // namespace numlang::support
