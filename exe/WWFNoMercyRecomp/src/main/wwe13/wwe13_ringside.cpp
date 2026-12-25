// [wwe13crowd, the ringside fans, 2026-11-30] See wwe13_ringside.h. Each step is tools/wwe13/ringside.py's, in the same order
// with the same arithmetic (the developer twin; test/wwe13_ringside_test.cpp prints what this makes for it to compare).
#include "wwe13_ringside.h"

#include <array>
#include <cstdlib>
#include <cstring>

namespace wwe13_ringside {
namespace {

using Bytes = std::vector<uint8_t>;

// 80119928's tokenizer: each line's characters but spaces and tabs; ';' ends the line's text (the rest of the line a comment);
// a line is kept when it has a character. The game reads to a NUL (the file has none: the end of the data stands for it); a
// last line with no line end isn't kept (as the game's count of lines doesn't take it).
bool lines_of(const Bytes& t, std::vector<std::string>& out, std::string& why) {
    std::string cur;
    size_t i = 0;
    auto line_end = [&]() {
        while (i < t.size() && (t[i] == '\r' || t[i] == '\n')) i++;
        if (!cur.empty()) out.push_back(cur);
        cur.clear();
    };
    while (i < t.size()) {
        const uint8_t c = t[i++];
        if (c == 0) break;
        if (c == ' ' || c == '\t') continue;
        if (c == ';') {
            while (i < t.size() && t[i] != '\r' && t[i] != '\n') i++;
            line_end();
            continue;
        }
        if (c == '\r' || c == '\n') { line_end(); continue; }
        cur += char(c);
        if (cur.size() >= 0x80) { why = "a seat file line longer than WWE '13's 127 characters"; return false; }
    }
    if (out.size() > 0x500) { why = "a seat file of more than WWE '13's 1280 lines"; return false; }
    return true;
}

// Whether a character is an ASCII letter.
bool is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
// The row number of a seat letter: A-Z are 0-25, a-z are 26-51.
int row_of(char c) { return c < 'a' ? c - 'A' : c - 'a' + 26; }        // (80119BA4 / 80119E34: A-Z 0-25, a-z 26-51)

// sscanf's "%f": a number as the C library reads it, as a single (its value correctly rounded; the files' are whole numbers)
bool scan_float(const std::string& s, size_t& p, float& v) {
    const char* b = s.c_str() + p;
    char* e = nullptr;
    const double d = std::strtod(b, &e);
    if (e == b) return false;
    v = float(d);
    p += size_t(e - b);
    return true;
}
// Reads a decimal number from a string at a position and moves the position
// past it. Returns false if there is no number there.
bool scan_int(const std::string& s, size_t& p, int& v) {
    const char* b = s.c_str() + p;
    char* e = nullptr;
    const long d = std::strtol(b, &e, 10);
    if (e == b) return false;
    v = int(d);
    p += size_t(e - b);
    return true;
}

// 806CC880 -> 80797B40 -> 800167D8 (wwe13_crowd::facing): the member's word with the facing toward p in its top byte
uint32_t faced(const wwe13_crowd::Constants& k, const wwe13_crowd::Member& m, const double p[3], uint32_t low24) {
    const uint32_t v = wwe13_crowd::facing(k, m, p);
    return ((v << 19) & 0xFF000000u) | (low24 & 0x00FFFFFFu);
}

}  // namespace

// The text part of a stage that lists the ringside seats.
bool seat_file(const Bytes& bg, const std::string& stage, Bytes& text, std::string& why) {
    return wwe13_crowd::nested_part(bg, stage, 21100, text, why);
}

// Parses the ringside seat file: the rows (a letter and four numbers each),
// then the groups with their members, each member placed at seat x step +
// first along his row. A failed read of a row keeps the last row's values, as
// the game's own reading does.
bool parse(const Bytes& text, std::vector<Group>& groups, std::string& why) {
    std::vector<std::string> L;
    if (!lines_of(text, L, why)) return false;
    groups.assign(MAX_GROUP + 1, Group{});
    // the rows: from the first line starting '{' to the one starting '}' ("%c(%f,%f,%f,%f)": the outputs a failed scan leaves
    // keep the last row's, as the game's stack does)
    std::array<std::array<float, 4>, 52> rows{};
    size_t i = 0;
    while (i < L.size() && L[i][0] != '{') i++;
    i++;
    float f[4] = { 0, 0, 0, 0 };
    for (; i < L.size(); i++) {
        const std::string& s = L[i];
        if (s[0] == '}') break;
        const char c = s[0];
        size_t p = 1;
        if (p < s.size() && s[p] == '(') {
            p++;
            for (int k = 0; k < 4; k++) {
                if (!scan_float(s, p, f[k])) break;
                if (k < 3) { if (p < s.size() && s[p] == ',') p++; else break; }
            }
        }
        if (!is_letter(c)) continue;
        rows[size_t(row_of(c))] = { f[0], f[1], f[2], f[3] };
    }
    // the groups: "[g] n" then its members to the next '}'; a line starting '0' ends the file's reading
    for (; i < L.size(); i++) {
        const std::string& s = L[i];
        if (s[0] == '0') break;
        if (s[0] != '[') continue;
        size_t p = 1;
        int g = 0, n = 0;
        if (!scan_int(s, p, g) || p >= s.size() || s[p] != ']') continue;
        p++;
        if (!scan_int(s, p, n)) continue;
        if (g > MAX_GROUP || n > MAX_PER_ROW) continue;
        if (g < 0 || n < 0) { why = "a seat file group out of WWE '13's range"; return false; }
        Group& G = groups[size_t(g)];
        G = Group{};
        G.n = n;
        const int count = n * (g < 6 ? 3 : 2);                       // (80119C78)
        G.members.assign(size_t(count), wwe13_crowd::Member{ 0.0f, 0.0f, 0.0f, 0u });
        if (g < 6) G.signs.assign(size_t(count), 0xFF);
        int at = 0;
        for (i++; i < L.size(); i++) {
            const std::string& m = L[i];
            if (m[0] == '}') break;
            if (!is_letter(m[0]) || m.size() < 3 || m[1] < '0' || m[1] > '9' || m[2] < '0' || m[2] > '9') continue;
            if (at >= count) continue;
            const int seat = (m[1] - '0') * 10 + (m[2] - '0');
            const auto& r = rows[size_t(row_of(m[0]))];
            // the place: seat x step + first, each a fused multiply-add (the exact product and sum, rounded once)
            const float x = float(double(seat) * double(r[2]) + double(r[0]));
            const float z = float(double(seat) * double(r[3]) + double(r[1]));
            wwe13_crowd::Member& M = G.members[size_t(at)];
            if (m.size() > 3 && m[3] == '(') {
                if (m.size() > 4 && m[4] == 'b') {                  // a sign: "(bNN)" -- its number, the member in the draw
                    auto ch = [&m](size_t q) { return q < m.size() ? int(int8_t(m[q])) : 0; };     // (the line's NUL past its end)
                    if (g < 6) G.signs[size_t(at)] = uint8_t((ch(5) - '0') * 10 + ch(6) - '0');
                    M = { x, 0.0f, z, 0x3F800000u };
                } else {                                            // WWE '13's WiseAudience ("(c..)", "(w..)"): not the group's
                    M.y = EMPTY_Y;
                }
            } else {
                M = { x, 0.0f, z, 0x3F800000u };                    // (the word: the float 1, until the turn below)
            }
            at++;
        }
    }
    return true;
}

// Sets the ringside members up for a match: each is turned to face the centre
// of the ring and given his shade.
void setup(const wwe13_crowd::Constants& k, std::vector<Group>& groups) {
    const double centre[3] = { 0.0, 0.0, 0.0 };
    for (int g = 0; g < DRAWN && g < int(groups.size()); g++)
        for (wwe13_crowd::Member& m : groups[size_t(g)].members) {
            if (m.y == EMPTY_Y) continue;
            const uint32_t v = uint32_t(wwe13_crowd::shade(k, m)) & 0xFF;
            m.word = faced(k, m, centre, v | v << 8 | v << 16);     // (80104024 -> 80102648 -> 801024C4: v in each colour byte)
        }
}

// Turns the members of the first twelve groups to face a point; empty seats
// are skipped.
void turn(const wwe13_crowd::Constants& k, std::vector<Group>& groups, const double point[3]) {
    for (int g = 0; g < 12 && g < int(groups.size()); g++)
        for (wwe13_crowd::Member& m : groups[size_t(g)].members)
            if (m.y != EMPTY_Y) m.word = faced(k, m, point, m.word);
}

}  // namespace wwe13_ringside
