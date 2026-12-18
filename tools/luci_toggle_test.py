import os, sys, json, time
sys.path.insert(0, os.path.join(os.path.dirname(__file__), 'pydeps'))
from playwright.sync_api import sync_playwright
EDGE = r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'
HOST = 'http://192.168.2.1'; OUT = os.path.join(os.path.dirname(__file__), '..', 'tests', 'router-v5')
with sync_playwright() as pw:
    b=pw.chromium.launch(executable_path=EDGE,headless=True,args=['--no-sandbox']); ctx=b.new_context(viewport={'width':1440,'height':1050},locale='zh-CN'); p=ctx.new_page(); errs=[]
    p.on('pageerror', lambda e: errs.append(str(e)))
    p.goto(HOST+'/cgi-bin/luci/',wait_until='domcontentloaded',timeout=30000); p.fill('#cbi-input-user','root'); p.fill('#cbi-input-password',os.environ['TS_ROUTER_PASS']); p.click('input[type=submit]'); p.wait_for_timeout(1800)
    p.goto(HOST+'/cgi-bin/luci/admin/services/turing-screen',wait_until='domcontentloaded',timeout=30000); p.wait_for_selector('#ts-apply',timeout=20000); p.wait_for_function("document.querySelector('#ts-preview-meta').textContent.indexOf('实际采样')>=0",timeout=25000)
    print('TOGGLE_START', p.locator('#ts-state-sub').inner_text(), p.locator('#ts-msg').inner_text(), 'enabled', p.is_checked('#ts-enabled'))
    print('FOOTER_VISIBLE', p.locator('.cbi-page-actions').evaluate_all("els=>els.map(e=>getComputedStyle(e).display)"), 'our_apply_visible', p.locator('#ts-apply').is_visible(), 'our_text', p.locator('#ts-apply').inner_text())
    # Disable by real click; expect process to stop and device released.
    p.uncheck('#ts-enabled'); t0=time.time(); p.click('#ts-apply'); p.wait_for_function("document.querySelector('#ts-msg').textContent.indexOf('屏幕服务已禁用')>=0",timeout=30000)
    print('DISABLED_SECONDS', round(time.time()-t0,2), 'MSG', p.locator('#ts-msg').inner_text(), '|', p.locator('#ts-state-sub').inner_text(), '| class', p.locator('#ts-state').get_attribute('class'))
    p.screenshot(path=os.path.join(OUT,'luci-disabled.png'),full_page=False)
    # Re-enable via real click; must come back with a fresh PID and a bound ttyACM device.
    p.check('#ts-enabled'); t0=time.time(); p.click('#ts-apply'); p.wait_for_function("document.querySelector('#ts-msg').textContent.indexOf('已保存并应用')>=0",timeout=30000); print('REENABLED_SECONDS', round(time.time()-t0,2), 'MSG', p.locator('#ts-msg').inner_text(), '|', p.locator('#ts-state-sub').inner_text())
    p.wait_for_timeout(1300); print('FINAL_META', p.locator('#ts-preview-meta').inner_text())
    p.evaluate('window.scrollTo(0,0)'); p.wait_for_timeout(300); p.screenshot(path=os.path.join(OUT,'luci-final-top.png'),full_page=False); p.screenshot(path=os.path.join(OUT,'luci-final.png'),full_page=True)
    p.reload(wait_until='domcontentloaded'); p.wait_for_selector('#ts-apply'); p.wait_for_function("document.querySelector('#ts-preview-meta').textContent.indexOf('实际采样')>=0",timeout=25000); p.wait_for_timeout(300); p.evaluate('window.scrollTo(0,0)'); p.screenshot(path=os.path.join(OUT,'luci-final-top.png'),full_page=False); p.screenshot(path=os.path.join(OUT,'luci-final.png'),full_page=True)
    print('RELOADED', p.locator('#ts-state-sub').inner_text(), 'enabled', p.is_checked('#ts-enabled'), 'values', {k:p.locator(k).input_value() for k in ['#ts-iface','#ts-interval','#ts-brightness','#ts-top-n']})
    print('PAGE_ERRORS', json.dumps(errs,ensure_ascii=False), 'selectCount', p.locator('select').count(), 'footerDisplay', p.locator('.cbi-page-actions').evaluate_all("els=>els.map(e=>getComputedStyle(e).display)"))
    b.close()
