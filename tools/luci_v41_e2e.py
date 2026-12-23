import os, sys, json, time
sys.path.insert(0, os.path.join(os.path.dirname(__file__), 'pydeps'))
from playwright.sync_api import sync_playwright
EDGE = r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'
HOST = 'http://192.168.2.1'; OUT = os.path.join(os.path.dirname(__file__), '..', 'tests', 'router-v41')
os.makedirs(OUT,exist_ok=True)
def info(p):
    return {'state':p.locator('#ts-state-title').inner_text()+' | '+p.locator('#ts-state-sub').inner_text(),'msg':p.locator('#ts-msg').inner_text(),'version':p.locator('#ts-version').inner_text(),'iface':p.locator('#ts-iface').input_value(),'wan_iface':p.locator('#ts-wan-iface').input_value(),'showwan':p.is_checked('#ts-show-wan'),'rotation':p.locator('#ts-rotation').input_value(),'interval':p.locator('#ts-interval').input_value(),'brightness':p.locator('#ts-brightness').input_value(),'disk':p.locator('#ts-disk').input_value(),'showmem':p.is_checked('#ts-show-memory'),'showdisk':p.is_checked('#ts-show-disk'),'delta':p.is_checked('#ts-delta'),'enabled':p.is_checked('#ts-enabled'),'temps':p.locator('input[data-temp-id]:checked').evaluate_all('els=>els.map(e=>e.dataset.tempId)'),'natural':p.locator('#ts-preview-img').evaluate('e=>[e.naturalWidth,e.naturalHeight]'),'wan_rx_title':p.locator('#ts-m-wanrx').get_attribute('title'),'wan_tx_title':p.locator('#ts-m-wantx').get_attribute('title'),'lan_title':p.locator('#ts-m-lan').inner_text(),'meta':p.locator('#ts-preview-meta').inner_text(),'min':p.locator('#ts-interval').get_attribute('min')}
def wait_page(p):
    p.wait_for_selector('#ts-apply',timeout=20000); p.wait_for_function("document.querySelector('#ts-preview-meta').textContent.indexOf('实际采样')>=0",timeout=25000); p.wait_for_timeout(600)
def pidof(inf): return inf['state'].split('PID ')[1].split(' ')[0]
def apply_and_reload(p, oldpid, image):
    p.click('#ts-apply')
    p.wait_for_function("old => (function(){var sub=document.querySelector('#ts-state-sub').textContent;var msg=document.querySelector('#ts-msg').textContent;return sub.indexOf('PID '+old+' ') < 0 && msg.indexOf('已保存并应用')>=0;})()",arg=int(oldpid),timeout=45000)
    p.wait_for_function("document.querySelector('#ts-preview-img').complete && document.querySelector('#ts-preview-img').naturalWidth>0",timeout=20000); p.wait_for_timeout(700)
    a=info(p); p.screenshot(path=os.path.join(OUT,image),full_page=False)
    assert pidof(a)!=oldpid and a['version']=='v4.1.0'
    p.reload(wait_until='domcontentloaded'); wait_page(p); r=info(p); assert pidof(r)==pidof(a) and r['version']=='v4.1.0'
    return a,r
with sync_playwright() as pw:
    b=pw.chromium.launch(executable_path=EDGE,headless=True,args=['--no-sandbox']); ctx=b.new_context(viewport={'width':1440,'height':1050},locale='zh-CN'); p=ctx.new_page(); errs=[]
    p.on('pageerror', lambda e: errs.append('pageerror '+str(e))); p.on('console', lambda m: errs.append('console '+m.type+': '+m.text) if m.type=='error' and '403' not in m.text else None)
    p.goto(HOST+'/cgi-bin/luci/',wait_until='domcontentloaded',timeout=30000); p.fill('#cbi-input-user','root'); p.fill('#cbi-input-password',os.environ['TS_ROUTER_PASS']); p.click('input[type=submit]'); p.wait_for_timeout(1600)
    p.goto(HOST+'/cgi-bin/luci/admin/services/turing-screen',wait_until='domcontentloaded',timeout=30000); wait_page(p); initial=info(p); print('INITIAL',json.dumps(initial,ensure_ascii=False)); assert initial['version']=='v4.1.0' and initial['wan_iface']=='auto' and initial['showwan'] and initial['iface']=='br-lan' and initial['rotation']=='90' and initial['interval']=='1' and initial['brightness']=='80' and initial['showmem'] and initial['showdisk'] and initial['delta'] and initial['enabled'] and len(initial['temps'])==6 and initial['natural']==[320,480] and 'eth3 独立 WAN RX' in initial['wan_rx_title'] and '5 个桥成员汇总' in p.locator('#ts-m-rx').get_attribute('title')
    oldpid=pidof(initial)
    # 1) Pin the WAN counter to eth0 through the actual browser form.
    p.locator('#ts-wan-iface').scroll_into_view_if_needed(); p.select_option('#ts-wan-iface','eth0'); print('BEFORE_ETH0_APPLY',p.locator('#ts-wan-iface').input_value()); a,r=apply_and_reload(p,oldpid,'luci-v41-e2e-wan-eth0.png'); oldpid=pidof(r); print('APPLIED_EXPLICIT_WAN',json.dumps(r,ensure_ascii=False)); assert r['wan_iface']=='eth0' and r['showwan'] and 'eth0 独立 WAN RX' in r['wan_rx_title'] and r['iface']=='br-lan' and r['rotation']=='90' and len(r['temps'])==6
    # 2) Switch the WAN card off and verify the browser/server agree.
    p.uncheck('#ts-show-wan'); a,r=apply_and_reload(p,oldpid,'luci-v41-e2e-wan-off.png'); oldpid=pidof(r); print('APPLIED_WAN_OFF',json.dumps(r,ensure_ascii=False)); assert not r['showwan'] and 'WAN —' in r['meta'] and r['wan_rx_title'].startswith('WAN 卡已关闭'), 'wan off state expected'
    # 3) Restore the user's original auto + visible WAN setting and verify after reload.
    p.locator('#ts-wan-iface').scroll_into_view_if_needed(); p.select_option('#ts-wan-iface','auto'); p.check('#ts-show-wan'); a,r=apply_and_reload(p,oldpid,'luci-v41-e2e-restored.png'); oldpid=pidof(r); print('FINAL',json.dumps(r,ensure_ascii=False)); assert r['wan_iface']=='auto' and r['showwan'] and 'eth3 独立 WAN RX' in r['wan_rx_title'] and r['iface']=='br-lan' and r['rotation']=='90' and r['interval']=='1' and r['brightness']=='80' and r['showmem'] and r['showdisk'] and r['delta'] and r['enabled'] and r['disk']=='auto' and len(r['temps'])==6 and r['natural']==[320,480]
    print('BROWSER_ERRORS',json.dumps(errs,ensure_ascii=False)); assert errs==[]; print('V41_LUCI_WAN_E2E_PASSED')
    ctx.close(); b.close()