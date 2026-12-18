import os, sys, json, time, re
sys.path.insert(0, os.path.join(os.path.dirname(__file__), 'pydeps'))
from playwright.sync_api import sync_playwright
EDGE = r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'
HOST = 'http://192.168.2.1'; OUT = os.path.join(os.path.dirname(__file__), '..', 'tests', 'router-v5')
with sync_playwright() as pw:
    browser = pw.chromium.launch(executable_path=EDGE, headless=True, args=['--no-sandbox'])
    ctx = browser.new_context(viewport={'width':1440,'height':1050}, locale='zh-CN')
    page = ctx.new_page(); errors=[]; bad=[]
    page.on('console', lambda m: errors.append(m.type+': '+m.text) if m.type=='error' else None)
    page.on('pageerror', lambda e: errors.append('pageerror '+str(e)))
    page.on('response', lambda r: bad.append((r.status,r.url)) if r.status>=400 and '/cgi-bin/luci/' not in r.url else None)
    def login():
        page.goto(HOST+'/cgi-bin/luci/', wait_until='domcontentloaded', timeout=30000)
        page.fill('#cbi-input-user', 'root'); page.fill('#cbi-input-password', os.environ['TS_ROUTER_PASS']); page.click('input[type=submit]'); page.wait_for_timeout(1800)
        page.goto(HOST+'/cgi-bin/luci/admin/services/turing-screen', wait_until='domcontentloaded', timeout=30000)
        page.wait_for_selector('#ts-apply', timeout=20000); page.wait_for_function("document.querySelector('#ts-preview-meta').textContent.indexOf('实际采样')>=0", timeout=20000)
    login()
    print('FINAL_BEFORE', page.locator('#ts-state-sub').inner_text(), '|', page.locator('#ts-msg').inner_text())
    print('FINAL_BEFORE_VALUES', {k: page.locator(k).input_value() for k in ['#ts-iface','#ts-interval','#ts-brightness','#ts-top-n']})
    # Restore production settings through real browser controls.
    page.select_option('#ts-iface', 'br-lan'); page.click('button[data-interval="0.5"]'); page.fill('#ts-brightness', '80'); page.select_option('#ts-top-n', '5')
    page.locator('input[data-temp-id]').evaluate_all("els=>els.forEach(e=>{const want=e.dataset.tempId!=='thermal_zone0' && e.dataset.tempId!=='thermal_zone1' && (e.dataset.tempId==='hwmon0/temp1_input'||e.dataset.tempId==='hwmon1/temp1_input'||e.dataset.tempId==='hwmon3/temp1_input'||e.dataset.tempId==='hwmon4/temp1_input'); if(e.checked!==want){e.click();}})")
    for sel in ['#ts-enabled','#ts-show-memory','#ts-show-threads','#ts-delta']:
        if not page.is_checked(sel): page.check(sel)
    page.wait_for_timeout(250)
    print('FINAL_EDITED', {k: page.locator(k).input_value() for k in ['#ts-iface','#ts-interval','#ts-brightness','#ts-top-n']}, page.locator('#ts-temp-warn').inner_text())
    t0=time.time(); page.click('#ts-apply')
    page.wait_for_function("document.querySelector('#ts-msg').textContent.indexOf('已保存并应用')>=0", timeout=30000)
    print('FINAL_APPLY_SECONDS', round(time.time()-t0,2))
    print('FINAL_MSG', page.locator('#ts-msg').inner_text(), '|', page.locator('#ts-state-sub').inner_text())
    page.wait_for_timeout(1000); print('FINAL_META', page.locator('#ts-preview-meta').inner_text())
    page.screenshot(path=os.path.join(OUT,'luci-final.png'), full_page=True)
    page.reload(wait_until='domcontentloaded'); page.wait_for_selector('#ts-apply', timeout=20000); page.wait_for_function("document.querySelector('#ts-preview-meta').textContent.indexOf('实际采样')>=0", timeout=20000)
    print('FINAL_RELOADED', page.locator('#ts-state-sub').inner_text(), {k: page.locator(k).input_value() for k in ['#ts-iface','#ts-interval','#ts-brightness','#ts-top-n']})
    print('FINAL_CHECKED', page.locator('input[data-temp-id]').evaluate_all("(els)=>els.filter(e=>e.checked).map(e=>e.dataset.tempId)"), 'enabled=', page.is_checked('#ts-enabled'), 'delta=', page.is_checked('#ts-delta'))
    print('FINAL_META2', page.locator('#ts-preview-meta').inner_text(), '|', page.locator('#ts-m-temps').inner_text())
    print('FINAL_CONSOLE_ERRORS', json.dumps(errors, ensure_ascii=False), 'HTTP_ERRORS', json.dumps(bad, ensure_ascii=False))
    ctx.close(); browser.close()
