import json, os, pathlib, runpy, shutil, subprocess, sys
ROOT=pathlib.Path(__file__).resolve().parents[1]
def config():
    path=ROOT/'local.json'
    if not path.exists(): raise SystemExit('Copy config.example.json to local.json and set your paths.')
    result=json.loads(path.read_text(encoding='utf-8-sig'))
    for key in ('xenia','sdk_source','sdk_package','compiler_bin','sdl_install','assets','models','state'):
        result[key]=(ROOT/result[key]).resolve()
    return result
def run(*args,**kwargs): subprocess.run([str(x) for x in args],check=True,**kwargs)
def environment(cfg):
    # Xenia's helper locates VS/MSVC and imports its developer environment.
    os.chdir(cfg['xenia'])
    os.environ['TEMP']=os.environ['TMP']=str(ROOT/'temp')
    (ROOT/'temp').mkdir(exist_ok=True)
    runpy.run_path(str(cfg['xenia']/'xenia-build.py'),run_name='jd2015_build_environment')
    os.environ['PATH']=str(cfg['compiler_bin'])+os.pathsep+str(pathlib.Path(sys.executable).parent)+os.pathsep+os.environ['PATH']
    os.chdir(ROOT)
