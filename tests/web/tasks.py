#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Browser regression for live task boards and history persistence.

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
store = {'version': 1, 'conversations': [
    {'id': i, 'title': i, 'updatedAt': 1, 'messages': [
        {'role':'user','content':'previous question','time':1},
        {'role':'assistant','content':'previous answer','time':1,'taskPlan':[{'content':i+' previous task','status':'completed'}]},
    ]} for i in ['left', 'right']
]}
call('/goog/cdp/execute', {'cmd': 'Page.addScriptToEvaluateOnNewDocument', 'params': {'source': "window.gxdeLanguage='en-US';localStorage.setItem('gxde-dev-chat'," + json.dumps(json.dumps(store)) + ');'}})


def open_session(id):
    js('document.querySelector(`[data-session-id="${arguments[0]}"]`).click()', id)
    time.sleep(.2)


def board_text():
    return js("return document.querySelector('[data-task-board]')?.textContent || ''")


def send():
    js("const input=document.querySelector('textarea');Object.getOwnPropertyDescriptor(HTMLTextAreaElement.prototype,'value').set.call(input,'new question');input.dispatchEvent(new Event('input',{bubbles:true}));")
    time.sleep(.1)
    js("document.querySelector('textarea').dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',ctrlKey:true,bubbles:true}))")
    time.sleep(.1)


try:
    call('/url', {'url': 'http://127.0.0.1:19787'})
    wait("window.gxdeDev && document.querySelector('[data-session-id=\"left\"]')")
    js("window.gxdeBridge.then(raw=>{raw.send=()=>{};raw.openHistoryDialog=(id)=>gxdeDev.emit('replied',id,{confirmed:true,files:false},'')})")
    open_session('left')
    assert 'left previous task' in board_text()
    send()
    emit('plan', 'left', [
        {'content':'Read the affected implementation', 'status':'in_progress'},
        {'content':'Implement and verify changes', 'status':'pending'},
        {'content':'Blocked by unavailable environment', 'status':'pending','_meta':{'gxde-ai-core/taskStatus':'blocked'}},
        {'content':'Cancelled optional work','status':'completed','_meta':{'gxde-ai-core/taskStatus':'cancelled'}},
    ])
    assert 'Read the affected implementation' in board_text() and '1 Blocked' in board_text()
    assert js("return !!document.querySelector('[data-task-board] [data-status=\"cancelled\"]')")
    expanded_height = js("return document.querySelector('[data-task-board]').getBoundingClientRect().height")
    js("document.querySelector('[data-task-board] button').click()")
    time.sleep(.3)
    assert js("return document.querySelector('[data-task-board]').getBoundingClientRect().height") < expanded_height
    assert js("return document.querySelector('[data-task-board] button').getAttribute('aria-expanded')") == 'false'
    js("document.querySelector('[data-task-board] button').click()")
    open_session('right')
    assert 'right previous task' in board_text() and 'Read the affected implementation' not in board_text()
    send()
    emit('plan','right',[])
    assert board_text() == ''
    emit('finished','right','end_turn')
    open_session('left')
    assert 'Read the affected implementation' in board_text()
    emit('finished','left','end_turn')
    saved = js("return JSON.parse(localStorage.getItem('gxde-dev-chat'))")
    tasks = next(c for c in saved['conversations'] if c['id']=='left')['messages'][-1]['taskPlan']
    assert tasks[2]['status']=='blocked' and tasks[3]['status']=='cancelled'
    # The board is outside the scrollable chat stream and immediately before the composer.
    assert js("const board=document.querySelector('[data-task-board]').getBoundingClientRect();const input=document.querySelector('[data-composer-card]').getBoundingClientRect();return board.bottom <= input.top + 1 && board.width <= input.width + 1")
    print('PASS task board: live state, custom statuses, collapse, simultaneous conversations and persisted history')
    js("document.querySelectorAll('button[aria-label=\"Rewind to here\"]')[1].click()")
    time.sleep(.3)
    assert 'left previous task' in board_text() and 'Read the affected implementation' not in board_text()
    print('PASS task board: history rewind restores the previous plan')
finally:
    request('DELETE',url)
