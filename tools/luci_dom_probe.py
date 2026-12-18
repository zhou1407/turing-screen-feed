import os, sys, json
sys.path.insert(0, os.path.join(os.path.dirname(__file__), 'pydeps'))
from playwright.sync_api import sync_playwright
EDGE = r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'
with sync_playwright() as pw:
    b=pw.chromium.launch(executable_path=EDGE,headless=True,args=['--no-sandbox']); p=b.new_page(viewport={'width':1440,'height':1000}); p.goto('http://192.168.2.1/cgi-bin/luci/',wait_until='domcontentloaded'); p.fill('#cbi-input-user','root'); p.fill('#cbi-input-password',os.environ['TS_ROUTER_PASS']); p.click('input[type=submit]'); p.wait_for_timeout(1800); p.goto('http://192.168.2.1/cgi-bin/luci/admin/services/turing-screen',wait_until='domcontentloaded'); p.wait_for_selector('#ts-apply'); p.wait_for_timeout(1200)
    info=p.locator('button').evaluate_all("els=>els.map(e=>{let a=e,path=[];for(let i=0;i<4&&a;i++,a=a.parentElement){path.push(a.tagName+'.'+(a.className||'').toString().slice(0,100)+'#'+a.id)}return {text:e.innerText.trim(),id:e.id,cls:e.className,hidden:getComputedStyle(e).display,path}})")
    for x in info:
        if x['id'] not in ('ts-apply','ts-reset','ts-refresh'): print(json.dumps(x,ensure_ascii=False))
    print('TAGS', p.locator('body > *').evaluate_all("els=>els.map(e=>e.tagName+'#'+e.id+'.'+e.className)"))
    b.close()
