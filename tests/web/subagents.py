#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Browser regression for streamed subagent details and isolation.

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


def open_session(id):
    js('document.querySelector(`[data-session-id="${arguments[0]}"]`).click()', id)
    time.sleep(.2)


def send():
    js("const input=document.querySelector('textarea');Object.getOwnPropertyDescriptor(HTMLTextAreaElement.prototype,'value').set.call(input,'delegate this task');input.dispatchEvent(new Event('input',{bubbles:true}));")
    time.sleep(.1)
    js("document.querySelector('textarea').dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',ctrlKey:true,bubbles:true}))")
    time.sleep(.1)


def update(id, state, result=None):
    progress = {'agentName':'generalist','state':state,'recentActivity':[
        {'id':'thought','type':'thought','content':id+' child reasoning','status':'completed'},
        {'id':'shell','type':'tool_call','content':'run_shell_command','displayName':'Shell',
         'description':id+' child command','args':json.dumps({'command':'printf '+id}),
         'output':id+' child output','status':'running' if state=='running' else 'completed'},
    ]}
    if result is not None:
        progress['result'] = result
    content = [{'type':'content','content':{'type':'text','text':result or ''},'_meta':{'gxde-ai-core/subagent':progress}}]
    emit('toolCall', id, 'child-'+id, 'Delegating to generalist', 'think', 'in_progress' if state=='running' else 'completed', content, None)


try:
    call('/url', {'url': 'http://127.0.0.1:19787'})
    wait("window.gxdeDev && document.querySelector('[data-session-id=\"left\"]')")
    js("window.gxdeBridge.then(raw=>{raw.send=()=>{};raw.cancel=id=>{gxdeDev.emit('toolCall',id,'child-'+id,'','think','failed',[{type:'content',content:{type:'text',text:'cancelled'}}],null);gxdeDev.emit('finished',id,'cancelled')}})")
    open_session('left')
    send()
    update('left','running')
    assert js("return document.querySelector('[data-subagent]').dataset.state") == 'running'
    js("document.querySelector('[data-subagent] > button').click()")
    time.sleep(.3)
    js("document.querySelector('[data-subagent] details').open=true")
    assert js("return document.querySelector('[data-subagent]').textContent.includes('printf left')")
    assert js("return document.querySelector('[data-subagent]').textContent.includes('left child output')")
    open_session('right')
    send()
    update('right','running')
    assert js("return !document.querySelector('[data-subagent]').textContent.includes('left child')")
    update('left','completed','Left child final result')
    emit('finished','left','end_turn')
    open_session('left')
    assert js("return document.querySelector('[data-subagent]').dataset.state") == 'completed'
    js("document.querySelector('[data-subagent] > button').click()")
    time.sleep(.2)
    assert js("return document.querySelector('[data-subagent]').textContent.includes('Left child final result')")
    open_session('right')
    js("document.querySelector('button[aria-label=\"Stop\"]').click()")
    time.sleep(.3)
    assert js("return document.querySelector('[data-subagent]').dataset.state") == 'cancelled'
    saved = js("return JSON.parse(localStorage.getItem('gxde-dev-chat'))")
    left = next(c for c in saved['conversations'] if c['id']=='left')
    assert left['messages'][-1]['parts'][0]['subagent']['result'] == 'Left child final result'
    right = next(c for c in saved['conversations'] if c['id']=='right')
    assert right['messages'][-1]['parts'][0]['subagent']['recentActivity'][1]['output'] == 'right child output'
    print('PASS subagents: live details, command/output, final results, independent conversations and parent cancellation persist')
finally:
    request('DELETE',url)
