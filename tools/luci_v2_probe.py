import os, sys, json, time
sys.path.insert(0, os.path.join(os.path.dirname(__file__), 'pydeps'))
from playwright.sync_api import sync_playwright
EDGE = r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'
HOST = 'http://192.168.2.1'; OUT = os.path.join(os.path.dirname(__file__), '..', 'tests', 'router-v2')
os.makedirs(OUT, exist_ok=True)
with sync_playwright() as pw:
    b=pw.chromium.launch(executable_path=EDGE,headless=True,args=['--no-sandbox']); ctx=b.new_context(viewport={'width':1440,'height':1050},locale='zh-CN'); p=ctx.new_page(); errs=[]
    p.on('pageerror', lambda e: errs.append('pageerror '+str(e)))
    p.on('console', lambda m: errs.append('console '+m.type+': '+m.text) if m.type=='error' and '403' not in m.text else None)
    p.goto(HOST+'/cgi-bin/luci/',wait_until='domcontentloaded',timeout=30000); p.fill('#cbi-input-user','root'); p.fill('#cbi-input-password',os.environ['TS_ROUTER_PASS']); p.click('input[type=submit]'); p.wait_for_timeout(1600)
    p.goto(HOST+'/cgi-bin/luci/admin/services/turing-screen',wait_until='domcontentloaded',timeout=30000); p.wait_for_selector('#ts-apply',timeout=20000); p.wait_for_function("document.querySelector('#ts-preview-meta').textContent.indexOf('实际采样')>=0",timeout=25000); p.wait_for_timeout(500)
    print('STATE', p.locator('#ts-state-title').inner_text(), '|', p.locator('#ts-state-sub').inner_text(), '| pid shown in meta', p.locator('#ts-version').inner_text())
    print('VALUES', {k:p.locator(k).input_value() for k in ['#ts-iface','#ts-interval','#ts-brightness','#ts-disk']}, 'diskCheck',p.is_checked('#ts-show-disk'),'memCheck',p.is_checked('#ts-show-memory'),'threadControls',p.locator('#ts-top-n,#ts-show-threads').count())
    print('DISK_OPTIONS', p.locator('#ts-disk option').all_inner_texts())
    print('REFRESH_NOTE', p.locator('#ts-refresh-note').inner_text(), 'min',p.locator('#ts-interval').get_attribute('min'), 'presetsDisabled',p.locator('[data-interval]').evaluate_all("els=>els.map(e=>[e.dataset.interval,e.disabled])"))
    print('METRICS_META', p.locator('#ts-preview-meta').inner_text(), '| disk',p.locator('#ts-m-disk').inner_text(), '| cpu',p.locator('#ts-m-cpu').inner_text(),'| mem',p.locator('#ts-m-mem').inner_text())
    print('HERO_TITLE_COLOR', p.locator('.ts-hero h2').evaluate("e=>getComputedStyle(e).color"), 'tempCards', p.locator('input[data-temp-id]:checked').count(), 'footerDisplay', p.locator('.cbi-page-actions').evaluate_all("els=>els.map(e=>getComputedStyle(e).display)"))
    print('PAGE_ERRORS', json.dumps(errs,ensure_ascii=False))
    p.screenshot(path=os.path.join(OUT,'luci-v2-initial.png'),full_page=True)
    ctx.close(); b.close()