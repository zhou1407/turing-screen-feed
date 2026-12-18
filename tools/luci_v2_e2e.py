import os, sys, json, time
sys.path.insert(0, os.path.join(os.path.dirname(__file__), 'pydeps'))
from playwright.sync_api import sync_playwright
EDGE = r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'
HOST = 'http://192.168.2.1'; OUT = os.path.join(os.path.dirname(__file__), '..', 'tests', 'router-v2')
def info(p):
    return {'state':p.locator('#ts-state-title').inner_text()+' | '+p.locator('#ts-state-sub').inner_text(),'msg':p.locator('#ts-msg').inner_text(),'iface':p.locator('#ts-iface').input_value(),'interval':p.locator('#ts-interval').input_value(),'brightness':p.locator('#ts-brightness').input_value(),'disk':p.locator('#ts-disk').input_value(),'showmem':p.is_checked('#ts-show-memory'),'showdisk':p.is_checked('#ts-show-disk'),'delta':p.is_checked('#ts-delta'),'enabled':p.is_checked('#ts-enabled'),'temps':p.locator('input[data-temp-id]:checked').evaluate_all('els=>els.map(e=>e.dataset.tempId)'),'min':p.locator('#ts-interval').get_attribute('min'),'note':p.locator('#ts-refresh-note').inner_text(),'meta':p.locator('#ts-preview-meta').inner_text()}
def openpage(p):
    p.goto(HOST+'/cgi-bin/luci/admin/services/turing-screen',wait_until='domcontentloaded',timeout=30000); p.wait_for_selector('#ts-apply',timeout=20000); p.wait_for_function("document.querySelector('#ts-preview-meta').textContent.indexOf('实际采样')>=0",timeout=25000); p.wait_for_timeout(350)
with sync_playwright() as pw:
    b=pw.chromium.launch(executable_path=EDGE,headless=True,args=['--no-sandbox']); ctx=b.new_context(viewport={'width':1440,'height':1050},locale='zh-CN'); p=ctx.new_page(); errs=[]
    p.on('pageerror', lambda e: errs.append('pageerror '+str(e))); p.on('console', lambda m: errs.append('console '+m.type+': '+m.text) if m.type=='error' and '403' not in m.text else None)
    p.goto(HOST+'/cgi-bin/luci/',wait_until='domcontentloaded',timeout=30000); p.fill('#cbi-input-user','root'); p.fill('#cbi-input-password',os.environ['TS_ROUTER_PASS']); p.click('input[type=submit]'); p.wait_for_timeout(1600)
    openpage(p); print('PHASE1_BEFORE', json.dumps(info(p),ensure_ascii=False))
    p.locator('details.ts-advanced summary').click(); p.wait_for_timeout(150)
    p.select_option('#ts-disk','/overlay'); p.fill('#ts-interval','0.3'); p.uncheck('#ts-show-memory'); p.wait_for_timeout(200)
    p.click('#ts-apply'); p.wait_for_function("document.querySelector('#ts-msg').textContent.indexOf('已保存并应用')>=0",timeout=45000); p.wait_for_timeout(1200)
    print('PHASE1_AFTER', json.dumps(info(p),ensure_ascii=False)); print('PHASE1_DISK_METRIC',p.locator('#ts-m-disk').inner_text(),'MEM_CARD',p.locator('#ts-m-mem').count())
    p.evaluate('window.scrollTo(0,0)'); p.wait_for_timeout(250); p.screenshot(path=os.path.join(OUT,'luci-v2-edited-top.png'),full_page=False)
    p.reload(wait_until='domcontentloaded'); p.wait_for_selector('#ts-apply',timeout=20000); p.wait_for_function("document.querySelector('#ts-preview-meta').textContent.indexOf('实际采样')>=0",timeout=25000); p.wait_for_timeout(700)
    print('PHASE1_RELOADED', json.dumps(info(p),ensure_ascii=False))
    # restore desired configuration using real browser controls
    p.locator('details.ts-advanced summary').click(); p.wait_for_timeout(150)
    p.select_option('#ts-iface','br-lan'); p.select_option('#ts-disk','auto'); p.fill('#ts-interval','0.5'); p.fill('#ts-brightness','80'); p.check('#ts-show-memory'); p.check('#ts-show-disk'); p.check('#ts-delta')
    p.locator('input[data-temp-id]').evaluate_all("els=>els.forEach(e=>{const want=['hwmon0/temp1_input','hwmon1/temp1_input','hwmon3/temp1_input','hwmon4/temp1_input'].includes(e.dataset.tempId); if(e.checked!==want){e.click();}})")
    if not p.is_checked('#ts-enabled'): p.check('#ts-enabled')
    p.wait_for_timeout(300); print('RESTORE_EDITED', json.dumps(info(p),ensure_ascii=False))
    p.click('#ts-apply'); p.wait_for_function("document.querySelector('#ts-msg').textContent.indexOf('已保存并应用')>=0",timeout=45000); p.wait_for_timeout(1300)
    print('FINAL_AFTER', json.dumps(info(p),ensure_ascii=False)); p.evaluate('window.scrollTo(0,0)'); p.wait_for_timeout(250); p.screenshot(path=os.path.join(OUT,'luci-v2-final-top.png'),full_page=False)
    p.reload(wait_until='domcontentloaded'); p.wait_for_selector('#ts-apply',timeout=20000); p.wait_for_function("document.querySelector('#ts-preview-meta').textContent.indexOf('实际采样')>=0",timeout=25000); p.wait_for_timeout(700)
    print('FINAL_RELOADED', json.dumps(info(p),ensure_ascii=False)); p.evaluate('window.scrollTo(0,0)'); p.wait_for_timeout(250); p.screenshot(path=os.path.join(OUT,'luci-v2-final-top.png'),full_page=False)
    print('ERRORS', json.dumps(errs,ensure_ascii=False))
    ctx.close(); b.close()