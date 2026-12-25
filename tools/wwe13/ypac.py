"""Research reader for WWE '13 (Wii) containers: EPAC / EPK8 (outer), PACH (inner), BPE (Yuke's byte pair encoding).

Developer research only (tools/wwe13, branch wwe13). Reads files the developer extracted from their own disc; writes
only where told. Formats as measured on the USA disc (S3XE78), 2026-11-28 -- see docs/WWE13.md.
  EPAC/EPK8: 'EPAC'|'EPK8', u32 dir_bytes, u32 data_bytes?, u32 7; the directory at 0x800: a group header record, then
             records (EPAC: name[4], EPK8: name[8]; then u32 offset/0x800, u32 size/0x100). Data from 0x4000.
  PACH:      'PACH', u32 n, n x (u32 id, u32 offset, u32 size), the data right after the table.
  BPE:       'BPE ', u32 0x100, u32 packed, u32 unpacked, then Philip Gage's byte-pair blocks (C Users Journal, 1994),
             except that each block's u16 size is little-endian.

usage: ypac.py <file.pac>            list the containers, recursively, with each part's first bytes
       ypac.py <file.pac> <outdir>   also write every part, unpacked, as outdir/<group>_<name>/<id>.bin
"""
import os
import struct
import sys


def bpe_unpack(d, at=0):
    assert d[at:at + 4] == b'BPE ', d[at:at + 4]
    _, packed, size = struct.unpack_from('<3I', d, at + 4)
    p = at + 16
    end = p + packed
    out = bytearray()
    left = list(range(256))
    right = [0] * 256
    while p < end and len(out) < size:
        for i in range(256):
            left[i] = i
        c = 0
        while True:
            count = d[p]; p += 1
            if count > 127:
                c += count - 127
                count = 0
            if c == 256:
                break
            for _ in range(count + 1):
                left[c] = d[p]; p += 1
                if c != left[c]:
                    right[c] = d[p]; p += 1
                c += 1
            if c == 256:
                break
        n = d[p] + d[p + 1] * 256; p += 2           # (Yuke's: the block's size little-endian; Gage's is big-endian)
        stack = []
        for b in d[p:p + n]:
            stack.append(b)
            while stack:
                x = stack.pop()
                if x == left[x]:
                    out.append(x)
                else:
                    stack.append(right[x]); stack.append(left[x])
        p += n
    return bytes(out), size


def maybe_unpack(b):
    if b[:4] == b'BPE ':
        out, size = bpe_unpack(b)
        return out, len(out) == size
    return b, True


def pach(b):
    assert b[:4] == b'PACH'
    n = struct.unpack_from('<I', b, 4)[0]
    base = 8 + 12 * n
    for i in range(n):
        id_, off, size = struct.unpack_from('<3I', b, 8 + 12 * i)
        yield id_, b[base + off: base + off + size]


def epac(b, data_at=0x4000):
    magic = b[:4]
    assert magic in (b'EPAC', b'EPK8'), magic
    dir_bytes = struct.unpack_from('<I', b, 4)[0]
    nl = 8 if magic == b'EPK8' else 4
    p = 0x800
    end = 0x800 + dir_bytes
    out = []
    while p + 12 <= end:                           # groups: tag[4], u16 words (the records' size / 4), u16, u32 0
        tag = b[p:p + 4].decode('latin1').strip()
        words = struct.unpack_from('<H', b, p + 4)[0]
        p += 12
        for _ in range(words * 4 // (nl + 8)):
            name = b[p:p + nl].rstrip(b'\0 ').decode('latin1')
            off, size = struct.unpack_from('<2I', b, p + nl)
            p += nl + 8
            out.append((tag, name, data_at + off * 0x800, size * 0x100))
    return out


def kind_of(d):
    """A part's kind: its magic (a DUMY wrapper's inner one too), or its first bytes."""
    m = d[:4]
    if m == b'DUMY':
        return 'DUMY>' + d[0x18:0x1c].decode('latin1')
    if m.isalpha() or m in (b'BPE ', b'EMD '):
        return m.decode('latin1')
    if m == b'\x00\x20\xaf\x30':
        return 'TPL'
    if len(d) > 0x30 and d[4:8] == b'\x00\x01\x00\x00' and d[0x20:0x24] == b'tpl\x00':
        return 'TEXLIST'
    return d[:12].hex()


def walk(b, depth=0, label='', outdir=None):
    pad = '  ' * depth
    if b[:4] in (b'EPAC', b'EPK8'):
        for tag, name, off, size in epac(b):
            body = b[off:off + size]
            if body[:4] == b'BPE ':
                body, _ = maybe_unpack(body)
            print(f'{pad}{tag}/{name}\t@{off:#x}\t{size:#x}\t{len(body)}\t{kind_of(body)}')
            if outdir and body[:4] not in (b'PACH', b'EPAC', b'EPK8'):
                os.makedirs(outdir, exist_ok=True)
                open(os.path.join(outdir, f'{tag}_{name}.bin'), 'wb').write(body)
            walk(body, depth + 1, f'{tag}_{name}', outdir)
    elif b[:4] == b'PACH':
        for id_, raw in pach(b):
            data, ok = maybe_unpack(raw)
            kind = 'BPE ' if raw[:4] == b'BPE ' else ''
            print(f'{pad}#{id_}\t{len(raw)}{" " + kind + "-> " + str(len(data)) if kind else ""}{"" if ok else " (SHORT)"}\t{kind_of(data)}')
            if outdir:
                d = os.path.join(outdir, label or 'root')
                os.makedirs(d, exist_ok=True)
                open(os.path.join(d, f'{id_}.bin'), 'wb').write(data)
            if data[:4] in (b'PACH', b'EPAC', b'EPK8'):
                walk(data, depth + 1, f'{label}_{id_}', outdir)


if __name__ == '__main__':
    walk(open(sys.argv[1], 'rb').read(), outdir=sys.argv[2] if len(sys.argv) > 2 else None)
