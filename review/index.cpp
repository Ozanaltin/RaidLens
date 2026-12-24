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

// Retain only the summary of each attempt. No combatant names or raw lines.
class Index {
    Tracker tracker;
    std::map<i64, Attempt> rows;

public:
    void consume(const Event& e) {
        if (e.kind == Kind::Death) return; // Don't retain player identifiers.
        const auto& active = tracker.live;
        if (active.present && e.stamp < active.pull.stamp) return;
        const bool start = e.key() || (e.kind == Kind::Raid && *tierName(e.difficulty));
        if (start && rows.contains(e.stamp)) return;
        // Refresh the row even after an exit. A delayed completion can
        // correct the same attempt without adding a second entry.
        tracker.event(e, e.stamp, e.stamp);
        if (!active.present) return;
        const auto& pull = active.pull;
        if (start) {
            rows.emplace(pull.stamp, Attempt{
                pull.stamp, pull.name, pull.key() ? "Mythic+" : tierName(pull.difficulty),
                "Incomplete", pull.id, pull.map, pull.level
            });
        } else if (active.finished) {
            auto& row = rows.at(pull.stamp);
            row.result = active.result;
            // Do not present a disconnect, next pull or EOF as a finish time.
            if (active.official) row.duration = active.frozenMs;
        }
    }

    const auto& attempts() const { return rows; }
};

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

void print(const Attempt& row, bool json) {
    const string start = localTime(row.start);
    if (json) {
        std::cout << "{\"start_local\":\"" << start << "\",\"name\":\"" << escaped(row.name)
                  << "\",\"mode\":\"" << row.mode << "\",\"id\":" << row.id
                  << ",\"map\":" << row.map << ",\"level\":" << row.level
                  << ",\"result\":\"" << row.result << "\",\"duration_ms\":"
                  << (row.duration < 0 ? "null" : std::to_string(row.duration)) << "}\n";
    } else {
        std::cout << start << "  " << row.mode << ' ';
        if (row.level) std::cout << row.level << ' ';
        std::cout << escaped(row.name) << "  " << row.result;
        if (row.duration >= 0)
            std::cout << "  " << row.duration / 1000.0 << 's';
        std::cout << '\n';
    }
}

int usage() {
    std::cerr << "Usage: raidlens-index LOG [--search TEXT] [--min-key N] [--jsonl]\n";
    return 2;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) return usage();
    string query;
    int minimum = 0;
    bool json = false;
    for (int i = 2; i < argc; ++i) {
        const string_view flag = argv[i];
        if (flag == "--search" && i + 1 < argc) query = folded(argv[++i]);
        else if (flag == "--min-key" && i + 1 < argc) {
            minimum = number(argv[++i]);
            if (minimum < 2 || minimum > 99) return usage();
        } else if (flag == "--jsonl") json = true;
        else return usage();
    }
    std::ifstream input(std::filesystem::path(argv[1]), std::ios::binary);
    if (!input) {
        std::cerr << "Could not open the combat log for reading.\n";
        return 1;
    }
    Index index;
    Decoder decoder;
    std::vector<char> block(128 * 1024);
    while (input) {
        input.read(block.data(), block.size());
        decoder.feed(string_view(block.data(), input.gcount()),
                     [&](const Event& event) { index.consume(event); });
    }
    if (input.bad() || !input.eof()) {
        std::cerr << "Combat log read failed.\n";
        return 1;
    }
    // A file may still be growing. Never treat an unterminated tail as a row.
    for (const auto& [stamp, row] : index.attempts()) {
        if (row.level && row.level < minimum) continue;
        if (!query.empty()) {
            string label = row.mode + (row.level ? std::to_string(row.level) : "");
            string text = localTime(stamp) + " " + row.name + " " + label + " " + row.result;
            if (folded(text).find(query) == string::npos) continue;
        }
        print(row, json);
    }
    return std::cout ? 0 : 1;
}
