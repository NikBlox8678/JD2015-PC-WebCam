"""Audit the Git index before publishing; ignores are not the security boundary."""
from pathlib import Path
import re,subprocess
root=Path(__file__).resolve().parents[1]
names=subprocess.check_output(['git','-C',str(root),'ls-files','-z']).decode().split('\0')
patterns=[r'gh[pousr]_[A-Za-z0-9]{20,}',r'github_pat_[A-Za-z0-9_]+',r'-----BEGIN [A-Z0-9 ]*PRIVATE KEY-----',r'[A-Za-z]:[/\\]Users[/\\]']
bad=[];size=0;count=0
for name in filter(None,names):
    path=Path(name)
    if (name.startswith(('private/','deps/','build/','project/generated/')) or
        path.name=='local.json' or path.suffix.lower() in ('.xex','.ipk','.iso','.mp4','.dll','.exe','.onnx','.ico')):
        bad.append(name+': excluded content');continue
    content=subprocess.check_output(['git','-C',str(root),'show',':'+name])
    count+=1;size+=len(content)
    text=content.decode('utf-8')
    if any(re.search(pattern,text) for pattern in patterns):bad.append(name+': personal path or credential pattern')
if bad:raise SystemExit('\n'.join(bad))
print(f'Publication audit passed: {count} indexed text files, {size} bytes; no game binaries/generated files, local settings, media or credential patterns.')
