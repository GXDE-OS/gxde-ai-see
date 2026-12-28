#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Long transcript regression, using an isolated browser and synthetic messages.

Start the web UI dev server on port 19787 and chromedriver on port 19788.
Override with GXDE_TEST_UI_URL and GXDE_TEST_DRIVER_URL if necessary.
No user histories, model endpoints or credentials are accessed.
"""
import os, time, json, urllib.request

def request(method, url, data=None):
    body = json.dumps(data).encode() if data is not None else None
    req = urllib.request.Request(url, data=body, method=method, headers={'Content-Type': 'application/json'})
    with urllib.request.urlopen(req, timeout=30) as response:
        return json.load(response)
base = os.environ.get('GXDE_TEST_DRIVER_URL', 'http://127.0.0.1:19788')
r = request('POST', base + '/session', {'capabilities': {'alwaysMatch': {'browserName': 'chrome', 'goog:chromeOptions': {'args': ['--headless=new', '--no-sandbox', '--disable-dev-shm-usage', '--window-size=1200,900']}}}})
url = base + '/session/' + r['value']['sessionId']

def call(path, data):
    r = request('POST', url + path, data)
    v = r.get('value')
    if isinstance(v, dict) and 'error' in v:
        raise Exception(v)
    return v

def js(s, *args):
    return call('/execute/sync', {'script': s, 'args': list(args)})

def wait(s):
    for _ in range(100):
        if js('return !!(' + s + ')'):
            return
        time.sleep(0.1)
    raise Exception('Timed out ' + s)
messages = []
for i in range(600):
    messages.extend([{'role': 'user', 'content': f'question {i}', 'time': i + 1}, {'role': 'assistant', 'content': f'answer {i}\n\n' + '\n'.join((f'paragraph {j} **bold** $x^2$' for j in range(12))) + '\n```python\nprint(42)\n```', 'time': i + 1}])
toolparts = [{'type': 'tool', 'id': f'tool-{i}', 'kind': 'execute', 'title': f'command {i}', 'command': f'echo TOOL-{i}', 'status': 'completed', 'output': [{'type': 'text', 'text': 'output ' + str(i) + ' data' * 100}]} for i in range(1000)]
store = {'version': 1, 'conversations': [{'id': 'long', 'title': 'long', 'updatedAt': 1, 'messages': messages}, {'id': 'live', 'title': 'live', 'updatedAt': 3, 'messages': []}, {'id': 'tools', 'title': 'tools', 'updatedAt': 2, 'messages': [{'role': 'user', 'content': 'run tools'}, {'role': 'assistant', 'content': '', 'parts': toolparts}]}]}
call('/goog/cdp/execute', {'cmd': 'Page.addScriptToEvaluateOnNewDocument', 'params': {'source': "window.gxdeLanguage='en-US';localStorage.setItem('gxde-dev-chat'," + json.dumps(json.dumps(store)) + ');'}})
try:
    call('/url', {'url': os.environ.get('GXDE_TEST_UI_URL', 'http://127.0.0.1:19787')})
    wait("document.querySelector('[data-session-id=long]')")
    js("document.querySelector('[data-session-id=long]').click()")
    wait("document.querySelectorAll('[data-transcript-mounted]').length > 0")
    time.sleep(2)
    stats = js("return {seats:document.querySelectorAll('[data-chat-flow-kind]').length,mounted:document.querySelectorAll('[data-transcript-mounted]').length,nodes:document.querySelectorAll('*').length}")
    print('initial:', stats)
    assert stats['seats'] >= 1200 and stats['mounted'] < 100, stats
    print(js("return [...document.querySelectorAll('[data-conversation-scroll]')].map(e=>({h:e.scrollHeight,y:e.scrollTop,c:e.clientHeight}))"))
    assert js("return document.body.innerText.includes('answer 599')"), 'tail not mounted'
    js("document.querySelector('[data-conversation-scroll]').scrollTop=0")
    wait("document.body.innerText.includes('answer 0')")
    time.sleep(1)
    assert js("return document.querySelectorAll('[data-transcript-mounted]').length") < 100
    js("document.querySelector('[data-conversation-scroll]').scrollTop=1e9")
    wait("document.body.innerText.includes('answer 599')")
    js("Object.defineProperty(document,'hidden',{configurable:true,value:true});document.dispatchEvent(new Event('visibilitychange'))")
    time.sleep(0.5)
    assert js("return document.body.innerText.includes('answer 599')"), 'a hidden page comes back blank'
    js("Object.defineProperty(document,'hidden',{configurable:true,value:false});document.dispatchEvent(new Event('visibilitychange'))")
    print('PASS: a hidden page keeps the rows in view')
    js("document.querySelector('[data-session-id=tools]').click()")
    # A finished reply folds its steps; opening them stays at the fold instead of jumping to the end.
    wait("document.querySelector('[data-process-fold]')")
    assert js("return document.querySelectorAll('[data-chat-flow-kind=tool]').length") == 0
    js("document.querySelector('[data-process-fold]').click()")
    wait("document.body.innerText.includes('command 0')")
    time.sleep(0.5)
    assert js("const box=document.querySelector('[data-process-fold]').getBoundingClientRect();return box.top>=0&&box.bottom<=innerHeight"), 'opening the steps lost the place'
    js("document.querySelector('[data-conversation-scroll]').scrollTop=1e9")
    wait("document.body.innerText.includes('command 999')")
    assert js("return document.querySelectorAll('[data-transcript-mounted]').length") < 100
    js("[...document.querySelectorAll('[data-transcript-mounted]')].find(e=>e.innerText.includes('command 999')).querySelector('[data-disclosure-row]').click()")
    wait("document.body.innerText.includes('TOOL-999')")
    js("document.querySelector('[data-conversation-scroll]').scrollTop=0")
    wait("document.body.innerText.includes('command 0')")
    assert js("return document.body.innerText.includes('TOOL-999')"), 'expanded shell lost state'
    print('PASS: 1000-tool single reply bounded DOM, expanded command/output preserved')
    # A window in the background draws no frames, so observers stay silent.
    js("document.querySelector('[data-session-id=live]').click()")
    wait("document.querySelector('textarea')")
    js("window.gxdeBridge.then(raw=>{raw.send=()=>{};})")
    js("const i=document.querySelector('textarea');Object.getOwnPropertyDescriptor(HTMLTextAreaElement.prototype,'value').set.call(i,'go');i.dispatchEvent(new Event('input',{bubbles:true}))")
    js("document.querySelector('textarea').dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',bubbles:true}))")
    wait("document.querySelector('[data-chat-flow-kind=user]')")
    js("IntersectionObserver.prototype.observe=()=>{}")
    js("for(let i=0;i<60;i++){gxdeDev.emit('delta','live','background '+i);gxdeDev.emit('toolCall','live','t'+i,'step '+i,'execute','completed',null,null)}")
    wait("document.body.innerText.includes('step 59')")
    assert js("return document.body.innerText.includes('background 59')"), 'rows of a background turn are blank'
    assert js("return document.querySelectorAll('[data-transcript-mounted]').length") < 40
    print('PASS: a turn in the background has its last rows ready, and only those')
    js("window.steps=[];const body=document.querySelector('[data-chat-flow]');let n=0;window.pump=setInterval(()=>{for(let k=0;k<8;k++)gxdeDev.emit('delta','live',(n++%12?'word '+n+' **bold** $x^2$ ':'\\n\\n'))},4)")
    time.sleep(6)
    sent = js("clearInterval(window.pump);return true")
    time.sleep(1.5)
    assert js("const rows=[...document.querySelectorAll('[data-chat-flow-kind=assistant]')];return rows.at(-1).innerText.length") > 500, 'a long reply stopped rendering'
    print('PASS: a fast long reply keeps up')
    # Finishing leaves the last answer only; the steps come back on request.
    js("gxdeDev.emit('toolCall','live','last','last step','execute','completed',null,null);gxdeDev.emit('delta','live','final answer')")
    wait("document.body.innerText.includes('final answer')")
    assert js("return document.querySelector('[data-process-fold]') === null"), 'folded while running'
    js("gxdeDev.emit('finished','live','end_turn')")
    wait("document.querySelector('[data-process-fold]')")
    flow = js("return document.querySelector('[data-chat-flow]').innerText")
    assert 'final answer' in flow and 'last step' not in flow and '61 step(s)' in flow, flow[-300:]
    js("document.querySelector('[data-process-fold]').click()")
    wait("document.querySelectorAll('[data-chat-flow-kind=tool]').length === 61")
    js("document.querySelector('[data-process-fold]').click()")
    wait("document.querySelectorAll('[data-chat-flow-kind=tool]').length === 0")
    # update_topic names the work: under the title, on the folded line and between the steps.
    def topic(id, title):
        js("gxdeDev.emit('toolCall','live',arguments[0],'Update topic to: \"'+arguments[1]+'\"','think','completed',[{type:'content',content:{type:'text',text:'## Topic: **'+arguments[1]+'**\\n\\n**Summary:**\\nabout '+arguments[1]+'\\n\\n> [!STRATEGY]\\n> **Intent:** hidden'}}],null)", id, title)
    js("const i=document.querySelector('textarea');Object.getOwnPropertyDescriptor(HTMLTextAreaElement.prototype,'value').set.call(i,'more');i.dispatchEvent(new Event('input',{bubbles:true}))")
    js("document.querySelector('textarea').dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',bubbles:true}))")
    wait("document.querySelectorAll('[data-chat-flow-kind=user]').length === 2")
    topic('topic-1', 'First "quoted" part')
    wait("document.querySelector('[data-topic]')?.textContent === 'First \"quoted\" part'")
    js("gxdeDev.emit('toolCall','live','work','some work','execute','completed',null,null)")
    topic('topic-2', 'Second part')
    wait("document.querySelector('[data-topic]').textContent === 'Second part'")
    assert js("return document.querySelector('[data-topic]').title") == 'about Second part'
    assert js("return [...document.querySelectorAll('[data-topic-heading]')].at(-1).innerText") == 'Second part\nabout Second part'
    js("gxdeDev.emit('delta','live','done');gxdeDev.emit('finished','live','end_turn')")
    wait("document.querySelectorAll('[data-chat-flow-kind=turn-process]').length === 2")
    fold = js("return [...document.querySelectorAll('[data-process-fold]')].at(-1).textContent")
    assert '1 step(s)' in fold and 'Second part' in fold, fold
    assert 'Update topic' not in js("return document.body.innerText")
    print('PASS: topics head the conversation, its folded replies and their steps')
    print('PASS: a finished reply folds its steps and opens them on request')
    print('PASS: 1200-message history bounded DOM, tail follows, old rows remount, return to bottom')
finally:
    request('DELETE', url)
