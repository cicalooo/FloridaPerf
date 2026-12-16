#!/usr/bin/env python3
"""Extract verified FSR 4.1.2 tables (S3 student + fp16P5h teacher + exp/rcas SPIR-V) into fsr4_f4_data.h.

Usage: python3 -I native/m3b3/fsr4/extract_f4_h.py <f7c_vk.bin> <out_fsr4_f4_data.h>
"""
import os
import struct
import subprocess
import sys
import tempfile

KINDS = ("F4K_SSBO", "F4K_UBO", "F4K_SIMG", "F4K_TEX", "F4K_SAMP")
ROLES = (
    "F4R_HIST", "F4R_VEL", "F4R_DEPTH", "F4R_COLOR", "F4R_RECUR",
    "F4R_EXP", "F4R_REPROJ", "F4R_SCRATCH", "F4R_UBO", "F4R_SAMP", "F4R_OUT",
)
VSIZE = 48 + 14 * 80


def die(msg):
    sys.exit("extract_f4_h: " + msg)


def load_elf(path):
    b = open(path, "rb").read()
    if b[:4] != b"\x7fELF":
        die("not an ELF: " + path)
    phoff, = struct.unpack_from("<Q", b, 0x20)
    phent, phnum = struct.unpack_from("<HH", b, 0x36)
    segs, dyns = [], []
    for i in range(phnum):
        t, _, off, va, _, fsz, _, _ = struct.unpack_from("<IIQQQQQQ", b, phoff + i * phent)
        if t == 1:
            segs.append((va, off, fsz))
        elif t == 2:
            dyns.append((off, fsz))

    def va2off(va):
        for sva, soff, sfsz in segs:
            if sva <= va < sva + sfsz:
                return soff + (va - sva)
        return None

    reloc = {}
    rela_va = rela_sz = 0
    for off, fsz in dyns:
        for p in range(off, off + fsz, 16):
            tag, val = struct.unpack_from("<qQ", b, p)
            if tag == 7:
                rela_va = val
            elif tag == 8:
                rela_sz = val
            elif tag == 0:
                break
    if rela_va and rela_sz:
        ro = va2off(rela_va)
        if ro is None:
            die("DT_RELA outside PT_LOAD")
        for p in range(ro, ro + rela_sz, 24):
            r_off, r_info, r_add = struct.unpack_from("<QQq", b, p)
            if (r_info & 0xffffffff) == 8:  # R_X86_64_RELATIVE
                reloc[r_off] = r_add

    def ptr(va):
        if va in reloc:
            return reloc[va]
        o = va2off(va)
        return None if o is None or o + 8 > len(b) else struct.unpack_from("<Q", b, o)[0]

    def cstr(va):
        o = va2off(va)
        if o is None:
            return None
        e = b.find(0, o)
        return None if e < 0 else b[o:e].decode("utf-8", "strict")

    def cstr_va(text):
        needle = b"\x00" + text.encode() + b"\x00"
        pos = b.find(needle)
        if pos < 0:
            return None
        off = pos + 1
        for sva, soff, sfsz in segs:
            if soff <= off < soff + sfsz:
                return sva + (off - soff)
        return None

    return b, va2off, ptr, cstr, cstr_va, reloc


