import os, sys, json, time
sys.path.insert(0, os.path.join(os.path.dirname(__file__), 'pydeps'))
from playwright.sync_api import sync_playwright
EDGE = r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'
HOST = 'http://192.168.2.1'; OUT = os.path.join(os.path.dirname(__file__), '..', 'tests', 'router-v2')
def snap(p):
    return {'min':p.locator('#ts-interval').get_attribute('min'),'note':p.locator('#ts-refresh-note').inner_text(),'presets':p.locator('[data-interval]').evaluate_all("els=>els.map(e=>[e.dataset.interval,e.disabled])"),'msg':p.locator('#ts-msg').inner_text(),'pid':p.locator('#ts-state-sub').inner_text()}
with sync_playwright() as pw:
    b=pw.chromium.launch(executable_path=EDGE,headless=True,args=['--no-sandbox']); ctx=b.new_context(viewport={'width':1440,'height':1050},locale='zh-CN'); p=ctx.new_page(); errs=[]
    p.on('pageerror', lambda e: errs.append('pageerror '+str(e))); p.on('console', lambda m: errs.append('console '+m.type+': '+m.text) if m.type=='error' and '403' not in m.text else None)
    p.goto(HOST+'/cgi-bin/luci/',wait_until='domcontentloaded',timeout=30000); p.fill('#cbi-input-user','root'); p.fill('#cbi-input-password',os.environ['TS_ROUTER_PASS']); p.click('input[type=submit]'); p.wait_for_timeout(1600)
    p.goto(HOST+'/cgi-bin/luci/admin/services/turing-screen',wait_until='domcontentloaded',timeout=30000); p.wait_for_selector('#ts-apply',timeout=20000); p.wait_for_function("document.querySelector('#ts-preview-meta').textContent.indexOf('实际采样')>=0",timeout=25000); p.wait_for_timeout(300)
    print('DELTA_ON_INITIAL', json.dumps(snap(p),ensure_ascii=False))
    p.locator('details.ts-advanced summary').click(); p.wait_for_timeout(250)
    print('DETAILS_OPEN', p.locator('details.ts-advanced').get_attribute('open'))
    p.uncheck('#ts-delta'); p.wait_for_timeout(250); print('FULL_MODE_UI', json.dumps(snap(p),ensure_ascii=False))
    p.fill('#ts-interval','0.15'); p.click('#ts-apply'); p.wait_for_timeout(400); print('FULL_REJECTED', json.dumps(snap(p),ensure_ascii=False))
    print('STILL_NO_CONFIG_SAVED_CHECK_BY_SSH_DONE_ELSEWHERE')
    p.check('#ts-delta'); p.wait_for_timeout(250); p.fill('#ts-interval','0.05'); p.click('#ts-apply'); p.wait_for_timeout(400); print('DELTA_REJECTED', json.dumps(snap(p),ensure_ascii=False))
    p.check('#ts-delta'); p.wait_for_timeout(200); print('EDITABLE_STILL', p.locator('#ts-apply').is_enabled(), 'errors', json.dumps(errs,ensure_ascii=False))
    p.screenshot(path=os.path.join(OUT,'luci-v2-validation.png'),full_page=True)
    ctx.close(); b.close()