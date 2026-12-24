#!/usr/bin/env python3
"""Builds squeeze.py's output for this computer and compares every table with the original, byte by byte.

The ESP-IDF headers it uses are stood in for by the ones below, zlib doing the inflating.
Needs a C compiler and zlib's headers. Writes only to a temporary directory.
"""
import os
import re
import subprocess
import sys
import tempfile

import squeeze

SHIMS = {
    "esp_attr.h": "#define EXT_RAM_BSS_ATTR\n",
    "esp_heap_caps.h": """#include <stdlib.h>
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_8BIT 2
#define MALLOC_CAP_SPIRAM 4
#define heap_caps_malloc_prefer(size, ...) malloc(size)
#define heap_caps_free free
""",
    "esp_rom_crc.h": """#include <zlib.h>
#define esp_rom_crc32_le(c, p, n) ((uint32_t)crc32((c), (const unsigned char *)(p), (uInt)(n)))
""",
    # The ROM's tinfl_decompress, as far as unsqueeze() uses it: raw deflate into a 32 kB ring.
    "miniz.h": """#include <zlib.h>
#define TINFL_LZ_DICT_SIZE 32768
typedef enum { TINFL_STATUS_FAILED = -1, TINFL_STATUS_DONE = 0, TINFL_STATUS_HAS_MORE_OUTPUT = 2 } tinfl_status;
typedef struct { z_stream z; } tinfl_decompressor;
#define tinfl_init(r) (memset(&(r)->z, 0, sizeof (r)->z), inflateInit2(&(r)->z, -15))
static tinfl_status tinfl_decompress(tinfl_decompressor *r, const unsigned char *in, size_t *in_n,
                                     unsigned char *ring, unsigned char *out, size_t *out_n, unsigned flags)
{
    (void)ring; (void)flags;
    r->z.next_in = (unsigned char *)in; r->z.avail_in = (uInt)*in_n;
    r->z.next_out = out; r->z.avail_out = (uInt)*out_n;
    int const rc = inflate(&r->z, Z_NO_FLUSH);
    *in_n -= r->z.avail_in; *out_n -= r->z.avail_out;
    return rc == Z_STREAM_END ? TINFL_STATUS_DONE : rc == Z_OK ? TINFL_STATUS_HAS_MORE_OUTPUT : TINFL_STATUS_FAILED;
}
""",
}


def main():
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    draw = os.path.join(root, "draw")
    tables, _ = squeeze.read(draw)
    squeezed = {t[2] for t in tables}
    names, sources = [], {}
    for stem in squeeze.SOURCES:
        with open(f"{draw}/{stem}.c", encoding="utf-8") as f:
            sources[stem] = f.read()
        names += re.findall(r"^(static )?const \w+ (\w+)(?:\[[^\]]*\])+ = \{", sources[stem], re.M)

    # The originals, renamed, in one file beside the generated one.
    harness = ["#include <stdio.h>", "#include <string.h>"]
    fonts = ("font_big", "font_small", "font_head")
    renamed = [n for _, n in names] + list(fonts)
    harness += [f"#define {n} orig_{n}" for n in renamed]
    harness += [f'#include "{draw}/{stem}.c"' for stem in squeeze.SOURCES]
    harness += [f"#undef {n}" for n in renamed]
    checks = []
    for static, name in names:
        if not static:
            harness.append(f"extern unsigned char {name}[];")
            checks.append(f'    same("{name}", {name}, orig_{name}, sizeof orig_{name});')
    # The fonts' tables are static: reached through the fonts.
    harness += [f"extern const Font {f};" for f in fonts]
    for f in ("big", "small", "head"):
        checks.append(f'    same("{f}_bits", font_{f}.bits, orig_{f}_bits, sizeof orig_{f}_bits);')
        checks.append(f'    same("{f}_glyphs", font_{f}.g, orig_{f}_glyphs, sizeof orig_{f}_glyphs);')
    harness += ["_Bool unsqueeze(void);", "static int bad;",
                "static void same(const char *what, const void *a, const void *b, size_t n)",
                '{ if (memcmp(a, b, n)) { printf("%s differs\\n", what); bad = 1; } }',
                "int main(void)", "{", '    if (!unsqueeze()) { puts("unsqueeze failed"); return 1; }']
    harness += checks
    harness += [f'    if (!bad) printf("ok: {len(checks)} tables are the same, {len(squeezed)} of them squeezed\\n");',
                "    return bad;", "}"]

    with tempfile.TemporaryDirectory() as tmp:
        for name, text in SHIMS.items():
            with open(f"{tmp}/{name}", "w", encoding="utf-8") as f:
                f.write(text)
        with open(f"{tmp}/harness.c", "w", encoding="utf-8") as f:
            f.write("\n".join(harness) + "\n")
        tool = os.path.join(root, "tools", "squeeze.py")
        subprocess.run([sys.executable, tool, draw, f"{tmp}/squeezed.c"], check=True)
        subprocess.run(["cc", "-std=gnu11", "-O2", f"-I{tmp}", f"-I{draw}", f"-I{root}/core",
                        f"{tmp}/squeezed.c", f"{tmp}/harness.c", "-lz", "-o", f"{tmp}/t"], check=True)
        sys.exit(subprocess.run([f"{tmp}/t"]).returncode)


if __name__ == "__main__":
    main()
