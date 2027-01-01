"""Run from repo root with the staged WebMesh package, Playwright and Chromium."""
from pathlib import Path
import json,os,sys
from playwright.sync_api import sync_playwright
root=Path(sys.argv[1]).resolve()
results=Path(sys.argv[2])
results.mkdir(parents=True,exist_ok=True)
flags=['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader','--enable-unsafe-webgpu',
       '--enable-features=Vulkan','--disable-vulkan-surface','--use-vulkan=swiftshader']
def route(r):
    key=r.request.url.split('http://localhost/')[-1]
    if key=='test':
        r.fulfill(body='<!doctype html><title>Packet</title>',content_type='text/html',
                  headers={'Cross-Origin-Opener-Policy':'same-origin','Cross-Origin-Embedder-Policy':'require-corp'})
        return
    f=(root/key).resolve()
    if not f.is_relative_to(root):r.abort();return
    if key=='bench.js':f=Path(__file__).with_name('bench.js')
    if not f.is_file():r.abort();return
    r.fulfill(body=f.read_bytes(),content_type='application/wasm' if key.endswith('.wasm') else 'text/javascript')
def page(engine,options):
    b=engine.chromium.launch(executable_path=os.getenv('CHROMIUM','/usr/bin/chromium'),args=options)
    x=b.new_page();x.route('**/*',route);x.goto('http://localhost/test')
    x.evaluate("async()=>{window.bench=await import('/bench.js')}")
    return b,x
with sync_playwright() as engine:
    b,x=page(engine,[])
    probe=x.evaluate('()=>bench.fallback()')
    assert probe[1]=='scalar'
    print('default browser, synthetic SIMD miss:',probe,flush=True)
    b.close()
    b,x=page(engine,flags)
    for n in (list(map(int,sys.argv[3:])) or [1000,10000,50000,100000]):
        r=x.evaluate('args=>bench.test(...args)',[n,int(os.getenv('SAMPLES','30')),True,n==1000])
        (results/f'{n}.json').write_text(json.dumps(r,indent=2))
        assert all(a['initialDiff']['max']<=1 and a['movingDiff']['max']<=1 for a in r['paths'])
        if 'legacy' in r:assert r['legacy']['diff']['max']<=1
        print(n,[a['summary'] for a in r['paths']],flush=True)
    b.close()
    # Use a fresh page for the longer lifecycle exercise.
    b,x=page(engine,flags)
    cases=x.evaluate('()=>bench.conformance()')
    (results/'conformance.json').write_text(json.dumps(cases,indent=2))
    print('conformance:',cases,flush=True)
    b.close()
