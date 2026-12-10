import sys
from common import ROOT, config, environment, run
c=config(); environment(c)
mode=sys.argv[1] if len(sys.argv)>1 else 'game'
compiler=c['compiler_bin']
if mode=='sdl':
    run('cmake','-S',c['sdk_source']/'thirdparty/sdl3','-B',ROOT/'sdl-build','-G','Ninja',
        '-DCMAKE_BUILD_TYPE=Release','-DCMAKE_INSTALL_PREFIX='+str(c['sdl_install']),
        '-DSDL_SHARED=ON','-DSDL_STATIC=OFF','-DSDL_CAMERA=ON','-DSDL_TEST_LIBRARY=OFF',
        '-DSDL_TESTS=OFF','-DSDL_RENDER=OFF','-DSDL_OPENGL=OFF','-DSDL_OPENGLES=OFF')
    run('cmake','--build',ROOT/'sdl-build','--parallel','6')
    run('cmake','--install',ROOT/'sdl-build')
elif mode=='gpu':
    run('cmake','-S',c['sdk_source'],'-B',ROOT/'gpu-build','-G','Ninja',
        '-DCMAKE_BUILD_TYPE=Release','-DCMAKE_C_COMPILER='+str(compiler/'clang.exe'),
        '-DCMAKE_CXX_COMPILER='+str(compiler/'clang++.exe'),'-DCMAKE_CXX_FLAGS=-mmmx',
        '-DREXGLUE_BUILD_TESTS=OFF','-DCMAKE_INSTALL_PREFIX='+str(ROOT/'gpu-install'))
    run('cmake','--build',ROOT/'gpu-build','--target','rexgpu-xenos-vulkan','--parallel','6')
elif mode in ('game','test'):
    import hashlib,json
    xex=c['assets']/'default.xex'
    if hashlib.sha256(xex.read_bytes()).hexdigest()!='48aed58a7bcadb8b96ab0d72c8f6bfe95278b79907b8b2bbbdc19dc9126f6ffb':
        raise SystemExit('Unsupported default.xex revision; do not apply the fixed-address hooks.')
    manifest=ROOT/'project/jd2015_manifest.toml'
    text=manifest.read_text()
    import re
    text=re.sub(r'^game_root = .*$', 'game_root = '+json.dumps(c['assets'].as_posix()),text,flags=re.M)
    text=re.sub(r'^file_path = .*$', 'file_path = '+json.dumps(xex.as_posix()),text,flags=re.M)
    manifest.write_text(text)
    tool=c['sdk_package']/'bin/rexglue.exe'
    run(tool,'codegen',manifest,cwd=ROOT/'project')
    run(sys.executable,ROOT/'project/tools/fix_codegen.py')
    run(sys.executable,ROOT/'project/tools/verify_vrlb.py',compiler/'clang++.exe')
    gpu=c['sdk_source']/'out/win-amd64/rexgpu-xenos-vulkan.dll'
    if not gpu.exists(): raise SystemExit('Build the patched GPU first: python tools/build.py gpu')
    run('cmake','-S',ROOT/'project','-B',ROOT/'build','-G','Ninja',
        '-DCMAKE_BUILD_TYPE=Release','-DCMAKE_C_COMPILER='+str(compiler/'clang.exe'),
        '-DCMAKE_CXX_COMPILER='+str(compiler/'clang++.exe'),'-DCMAKE_CXX_FLAGS=-mmmx',
        '-DCMAKE_PREFIX_PATH='+str(c['sdk_package']),'-DSDL3_DIR='+str(c['sdl_install']/'cmake'),
        '-DJD2015_XENIA='+str(c['xenia']),'-DJD2015_SDK_SOURCE='+str(c['sdk_source']),
        '-DJD2015_PATCHED_GPU='+str(gpu),'-DPython3_EXECUTABLE='+sys.executable)
    run('cmake','--build',ROOT/'build','--parallel','6')
    if mode=='test': run('ctest','--test-dir',ROOT/'build','--output-on-failure')
else: raise SystemExit('Usage: python tools/build.py [sdl|gpu|game|test]')
