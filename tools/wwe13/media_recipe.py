"""Makes exe/WWFNoMercyRecomp/assets/wwe13/media.json: the recipe the game uses to give built-in wrestlers a Titantron video
and an entrance theme from the player's own WWE '13 (Wii) disc (src/main/wwe13). Developer tool (wwe13, 2026-11-28).

The recipe holds no disc material: for each of our built-in wrestlers, the WWE '13 file to copy (a Titantron .bik, by its
disc path, with its size and SHA-1 to know it), and the Wwise media to decode for his theme (its ID, size and SHA-1). The
music event's name stays beside it so the choice can be checked.

How a WWE '13 wrestler's theme is found (measured 2026-11-28; docs/WWE13.md):
  - the game posts "Play_MUS_%04d_%d_%d" (its main.dol's format string), the number being the wrestler's; the events are in
    Music.pck's bank "Entrance_Music" (FNV-1 hashes of the lower-case names: 838 of its 860 events are such names);
  - each event's Play action targets an object in the bank "Entrance_Music_M", which leads to one streamed .wem.
  Titantron videos are movies/titantron/<number>.bik (the main.dol's "movies/titantron/%03d%s").

usage: media_recipe.py <extracted disc folder> <out json>
  the folder holds the disc's files at their disc paths (sound/Music.pck, movies/titantron/*.bik), as tools/wwe13 and
  wii_disc_test extract them.
"""
import hashlib
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'commentary'))
import akpk  # noqa: E402

# Our built-in wrestler (his frozen string ID, mod/gen/roster_ids.json) -> WWE '13's Titantron number and theme number
# (None: not taken from the disc). Each one was checked by a picture from the video (2026-11-28): the man, and the era where
# WWE '13 has two. Notes say where the era isn't No Mercy's own.
MEN = [
    # builtin              tron  theme  note
    ('the_rock',            344, 344, "WWE '13's Attitude Era Rock"),
    ('steve_austin',        101, 101, ''),
    ('undertaker',          103, 103, "WWE '13's modern Undertaker (No Mercy's is the 2000 biker)"),
    ('undertaker_1999',     410, None, "the Ministry-era video (picked by its picture); no theme of that era on the disc"),
    ('kane',                348, 348, "WWE '13's Attitude Era Kane"),
    ('mankind',             246, 246, ''),
    ('cactus_jack',         245, 245, ''),
    ('shawn_michaels',      145, 145, "WWE '13's DX Shawn Michaels"),
    ('triple_h',            358, None, "WWE '13's Attitude Era Triple H video; his theme of that era isn't a numbered one"),
    ('x_pac',               314, 314, ''),
    ('road_dogg',           312, None, "the New Age Outlaws video; no theme numbered his"),
    ('mr_ass',              313, None, "the New Age Outlaws video (Billy Gunn); his numbered theme is left out: Mr. Ass's isn't on the disc"),
    ('chris_jericho',       347, 347, "WWE '13's classic Jericho"),
    ('edge',                349, None, "the Brood-era video (WWE '13's 'alt gear' Edge); no theme numbered it"),
    ('christian',           350, None, "the Brood-era video (WWE '13's 'alt gear' Christian); no theme numbered it"),
    ('faarooq',             315, None, "the APA video; no theme numbered his"),
    ('bradshaw',            124, None, "the APA video; no theme numbered his"),
    ('godfather',           316, 316, ''),
    ('ken_shamrock',        311, 311, ''),
    ('british_bulldog',     212, 212, ''),
    ('big_boss_man',        238, 238, ''),
    ('mark_henry',          179, 179, "WWE '13's modern Mark Henry"),
    ('trish_stratus',       302, 302, ''),
    ('lita',                305, 305, ''),
    ('stephanie_mcmahon',   147, 147, ''),
    ('vince_mcmahon',       115, 115, ''),
    ('shane_mcmahon',       152, 152, ''),
    ('big_show',            351, 351, "WWE '13's Attitude Era Big Show"),
    ('bret_hart',           177, 177, ''),
    ('kevin_nash',          335, 335, "WWE '13's later Kevin Nash (the Revenge port's is 1998)"),
    ('booker_t',            338, 338, "WWE '13's modern Booker T (the Revenge port's is 1998)"),
    ('rey_mysterio',        123, 123, "WWE '13's modern Rey Mysterio (the Revenge port's is 1998)"),
    ('eddie_guerrero',      156, 156, ''),
]

