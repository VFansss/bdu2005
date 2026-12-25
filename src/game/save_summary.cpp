#include "save_summary.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace bomb2k5 {
namespace {

constexpr std::size_t kSize = 6932, kHeader = 20, kProfile = 0x900, kNameSize = 0x100, kLongestName = 32;
constexpr std::uint32_t kMinute = 60000;

std::uint32_t word(std::span<const std::uint8_t> bytes, std::size_t at) {
    return bytes[at] | static_cast<std::uint32_t>(bytes[at + 1]) << 8 | static_cast<std::uint32_t>(bytes[at + 2]) << 16 | static_cast<std::uint32_t>(bytes[at + 3]) << 24;
}

/// The game's hash, for names in lower case.
std::uint32_t name_hash(std::string_view name) {
    std::uint32_t value = 0;
    for (const char c : name) value = value * 0x183 + static_cast<std::uint8_t>(c);
    return value;
}

std::string numbered(std::string_view name, int number) {
    return std::string(name) + static_cast<char>('0' + number / 10) + static_cast<char>('0' + number % 10);
}

std::optional<SaveSummary::Profile> read_profile(std::span<const std::uint8_t> bytes) {
    SaveSummary::Profile profile;
    for (const std::uint8_t c : bytes.first(kNameSize)) {
        if (c == 0) break;
        profile.name += static_cast<char>(c);
    }
    if (profile.name.empty() || profile.name == "_emptyslot") return std::nullopt;

    std::map<std::uint32_t, std::uint32_t> values;
    for (std::size_t at = kNameSize; at < kProfile; at += 8) values[word(bytes, at)] = word(bytes, at + 4);
    const auto value = [&](std::string_view name) {
        const auto found = values.find(name_hash(name));
        return found == values.end() ? 0U : found->second;
    };

    profile.special = value("_endstory") != 0;
    int bombs = profile.special ? 1 : 0;  // each defused bomb opens the next one, and Challenge n opens with bomb n + 1
    for (int i = 2; i <= 10; ++i) bombs += value(numbered("_story", i)) != 0 ? 1 : 0;
    int arcade = 0;
    for (const auto name : {"_arcade_easy", "_arcade_medium", "_arcade_hard", "_endarcade"}) arcade += value(name) != 0 ? 1 : 0;

    int records = 0;  // those that are no longer the ones the game starts with: points, or milliseconds
    constexpr std::array<std::uint32_t, 10> kMinutes{10, 10, 10, 15, 15, 20, 20, 25, 25, 25};
    for (int i = 1; i <= 10; ++i) {
        records += value(numbered("hiscore_story", i)) != 1000 ? 1 : 0;
        records += value(numbered("hiscore_challenge", i)) != kMinutes[static_cast<std::size_t>(i - 1)] * kMinute ? 1 : 0;
    }
    for (const auto name : {"hiscore_arcadeeasy", "hiscore_arcademedium", "hiscore_arcadehard", "hiscore_arcadeextreme"}) records += value(name) != 1000 ? 1 : 0;
    for (int i = 1; i <= 11; ++i) records += value(numbered("hiscore_special", i)) != (i <= 3 ? 1000 : 30 * kMinute) ? 1 : 0;

    profile.parts = {std::min(10, bombs), std::min(10, bombs), arcade, records};
    return profile;
}

// ---- JSON: only what a summary needs ----

std::string json_text(std::string_view text) {
    std::string out = "\"";
    for (const char c : text) {
        const auto code = static_cast<std::uint8_t>(c);
        if (c == '"' || c == '\\') (out += '\\') += c;
        else out += code < 0x20 || code > 0x7E ? '?' : c;  // the game writes only these
    }
    return out + '"';
}

/// Walks over a text that may hold anything. After an error `ok` is false and everything it returns is empty.
class Reader {
public:
    explicit Reader(std::string_view text) : text_(text) {}
    bool ok = true;

    bool take(char wanted) {
        while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\n' || text_[at_] == '\r' || text_[at_] == '\t')) ++at_;
        if (at_ >= text_.size() || text_[at_] != wanted) return false;
        ++at_;
        return true;
    }
    [[nodiscard]] bool next_is(char wanted) {
        const bool there = take(wanted);
        if (there) --at_;
        return there;
    }

