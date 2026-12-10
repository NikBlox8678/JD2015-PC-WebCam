"""Supply byte rotate semantics missing from the pinned ReXGlue 0.14 generator."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1] / "generated" / "default"
expected = {0x82CD31A4, 0x82CD31AC, 0x82CD31B4, 0x82CD31BC}
seen = set()
pattern = re.compile(
    r'\t// vrlb v(\d+),v(\d+),v(\d+)\n'
    r'\t// UNIMPLEMENTED: vrlb\n'
    r'\tREX_UNIMPLEMENTED\(0x([0-9A-F]+), "vrlb"\);'
)

def replace(match):
    dst, src, shift, addr = match.groups()
    address = int(addr, 16)
    if address not in expected:
        raise RuntimeError(f"Unexpected vrlb at {addr}; inspect before extending patch")
    seen.add(address)
    return (
        f"\t// vrlb v{dst},v{src},v{shift} (JD2015 compatibility: {addr})\n"
        "\tfor (unsigned lane = 0; lane < 16; ++lane) {\n"
        f"\t\tconst unsigned value = ctx.v{src}.u8[lane];\n"
        f"\t\tconst unsigned bits = ctx.v{shift}.u8[lane] & 7u;\n"
        f"\t\tctx.v{dst}.u8[lane] = static_cast<uint8_t>((value << bits) | (value >> ((8u - bits) & 7u)));\n"
        "\t}"
    )

for path in root.glob("*_recomp.*.cpp"):
    original = path.read_text(encoding="utf-8")
    for marker in re.findall(r'JD2015 compatibility: ([0-9A-F]+)', original):
        seen.add(int(marker, 16))
    patched = pattern.sub(replace, original)
    # The two suspicious bdz targets decode to an illegal zero instruction,
    # not a normal return or a call to the next function. Preserve a visible
    # failure if that path is reached instead of silently continuing.
    patched = patched.replace(
        'loc_82ADEDC4:\n\t// .long 0x0\n\tsub_82ADEDC8(ctx, base);\n\treturn;',
        'loc_82ADEDC4:\n\t// Original illegal PPC instruction 0x00000000.\n'
        '\t::rex::ppc::UnimplementedInstruction("illegal PPC instruction at 0x82ADEDC4");'
    )
    if "REX_UNIMPLEMENTED(" in patched:
        raise RuntimeError(f"Unhandled instruction remains in {path.name}")
    if "outside function */ return" in patched:
        raise RuntimeError(f"Unresolved branch remains in {path.name}")
    if patched != original:
        path.write_text(patched, encoding="utf-8", newline="\n")
if seen != expected:
    raise RuntimeError(f"vrlb sites changed: {seen ^ expected}")
print("Verified four vrlb sites; no unsupported instructions or truncated branches remain.")
