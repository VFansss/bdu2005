#include "options_menu.hpp"

#include <algorithm>
#include <bit>

namespace bdu2005 {
namespace {

using psprecomp::GuestMemory;

constexpr std::uint32_t kRight = 0x20, kLeft = 0x80, kCross = 0x4000;

// ULUS-10016. Names are hashes, and an entry shows the text whose hash it holds.
constexpr std::uint32_t kOptionsMenu = 0x298DBD30;  // "options_menu"
constexpr std::uint32_t kAudio = 0x2BDFF636;        // "audio", the entry AUDIO
constexpr std::uint32_t kScores = 0x509F2961;       // "profile", the entry HIGH SCORES
constexpr std::uint32_t kLine = 0x41CED130;         // "line19", the line that points at the entries
constexpr std::uint32_t kLineTop = 0x41CED12F;      // "line18"
constexpr std::uint32_t kOurs = 0xBD020050;         // ours: one name per row

// The menu object lives in the game's heap for as long as the menus do.
constexpr std::uint32_t kMenuClass = 0x089864D0;
constexpr std::uint32_t kClassAt = 0x20, kDataAt = 0x24;
constexpr std::uint32_t kHeapStart = 0x08C00000, kHeapEnd = 0x08F00000, kScanStep = 0x10000;

// The data of the open menu. Its name comes first.
constexpr std::uint32_t kEntries = 0x8, kEntrySize = 0x1B8, kEntryLimit = 0x28;
constexpr std::uint32_t kList = 0x7C64, kListCount = 0x7D20, kEntryCount = 0x7D24, kSelected = 0x7D3C;

// An entry. Each value that moves is: from, to, progress, speed, moving.
constexpr std::uint32_t kName = 0x8, kX = 0x10, kY = 0x24, kVisibility = 0xC4, kText = 0x13C, kUp = 0x168, kDown = 0x16C;

// The game searches five tables of texts and fills only the first: the last one is ours.
// A table: mark, count, (hash, offset) in order of hash, texts.
constexpr std::uint32_t kTableNames = 0x089DF438, kTables = 0x08982E74, kOurTable = 4 * 4;
constexpr std::uint32_t kTableMark = 0x10000001;
constexpr std::uint32_t kTextSize = 48;
constexpr std::uint32_t kOurTexts = kOptionsMemory + 8 + 8 * OptionsMenu::kMaxRows;
static_assert(kOurTexts + kTextSize * OptionsMenu::kMaxRows <= kOptionsMemory + kOptionsMemorySize);

// In screen heights from the centre. The list moves up and left to make room for our rows.
constexpr float kLineHeight = 0.0432f, kMoveX = -0.10f, kMoveY = -0.11f;

std::uint32_t entry(const GuestMemory& m, std::uint32_t data, std::uint32_t index) { return m.load32(data + kList + index * 4); }

bool in_ram(std::uint32_t address) { return address >= 0x08800000 && address < 0x09FF0000 && address % 4 == 0; }

/// The entry with this name, or 0.
std::uint32_t find(const GuestMemory& m, std::uint32_t data, std::uint32_t name) {
    const std::uint32_t count = std::min(m.load32(data + kListCount), kEntryLimit);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t at = entry(m, data, i);
        if (in_ram(at) && m.load32(at + kName) == name) return at;
    }
    return 0;
}

/// Moves an entry from where another one is.
void place(GuestMemory& m, std::uint32_t at, std::uint32_t field, std::uint32_t from, float by) {
    const auto value = std::bit_cast<std::uint32_t>(std::bit_cast<float>(m.load32(from + field + 4)) + by);
    m.store32(at + field, value);
    m.store32(at + field + 4, value);
}

void move(GuestMemory& m, std::uint32_t at) {
    if (at == 0) return;
    place(m, at, kX, at, kMoveX);
    place(m, at, kY, at, kMoveY);
}

/// Adds a copy of an entry at the end of the list.
std::uint32_t add(GuestMemory& m, std::uint32_t data, std::uint32_t model, std::uint32_t name) {
    const std::uint32_t count = m.load32(data + kEntryCount), listed = m.load32(data + kListCount);
    const std::uint32_t at = data + kEntries + count * kEntrySize;
    for (std::uint32_t i = 0; i < kEntrySize; i += 4) m.store32(at + i, m.load32(model + i));
    m.store32(at + kName, name);
    m.store32(at + kText, name);
    m.store32(data + kList + listed * 4, at);
    m.store32(data + kEntryCount, count + 1);
    m.store32(data + kListCount, listed + 1);
    return at;
}

}  // namespace

