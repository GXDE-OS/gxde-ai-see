#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Browser regression for history rewind and edit transactions.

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
store = {'version': 1, 'conversations': [], 'workspaces': [
    {'path': '', 'sessions': [{'id': 'loose', 'title': 'loose', 'updatedAt': 1, 'messages': [
        {'role': 'user', 'content': 'loose question', 'time': 1},
        {'role': 'assistant', 'content': 'loose answer', 'time': 1},
    ]}]},
    {'path': '/tmp/history-workspace', 'name': 'history-workspace', 'sessions': [{
        'id': 'code', 'title': 'code history', 'updatedAt': 1,
        'messages': [{'role': role, 'content': text, 'time': 1} for role, text in [
            ('user', 'first question'), ('assistant', 'first answer'),
            ('user', 'second question'), ('assistant', 'second answer'),
        ]],
    }]},
]}
call('/goog/cdp/execute', {'cmd': 'Page.addScriptToEvaluateOnNewDocument', 'params': {
    'source': "window.gxdeLanguage='en-US';localStorage.setItem('gxde-dev-chat'," + json.dumps(json.dumps(store)) + ');',
}})


def navigation(index):
    js("document.querySelector('[data-mode-content]').previousElementSibling.querySelectorAll('button')[arguments[0]].click()", index)
    time.sleep(0.2)


def action(label, index=0):
    js('document.querySelectorAll(`button[aria-label="${arguments[0]}"]`)[arguments[1]].click()', label, index)
    time.sleep(0.3)


def saved():
    return js("return JSON.parse(localStorage.getItem('gxde-dev-chat')).workspaces.find(w=>w.path==='/tmp/history-workspace').sessions[0].messages")


try:
    call('/url', {'url': 'http://127.0.0.1:19787'})
    wait("window.gxdeDev && document.querySelector('[data-mode-content]')")
    navigation(1)
    js("document.querySelector('[data-session-id=\"code\"]').click()")
    time.sleep(0.3)
    js("""
        window.calls=[];window.choice={confirmed:false, files:true};window.failure='';
        window.gxdeBridge.then(raw=>{
            raw.send=(...args)=>calls.push(['send',...args]);
            raw.forget=id=>calls.push(['forget',id]);
            raw.openHistoryDialog=(id,code,count)=>{
                calls.push(['confirm',code,count]);
                gxdeDev.emit('replied',id,choice,'');
            };
            raw.rewindHistory=(id,...args)=>{
                calls.push(['rewind',...args]);
                gxdeDev.emit('replied',id,{files:[]},failure);
            };
        });
    """)
    action('Rewind to here')
    assert len(saved()) == 4
    assert js("return calls.filter(c=>c[0]==='rewind').length") == 0
    js("choice.confirmed=true;failure='conflicting user edit'")
    action('Rewind to here')
    assert len(saved()) == 4
    assert js("return document.body.textContent.includes('conflicting user edit')")
    js("failure=''")
    action('Rewind to here', 1)
    assert len(saved()) == 2
    assert js("return document.querySelector('textarea').value") == 'second question'
    assert js("return calls.filter(c=>c[0]==='rewind').at(-1).slice(1)") == ['code', '/tmp/history-workspace', 2, True]
    print('PASS history: cancel and conflicts preserve records; successful rewind truncates only after file restoration')
    # Editing an earlier prompt must wait for successful file rewind before resending.
    action('Edit')
    js("const input=document.querySelector('textarea[aria-label=\"Edit\"]');Object.getOwnPropertyDescriptor(HTMLTextAreaElement.prototype,'value').set.call(input,'edited question');input.dispatchEvent(new Event('input',{bubbles:true}));")
    time.sleep(0.1)
    js("failure='second conflict'")
    js("document.querySelector('textarea[aria-label=\"Edit\"]').dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',ctrlKey:true,bubbles:true}))")
    time.sleep(0.3)
    assert len(saved()) == 2
    assert js("return calls.filter(c=>c[0]==='send').length") == 0
    assert js("return document.querySelector('textarea[aria-label=\"Edit\"]').value") == 'edited question'
    js("failure='';choice.files=false")
    js("document.querySelector('textarea[aria-label=\"Edit\"]').dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',ctrlKey:true,bubbles:true}))")
    time.sleep(0.3)
    assert js("return calls.filter(c=>c[0]==='send').at(-1)[2].at(-1).content") == 'edited question'
    assert js("return calls.filter(c=>c[0]==='send').at(-1).at(-1)") is True
    assert js("return calls.filter(c=>c[0]==='rewind').at(-1).at(-1)") is False
    print('PASS history: failed edits retain their text; history-only edit resends with Code recording enabled')
    before = js("return calls.filter(c=>c[0]==='rewind').length")
    js("document.querySelector('[data-session-id=\"loose\"]').click()")
    time.sleep(0.2)
    action('Rewind to here')
    assert js("return calls.filter(c=>c[0]==='confirm').at(-1)[1]") is False
    assert js("return calls.filter(c=>c[0]==='rewind').length") == before
    assert js("return document.querySelector('textarea').value") == 'loose question'
    print('PASS history: folderless Code rewinds records without snapshotting the home directory')
finally:
    request('DELETE', url)
