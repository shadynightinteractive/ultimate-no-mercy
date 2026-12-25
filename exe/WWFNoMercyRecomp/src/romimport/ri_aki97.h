// ri_aki97.h (worldtour, 2026-12-01): AKI's 1997 engine -- WCW vs. nWo: World Tour and Virtual Pro Wrestling 64, the same
// engine apart from addresses -- the parts its source games share. The C++ twin of tools\handlers\handlers\aki\roster97.py.
//
// The roster is static data of the main segment (ROM 0x1000 -> RAM 0x80000400, up to the file data): a table of groups, 16
// bytes each (a pointer to a list of record pointers, the list's count, then the group's teams: not read here). A record is
// 24 bytes: u16 number, u8 group, u8 row, u8 code, u8 class, u16 word, then pointers to his name (with the select screen's
// marks), profile, height and weight texts. A man listed in more than one group is read once, where a group first lists him.
#pragma once
#include "ri_roms.h"
#include <string>
#include <vector>

namespace ri {

// One roster record: the 24-byte entry's numbers and the four texts its pointers name.
struct Aki97Record {
    int number, group, row, code, cls, word;
    Bytes name, profile, height, weight;          // the texts as the ROM has them (World Tour latin-1, VPW64 EUC-JP)
};

// The games this layer knows ("worldtour", "vpw64"): false for another.
bool aki97_game(const std::string& game);
// Every record, in the order the game's groups first list them (Error if a pointer leaves the main segment).
std::vector<Aki97Record> aki97_roster(const Bytes& rom, const std::string& game);
// roster97.py lines(): one line a record, tab-separated -- the numbers in decimal, the texts in hex.
std::string aki97_roster_lines(const std::vector<Aki97Record>& recs);

}  // namespace ri