bool OptionsMenu::find_menu(const GuestMemory& memory) {
    if (menu_ != 0 && memory.load32(menu_ + kClassAt) == kMenuClass) return true;
    menu_ = 0;
    // A slice per frame: the whole heap would take too long.
    if (scan_ < kHeapStart || scan_ >= kHeapEnd) scan_ = kHeapStart;
    for (const std::uint32_t end = scan_ + kScanStep; scan_ < end; scan_ += 4)
        if (memory.load32(scan_) == kMenuClass && in_ram(memory.load32(scan_ + kDataAt - kClassAt))) menu_ = scan_ - kClassAt;
    return menu_ != 0;
}

void OptionsMenu::write_texts(GuestMemory& memory, const std::vector<Row>& rows) {
    for (std::uint32_t i = 0; i < kMaxRows; ++i) {
        const std::string text = i < rows.size() ? rows[i].text : "";
        if (text == written_[i]) continue;
        written_[i] = text;
        for (std::uint32_t c = 0; c < kTextSize; ++c)
            memory.store8(kOurTexts + i * kTextSize + c, c < text.size() && c + 1 < kTextSize ? static_cast<std::uint8_t>(text[c]) : 0);
    }
    if (memory.load32(kTables + kOurTable) != 0) return;
    memory.store32(kOptionsMemory, kTableMark);
    memory.store32(kOptionsMemory + 4, kMaxRows);
    for (std::uint32_t i = 0; i < kMaxRows; ++i) {
        memory.store32(kOptionsMemory + 8 + i * 8, kOurs + i);
        memory.store32(kOptionsMemory + 12 + i * 8, i * kTextSize);
    }
    memory.store32(kTables + kOurTable, kOptionsMemory);
    memory.store32(kTableNames + kOurTable, kOurs);
}

std::optional<OptionsMenu::Change> OptionsMenu::update(GuestMemory& memory, std::uint32_t& buttons, const std::vector<Row>& rows) {
    const std::uint32_t held = buttons, pressed = buttons & ~before_;
    before_ = buttons;
    ignored_ &= held;
    buttons &= ~ignored_;

    const bool found = find_menu(memory);
    const std::uint32_t data = found ? memory.load32(menu_ + kDataAt) : 0;
    const std::uint32_t scores = in_ram(data) && memory.load32(data) == kOptionsMenu ? find(memory, data, kScores) : 0;
    const std::uint32_t audio = scores != 0 ? find(memory, data, kAudio) : 0;
    if (audio == 0) return std::nullopt;  // another menu, or a bomb

    const auto shown = static_cast<std::uint32_t>(std::min(rows.size(), kMaxRows));
    if (find(memory, data, kOurs) == 0) {
        // The game fills the list in one go and then selects an entry: before that it is not ready.
        if (memory.load32(data + kSelected) >= memory.load32(data + kListCount) || memory.load32(data + kEntryCount) + shown > kEntryLimit)
            return std::nullopt;
        std::uint32_t above = scores;
        for (std::uint32_t i = 0; i < shown; ++i) {
            const std::uint32_t row = add(memory, data, scores, kOurs + i);
            place(memory, row, kX, scores, rows[i].selectable ? 0 : kLineHeight);
            place(memory, row, kY, scores, static_cast<float>(i + 1) * kLineHeight);
            memory.store32(row + kDown, 0);
            if (!rows[i].selectable) continue;
            memory.store32(row + kUp, memory.load32(above + kName));
            memory.store32(above + kDown, kOurs + i);
            above = row;
        }
        for (const std::uint32_t name : {kAudio, kScores, kLine, kLineTop}) move(memory, find(memory, data, name));
        for (std::uint32_t i = 0; i < shown; ++i) move(memory, find(memory, data, kOurs + i));
    }
    write_texts(memory, rows);

    const std::uint32_t selected = memory.load32(data + kSelected);
    const std::uint32_t row = selected < kEntryLimit ? memory.load32(entry(memory, data, selected) + kName) - kOurs : shown;
    std::optional<Change> change;
    if (row < shown) {
        if ((pressed & (kCross | kLeft | kRight)) != 0) change = Change{row, (pressed & kLeft) != 0 ? -1 : 1};
        ignored_ |= held & (kCross | kLeft | kRight);
        buttons &= ~ignored_;
    }

    // The game fades its own entries when it enters or leaves the menu: ours follow HIGH SCORES.
    for (std::uint32_t i = 0; i < shown; ++i) {
        const std::uint32_t ours = find(memory, data, kOurs + i);
        if (ours == 0) continue;
        for (std::uint32_t at = kVisibility; at < kVisibility + 5 * 4; at += 4) memory.store32(ours + at, memory.load32(scores + at));
    }
    return change;
}

}  // namespace bdu2005
