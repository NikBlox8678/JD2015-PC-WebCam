import os, subprocess
from common import ROOT,config
c=config()
for path in [c['assets']/'default.xex',c['models']/'pose_detector.onnx',c['models']/'pose_landmarks_detector.onnx',c['models']/'onnxruntime.dll',ROOT/'build/jd2015.exe']:
    if not path.exists(): raise SystemExit('Missing required file: '+str(path))
c['state'].mkdir(parents=True,exist_ok=True)
env=os.environ.copy()
env.update(JD2015_MODELS=str(c['models']),JD2015_STATE=str(c['state']),JD2015_CAMERA=c.get('camera',''),JD2015_HEIGHT=str(c.get('height',1.45)))
env.pop('JD2015_WEBCAM_REPLAY',None)
args=[str(ROOT/'build/jd2015.exe'),'--title.game_root='+str(c['assets']),'--app.root='+str(c['state']),
 '--gpu.driver=vulkan','--gpu.xenos.readback_resolve=full','--gpu.xenos.readback_memexport=true',
 '--gpu.xenos.allow_invalid_fetch_constants=true','--hid.drivers=sdl3','--hid.mnk_mode=true','--hid.shared_pads=true',
 '--hid.keybind_a=Space','--hid.keybind_b=Backspace','--hid.keybind_y=T,P','--hid.keybind_x=L',
 '--hid.keybind_start=Return','--hid.keybind_back=Tab','--hid.keybind_dpad_up=Up','--hid.keybind_dpad_down=Down',
 '--hid.keybind_dpad_left=Left','--hid.keybind_dpad_right=Right','--log.level=info']
with (c['state']/'stdout.log').open('wb') as stdout,(c['state']/'stderr.log').open('wb') as stderr:
    p=subprocess.Popen(args,cwd=ROOT/'build',env=env,stdout=stdout,stderr=stderr)
print('JD2015 launched, PID',p.pid,'; logs:',c['state'])
