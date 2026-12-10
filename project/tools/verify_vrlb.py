"""Compile and exercise the actual emitted vrlb bodies against std::rotl."""
from pathlib import Path
import re
import subprocess
import sys

project = Path(__file__).resolve().parents[1]
out = project.parent / "tests"
out.mkdir(exist_ok=True)
blocks = []
for path in (project / "generated/default").glob("*_recomp.*.cpp"):
    blocks.extend(re.findall(
        r'// vrlb v(\d+),v(\d+),v(\d+) \(JD2015 compatibility: [0-9A-F]+\)\n'
        r'(\tfor \(unsigned lane = 0; lane < 16; \+\+lane\) \{.*?\n\t\})',
        path.read_text(encoding="utf-8"), re.S))
assert len(blocks) == 4
source = '#include <bit>\n#include <cstdint>\n#include <cstdio>\n'
source += 'struct V { uint8_t u8[16]; };\nstruct Context {'
source += ''.join(f'V v{i};' for i in range(128)) + '};\nint main() {\n'
for dst, src, shift, body in blocks:
    source += '{ Context ctx{};\nfor(unsigned value=0;value<256;++value)'
    source += ' for(unsigned count=0;count<256;++count) {\n'
    source += 'for(unsigned lane=0;lane<16;++lane) {'
    source += f'ctx.v{src}.u8[lane]=uint8_t(value+lane);ctx.v{shift}.u8[lane]=uint8_t(count+lane);}}\n'
    source += body + '\n'
    source += 'for(unsigned lane=0;lane<16;++lane) '
    source += f'if(ctx.v{dst}.u8[lane]!=std::rotl(uint8_t(value+lane),int((count+lane)&7))) return 1;\n'
    source += '} }\n'
source += 'std::puts("vrlb: 4194304 byte comparisons passed"); }\n'
cpp, exe = out / "vrlb.cpp", out / "vrlb.exe"
cpp.write_text(source, encoding="utf-8")
subprocess.run([sys.argv[1], "-std=c++23", "-O2", str(cpp), "-o", str(exe)], check=True)
subprocess.run([str(exe)], check=True)
