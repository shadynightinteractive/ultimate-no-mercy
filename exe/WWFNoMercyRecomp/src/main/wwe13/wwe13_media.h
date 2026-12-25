// [wwe13 2026-11-28] Titantron videos and entrance themes from the player's own WWE '13 (Wii) disc, for the built-in
// wrestlers WWE '13 also has (decided 2026-11-28: milestone 1 of the wwe13 branch; docs/WWE13.md).
//
// What ships is only the recipe, assets\wwe13\media.json (tools/wwe13/media_recipe.py): for each of our built-in wrestlers,
// the disc's Titantron video to copy (movies/titantron/NNN.bik: its path, size and SHA-1) and the Wwise sound to make his
// theme from (its media ID in sound/Music.pck, size and SHA-1). Everything else is made here, on the player's PC:
//  - titantron.bik: the disc's file, byte for byte (Bink 1, 224 x 192, silent; the game's FFmpeg plays it, drawn to fill the
//    screen as every Titantron video is);
//  - theme.ogg: the disc's music (Wwise Vorbis, stereo, 28 kHz) decoded (packbuild's wwise_decode, vgmstream's Wwise code)
//    and encoded again as plain Ogg Vorbis (libvorbis, quality 5 by default), which the media player plays.
// Each goes into the wwe13\ folder inside the wrestler's own folder (wrestlers\...	he_rock\wwe13	itantron.bik and theme.ogg).
// They are options there, never used by the game on its own (decided 2026-11-30: WWE '13's media don't always fit the
// wrestler's era): the media player reads a wrestler folder's top level only (arcade_media.cpp names_in), so a file in
// wwe13\ plays only once the player moves or copies it up into the folder. A file already in wwe13\ is never replaced: a
// wwe13\ folder with a theme.*, titantron.* or video.* the game didn't make is left as it is.
//
// This file is the work alone (no game state), so the test tool (test/wwe13_media_test.cpp) runs it as the game does;
// arcade_wwe13_media.cpp decides when (a start that finds the disc: each wrestler of the recipe once, by its entry's hash) and writes
// the record and the report.
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace wwe13_media {

// The recipe: for each built-in wrestler, which video file and which theme of the disc are his, each with its
// size and SHA-1.
struct Recipe {
    struct Video { std::string file; uint64_t bytes = 0; std::string sha1; };
    struct Theme { std::string event; uint32_t media = 0; uint64_t bytes = 0; std::string sha1; };
    struct Man {
        std::string builtin;            // our built-in wrestler's frozen string ID ("the_rock")
        std::optional<Video> video;
        std::optional<Theme> theme;
        std::string note;
    };
    std::vector<std::string> game_ids;  // the discs it was made from ("S3XE78")
    float quality = 0.5f;               // libvorbis's VBR quality for the themes (0.5 = "quality 5")
    std::vector<Man> men;
};
// Reads the recipe file. False, and why, if it can't.
bool load_recipe(const std::filesystem::path& file, Recipe& r, std::string& why);

// The player's WWE '13: a disc image (RVZ / WIA; a plain .iso / .wbfs with the player's own Wii key file beside it, as the
// commentary builder reads it) or a folder of the disc's files. One per thread.
class Source {
public:
    static std::unique_ptr<Source> open(const std::filesystem::path& where, std::string& why);
    virtual ~Source() = default;
    virtual std::string game_id() const = 0;                       // "" for a folder
    virtual bool has(const std::string& disc_path) const = 0;
    virtual bool size_of(const std::string& disc_path, uint64_t& bytes) const = 0;
    // a whole file of the disc, by its path ("movies/titantron/344.bik")
    bool read(const std::string& disc_path, std::vector<uint8_t>& out, std::string& why);
    virtual bool read_at(const std::string& disc_path, uint64_t at, uint8_t* dst, size_t n, std::string& why) = 0;
    // a streamed sound of sound/Music.pck, by its Wwise media ID (the package's stream table: never a sound bank's
    // shortened copy of its start)
    bool music(uint32_t media, std::vector<uint8_t>& out, std::string& why);
    // a streamed sound of any Wwise .pck on the disc (e.g. "sound/Music.pck" or "sound/R2WM.pck")
    bool pck_stream(const std::string& pck_path, uint32_t media, std::vector<uint8_t>& out, std::string& why);

private:
    struct Stream { uint64_t offset, size; };
    std::map<std::string, std::map<uint32_t, Stream>> pck_streams_;
};

// How many of the recipe's files this source has (to tell WWE '13 from another disc).
size_t recipe_files_found(const Recipe& r, const Source& s, size_t& needed);

// The folder's own theme / video file, if it has one (theme.*, titantron.*, video.* -- any extension, any case): its name.
std::string own_media(const std::filesystem::path& folder);

// [wwe13 2026-11-30] The folder inside a wrestler's folder that holds what this makes: "wwe13". Game-made, never read as media
// (the media player reads a wrestler folder's top level only); the importer's folder digests leave it out (ri_place.cpp).
extern const char* const OPTIONS_DIR;
std::filesystem::path options_dir(const std::filesystem::path& wrestler_folder);

// One wrestler's outcome, for the report.
struct Outcome {
    std::string builtin;
    std::filesystem::path folder;     // his wwe13\ folder (options_dir of his own); empty: he has no folder in this game
    std::string video, theme;         // "placed", "", or why not
    bool kept = false;                // his wwe13\ folder already had a theme or video the game didn't make: left alone
};
// The whole run's result: every man's outcome, and the counts.
struct Report {
    std::vector<Outcome> men;         // in the recipe's order
    int videos = 0, themes = 0, kept = 0, no_folder = 0, failed = 0;
    std::vector<std::string> notes;
};

// The work. folders: each built-in's own folder (the one whose media the game plays for him), by his string ID; the files
// go into its wwe13\ folder (made when a file is written; never left empty).
// threads >= 1 (each opens the disc for itself); thread_start runs first on each worker (the game: low priority).
void place(const std::filesystem::path& disc, const Recipe& r, const std::map<std::string, std::filesystem::path>& folders,
           Report& rep, int threads, void (*thread_start)() = nullptr);

// Interleaved float samples -> an Ogg Vorbis file (libvorbis VBR at `quality`, libogg's pages). Empty on failure.
std::vector<uint8_t> encode_ogg(const float* x, size_t frames, int channels, int rate, float quality);

// Extracts a streamed Wwise Vorbis .wem from any .pck on the WWE '13 disc and encodes it as stereo Ogg Vorbis.
bool decode_pck_wem_to_ogg(Source& s, const std::string& pck_path, uint32_t media_id,
                           std::vector<uint8_t>& out_ogg, float quality, std::string& why);

}  // namespace wwe13_media
