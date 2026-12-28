// SPDX-License-Identifier: GPL-2.0-or-later
// Read-only, offline attempt index. See review/README.md for build and usage.
#include "../src/encounter.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>

namespace {
using namespace rl;

struct Attempt {
    i64 start;
    string name, mode, result;
    int id, map, level;
    i64 duration = -1;

    void conflict() {
        result = "Conflict";
        duration = -1;
    }

    // Merge only observations of the same start. Missing evidence can be
    // filled in, but no number of copies gets to overrule a disagreement.
    void observe(const Encounter& encounter) {
        if (!encounter.finished || result == "Conflict") return;
        const auto ms = encounter.official ? encounter.frozenMs : -1;
        // A success without a clock can coexist with a timed success.
        auto timed = [](const string& label) { return label == "In time" || label == "Overtime"; };
        if (timed(result) && encounter.result == "Complete") return;
        const bool refinement = result == "Complete" && timed(encounter.result);
        if ((!refinement && result != "Incomplete" && result != encounter.result) ||
            (duration >= 0 && ms >= 0 && duration != ms)) {
            conflict();
            return;
        }
        result = encounter.result;
        if (ms >= 0) duration = ms;
    }
};

string localTime(i64 ms) {
    auto seconds = static_cast<std::time_t>(ms / 1000);
    char date[32];
    auto tm = std::localtime(&seconds);
    if (!tm || !std::strftime(date, sizeof date, "%Y-%m-%d %H:%M:%S", tm)) return {};
    char fraction[8];
    std::snprintf(fraction, sizeof fraction, ".%03d", int(ms % 1000));
    return string(date) + fraction;
}

// Local log identity, independent of the filename, scan order and outcome.
// A matching ID alone is not evidence that a particular video belongs here.
string attemptId(const Event& e) {
    string time = localTime(e.stamp);
    std::erase_if(time, [](char c) { return c < '0' || c > '9'; });
    return "rl1-" + time + (e.key() ? "-k" : "-r") + std::to_string(e.difficulty)
           + "-" + std::to_string(e.id) + "-" + std::to_string(e.map)
           + "-" + std::to_string(e.level);
}

using Attempts = std::map<i64, std::map<string, Attempt>>;

// A decoder and tracker belong to exactly one source. Even a perfectly
// matching orphan end in the next file cannot close a pull from this file.
class Source {
    Attempts& rows;
    Tracker tracker;
    Attempt* current = nullptr;
    bool collision = false;

public:
    explicit Source(Attempts& index) : rows(index) {}

    void flush() {
        // Wait for the tracker's late key correction before merging an exit.
        if (current) current->observe(tracker.live);
        current = nullptr;
    }

    void consume(const Event& e) {
        if (e.kind == Kind::Death) return;
        // A partial end or delayed level-zero reset can belong to another
        // run. Offline review requires positive identity before closing a key.
        if ((e.kind == Kind::RaidEnd || e.kind == Kind::KeyEnd) &&
            e.result != 0 && e.result != 1) return;
        if (e.kind == Kind::KeyEnd && (e.map <= 0 || e.level < 2)) return;
        const auto& active = tracker.live;
        if (active.present && e.stamp < active.pull.stamp) return;
        // An overlapping copy may begin with the restart and omit its
        // predecessor. Apply the same late-success window to every key
        // before tracking, including provisional exits.
        if (active.present && active.key() && KeyExit::earlySuccess(e, active.pull.stamp)) return;
        const bool start = e.key() || (e.kind == Kind::Raid && *tierName(e.difficulty));
        if (start) {
            auto& group = rows[e.stamp];
            auto [it, inserted] = group.try_emplace(attemptId(e), Attempt{
                e.stamp, e.name, e.key() ? "Mythic+" : tierName(e.difficulty),
                "Incomplete", e.id, e.map, e.level
            });
            auto& row = it->second;
            if (!inserted && row.name != e.name) {
                row.name = "[conflicting names]";
                row.conflict();
            }
            if (active.present && e.stamp == active.pull.stamp) {
                if (current != &row) {
                    // Two different starts in this file with no ordering.
                    // Keep both, but do not guess which one later events end.
                    flush();
                    collision = true;
                }
                return;
            }
            flush();
            current = &row;
            collision = false;
        }
        if (!collision) tracker.event(e, e.stamp, e.stamp);
    }
};

bool scan(const std::filesystem::path& path, Attempts& rows) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    Source source(rows);
    Decoder decoder;
    std::vector<char> block(128 * 1024);
    while (input) {
        input.read(block.data(), block.size());
        decoder.feed(string_view(block.data(), input.gcount()),
                     [&](const Event& event) { source.consume(event); });
    }
    if (input.bad() || !input.eof()) return false;
    // Never treat an unterminated tail as a row.
    source.flush();
    return true;
}

