"""The importer's NSZ/XCZ support (android/wonder/importer): a made-up game (no game data, made-up keys) is packed as an
NSP and as NSZs, solid and in blocks, and each import has to write the same files as the NSP's.

    cmake -S android/wonder/importer -B build -G Ninja && cmake --build build
    python tests/nsz_import_test.py build/nximport        (needs: pip install pycryptodome zstandard)
"""
import hashlib
import os
import random
import struct
import subprocess
import sys
import tempfile

import zstandard
from Crypto.Cipher import AES
from Crypto.Util import Counter

RIGHTS, TITLE_KEY, TITLE_ID = bytes(range(1, 17)), bytes(range(50, 66)), 0x0100000000AB0000
AREA_KEY = bytes(range(90, 106))
rng = random.Random(7)


def sha(b):
    return hashlib.sha256(b).digest()


def align(b, n):
    return b + bytes(-len(b) % n)


def ctr(key, upper, off, data):
    assert off % 16 == 0
    return AES.new(key, AES.MODE_CTR, counter=Counter.new(64, prefix=upper, initial_value=off >> 4)).encrypt(data)


def xts(data):  # the header: AES-XTS with an all-zero key, Nintendo's big-endian sector tweak
    ecb = AES.new(bytes(16), AES.MODE_ECB)
    out = b""
    for s in range(len(data) // 0x200):
        t = int.from_bytes(ecb.encrypt(s.to_bytes(16, "big")), "little")
        for i in range(0x20):
            tw = t.to_bytes(16, "little")
            blk = data[s * 0x200 + 16 * i:][:16]
            out += bytes(a ^ b for a, b in zip(ecb.encrypt(bytes(a ^ b for a, b in zip(blk, tw))), tw))
            t = (t << 1) ^ (0x87 if t >> 127 else 0)
            t &= (1 << 128) - 1
    return out


def pfs0(files):
    names, table, data = b"", b"", b""
    for name, blob in files:
        table += struct.pack("<QQII", len(data), len(blob), len(names), 0)
        names += name.encode() + b"\0"
        data += blob
    names = align(names, 0x20)
    return b"PFS0" + struct.pack("<III", len(files), len(names), 0) + table + names + data


def nso(size):
    text = rng.randbytes(size)
    h = bytearray(0x100)
    h[0:4] = b"NSO0"
    struct.pack_into("<III", h, 0x10, 0x100, 0, size)
    struct.pack_into("<I", h, 0x60, size)
    for i in (1, 2):
        struct.pack_into("<III", h, 0x10 + 0x10 * i, 0x100 + size, size, 0)
    return bytes(h) + text


def romfs(files):
    entries, data, offs = b"", b"", []
    for i, (name, blob) in enumerate(files):
        data = align(data, 0x10)
        n = align(name.encode(), 4)
        nxt = len(entries) + 0x20 + len(n) if i + 1 < len(files) else 0xFFFFFFFF
        entries += struct.pack("<IIQQII", 0, nxt, len(data), len(blob), 0xFFFFFFFF, len(name)) + n
        data += blob
    root = struct.pack("<IIIIII", 0, 0xFFFFFFFF, 0xFFFFFFFF, 0, 0xFFFFFFFF, 0)
    dir_off = 0x50
    file_off = dir_off + len(root)
    data_off = (file_off + len(entries) + 0x1FF) & ~0x1FF
    h = struct.pack("<10Q", 0x50, 0, 0, dir_off, len(root), 0, 0, file_off, len(entries), data_off)
    return (h + root + entries).ljust(data_off, b"\0") + data


def make_nca(files, title=TITLE_ID):
    exe = pfs0([("main", nso(300_000)), ("main.npdm", b"META" + rng.randbytes(400)), ("rtld", nso(20_000))])
    bs = 0x10000
    table = b"".join(sha(exe[i:i + bs]) for i in range(0, len(exe), bs))
    exe_off = (len(table) + 0x1FF) & ~0x1FF
    fs0 = bytearray(0x200)
    fs0[2], fs0[3], fs0[4] = 1, 2, 3
    fs0[8:40] = sha(table)
    struct.pack_into("<II4Q", fs0, 0x28, bs, 2, 0, len(table), exe_off, len(exe))
    fs0[0x140:0x148] = bytes([1, 0, 0, 0, 9, 0, 0, 0])
    sec0 = table.ljust(exe_off, b"\0") + exe

    rom, order = romfs(files), 14
    bs = 1 << order
    table = b"".join(sha(rom[i:i + bs].ljust(bs, b"\0")) for i in range(0, len(rom), bs))
    rom_off = (len(table) + bs - 1) & ~(bs - 1)
    assert len(table) <= bs
    fs1 = bytearray(0x200)
    fs1[2], fs1[3], fs1[4] = 0, 3, 3
    struct.pack_into("<4sIII", fs1, 8, b"IVFC", 0x20000, 0x20, 3)
    struct.pack_into("<QQII", fs1, 0x18, 0, len(table), order, 0)
    struct.pack_into("<QQII", fs1, 0x30, rom_off, len(rom), order, 0)
    fs1[0xC8:0xE8] = sha(table.ljust(bs, b"\0"))
    fs1[0x140:0x148] = bytes([2, 0, 0, 0, 5, 0, 0, 0])
    sec1 = table.ljust(rom_off, b"\0") + rom

    h = bytearray(0xC00)
    h[0x200:0x204] = b"NCA3"
    struct.pack_into("<Q", h, 0x210, title)
    h[0x230:0x240] = RIGHTS
    pos, body, secs = 0xC00, b"", []
    for i, (fs, sec) in enumerate(((fs0, sec0), (fs1, sec1))):
        sec = align(sec, 0x200)
        struct.pack_into("<II", h, 0x240 + 16 * i, pos // 0x200, (pos + len(sec)) // 0x200)
        h[0x280 + 32 * i:0x2A0 + 32 * i] = sha(bytes(fs))
        h[0x400 + 0x200 * i:0x600 + 0x200 * i] = fs
        upper = bytes(fs[0x140:0x148])[::-1]
        body += ctr(TITLE_KEY, upper, pos, sec)
        secs.append([pos, len(sec), 3, TITLE_KEY, upper])
        pos += len(sec)
    struct.pack_into("<Q", h, 0x208, pos)
    return xts(bytes(h)) + body, secs


def make_meta(title, version, kind, nca_id, gen=0):
    """A .cnmt.nca naming one program: its key is in the key area, as real ones have it."""
    cnmt = struct.pack("<QIBBHHH", title, version, kind, 0, 0x10, 1, 1).ljust(0x20, b"\0") + bytes(0x10)
    cnmt += bytes(32) + bytes.fromhex(nca_id) + bytes(8) + bytes(32)
    sec = align(pfs0([("Application_x.cnmt", cnmt)]), 0x200)
    fs = bytearray(0x200)
    fs[2], fs[3], fs[4] = 1, 2, 3
    struct.pack_into("<QQ", fs, 0x40, 0, len(sec))
    h = bytearray(0xC00)
    h[0x200:0x204], h[0x205], h[0x220] = b"NCA3", 1, gen
    struct.pack_into("<Q", h, 0x210, title)
    struct.pack_into("<II", h, 0x240, 6, 6 + len(sec) // 0x200)
    h[0x280:0x2A0], h[0x400:0x600] = sha(bytes(fs)), fs
    h[0x320:0x330] = AES.new(AREA_KEY, AES.MODE_ECB).encrypt(TITLE_KEY)
    return xts(bytes(h)) + ctr(TITLE_KEY, bytes(8), 0xC00, sec)


def make_update(title, seed):
    """An update program as far as its header tells (the tables of its patch are not made)."""
    fs = bytearray(0x200)
    fs[2], fs[3], fs[4] = 0, 3, 4
    struct.pack_into("<4sIi", fs, 0x110, b"BKTR", 1, 1)
    h = bytearray(0xC00)
    h[0x200:0x204] = b"NCA3"
    struct.pack_into("<Q", h, 0x210, title)
    h[0x230:0x240] = RIGHTS
    struct.pack_into("<II", h, 0x240, 6, 7)
    h[0x280:0x2A0], h[0x400:0x600] = sha(bytes(fs)), fs
    return xts(bytes(h)) + bytes([seed]) * 0x200


def make_ncz(nca, secs, block_exp=None, threads=0):
    plain = bytearray(nca)
    for off, size, kind, key, upper in secs:
        if kind in (3, 4):
            plain[off:off + size] = ctr(key, upper, off, nca[off:off + size])
    plain = bytes(plain[0x4000:])
    out = nca[:0x4000] + b"NCZSECTN" + struct.pack("<Q", len(secs))
    for off, size, kind, key, upper in secs:
        out += struct.pack("<QQQQ", off, size, kind, 0) + key + upper + bytes(8)
    c = zstandard.ZstdCompressor(level=3, threads=threads)
    if block_exp is None:
        z = c.compressobj()  # a stream without its size in the header, as the nsz tool writes
        return out + z.compress(plain) + z.flush()
    bs = 1 << block_exp
    blocks = []
    for i in range(0, len(plain), bs):
        b = plain[i:i + bs]
        p = c.compress(b)
        blocks.append(p if len(p) < len(b) else b)
    out += b"NCZBLOCK" + struct.pack("<BBBBIQ", 2, 1, 0, block_exp, len(blocks), len(plain))
    return out + b"".join(struct.pack("<I", len(b)) for b in blocks) + b"".join(blocks)


def tree(root):
    return {os.path.relpath(os.path.join(d, f), root): sha(open(os.path.join(d, f), "rb").read())
            for d, _, fs in os.walk(root) for f in fs if ".import" not in d}


def main():
    tool = os.path.abspath(sys.argv[1])
    words = [rng.randbytes(40) for _ in range(500)]
    files = [("a.bin", b"".join(rng.choice(words) for _ in range(100_000))),  # compresses
             ("b.bin", rng.randbytes(3_000_001)), ("empty.bin", b""), ("c.txt", b"hello"), ("data000.cpk", rng.randbytes(70_000)), ("z.bin", b"last by name")]
    nca, secs = make_nca(files)
    # As an update's patch section: many pieces, each with its own counter; and one that is not encrypted.
    s0, (off, size, _, key, upper) = secs
    pieces, at = [s0], off
    while at < off + size:
        n = min(rng.randrange(1, 40_000) * 16, off + size - at)
        pieces.append([at, n, 4 if len(pieces) % 5 else 1, key, upper[:4] + len(pieces).to_bytes(4, "big")])
        at += n
    late = [[0x4000 + 0x200, len(nca) - 0x4200, 3, key, upper]]  # the first section starts after 0x4000
    fails = 0

    def check(ok, what, log=""):
        nonlocal fails
        fails += not ok
        print("ok  " if ok else "FAIL", what, "" if ok else log)

    with tempfile.TemporaryDirectory() as tmp:
        open(tmp + "/prod.keys", "w").write("header_key = " + "00" * 32 + f"\nkey_area_key_application_00 = {AREA_KEY.hex()}\n")
        open(tmp + "/title.keys", "w").write(f"{RIGHTS.hex()} = {TITLE_KEY.hex()}\n")

        def run(name, blob):
            out = f"{tmp}/{name}.out"
            open(f"{tmp}/{name}", "wb").write(blob)
            r = subprocess.run([tool, "--out", out, "--exefs", tmp + "/prod.keys", tmp + "/title.keys", f"{tmp}/{name}"],
                               capture_output=True, text=True, errors="replace")
            left = [f for f in os.listdir(out + "/.import") if f.startswith("unpacked")]
            return r.returncode, tree(out), r.stderr, left

        rc, want, log, _ = run("plain.nsp", pfs0([("x.nca", nca)]))
        check(rc == 0 and want.get("extract/romfs/b.bin") == sha(files[1][1]), "NSP imports", log)
        check("exefs/rtld" in want and "analysis/rtld.bin" not in want, "rtld is kept for a dump of the ExeFS, and only there")
        for name, blob in {"solid": make_ncz(nca, secs), "solid-threads": make_ncz(nca, secs, threads=2),
                           "blocks-16k": make_ncz(nca, secs, 14), "blocks-1m": make_ncz(nca, secs, 20),
                           "pieces-solid": make_ncz(nca, pieces), "pieces-blocks": make_ncz(nca, pieces, 17),
                           "late-solid": make_ncz(nca, late), "late-blocks": make_ncz(nca, late, 16)}.items():
            rc, got, log, left = run(name + ".nsz", pfs0([("x.ncz", blob)]))
            check(rc == 0 and got == want and not left, f"NSZ ({name}) writes the same files", log)
        # The RomFS in a folder of its own (an SD card), data000.cpk last: a folder that has it is complete.
        for name, blob in (("card.nsp", pfs0([("x.nca", nca)])), ("card.nsz", pfs0([("x.ncz", make_ncz(nca, secs))]))):
            open(f"{tmp}/{name}", "wb").write(blob)
            out, card = f"{tmp}/{name}.out", f"{tmp}/{name}.card/extract/romfs"

            def to_card(*more):
                r = subprocess.run([tool, "--out", out, "--romfs", card, "--exefs", *more, tmp + "/prod.keys", tmp + "/title.keys",
                                    f"{tmp}/{name}"], capture_output=True, text=True, errors="replace")
                got = {**tree(out), **{"extract/romfs/" + k: v for k, v in tree(card).items()}}
                return r.returncode == 0 and got == want and os.listdir(os.path.dirname(card)) == ["romfs"], r.stderr

            ok, log = to_card()
            check(ok and not os.path.exists(out + "/extract"), f"the RomFS on a card, the rest in the data folder ({name})", log)
            times = {f: os.stat(f"{card}/{f}").st_mtime_ns for f in os.listdir(card)}
            journal = open(out + "/.import/journal.tsv").read().split()
            check(journal[-1] == "extract/romfs/data000.cpk" and len(times) == len(files), "data000.cpk is written last")
            check(to_card("--verify")[0], "the check finds it on the card")
            os.remove(card + "/b.bin")
            ok, log = to_card()
            check(ok and os.stat(card + "/a.bin").st_mtime_ns == times["a.bin"], "a missing file is written again, the others are kept", log)

        ncz = make_ncz(nca, secs)
        rc, _, log, left = run("cut.nsz", pfs0([("x.ncz", ncz[:-200_000])]))
        check(rc != 0 and not left and "truncated" in log, "a truncated solid NSZ is refused and leaves nothing behind", log)
        bad = bytearray(ncz)
        bad[len(bad) // 2] ^= 0x55
        rc, _, log, left = run("bad.nsz", pfs0([("x.ncz", bytes(bad))]))
        check(rc != 0 and not left, "a damaged solid NSZ is refused", log)
        bad = bytearray(make_ncz(nca, secs, 17))
        bad[len(bad) // 2] ^= 0x55
        rc, _, log, left = run("badblocks.nsz", pfs0([("x.ncz", bytes(bad))]))
        check(rc != 0, "a damaged NSZ in blocks is refused", log)
        rc, _, log, _ = run("nosections.nsz", pfs0([("x.ncz", nca)]))
        check(rc != 0 and "not an NCZ" in log, "an NCA named .ncz is refused", log)

        # An NSZ back to its NSP: the same bytes, checked against the NCAs' names.
        def convert(blob):
            open(tmp + "/c.nsz", "wb").write(blob)
            out = tmp + "/c.nsp"
            r = subprocess.run([tool, "--to-nsp", out, tmp + "/c.nsz"], capture_output=True, text=True, errors="replace")
            left = [f for f in os.listdir(tmp) if f.startswith("c.nsp")]
            data = open(out, "rb").read() if left == ["c.nsp"] else None
            for f in left:
                os.remove(f"{tmp}/{f}")
            return r.returncode, data, left, r.stdout + r.stderr

        good = sha(nca)[:16].hex()
        other = [("readme.txt", b"not an NCA"), ("t.tik", rng.randbytes(0x2C0))]
        nsp = pfs0([other[0], (good + ".nca", nca), other[1]])
        for name, z in (("solid", ncz), ("blocks", make_ncz(nca, secs, 17)), ("pieces", make_ncz(nca, pieces))):
            rc, got, _, log = convert(pfs0([other[0], (good + ".ncz", z), other[1]]))
            check(rc == 0 and got == nsp and "mismatch" not in log, f"NSZ ({name}) converts to the very same NSP", log)
        rc, got, _, log = convert(pfs0([("ab" * 16 + ".ncz", ncz)]))
        check(rc == 0 and got and "mismatch " + "ab" * 16 in log, "an NCA that is not what its name says is told", log)
        rc, _, left, log = convert(pfs0([(good + ".ncz", ncz[:-200_000])]))
        check(rc != 0 and not left, "a truncated NSZ leaves no NSP", log)
        rc, _, left, log = convert(nsp)
        check(rc != 0 and not left and "nothing compressed" in log, "an NSP is not converted", log)

        # What a dump holds, told from its headers: the update inside or not, and its version.
        report = [""]

        def inspect(**dumps):
            paths = []
            for name, files_ in dumps.items():
                paths.append(f"{tmp}/{name}.nsz")
                open(paths[-1], "wb").write(pfs0(files_))
            r = subprocess.run([tool, "--inspect", tmp + "/prod.keys", tmp + "/title.keys", *paths], capture_output=True, text=True)
            report[0] = r.stdout
            return r.stdout.split("\n")[0] + r.stderr

        def update(version, seed, title=TITLE_ID):
            i = f"{seed:032x}"
            return [(i + ".nca", make_update(title, seed)), (f"{seed + 99:032x}.cnmt.nca", make_meta(title | 0x800, version, 0x81, i))]

        t, one = f"{TITLE_ID:016X}", "ab" * 16
        base = [(one + ".ncz", ncz), ("cd" * 16 + ".cnmt.nca", make_meta(TITLE_ID, 0, 0x80, one))]
        got = inspect(a=base)
        check(got == f"base 1 {t} update 0 {0:016X} v-1 maybe 0", "a base game alone has no update", got)
        got = inspect(a=base + update(131072, 1))
        check(got == f"base 1 {t} update 1 {t} v131072 maybe 0", "base game and update in one NSZ, with its version", got)
        got = inspect(a=base + update(65536, 1), b=update(131072, 2))
        check(got.endswith("v131072 maybe 0"), "of two updates the newer one counts", got)
        got = inspect(a=base, b=update(131072, 1, TITLE_ID + 0x10000))
        check(got == f"base 1 {t} update 1 {TITLE_ID + 0x10000:016X} v131072 maybe 0", "another region's update is told apart", got)
        # An update that these keys do not open has to be told from no update.
        none = f"base 1 {t} update 0 {0:016X} v-1 maybe 1"
        new_meta = ("ef" * 16 + ".cnmt.nca", make_meta(TITLE_ID | 0x800, 131072, 0x81, "01" * 16, gen=9))
        got = inspect(a=base + [new_meta])
        check(got == none and "Not readable" in report[0] and "key_area_key_application_08" in report[0],
              "metadata that needs newer keys is reported", got + report[0])
        got = inspect(a=base + [(f"{TITLE_ID | 0x800:016x}{9:016x}.tik", bytes(0x2C0))])
        check(got == none and "ticket of an update" in report[0], "an update's ticket on its own is reported", got + report[0])
        got = inspect(a=base + update(131072, 1)[1:])
        check(got == none and "UPDATE  v131072" in report[0], "an update's metadata without its program is reported", got + report[0])
        got = inspect(a=base + [("99" * 16 + ".nca", bytes(0x4000))])
        check(got == none and "NOT READABLE" in report[0], "an NCA that does not decrypt is reported", got + report[0])
        got = inspect(a=[("99" * 16 + ".nca", bytes(0x4000))])
        check("header_key" in got, "wrong keys are an error, not an empty dump", got)
        inspect(a=base + update(131072, 1))
        print(report[0])
        for name, dump, want_log in (("same", base + update(65536, 1) + update(65536, 1), "v65536"),
                                     ("newer", base + update(131072, 2) + update(65536, 1), "v131072")):
            _, _, log, _ = run(name + ".nsz", pfs0(dump))  # stops later, at the update's made-up contents
            check("two updates" not in log and f"title {t}, {want_log})" in log, f"import picks the update ({name})", log)
        if len(sys.argv) > 2:  # keep the made-up NCA and NCZs, to compare with another tool
            for n, b in {"x.nca": nca, "solid.ncz": ncz, "blocks.ncz": make_ncz(nca, secs, 20),
                         "pieces.ncz": make_ncz(nca, pieces)}.items():
                open(os.path.join(sys.argv[2], n), "wb").write(b)
    print("FAILED" if fails else "all passed")
    return bool(fails)


if __name__ == "__main__":
    sys.exit(main())
