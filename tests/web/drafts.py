#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Browser regression for conversation and mode drafts.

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
store = {
    'version': 1,
    'conversations': [{'id': i, 'title': i, 'updatedAt': 1, 'messages': []} for i in ['left', 'right']],
    'workspaces': [
        {'path': '', 'sessions': [{'id': 'code', 'title': 'code', 'updatedAt': 1, 'messages': []}]},
        {'path': '/tmp/draft-workspace', 'name': 'draft-workspace', 'sessions': []},
    ],
}
call('/goog/cdp/execute', {'cmd': 'Page.addScriptToEvaluateOnNewDocument', 'params': {
    'source': "window.gxdeLanguage='en-US';localStorage.setItem('gxde-dev-chat'," + json.dumps(json.dumps(store)) + ');',
}})


def type_text(text):
    js("""
        const input = document.querySelector('textarea');
        Object.getOwnPropertyDescriptor(HTMLTextAreaElement.prototype, 'value').set.call(input, arguments[0]);
        input.dispatchEvent(new Event('input', {bubbles: true}));
    """, text)
    time.sleep(0.1)


def expect_text(text):
    assert js("return document.querySelector('textarea').value") == text, text


def open_session(id):
    js('document.querySelector(`[data-session-id="${arguments[0]}"]`).click()', id)
    time.sleep(0.2)


def navigation(index):
    js("document.querySelector('[data-mode-content]').previousElementSibling.querySelectorAll('button')[arguments[0]].click()", index)
    time.sleep(0.2)


def files():
    return js("return [...document.querySelectorAll('[data-attachment-card]')].map(card => card.title)")


try:
    call('/url', {'url': 'http://127.0.0.1:19787'})
    wait('window.gxdeDev && document.querySelector(\'[data-session-id="left"]\')')
    js("window.sent=[];window.gxdeBridge.then(raw=>{raw.send=(...args)=>sent.push(args)})")
    type_text('unfinished new chat')
    navigation(1)
    expect_text('')
    type_text('unfinished new Code')
    navigation(1)
    expect_text('unfinished new chat')
    open_session('left')
    expect_text('')
    type_text('unfinished A')
    emit('urlsDropped', ['file:///tmp/draft-A.txt'], 0, 0)
    assert files() == ['/tmp/draft-A.txt']
    open_session('right')
    expect_text('')
    assert files() == []
    type_text('unfinished B')
    navigation(1)
    expect_text('unfinished new Code')
    open_session('code')
    expect_text('')
    type_text('unfinished C')
    navigation(1)
    expect_text('unfinished B')
    open_session('left')
    expect_text('unfinished A')
    assert files() == ['/tmp/draft-A.txt']
    navigation(1)
    expect_text('unfinished C')
    navigation(0)
    expect_text('unfinished new Code')
    js("document.querySelector('button[title=\"/tmp/draft-workspace\"]').parentElement.querySelectorAll('button')[1].click()")
    time.sleep(0.2)
    expect_text('')
    type_text('unfinished folder Code')
    navigation(1)
    expect_text('unfinished A')
    navigation(1)
    expect_text('unfinished folder Code')
    print('PASS drafts: conversations, modes, folder and folderless Code keep separate text and attachments')
    navigation(1)
    js("document.querySelector('textarea').dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',ctrlKey:true,bubbles:true}))")
    time.sleep(0.2)
    expect_text('')
    assert files() == []
    emit('finished', 'left', 'end_turn')
    open_session('right')
    expect_text('unfinished B')
    open_session('left')
    expect_text('')
    print('PASS drafts: sending clears only the submitted conversation')
    # An attachment chooser opened for A must still resolve into A after switching to B.
    js("window.gxdeBridge.then(raw=>{raw.pickAttachments=id=>window.pendingPick=id})")
    time.sleep(0.1)
    js("document.querySelector('button[aria-label=\"Add attachment\"]').click()")
    time.sleep(0.1)
    open_session('right')
    js("window.gxdeDev.emit('replied',window.pendingPick,[{path:'/tmp/late-A.txt',name:'late-A.txt',image:false}], '')")
    time.sleep(0.2)
    expect_text('unfinished B')
    assert files() == []
    open_session('left')
    assert files() == ['/tmp/late-A.txt']
    # Dropping on B's row selects B and inserts into B, while A's draft remains intact.
    type_text('A after send')
    point = js("const box=document.querySelector('[data-session-id=\"right\"]').getBoundingClientRect();return [box.x+box.width/2,box.y+box.height/2]")
    emit('urlsDropped', ['file:///tmp/drop-B.txt'], *point)
    expect_text('unfinished B')
    assert files() == ['/tmp/drop-B.txt']
    open_session('left')
    expect_text('A after send')
    assert files() == ['/tmp/late-A.txt']
    print('PASS drafts: delayed chooser and drops retain the intended conversation owner')
    # Pasting a screenshot (image only, no text) attaches it to the draft it was pasted into.
    paste = '''
        const data = new DataTransfer();
        data.items.add(new File([new Uint8Array([1, 2, 3])], 'image.png', {type: 'image/png'}));
        if (arguments[0] !== '') data.setData('text/plain', arguments[0]);
        const event = new ClipboardEvent('paste', {clipboardData: data, bubbles: true, cancelable: true});
        document.querySelector('textarea').dispatchEvent(event);
        return event.defaultPrevented;
    '''
    js("window.gxdeBridge.then(raw=>{raw.saveImage=(data,done)=>{window.pasted=data;window.finishPaste=done}})")
    time.sleep(0.1)
    assert js(paste, 'cell text') is False
    assert js(paste, '') is True
    wait('window.finishPaste')
    assert js('return window.pasted') == 'AQID'
    open_session('right')
    js("window.finishPaste('/tmp/pasted.png')")
    time.sleep(0.2)
    assert files() == ['/tmp/drop-B.txt']
    open_session('left')
    assert files() == ['/tmp/late-A.txt', '/tmp/pasted.png']
    expect_text('A after send')
    print('PASS drafts: pasted images become attachments; clipboards with text paste as text')
finally:
    request('DELETE', url)