string folded(string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return s;
}

// Leave non-ASCII bytes intact for UTF-8 log names. Escape control bytes
// even in text mode, where untrusted terminal control sequences are unsafe.
string escaped(string_view s) {
    string result;
    for (unsigned char c : s) {
        if (c < 32 || c == 127) {
            char code[8];
            std::snprintf(code, sizeof code, "\\u%04x", unsigned(c));
            result += code;
        } else {
            if (c == '"' || c == '\\') result += '\\';
            result += c;
        }
    }
    return result;
}

void print(const Attempt& row, const string& id, bool ambiguous, bool json) {
    const string start = localTime(row.start);
    if (json) {
        std::cout << "{\"start_local\":\"" << start << "\",\"name\":\"" << escaped(row.name)
                  << "\",\"mode\":\"" << row.mode << "\",\"id\":" << row.id
                  << ",\"map\":" << row.map << ",\"level\":" << row.level
                  << ",\"result\":\"" << row.result << "\",\"duration_ms\":"
                  << (row.duration < 0 ? "null" : std::to_string(row.duration))
                  << ",\"attempt_id\":\"" << id
                  << "\",\"ambiguous\":" << (ambiguous ? "true" : "false") << "}\n";
    } else {
        std::cout << start << "  " << row.mode << ' ';
        if (row.level) std::cout << row.level << ' ';
        std::cout << escaped(row.name) << "  " << row.result;
        if (row.duration >= 0)
            std::cout << "  " << row.duration / 1000.0 << 's';
        if (ambiguous) std::cout << "  [ambiguous]";
        std::cout << '\n';
    }
}

int usage() {
    std::cerr << "Usage: raidlens-index LOG [--also LOG]... [--search TEXT] [--min-key N] [--jsonl]\n";
    return 2;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) return usage();
    std::vector<std::filesystem::path> paths{argv[1]};
    string query;
    int minimum = 0;
    bool json = false;
    for (int i = 2; i < argc; ++i) {
        const string_view flag = argv[i];
        if (flag == "--also" && i + 1 < argc) paths.emplace_back(argv[++i]);
        else if (flag == "--search" && i + 1 < argc) query = folded(argv[++i]);
        else if (flag == "--min-key" && i + 1 < argc) {
            minimum = number(argv[++i]);
            if (minimum < 2 || minimum > 99) return usage();
        } else if (flag == "--jsonl") json = true;
        else return usage();
    }
    Attempts rows;
    for (size_t i = 0; i < paths.size(); ++i) {
        if (!scan(paths[i], rows)) {
            std::cerr << "Could not read combat log #" << i + 1 << ".\n";
            return 1;
        }
    }
    for (const auto& [stamp, group] : rows) {
        for (const auto& [id, row] : group) {
            if (row.level && row.level < minimum) continue;
            const bool ambiguous = group.size() > 1 || row.result == "Conflict";
            if (!query.empty()) {
                string label = row.mode + (row.level ? std::to_string(row.level) : "");
                string text = localTime(stamp) + " " + row.name + " " + label + " "
                              + row.result + (ambiguous ? " ambiguous" : "");
                if (id != query && folded(text).find(query) == string::npos) continue;
            }
            print(row, id, ambiguous, json);
        }
    }
    return std::cout ? 0 : 1;
}