    std::string string() {
        std::string out;
        if (!take('"')) return fail(), out;
        while (at_ < text_.size() && text_[at_] != '"') {
            char c = text_[at_++];
            if (c == '\\') {
                if (at_ >= text_.size()) break;
                c = text_[at_++];
                if (c == 'u') {
                    unsigned code = 0;
                    const std::string_view digits = text_.substr(at_, 4);
                    std::from_chars(digits.data(), digits.data() + digits.size(), code, 16);
                    at_ += digits.size();
                    c = code >= ' ' && code <= '~' ? static_cast<char>(code) : '?';
                }
            }
            out += c;
        }
        if (at_ >= text_.size()) return fail(), std::string();
        ++at_;
        return out;
    }

    /// Calls `member` with each name; it must consume the value.
    template <class F>
    void object(F member) {
        if (!take('{')) return fail();
        if (take('}')) return;
        do {
            const std::string name = string();
            if (!ok || !take(':')) return fail();
            member(name);
        } while (ok && take(','));
        if (!take('}')) fail();
    }
    template <class F>
    void array(F element) {
        if (!take('[')) return fail();
        if (take(']')) return;
        do element();
        while (ok && take(','));
        if (!take(']')) fail();
    }

    /// A number, true, false or null, as it is written.
    std::string_view plain() {
        (void)next_is(' ');  // goes past the spaces
        const std::size_t start = at_;
        while (at_ < text_.size() && std::string_view(",]} \n\r\t").find(text_[at_]) == std::string_view::npos) ++at_;
        if (at_ == start) fail();
        return text_.substr(start, at_ - start);
    }
    void skip(int depth = 0) {
        if (depth > 8) return fail();
        if (next_is('"')) (void)string();
        else if (next_is('{')) object([&](const std::string&) { skip(depth + 1); });
        else if (next_is('[')) array([&] { skip(depth + 1); });
        else (void)plain();
    }

private:
    void fail() { ok = false; }
    std::string_view text_;
    std::size_t at_ = 0;
};

std::int64_t parse_time(const std::string& text) {
    int year = 0;
    unsigned month = 0;
    unsigned day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    if (std::sscanf(text.c_str(), "%4d-%2u-%2uT%2d:%2d:%2d", &year, &month, &day, &hour, &minute, &second) != 6) return 0;
    const std::chrono::year_month_day date{std::chrono::year(year), std::chrono::month(month), std::chrono::day(day)};
    if (!date.ok()) return 0;
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::sys_days(date).time_since_epoch()).count() +
           ((hour * 60LL + minute) * 60 + second) * 1000;
}

std::string format_time(std::int64_t milliseconds) {
    using namespace std::chrono;
    const sys_seconds when{floor<seconds>(std::chrono::milliseconds(milliseconds))};
    const auto day = floor<days>(when);
    const year_month_day date{day};
    const hh_mm_ss time{when - day};
    std::array<char, 48> text{};
    std::snprintf(text.data(), text.size(), "%04d-%02u-%02uT%02d:%02d:%02dZ", static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
                  static_cast<unsigned>(date.day()), static_cast<int>(time.hours().count()), static_cast<int>(time.minutes().count()), static_cast<int>(time.seconds().count()));
    return text.data();
}

}  // namespace

std::array<std::uint8_t, 16> md5(std::span<const std::uint8_t> data) {
    constexpr std::array<std::array<int, 4>, 4> kShifts{{{7, 12, 17, 22}, {5, 9, 14, 20}, {4, 11, 16, 23}, {6, 10, 15, 21}}};
    std::vector<std::uint8_t> bytes(data.begin(), data.end());
    bytes.push_back(0x80);
    while (bytes.size() % 64 != 56) bytes.push_back(0);
    for (int i = 0; i < 8; ++i) bytes.push_back(static_cast<std::uint8_t>(static_cast<std::uint64_t>(data.size()) * 8 >> (8 * i)));
    std::array<std::uint32_t, 4> state{0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476};
    for (std::size_t block = 0; block < bytes.size(); block += 64) {
        auto [a, b, c, d] = state;
        for (std::uint32_t i = 0; i < 64; ++i) {
            const std::uint32_t round = i / 16;
            const std::uint32_t mix = round == 0 ? (b & c) | (~b & d) : round == 1 ? (d & b) | (~d & c) : round == 2 ? b ^ c ^ d : c ^ (b | ~d);
            const std::uint32_t place = (round == 0 ? i : round == 1 ? 5 * i + 1 : round == 2 ? 3 * i + 5 : 7 * i) % 16;
            const auto constant = static_cast<std::uint32_t>(std::floor(std::abs(std::sin(static_cast<double>(i + 1))) * 4294967296.0));
            const std::uint32_t sum = a + mix + constant + word(bytes, block + place * 4);
            a = d;
            d = c;
            c = b;
            b += std::rotl(sum, kShifts[round][i % 4]);
        }
        state = {state[0] + a, state[1] + b, state[2] + c, state[3] + d};
    }
    std::array<std::uint8_t, 16> out{};
    for (std::size_t i = 0; i < out.size(); ++i) out[i] = static_cast<std::uint8_t>(state[i / 4] >> (8 * (i % 4)));
    return out;
}

