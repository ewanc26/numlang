// Occasional, non-intrusive support hint for interactive terminal sessions.
//
// Rules:
//  - The first run only records when the tool was first used; nothing is shown.
//  - Nothing is shown until 14 days after that first use.
//  - At most one hint every 180 days.
//  - Hints go to stderr and only when stdout and stderr are both terminals.
//  - Set NUMLANG_NO_SUPPORT_NOTICE=1 to opt out. State is local; nothing is sent.
#pragma once

#include <filesystem>
#include <optional>
#include <ostream>
#include <string>

namespace numlang::support {

struct NoticeState {
    std::optional<long long> first_seen;
    std::optional<long long> last_shown;
    bool opted_out = false;
};

// Parses key=value lines. Unknown or malformed lines are ignored.
NoticeState parseState(const std::string &text);
std::string serializeState(const NoticeState &state);

bool isDue(const NoticeState &state, long long now);

// Returns true when the hint was printed. Writes state only when it changes.
bool maybeShowSupportHint(std::ostream &out, bool interactive,
                          const std::filesystem::path &statePath, long long now);

// Default state location: $HOME/.ewanc26/numlang/support-notice (empty if no HOME).
std::filesystem::path defaultStatePath();

}  // namespace numlang::support
