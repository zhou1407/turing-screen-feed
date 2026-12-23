import os, sys, json, time
sys.path.insert(0, os.path.join(os.path.dirname(__file__), 'pydeps'))
from playwright.sync_api import sync_playwright
EDGE = r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'
HOST = 'http://192.168.2.1'; OUT = os.path.join(os.path.dirname(__file__), '..', 'tests', 'router-brightness')
old_expected=sys.argv[1]; new_value=sys.argv[2]; shot=sys.argv[3]
def info(p):
    return {'state':p.locator('#ts-state-title').inner_text()+' | '+p.locator('#ts-state-sub').inner_text(),'version':p.locator('#ts-version').inner_text(),'brightness':p.locator('#ts-brightness').input_value(),'brightness_out':p.locator('#ts-brightness-out').inner_text(),'brightness_label':p.locator('#ts-brightness').evaluate("e=>e.closest('label').innerText"),'iface':p.locator('#ts-iface').input_value(),'wan_iface':p.locator('#ts-wan-iface').input_value(),'showwan':p.is_checked('#ts-show-wan'),'rotation':p.locator('#ts-rotation').input_value(),'interval':p.locator('#ts-interval').input_value(),'disk':p.locator('#ts-disk').input_value(),'showmem':p.is_checked('#ts-show-memory'),'showdisk':p.is_checked('#ts-show-disk'),'delta':p.is_checked('#ts-delta'),'enabled':p.is_checked('#ts-enabled'),'temps':p.locator('input[data-temp-id]:checked').evaluate_all('els=>els.map(e=>e.dataset.tempId)'),'natural':p.locator('#ts-preview-img').evaluate('e=>[e.naturalWidth,e.naturalHeight]'),'lan_title':p.locator('#ts-m-rx').get_attribute('title'),'wan_title':p.locator('#ts-m-wanrx').get_attribute('title')}
def wait_page(p):
    p.wait_for_selector('#ts-apply',timeout=20000); p.wait_for_function("document.querySelector('#ts-preview-meta').textContent.indexOf('实际采样')>=0",timeout=25000); p.wait_for_timeout(500)
def pidof(inf): return inf['state'].split('PID ')[1].split(' ')[0]
with sync_playwright() as pw:
    b=pw.chromium.launch(executable_path=EDGE,headless=True,args=['--no-sandbox']); ctx=b.new_context(viewport={'width':1440,'height':1050},locale='zh-CN'); p=ctx.new_page(); errs=[]
    p.on('pageerror', lambda e: errs.append('pageerror '+str(e))); p.on('console', lambda m: errs.append('console '+m.type+': '+m.text) if m.type=='error' and '403' not in m.text else None)
    p.goto(HOST+'/cgi-bin/luci/',wait_until='domcontentloaded',timeout=30000); p.fill('#cbi-input-user','root'); p.fill('#cbi-input-password',os.environ['TS_ROUTER_PASS']); p.click('input[type=submit]'); p.wait_for_timeout(1600)
    p.goto(HOST+'/cgi-bin/luci/admin/services/turing-screen',wait_until='domcontentloaded',timeout=30000); wait_page(p); initial=info(p); print('INITIAL',json.dumps(initial,ensure_ascii=False))
    assert initial['version']=='v4.1.1' and initial['brightness']==old_expected and initial['iface']=='br-lan' and initial['wan_iface']=='auto' and initial['showwan'] and initial['rotation']=='0' and initial['interval']=='1' and initial['disk']=='auto' and initial['showmem'] and initial['showdisk'] and initial['delta'] and initial['enabled'] and len(initial['temps'])==6 and initial['natural']==[480,320] and 'br-lan（5 个桥成员汇总）' in initial['lan_title'] and 'eth3 独立 WAN RX' in initial['wan_title']
    oldpid=pidof(initial)
    p.locator('#ts-brightness').scroll_into_view_if_needed(); p.fill('#ts-brightness',new_value); p.wait_for_timeout(250)
    print('BEFORE_APPLY', p.locator('#ts-brightness').input_value(), p.locator('#ts-brightness-out').inner_text()); assert p.locator('#ts-brightness').input_value()==new_value and p.locator('#ts-brightness-out').inner_text()==new_value+'%'
    p.screenshot(path=os.path.join(OUT,shot+'-edited.png'),full_page=False)
    p.click('#ts-apply')
    p.wait_for_function("old => (function(){var sub=document.querySelector('#ts-state-sub').textContent;var msg=document.querySelector('#ts-msg').textContent;return sub.indexOf('PID '+old+' ') < 0 && msg.indexOf('已保存并应用')>=0;})()",arg=int(oldpid),timeout=45000)
    p.wait_for_function("document.querySelector('#ts-preview-img').complete && document.querySelector('#ts-preview-img').naturalWidth>0",timeout=20000); p.wait_for_timeout(1800)
    applied=info(p); print('APPLIED',json.dumps(applied,ensure_ascii=False)); print('APPLY_MESSAGE',p.locator('#ts-msg').inner_text()); p.screenshot(path=os.path.join(OUT,shot+'.png'),full_page=False)
    assert pidof(applied)!=oldpid and applied['version']=='v4.1.1' and applied['brightness']==new_value and applied['brightness_out']==new_value+'%'
    for k in ['iface','wan_iface','showwan','rotation','interval','disk','showmem','showdisk','delta','enabled','temps','natural']:
        assert applied[k]==initial[k], (k,initial[k],applied[k])
    p.reload(wait_until='domcontentloaded'); wait_page(p); p.wait_for_timeout(1300); reloaded=info(p); print('RELOADED',json.dumps(reloaded,ensure_ascii=False)); p.screenshot(path=os.path.join(OUT,shot+'-reloaded.png'),full_page=False)
    assert pidof(reloaded)==pidof(applied) and reloaded['brightness']==new_value and reloaded['brightness_out']==new_value+'%' and all(reloaded[k]==initial[k] for k in ['iface','wan_iface','showwan','rotation','interval','disk','showmem','showdisk','delta','enabled','temps','natural'])
    print('BROWSER_ERRORS',json.dumps(errs,ensure_ascii=False)); assert errs==[]; print('BRIGHTNESS_UI_E2E_PASSED',old_expected,'->',new_value)
    ctx.close(); b.close()
