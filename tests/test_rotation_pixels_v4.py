from PIL import Image, ImageChops
import os, sys
root=os.path.abspath(sys.argv[1] if len(sys.argv)>1 else 'turing-screen/tests/output-v4-final')
fails=0
for rot in (0,90,180,270):
    v=Image.open(os.path.join(root,f'rot-{rot}.png')).convert('RGB'); r=Image.open(os.path.join(root,f'rot-{rot}-raw.png')).convert('RGB')
    want=(480,320) if rot in (0,180) else (320,480)
    assert r.size==(480,320) and v.size==want, (rot,r.size,v.size)
    if rot==0: got=r.copy()
    elif rot==180: got=r.transpose(Image.Transpose.ROTATE_180)
    elif rot==90: got=r.transpose(Image.Transpose.ROTATE_270)
    else: got=r.transpose(Image.Transpose.ROTATE_90)
    diff=ImageChops.difference(got,v); bad=sum(1 for p in diff.get_flattened_data() if p!=(0,0,0))
    ok=got.size==v.size and bad==0; fails += not ok
    print(f'rotation {rot:3d}: view={v.width}x{v.height} raw={r.width}x{r.height} inverse-transform pixels mismatch={bad} -> {"PASS" if ok else "FAIL"}')
print('RESULT:', 'ROTATION PIXEL TESTS PASSED' if fails==0 else 'FAILED', 'failures', fails)
raise SystemExit(1 if fails else 0)