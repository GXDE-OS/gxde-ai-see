#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Browser regression for restoring the last Chat / Code mode.

Start `npm run dev -- --host 127.0.0.1 --port 19787` in src/web_ui and
`chromedriver --port=19788 --allowed-ips=127.0.0.1`, then run this script.
Uses a disposable headless browser and simulated bridge events; no API keys.
"""
import json
import time
import urllib.request

def request(method, url, data=None):
    body = json.dumps(data).encode() if data is not None else None
    req = urllib.request.Request(url, data=body, method=method, headers={'Content-Type': 'application/json'})
    with urllib.request.urlopen(req, timeout=30) as response:
        return json.load(response)
base = 'http://127.0.0.1:19788'
r = request('POST', base + '/session', {'capabilities': {'alwaysMatch': {'browserName': 'chrome', 'goog:chromeOptions': {'args': ['--headless=new', '--no-sandbox', '--disable-dev-shm-usage', '--window-size=1200,900']}}}})
sid = r['value']['sessionId']
url = base + '/session/' + sid

def call(path, data):
    r = request('POST', url + path, data)
    if isinstance(r.get('value'), dict) and 'error' in r['value']:
        raise Exception(r)
    return r.get('value')

def js(s, *args):
    return call('/execute/sync', {'script': s, 'args': list(args)})

def wait(s):
    for _ in range(100):
        if js('return !!(' + s + ')'):
            return
        time.sleep(0.1)
    raise Exception('Timed out: ' + s)

store = {
    'version': 1,
    'conversations': [],
    'workspaces': [
        {'path': '', 'sessions': []},
        {'path': '/tmp/restore-workspace', 'name': 'restore-workspace', 'sessions': [
            {'id': 'older', 'title': 'older', 'updatedAt': 1, 'messages': []},
            {'id': 'newer', 'title': 'newer', 'updatedAt': 5, 'messages': []},
        ]},
    ],
}
settings = {'mcpServers': '', 'systemPrompt': '', 'sendOnEnter': True, 'portalEnabled': True, 'restoreLastMode': True}
# Seed once so a refresh later in the test keeps whatever the page wrote.
seed = """
if (!localStorage.getItem('gxde-restore-seeded')) {
  localStorage.setItem('gxde-restore-seeded', '1');
  localStorage.setItem('gxde-dev-chat', %s);
  localStorage.setItem('gxde-dev-ui', %s);
  localStorage.setItem('gxde-dev-settings', %s);
}
""" % (
    json.dumps(json.dumps(store)),
    json.dumps(json.dumps({'mode': 'code', 'workspace': '/tmp/restore-workspace'})),
    json.dumps(json.dumps(settings)),
)
call('/goog/cdp/execute', {'cmd': 'Page.addScriptToEvaluateOnNewDocument', 'params': {
    'source': "window.gxdeLanguage='en-US';" + seed,
}})

try:
    call('/url', {'url': 'http://127.0.0.1:19787'})
    wait('window.gxdeDev && document.querySelector(\'[data-session-id="newer"]\')')
    assert js("return document.querySelector('[data-session-id=\"newer\"]').getAttribute('aria-selected')") == 'true'
    assert js("return !!document.querySelector('button[aria-label=\"open folder\"]')")
    print('PASS restore: the last Code workspace and its most recent session come back')

    js("""
        const root = document.querySelector('[data-mode-content]').parentElement;
        [...root.querySelectorAll('button')].find(button => button.textContent.trim() === 'Chat').click();
    """)
    time.sleep(0.2)
    assert js("return JSON.parse(localStorage.getItem('gxde-dev-ui')).mode") == 'chat'
    print('PASS restore: switching back to Chat is written immediately')

    js("localStorage.setItem('gxde-dev-ui', JSON.stringify({mode:'code',workspace:'/tmp/restore-missing'}))")
    call('/refresh', {})
    wait("document.querySelector('textarea')")
    assert js("return document.querySelector('[data-mode-content]').textContent.includes('Workspaces')") is False
    assert js("return (document.querySelector('[role=\"status\"]')?.textContent || '').includes('/tmp/restore-missing')")
    print('PASS restore: a deleted workspace falls back to Chat with a notice')
finally:
    request('DELETE', url)
