from common import ROOT,config,run
import shutil,subprocess
c=config()
for key,commit,patch,overlay in [
 ('xenia','7ae7fe3ebe9bd5021cd146875e7b547a8e0abf47','xenia-webcam.patch','xenia'),
 ('sdk_source','54dc932a01b044847f022810a6abbb9d4f8ca4d4','rexglue-kinect.patch','rexglue-sdk')]:
    repo=c[key]
    head=subprocess.check_output(['git','-C',str(repo),'rev-parse','HEAD'],text=True).strip()
    if head!=commit: raise SystemExit('Wrong dependency commit: '+str(repo))
    p=ROOT/'patches'/patch
    # A repeated invocation is safe; mixed/partially applied changes fail loudly.
    if subprocess.run(['git','-C',str(repo),'apply','--reverse','--check',str(p)],capture_output=True).returncode:
        run('git','-C',repo,'apply','--check',p)
        run('git','-C',repo,'apply',p)
    shutil.copytree(ROOT/'overlays'/overlay,repo,dirs_exist_ok=True)
print('Dependency patches ready.')
