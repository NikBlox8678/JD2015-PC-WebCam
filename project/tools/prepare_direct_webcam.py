"""Prepare an owned native-camera variant, preserving the working Xenia checkout.

The copied source retains Xenia's BSD-3-Clause notice. Fail if upstream anchors
change rather than silently apply an incompatible transformation.
"""
from pathlib import Path
import sys
source,destination=map(Path,sys.argv[1:])
text=source.read_text()
def replace(old,new):
    global text
    assert text.count(old)==1,old
    text=text.replace(old,new)
replace('renderer_.Render(&body, placed ? 1 : 0,\n                       float(cvars::kinect_webcam_player_height), raw.data(),\n                       outlined ? &outline : nullptr);',
        'renderer_.Render(nullptr, 0, float(cvars::kinect_webcam_player_height), raw.data(), nullptr);')
replace('webcam.seen = pose && placement;', 'webcam.seen = pose != nullptr;')
replace('webcam.legs_seen = placement->legs_seen;', 'webcam.legs_seen = placement && placement->legs_seen;')
replace('webcam.distance = placement->t[2] * placement->mediapipe_scale;',
        'webcam.distance = placement ? placement->t[2] * placement->mediapipe_scale : 0;')
replace('webcam.play_distance = placement->play_distance;', 'webcam.play_distance = placement ? placement->play_distance : 0;')
replace('webcam.visibility[i] = pose->visibility[i];',
        'webcam.visibility[i] = pose->visibility[i];\n        webcam.presence[i] = pose->presence[i];\n        for (int axis=0;axis<3;++axis) webcam.world[i][axis]=pose->world[i][axis];')
start=text.index('  void MakeColor(')
body=text.index('{',start)
end=text.index('\n  // The room as the webcam',body)
text=text[:body]+'''{
    // Native mode: actual webcam video, aspect-preserving, GRBG Bayer.
    // No body warp, background reconstruction or silhouette masking.
    const float scale=std::min(float(kWidth)/frame.width,float(kHeight)/frame.height);
    const float left=(kWidth-frame.width*scale)*0.5f;
    const float top=(kHeight-frame.height*scale)*0.5f;
    for(int y=0;y<kHeight;++y) for(int x=0;x<kWidth;++x) {
      const float sx=(x-left)/scale,sy=(y-top)/scale;
      const int channel=(y&1)?((x&1)?1:2):((x&1)?0:1);
      out[y*kWidth+x]=(sx>=0 && sy>=0 && sx<frame.width && sy<frame.height)
        ? Sample(frame,sx,sy,channel):0;
    }
  }
''' +text[end:]
destination.parent.mkdir(parents=True,exist_ok=True)
if not destination.exists() or destination.read_text()!=text:
    destination.write_text(text,newline='\n')
