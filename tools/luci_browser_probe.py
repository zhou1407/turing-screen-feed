import os, sys, json, time
sys.path.insert(0, os.path.join(os.path.dirname(__file__), 'pydeps'))
from playwright.sync_api import sync_playwright
EDGE = r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'
HOST = 'http://192.168.2.1'; OUT = os.path.join(os.path.dirname(__file__), '..', 'tests', 'router-v5')
with sync_playwright() as pw:
    browser = pw.chromium.launch(executable_path=EDGE, headless=True, args=['--no-sandbox'])
    ctx = browser.new_context(viewport={'width':1440,'height':1200}, locale='zh-CN')
    page = ctx.new_page(); errors=[]
    page.on('console', lambda m: errors.append('console '+m.type+': '+m.text) if m.type=='error' else None)
    page.on('pageerror', lambda e: errors.append('pageerror '+str(e)))
    page.goto(HOST+'/cgi-bin/luci/', wait_until='domcontentloaded', timeout=30000)
    page.fill('#cbi-input-user', 'root'); page.fill('#cbi-input-password', os.environ['TS_ROUTER_PASS'])
    page.click('input[type=submit]'); page.wait_for_timeout(2500)
    print('after login URL', page.url, 'title', page.title())
    page.goto(HOST+'/cgi-bin/luci/admin/services/turing-screen', wait_until='domcontentloaded', timeout=30000)
    page.wait_for_timeout(3500)
    print('after page URL', page.url, 'title', page.title())
    print('BODY', page.locator('body').inner_text()[:2000])
    print('ERRORS', json.dumps(errors, ensure_ascii=False)[:1500])
    page.screenshot(path=os.path.join(OUT,'luci-initial.png'), full_page=True)
    ctx.close(); browser.close()
