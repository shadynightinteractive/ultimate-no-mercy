#pragma once
// native_qa_cli.h -- Native C++ command-line QA & scenario launcher flags parsed in main.cpp.
// Pure process-local overrides: never persisted into user settings or saves.
#include <string>

namespace native {

struct QaCliConfig {
    bool fast = false;            // --fast (sets WCW_SPEED=8, WCW_SPEED_MENUS=4 unless --speed given)
    int speed = 0;                // --speed=N (1..16)
    bool headless = false;        // --headless / --hidden (sets WCW_OUTPUT=none)
    int quit_after = 0;           // --quit-after=N (seconds)
    bool cpu_all = false;         // --cpu (hand player slots to CPU in launched scenario)
    std::string scenario;         // "singles", "tag", "triple", "handicap", "cage", "hardcore", "ladder",
                                  // "ironman", "guest_ref", "lumberjack", "survivor", "rumble", "kotr", "ppv",
                                  // "championship", "survival", "career", "caw", "options", "roster_groups", "arcade"
    std::string arena;            // --arena=<index|name_substr> (process-local arena override for QA runs)
    std::string caw_spec;         // --qa-caw=upper_body:20,ring_attire:20 (enables automated 3D CAW sweep)
    std::string qa_out;           // --qa-out=<dir> (output directory for --qa-caw screenshots & manifest)
    std::string hiac_qa;          // --hiac-qa=climb|autoclimb|roof|ring (process-local HIAC climb/roof QA sandbox)
    bool view_front = true;       // --qa-views=front,back
    bool view_back = true;
};

inline QaCliConfig& qa_cli() {
    static QaCliConfig cfg;
    return cfg;
}

}  // namespace native
