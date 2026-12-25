THE WRESTLERS FOLDER

Every Superstar in the game has a folder in here, each with a wrestler.json in it: the game's own, the ones from your
other games, and any you add. The game's first start makes them from the ROMs in the roms folder, and it does so again
for a ROM you add later:

  wrestlers\No Mercy\                   WWF No Mercy's 64 Superstars (The Rock, Steve Austin ... Jim Ross)
  wrestlers\Revenge\                    WCW/nWo Revenge's: its built-in Superstars (Bret Hart, Hollywood Hogan, Sting,
                                        Goldberg ...) and the rest of its roster
  wrestlers\WrestleMania 2000\          WWF WrestleMania 2000's: Jeff Jarrett, The Blue Meanie and the rest of its roster
  wrestlers\Other\No Mercy Plus\        No Mercy Plus V3's (Big Show, the 1999 Undertaker, Droz, Mideon ...)
  (an older install keeps its folders where they are)

That is only the starting layout. A wrestler can be right in here, or inside folders of your own, as deep as you like:
wrestlers\WCW\nWo\sting, wrestlers\Favourites\... Those other folders are only your own way of sorting them: move and
rename them whenever you like, it changes nothing -- the game knows each wrestler by his ID, never by where his folder
is. (A folder whose name starts with an underscore is skipped, with everything in it.)

The first start never writes over a folder that is there, and never makes one twice: a wrestler who has a folder
anywhere in here keeps it as it is. content\import_report.txt says what was made, and anything it had to rename.

IMPORTING AGAIN: content\reimport.txt

Put an empty file named reimport.txt in the content folder and the next start imports your games' wrestlers again (the
file is taken away when it's done). It never makes a second one of anybody:
  - a wrestler's folder that is still exactly as the game wrote it is written again IN PLACE: the same folder, the same
    ID, wherever you moved it to (his wrestler.override.json, your changes, stays as it is);
  - a folder you changed in any way -- a file edited, added or taken out -- is left exactly as it is, and no new one is
    made for him (import_report.txt names each);
  - a folder you made yourself is never touched;
  - a wrestler whose folder you deleted is made again, a built-in Superstar's too (below).
The game knows its own folders because it keeps a note of what it wrote into each (content\firstrun.json).

THEMES AND TITANTRON VIDEOS

Put a music file or a video in any wrestler's folder -- a No Mercy Superstar's, a Revenge one's, anyone's -- and he
enters to it:
  theme.mp3       his entrance theme (theme.ogg, theme.flac and theme.wav work too)
  titantron.mp4   his Titantron video, on the big screen during his entrance (other common kinds work too: .webm, .mkv,
                  .wmv ...; video.mp4 works as well). The video's own sound plays when there is no theme file.