def compile_comp(src):
    with tempfile.TemporaryDirectory() as td:
        spv = os.path.join(td, "out.spv")
        subprocess.run(
            ["glslangValidator", "-V", "--target-env", "vulkan1.1", "-o", spv, src],
            check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        )
        subprocess.run(["spirv-val", spv], check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        raw = open(spv, "rb").read()
        if len(raw) % 4 or raw[:4] != b"\x03\x02\x23\x07":
            die("bad SPIR-V from " + src)
        return tuple(int.from_bytes(raw[i:i + 4], "little") for i in range(0, len(raw), 4))


def c_words(name, words):
    lines = ["static const uint32_t %s[%d] = {" % (name, len(words))]
    for i in range(0, len(words), 12):
        lines.append("    " + ", ".join("0x%08xu" % x for x in words[i:i + 12]) + ",")
    lines.append("};")
    return "\n".join(lines)


def c_bytes(name, data):
    lines = ["alignas(16) static const uint8_t %s[%d] = {" % (name, len(data))]
    for i in range(0, len(data), 24):
        lines.append("    " + ",".join("%d" % x for x in data[i:i + 24]) + ",")
    lines.append("};")
    return "\n".join(lines)


def find_cstr(b, prefix):
    idx = b.find(prefix)
    if idx < 0:
        die("missing metadata string " + prefix.decode())
    s = b.rfind(0, 0, idx) + 1
    e = b.index(0, idx)
    return b[s:e].decode("utf-8", "strict").replace("\\", "/").replace('"', "'")


def main():
    if len(sys.argv) != 3:
        die(__doc__)
    vk_path, out_h = sys.argv[1], sys.argv[2]
    b, va2off, ptr, cstr, cstr_va, reloc = load_elf(vk_path)

    s_va = cstr_va("S3_stuq")
    if s_va is None:
        die("S3_stuq string not found in " + vk_path)
    var_va = None
    for r_va, target in reloc.items():
        if target == s_va:
            o = va2off(r_va)
            if o is not None and struct.unpack_from("<iIIIIII", b, o + 16) == (0, 2560, 1440, 1920, 1080, 51609600, 13):
                var_va = r_va
                break
    if var_va is None:
        die("f4_var_tab not found")

    variants = []
    max_w_idx = -1
    seen_spv = {}
    spv_c = []
    for i in range(24):
        va = var_va + i * VSIZE
        o = va2off(va)
        if o is None:
            die("variant %d outside file" % i)
        chain = cstr(ptr(va))
        what = cstr(ptr(va + 8))
        fam, ow, oh, lw, lh, scratch, nk = struct.unpack_from("<iIIIIII", b, o + 16)
        if not chain or not what or nk not in (13, 14):
            die("unexpected variant %d: %s nk=%d" % (i, chain, nk))
        kernels = []
        for k in range(nk):
            kva = va + 48 + k * 80
            ko = va2off(kva)
            kname = cstr(ptr(kva))
            spv_va = ptr(kva + 8)
            nw, gx, gy, nb = struct.unpack_from("<IIII", b, ko + 16)
            so = va2off(spv_va)
            if so is None or nw == 0 or nb > 12:
                die("bad kernel %s.%s" % (chain, kname))
            words = struct.unpack_from("<%dI" % nw, b, so)
            if words[0] != 0x07230203:
                die("bad SPIR-V magic in %s.%s" % (chain, kname))
            arr = seen_spv.get(words)
            if arr is None:
                arr = "f4_spv_%s_%s" % (chain, kname)
                seen_spv[words] = arr
                spv_c.append(c_words(arr, words))
            bl = []
            for j in range(nb):
                bn, kind, role = struct.unpack_from("<HBB", b, ko + 32 + j * 4)
                if kind >= len(KINDS):
                    die("bad bind kind %d" % kind)
                if role < len(ROLES):
                    rstr = ROLES[role]
                else:
                    w_idx = role - len(ROLES)
                    max_w_idx = max(max_w_idx, w_idx)
                    rstr = "F4R_W + %d" % w_idx
                bl.append((bn, KINDS[kind], rstr))
            kernels.append((kname, arr, nw, gx, gy, bl))
        variants.append((chain, what, fam, ow, oh, lw, lh, scratch, kernels))

    w0_va = cstr_va("w_S3_d1.bin")
    if w0_va is None:
        die("w_S3_d1.bin string not found")
    nw = max_w_idx + 1
    wtab_va = None
    for r_va, target in reloc.items():
        if target == w0_va:
            ok = True
            blobs = []
            for i in range(nw):
                e_va = r_va + i * 24
                eo = va2off(e_va)
                if eo is None:
                    ok = False
                    break
                nm = cstr(ptr(e_va))
                d_va = ptr(e_va + 8)
                nbytes, = struct.unpack_from("<I", b, eo + 16)
                do = va2off(d_va)
                if not nm or not nm.startswith("w_") or nbytes == 0 or do is None or do + nbytes > len(b):
                    ok = False
                    break
                blobs.append((nm, b[do:do + nbytes]))
            if ok:
                wtab_va = r_va
                break
    if wtab_va is None:
        die("f4_w_tab (%d entries) not found" % nw)

    here = os.path.dirname(os.path.abspath(__file__))
    exp_words = compile_comp(os.path.join(here, "f4_exp.comp"))
    rcas_words = compile_comp(os.path.join(here, "f4_rcas.comp"))
    w_notes = find_cstr(b, b"S3:")
    t_notes = find_cstr(b, b"FULL:")

    o = [
        "/* generated by native/m3b3/fsr4/extract_f4_h.py - do not edit.",
        " * Holds pieces of the S3 student network and FSR4-Lite FP16 teacher: gitignored, never committed. */",
        "#pragma once", "",
        c_words("f4_spv_exp", exp_words),
        c_words("f4_spv_rcas", rcas_words),
    ] + spv_c
    for i, (_, data) in enumerate(blobs):
        o.append(c_bytes("f4_w_%d" % i, data))
    o.append("")
    o.append('#define F4_WEIGHTS "%s"' % w_notes)
    o.append('#define F4_TEACHER "%s"' % t_notes)
    o.append("#define F4_TEACHER_NATIVE_N %d" % (1 if "native AA pair P5h_n" in t_notes else 0))
    o.append("#define F4_TEACHER_ULTRA_4U %d" % (1 if "720p -> 4K pair P5h_4u" in t_notes else 0))
    sc = [x for part in w_notes.split("trained scales ")[1:] for x in part.split(",")[0].split(";")[0].split("/")]
    o.append("#define F4_STU_NATIVE %d" % (1 if any(abs(float(x) - 1.0) < 1e-6 for x in sc) else 0))
    o.append("#define F4_NW %d" % nw)
    o.append("#define F4_MAXK %d" % max(len(v[8]) for v in variants))
    o.append("#define F4_NVAR %d" % len(variants))
    o.append("static const f4_blob f4_w_tab[F4_NW] = {")
    for i, (nm, _) in enumerate(blobs):
        o.append('    {"%s", f4_w_%d, (uint32_t)sizeof(f4_w_%d)},' % (nm, i, i))
    o.append("};")
    o.append("static const f4_variant f4_var_tab[F4_NVAR] = {")
    for chain, what, fam, ow, oh, lw, lh, scratch, kernels in variants:
        o.append('    {"%s", "%s", %d, %du, %du, %du, %du, %du, %d, {' % (
            chain, what, fam, ow, oh, lw, lh, scratch, len(kernels)))
        for kname, arr, nwords, gx, gy, bl in kernels:
            bs = ", ".join("{%d, %s, %s}" % item for item in bl)
            o.append('        {"%s", %s, %du, %du, %du, %du, {%s}},' % (kname, arr, nwords, gx, gy, len(bl), bs))
        o.append("    }},")
    o.append("};")
    o.append("")
    with open(out_h, "w") as f:
        f.write("\n".join(o))
    print("extract_f4_h: %d chains (%d distinct SPIR-V), %d weights (%d bytes) -> %s" % (
        len(variants), len(spv_c), nw, sum(len(d) for _, d in blobs), out_h))


if __name__ == "__main__":
    main()
