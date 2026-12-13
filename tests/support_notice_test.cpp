#include "../src/support_notice.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;
using namespace numlang::support;

static int failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::cerr << __FILE__ << ":" << __LINE__ << ": " #cond "\n";  \
            ++failures;                                                   \
        }                                                                 \
    } while (0)

constexpr long long DAY = 24LL * 60 * 60;

int main() {
    // isDue rules
    CHECK(!isDue(NoticeState{}, 1000 * DAY));
    CHECK(!isDue(NoticeState{.first_seen = 0}, 13 * DAY));
    CHECK(isDue(NoticeState{.first_seen = 0}, 14 * DAY));
    CHECK(!isDue(NoticeState{.first_seen = 0, .last_shown = 20 * DAY}, 199 * DAY));
    CHECK(isDue(NoticeState{.first_seen = 0, .last_shown = 20 * DAY}, 200 * DAY));
    CHECK(!isDue(NoticeState{.first_seen = 0, .opted_out = true}, 1000 * DAY));

    // parse/serialize round trip, and tolerance of junk
    NoticeState s{.first_seen = 5, .last_shown = 9, .opted_out = true};
    NoticeState back = parseState(serializeState(s));
    CHECK(back.first_seen == 5 && back.last_shown == 9 && back.opted_out);
    NoticeState junk = parseState("garbage\nfirst_seen=abc\nlast_shown=7x\n");
    CHECK(!junk.first_seen && !junk.last_shown && !junk.opted_out);

    fs::path dir = fs::temp_directory_path() / "numlang-support-test";
    fs::remove_all(dir);
    fs::path path = dir / "support-notice";

    // not interactive: no output, no state written
    std::ostringstream out;
    CHECK(!maybeShowSupportHint(out, false, path, 0));
    CHECK(out.str().empty() && !fs::exists(path));

    // first run records only
    CHECK(!maybeShowSupportHint(out, true, path, 0));
    CHECK(out.str().empty() && fs::exists(path));

    // due after 14 days: shows once, then waits 180 days
    CHECK(maybeShowSupportHint(out, true, path, 14 * DAY));
    CHECK(out.str().find("ko-fi.com/ewancroft") != std::string::npos);
    std::ostringstream again;
    CHECK(!maybeShowSupportHint(again, true, path, 100 * DAY));
    CHECK(again.str().empty());

    // env opt-out suppresses everything
    fs::remove_all(dir);
    setenv("NUMLANG_NO_SUPPORT_NOTICE", "1", 1);
    std::ostringstream none;
    CHECK(!maybeShowSupportHint(none, true, path, 0));
    CHECK(!fs::exists(path));
    unsetenv("NUMLANG_NO_SUPPORT_NOTICE");

    fs::remove_all(dir);
    if (failures) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "support_notice_test: all checks passed\n";
    return 0;
}