The file's name is what counts: theme.<anything> and titantron.<anything> (or video.<anything>); a file with another
name is not used. They play as they are -- nothing to convert -- and win over the game's own song and video for him
(and over the theme.bin / video.bin some imported wrestlers have). Take the file out and his own theme is back.
If one doesn't play, the game's log says why: lines starting [media] name each file looked at ("theme.mp3 is his
theme", or "... not used:" and the reason) the first time he makes his entrance.

THE GAME'S OWN SUPERSTARS

The game's built-in Superstars -- No Mercy's 64, and the built-in ones from Revenge, WrestleMania 2000 and No Mercy Plus --
each have a folder whose wrestler.json says "builtin" (which Superstar he is: his ID):
  {"id": "bret_hart", "builtin": "bret_hart", "source": {"game": "WCW/nWo Revenge"}, "about": "..."}
That folder IS him. Everything it doesn't give is the game's own data, so as it is he plays exactly as before. Whatever
you put in it goes over his built-in data -- for every built-in Superstar alike, No Mercy's, the Revenge ports, No Mercy
Plus's, WrestleMania 2000's, Big Show and Chris Benoit:
  - theme.mp3 and titantron.mp4 (above), "class" (below), and a wrestler.override.json (below);
  - his record: "name", "short_name", "nick", "height", "weight", "music", "video" (as for an added wrestler, below), and
    "per_variant" -- a list of four, one for each of his variants, with any of those that one variant has otherwise;
  - his looks: "looks", his four variants as numbers (as for an added wrestler, below; a No Mercy man's are kept to what
    the game's own looks can hold, and the log says when one is cut);
  - his moves: "moveset" (packed, as below), or a moves.json -- his moveset as a plain list of slots, any move in any slot
    (the importers write one for each wrestler they bring in: copy one to start). A Create-a-Wrestler edit of a No Mercy
    man's moves still plays as edited;
  - photo.bin, his select photo (photo_c1.bin .. photo_c3.bin for a variant with a photo of its own).
Leave a field out and that field is the game's own again. The log's [wrestlers] lines say what each folder gave ("the
built-in ... himself, loaded from his folder: record looks moves.json ...").

DELETING OR HIDING A SUPERSTAR

Delete a built-in Superstar's folder -- or the whole collection folder he is in, or the wrestlers folder itself -- and he
is REMOVED from the game: no box on the Superstar Select, never drawn at
random or in a Royal Rumble, and wherever something still asks for him -- Story Mode, a custom story, an exhibition
preset, a demo -- the man after him on his select page stands in (Triple H for The Rock). A title he holds is vacated at
once: it has no champion until someone wins it, and the save is written so. If he heads a family (below), the family
stays where his box was, headed by the next of it; folders nested in his go with him, being inside it. Other men's
run-ins and partners leave him out while he is away. A wrestler who can't be found can't be found, whatever else was
deleted: the game keeps a note of every built-in Superstar's folder it wrote (content\firstrun.json), and one with no
folder anywhere in wrestlers\ is removed -- with all his collection, if that is what went. Moving a folder removes no one:
the game finds a folder anywhere in here, by his ID. (The stock_roster.json in each collection lists its built-in men too;
a list of your own removes those it names in the same way.) Only the games you have count: without No Mercy Plus V3 in the
roms folder its men aren't in the game at all, deleted or not.

To take a wrestler off WITHOUT deleting anything, hide him instead: "hidden" in a families.json (below). He has no box
and is never drawn, nothing is deleted, and taking the line out brings him back exactly as he was. That is the safe way.

To bring a deleted Superstar back: put his folder back (from the Recycle Bin), or put a file named reimport.txt in the
content folder (the next start writes every missing built-in Superstar's folder again, IMPORTING AGAIN above), or make a
folder with a wrestler.json that says {"builtin": "the_rock"} (his ID: the game's stories\_roster.json lists them all,
the lines starting @ID:). He is on the roster again as he was -- but a title he lost while away stays lost. The game's log says what it did about each
removed man (lines starting [removal]). Deleting the folder of a wrestler who isn't built in (one imported from another
game, or one you added) just takes him out, like any folder.

ADDING A WRESTLER

  1. Copy the _example folder and rename the copy. Copying any wrestler's folder works too, even to have two of him
     exactly alike: both are on the Superstar Select. (A copy of a built-in Superstar's folder is a wrestler of his own,
     a copy of him.)
  2. Edit wrestler.json:
       "based_on"    The wrestler he starts as a copy of: looks, moves, music and size. His string ID ("steve_austin",
                     or another folder's), or his number ("0x0002"). The game's stories\_roster.json has them all
                     (the IDs are the lines starting @ID:). A name ("STEVE AUSTIN") still works in older folders, but
                     names on screen can change: use the ID.
       "id"          Optional. His ID is his folder's name in small letters ("Rock On Austin" -> rock_on_austin). Give
                     one here ("id": "stone_cold_99") to keep it whatever the folder is called. Older folders have a
                     number here, like "0x0340": he keeps it while no one else has it.
       "name"        His full name, up to 20 characters.
       "short_name"  His name in the match's bars, up to 10.
       "nick"        A nickname, up to 16. null ("nick": null) for none at all; left out, he keeps the copy's.
       "height"      Inches over 5'0".
       "weight"      Pounds, less 100.
       "music"       A music slot number.
       "video"       A Titantron video number (0: none).
     Only based_on is needed. Leave out anything you want kept from the copy.
     Two more that the importers write, not usually typed by hand:
       "looks"       His four variants' looks as numbers: four lists of the 38 fields the game keeps a variant's
                     looks in (body, face, hair, attire, colours ... and the photo), in the game's order.
                     Any two wrestlers may have the same.
       "moveset"     His moveset, packed as the game keeps it (216 bytes of hex).
  3. Put a theme.mp3 and a titantron.mp4 in his folder if you like (above).
  4. Start the game. He's on a MORE page of the Superstar Select, unless select_pages.json puts him somewhere else.
     Stories and select_pages.json name him by his ID ("rock_on_austin"), or by his name or short name in capitals.

Two with the same ID (a copied folder, or two that set the same "id") are both on the roster: the second, in folder
order, gets ~2 after his ID (rock_on_austin~2), the next ~3, and the game's log says so in a line with ID CLASH. Set an
"id" in one of them to choose his ID yourself. The log's [wrestlers] lines show every wrestler's ID and number.

If he doesn't appear, the game's log says why: look for lines starting [wrestlers].

FAMILIES: ONE BOX, MANY VARIANTS

A box on the Superstar Select can hold a FAMILY: an ordered list of VARIANTS, each one wrestler's variant 1-4. The Type
arrows (C-left / C-right) step through them in order, and each plays as his own wrestler -- his model, name, moves, music
and Titantron. Any number of variants, in any order, mixed as you like. Two ways, and neither changes a wrestler's folder:

  1. families.json, here in the wrestlers folder (or in any collection folder of yours):
       {"families": [
         {"id": "chris_jericho", "variants": [
           {"wrestler": "chris_jericho", "variant": 1}, {"wrestler": "chris_jericho", "variant": 2},
           {"wrestler": "chris_jericho_wm2000", "variant": 1}, {"wrestler": "0x0371", "variant": 1}]}],
        "hidden": [{"wrestler": "kane"}, {"wrestler": "undertaker", "variant": 2}]}
     "wrestler" is his ID (or his number), "variant" which of his four. The box is the FIRST variant's wrestler's, where
     his box is; the others' own boxes are off the pages -- but a variant the family doesn't name is never lost: the
     first wrestler's others go at the family's end, another's keep a box of his own ("unlisted": "off" on a family
     leaves them out). A wrestler is in one family. With no families.json anywhere
     the game has the families it always had (The Undertaker + Undertaker 1999, Big Show + The Giant, the Revenge
     wrestlers' second looks); once a families.json has a "families" list, the files are all there is -- so put those
     two in your file too (undertaker's variants 1-4 then undertaker_1999's 1-4; big_show's 1-4 then the_giant's 1-4).
  2. Nesting: move a wrestler's folder INSIDE another wrestler's folder (wrestlers\No Mercy\chris_jericho\
     revenge_jericho\). He joins that wrestler's family, after his four variants (nested folders in name order). A
     families.json that names him puts him where it says instead.

HIDDEN: "hidden" in a families.json takes a wrestler (or one variant of his) off the select and out of every random draw
(Random, the Royal Rumble's field), deleting nothing: whatever names him -- a title he holds, a story, a preset, your
save -- keeps him, and taking the line out brings him back exactly as he was. A hidden family head: the next variant
heads the box.

MERGE SAME WRESTLERS (the settings menu, F2: GAME SETTINGS; off to start with; it counts from the next start-up): the game puts the same
wrestler from each game in one box by itself -- No Mercy's own four variants first, then WrestleMania 2000's, then
Revenge's, then the rest -- exactly as the roster editor's "Consolidate automatically" would, with the editor's own
known-identity list (data\aliases.json beside the game: the FULL name, or a known identity such as PRINCE ALBERT =
ALBERT; never a nickname, and never one person's different characters such as MANKIND / CACTUS JACK). Nothing is
written and no folder changes: a family families.json makes stays (the others added at its end), a hidden wrestler
stays hidden. The log's "[families] auto-merge" lines say who joined whom.

The game's log says what it made of it all: lines starting [families].

WHAT HE IS: "class"

"class" in a wrestler.json says what he is on the roster: "wrestler", "woman", "valet", "manager", "announcer",
"referee", "official" or "authority" (an owner who wrestles, as Mr. McMahon). The random pools -- the Royal Rumble's
draw with NO WOMEN / ANNOUNCERS on (the settings menu, F2), a Lumberjack match's lumberjacks -- take only a wrestler or an authority; whom
you pick yourself is never checked. The importers write it from each game's own data ("class_from" says which). A
wrestler.json without it: as before (No Mercy's women's pages, Earl Hebner and Jim Ross are left out by their numbers).
To change one: {"class": "wrestler"} in his wrestler.override.json.

HIS VOICE IN STORIES: "voice"

"voice" in a wrestler.json (or his wrestler.override.json) gives him his words in custom stories -- anyone's folder, a
built-in Superstar's too:
  "voice": {"nickname": "The Rattlesnake", "finisher": "the Stunner", "insult": "punk",
            "catchphrases": ["Gimme a hell yeah!", "Don't trust anybody!"], "signoff": "That's the bottom line,\ncause I said so!"}
A story's voice tokens ({rival.nickname}, {player.catchphrase} ...) print them, and the AI story prompt the game writes
(stories\AI_STORY_PROMPT.md, stories\README.md) lists them on his line, so the AI writes his lines in his cadence. Each
field you give wins over the game's own for him (stories\_voices.json, which has the built-in Superstars'); one you leave
out stays the game's, and a wrestler with none at all has the defaults ("the competitor" ...), his line in the prompt just
his name and nickname. Every one is plain text (no accents), at most: nickname 20 characters, finisher 24 (with "the"),
insult 16, each catchphrase 40 (up to 15 of them: a story picks one), signoff two lines of 40 (\n between them). One that
doesn't fit is left out, and the log says so (a line starting [wrestlers] ... "voice").

RIVALS: rivals.json

Who is whose rival, besides No Mercy's own (each moveset's Rival 1-3): rivals.json here in the wrestlers folder (yours:
nothing ever writes it) and/or in any collection folder. The importers put one in each collection they make: Revenge's
men's real feuds of 1997-98, WrestleMania 2000's own Rival 1-3 (each game's men only). Never written over.
  {"rivals": [["goldberg", "hollywood_hogan"], {"pair": ["raven", "saturn"], "why": "Fall Brawl 1998"}],
   "not_rivals": [["the_rock", "triple_h"]]}
A wrestler is his ID (or his number); in a collection's file a name is first that collection's own folder. "not_rivals"
takes a pair out, the game's own too. A Lumberjack match's lumberjacks brawl only with their rivals. The log's lines
starting [rivals] say what was read.

YOUR CHANGES: wrestler.override.json

A wrestler.json you edit is yours: importing again leaves that whole folder as it is (IMPORTING AGAIN, above) -- which
also means it never gets what a newer import would bring. To change a wrestler and still have his folder refreshed by an
import, put your changes in a file of your own beside it, wrestler.override.json -- only what you change:
  {"name": "THE LADY", "nick": null, "height": 8, "body": {"nm_size": 70}}
The game lays it over his wrestler.json each time it reads him (a JSON Merge Patch, RFC 7386):
  O1  an object goes into the object at the same place, key by key: {"body": {"nm_size": 70}} changes only nm_size;
  O2  anything else -- text, a number, a list -- replaces what wrestler.json has (a list whole: give all four "looks");
  O3  null removes the key ("nick": null: no nickname of his own);
  O4  the override always wins over wrestler.json, and wrestler.json over the man he is based on;
  O5  his identity stays the folder's: "id", "string_id", "builtin" and "replaces" in it are left out;
  O6  a file that isn't a JSON object is not used (the log says so); with no file nothing changes;
  O7  only wrestler.json is overridden (not moves.json, his model, photo or theme).
No importer writes or deletes it, and a re-import refreshing his folder leaves it where it is (it doesn't count as a
change to his folder). The log says when one is used: [wrestlers] ...wrestler.override.json: laid over his wrestler.json.

Other files a folder can hold (the importers write them; you rarely make them by hand):
  theme.mp3, titantron.mp4         His theme and Titantron video, as they are (THEMES AND TITANTRON VIDEOS, above).
  photo.bin                        His select photo: 16 colours (32 bytes), then 64 x 64 at 4 bits a pixel (2048 bytes).
  theme.bin, theme.meta            His entrance theme in the game's own form (theme.mp3 beats them).
  video.bin                        His Titantron video in the game's own form (titantron.mp4 beats it).
  hd.bin, hd.json, pictures.pak    A full-detail model, imported from another game. He also needs a photo.bin, and
                                   based_on must be a built-in WCW/nWo Revenge Superstar (goldberg, sting, ...): the
                                   model is drawn over that Superstar's bones.

  model\model.json, model\c0.bin .. c3.bin, model\files\
                                   His own low-detail model, the N64 kind (the importers write it from the game he
                                   comes from). He also needs a photo.bin. Any number of wrestlers can have one: the
                                   game gives a model's files numbers only while it loads him.

Limits today: no count of wrestlers from folders -- every folder is on the roster. The game itself knows a
wrestler by a one-byte number, and 112 of those are left for folders: they are handed out as the game needs them (the
select's pages on screen, the match, the Rumble's entrants, the champions) and taken back when nothing uses them, so up to
112 folder wrestlers are in play at once, out of any number. That is temporary: the fix is the game's records made native,
with wide IDs. With that many folders the select's pages are a window that moves with the page shown (L / R go on
through all of them). A champion from a folder is kept beside the save (saves\<save>.ours.json), because the save itself
can't hold him. Still counted: 14 of them with full-detail models (the first 14 folders that have one), about 1,700
folders in all (the game's 12-bit wrestler numbers), 4 variants each (a family: any number of variants). Themes and videos from folders have no count.
(Low-detail models of their own: no limit on how many wrestlers have one or how many files their folders hold; as
many on screen at once as the game's 32 places for wrestlers; one variant names at most as many files as the game's
model record has places for -- Stage 2's native records lift that.)
