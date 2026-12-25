// arcade_host.h: what the host program tells the rest of the port -- where its folders are, the main volume, the
// settings load, a message box, how a path is shown, and whether a test run keeps its picture and sound hidden.
#pragma once
#include <filesystem>
#include <string>
namespace arcade {
    std::filesystem::path program_folder();     // beside the exe: the game's own files
    std::filesystem::path app_folder();         // settings and saves: beside the exe with portable.txt, else %LOCALAPPDATA%\\UltimateNoMercy
    int main_volume();                          // 0-100
    void load_settings();                       // what the operator menu hasn't set yet: general.json, sound.json
    // A message the player must see, in a box.
    void message_box(const char* text);
    // [privacy 2026-11-13] A path as the log, the crash reports and the messages show it: relative to the game's folder
    // ("content\hd.bin"), or to the settings folder ("settings\crash_reports\..."), never the folders above them -- the
    // player's user name and the PC's own folders stay out of what the game writes. Anything else shows its name alone.
    std::string shown(const std::filesystem::path& p);
    // [qaquiet 2026-12-01] A test run's presentation (WCW_OUTPUT=none: qa.ps1 sets it for every scripted run, never for a
    // recording or a run that keeps the PC's pads -- the same runs WCW_INPUT=script is for). The game draws every picture and
    // makes and mixes every sound exactly as ever, but none of it reaches a person: its windows are made hidden and never
    // shown (the picture is drawn into the hidden window, and the tests' shots are taken by the game from what it drew), and
    // the sound device is given silence of the same length (it plays and drains at its own pace as ever, so the game's sound
    // pacing -- the device's queue -- is unchanged). Players never set it: a window and sound, as always.
    bool output_hidden();
}