P = 16777619


def fnv(s):
    h = 2166136261
    for b in s.lower().encode():
        h = ((h * P) & 0xFFFFFFFF) ^ b
    return h


def hirc(bank):
    p = 0
    while p < len(bank):
        cid = bank[p:p + 4]
        size = struct.unpack_from('>I', bank, p + 4)[0]
        if cid == b'HIRC':
            body = bank[p + 8:p + 8 + size]
            break
        p += 8 + size
    else:
        raise ValueError('no HIRC')
    n = struct.unpack_from('>I', body, 0)[0]
    q = 4
    out = {}
    for _ in range(n):
        t = body[q]
        s = struct.unpack_from('>I', body, q + 1)[0]
        o = body[q + 5:q + 5 + s]
        out[struct.unpack_from('>I', o, 0)[0]] = (t, o)
        q += 5 + s
    return out


def main():
    disc, out_path = sys.argv[1], sys.argv[2]
    pk = akpk.Package(os.path.join(disc, 'sound', 'Music.pck'))
    banks = {e[1]: pk.read(e) for e in pk.files if e[0] == 'bnk'}
    wems = {e[1]: e for e in pk.files if e[0] == 'wem'}
    events = hirc(banks[fnv('Entrance_Music')])
    objects = hirc(banks[fnv('Entrance_Music_M')])

    def media_of(oid, depth=0):          # an object -> the streamed .wem(s) under it
        if oid in wems:
            return {oid}
        if oid not in objects or depth > 4:
            return set()
        t, o = objects[oid]
        found = set()
        for i in range(4, len(o) - 3):
            v = struct.unpack_from('>I', o, i)[0]
            if v in wems:
                found.add(v)
            elif v in objects and v != oid and objects[v][0] != 7:      # (7: the actor-mixer above everything)
                found |= media_of(v, depth + 1)
        return found

    def theme(number):
        name = 'Play_MUS_%04d_0_0' % number
        t, o = events[fnv(name)]
        k = struct.unpack_from('>I', o, 4)[0]
        media = set()
        for a in struct.unpack_from('>%dI' % k, o, 8):
            at, ao = events[a]
            if struct.unpack_from('>H', ao, 4)[0] == 0x403:            # (Play)
                media |= media_of(struct.unpack_from('>I', ao, 6)[0])
        if len(media) != 1:
            raise ValueError('%s: %d media' % (name, len(media)))
        m = media.pop()
        data = pk.read(wems[m])
        return {'event': name, 'media': m, 'bytes': len(data), 'sha1': hashlib.sha1(data).hexdigest()}

    men = []
    for sid, tron, mus, note in MEN:
        e = {'builtin': sid}
        if tron is not None:
            path = 'movies/titantron/%03d.bik' % tron
            data = open(os.path.join(disc, *path.split('/')), 'rb').read()
            e['titantron'] = {'file': path, 'bytes': len(data), 'sha1': hashlib.sha1(data).hexdigest()}
        if mus is not None:
            e['theme'] = theme(mus)
        if note:
            e['note'] = note
        men.append(e)
    recipe = {
        'about': "Ultimate No Mercy's recipe for Titantron videos and entrance themes from the player's own WWE '13 (Wii) disc: "
                 "which disc file or sound gives which built-in wrestler his titantron.bik / theme.ogg. No disc material: names, "
                 "numbers, sizes and SHA-1s only. Made by tools/wwe13/media_recipe.py; used by src/main/wwe13.",
        'game_ids': ['S3XE78'],
        'theme_quality': 0.5,
        'men': men,
    }
    with open(out_path, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(recipe, f, indent=1)
        f.write('\n')
    print('%d men: %d videos, %d themes' % (len(men), sum('titantron' in m for m in men), sum('theme' in m for m in men)))


if __name__ == '__main__':
    main()
