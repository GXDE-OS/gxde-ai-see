#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Browser regression for independent conversation state.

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

def emit(name, *args):
    js('window.gxdeDev.emit(arguments[0],...arguments[1])', name, list(args))
    time.sleep(0.1)
store = {'version': 1, 'conversations': [{'id': i, 'title': i, 'updatedAt': 1, 'messages': []} for i in ['left', 'right']]}
call('/goog/cdp/execute', {'cmd': 'Page.addScriptToEvaluateOnNewDocument', 'params': {'source': "window.gxdeLanguage='en-US';localStorage.setItem('gxde-dev-chat'," + json.dumps(json.dumps(store)) + ');'}})
try:
    call('/url', {'url': 'http://127.0.0.1:19787'})
    wait('window.gxdeDev && document.querySelector(\'[data-session-id="left"]\')')
    js("window.sent=[];window.stopped=[];window.gxdeBridge.then(raw=>{raw.send=(...args)=>sent.push(args);raw.cancel=id=>{stopped.push(id);gxdeDev.emit('finished',id,'cancelled')};})")
    time.sleep(0.3)

    def send(id):
        js('document.querySelector(`[data-session-id="${arguments[0]}"]`).click()', id)
        time.sleep(0.3)
        js("let e=document.querySelector('textarea');Object.getOwnPropertyDescriptor(HTMLTextAreaElement.prototype,'value').set.call(e,arguments[0]);e.dispatchEvent(new Event('input',{bubbles:true}));", 'question ' + id)
        time.sleep(0.1)
        assert js('return !document.querySelector(\'button[aria-label="Send"]\')?.disabled'), 'peer blocks composer'
        js("document.querySelector('textarea').dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',ctrlKey:true,bubbles:true}))")
        time.sleep(0.2)
    send('left')
    send('right')
    assert js('return sent.map(s=>s[0]).join()') == 'left,right'
    emit('streamState', 'left', 'stream-l', 'start')
    emit('delta', 'left', 'DISCARD')
    emit('delta', 'right', 'RIGHT only')
    emit('streamState', 'left', 'stream-l', 'retry')
    emit('delta', 'left', 'LEFT only')
    emit('finished', 'left', 'end_turn')
    assert js('return !!document.querySelector(\'button[aria-label="Stop"]\')'), 'ending left stopped right'
    js('document.querySelector(\'button[aria-label="Stop"]\').click()')
    time.sleep(0.4)
    assert js('return stopped.join()') == 'right'
    saved = js("return JSON.parse(localStorage.getItem('gxde-dev-chat'))")
    replies = {c['id']: c['messages'][-1] for c in saved['conversations']}
    assert replies['left']['content'] == 'LEFT only', replies
    assert replies['right']['content'] == 'RIGHT only', replies
    print('PASS browser: concurrent send, switching, independent rollback, finish and scoped stop')
    send('left')
    send('right')
    emit('streamState', 'left', 'stream-err', 'start')
    emit('delta', 'left', 'PARTIAL')
    emit('delta', 'right', 'RIGHT continues')
    emit('failed', 'left', 'mock failure')
    assert js('return !!document.querySelector(\'button[aria-label="Stop"]\')')
    emit('delta', 'right', ' after error')
    emit('finished', 'right', 'end_turn')
    saved = js("return JSON.parse(localStorage.getItem('gxde-dev-chat'))")
    replies = {c['id']: c['messages'][-1] for c in saved['conversations']}
    assert replies['left']['content'] == '' and replies['left']['error'] == 'mock failure', replies
    assert replies['right']['content'] == 'RIGHT continues after error', replies
    print('PASS browser: failing conversation rolls back alone while peer continues')
finally:
    request('DELETE', url)