std::optional<SaveSummary> SaveSummary::read(std::span<const std::uint8_t> save, std::int64_t saved_at) {
    constexpr std::string_view kMark = "CORE";
    if (save.size() != kSize || !std::equal(kMark.begin(), kMark.end(), save.begin())) return std::nullopt;
    const auto sum = md5(save.subspan(kHeader));
    if (!std::equal(sum.begin(), sum.end(), save.begin() + kMark.size())) return std::nullopt;
    SaveSummary summary;
    summary.saved_at = saved_at;
    for (std::size_t i = 0; i < summary.profiles.size(); ++i) summary.profiles[i] = read_profile(save.subspan(kHeader + i * kProfile, kProfile));
    return summary;
}

std::string SaveSummary::json() const {
    std::string out = "{\"updatedAt\":" + json_text(format_time(saved_at)) + ",\"sha256\":" + json_text(sha256) + ",\"profiles\":[";
    for (std::size_t i = 0; i < profiles.size(); ++i) {
        if (i > 0) out += ',';
        if (!profiles[i]) {
            out += "null";
            continue;
        }
        out += "{\"name\":" + json_text(profiles[i]->name) + ",\"special\":" + (profiles[i]->special ? "true" : "false");
        for (std::size_t part = 0; part < kParts.size(); ++part) out += ',' + json_text(kParts[part].key) + ':' + std::to_string(profiles[i]->parts[part]);
        out += '}';
    }
    return out + "]}";
}

std::optional<SaveSummary> SaveSummary::from_json(std::string_view text) {
    SaveSummary summary;
    Reader reader(text);
    const auto read_part = [&](Profile& profile, const std::string& name) {
        for (std::size_t part = 0; part < kParts.size(); ++part) {
            if (name != kParts[part].key || reader.next_is('"') || reader.next_is('{') || reader.next_is('[')) continue;
            const std::string_view number = reader.plain();
            double value = 0;
            std::from_chars(number.data(), number.data() + number.size(), value);
            profile.parts[part] = static_cast<int>(std::clamp(value, 0.0, static_cast<double>(kParts[part].total)));
            return;
        }
        reader.skip();
    };
    reader.object([&](const std::string& name) {
        if (name == "updatedAt" && reader.next_is('"')) summary.saved_at = parse_time(reader.string());
        else if (name == "sha256" && reader.next_is('"')) summary.sha256 = reader.string();
        else if (name == "profiles" && reader.next_is('[')) {
            std::size_t place = 0;
            reader.array([&] {
                const std::size_t i = place++;
                if (i >= summary.profiles.size() || !reader.next_is('{')) return reader.skip();
                Profile profile;
                reader.object([&](const std::string& field) {
                    if (field == "name" && reader.next_is('"')) profile.name = reader.string().substr(0, kLongestName);
                    else if (field == "special" && reader.next_is('t')) profile.special = reader.plain() == "true";
                    else read_part(profile, field);
                });
                summary.profiles[i] = std::move(profile);
            });
        } else reader.skip();
    });
    if (!reader.ok) return std::nullopt;
    return summary;
}

std::vector<std::string> losses(const SaveSummary& before, const SaveSummary& after) {
    std::vector<std::string> lost;
    for (std::size_t i = 0; i < before.profiles.size(); ++i) {
        const auto& old = before.profiles[i];
        const auto& now = after.profiles[i];
        if (!old) continue;
        if (!now) {
            lost.push_back("profile " + old->name);
        } else if (old->name != now->name) {
            lost.push_back("profile " + old->name + " (it becomes " + now->name + ")");
        } else {
            for (std::size_t part = 0; part < SaveSummary::kParts.size(); ++part)
                if (const int less = old->parts[part] - now->parts[part]; less > 0)
                    lost.push_back(std::to_string(less) + ' ' + std::string(SaveSummary::kParts[part].key) + " of " + now->name);
        }
    }
    return lost;
}

}  // namespace bomb2k5
