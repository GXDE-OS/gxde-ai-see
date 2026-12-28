#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Browser regression for attachments in sent messages.

Start `npm run dev -- --host 127.0.0.1 --port 19787` in src/web_ui and
`chromedriver --port=19788 --allowed-ips=127.0.0.1`, then run this script.
Set GXDE_ATTACHMENTS_SCREENSHOT to keep a picture of the transcript.
"""
import base64
import json
import os
import time
import urllib.request


def request(method, url, data=None):
    body = json.dumps(data).encode() if data is not None else None
    req = urllib.request.Request(url, data=body, method=method, headers={'Content-Type': 'application/json'})
    with urllib.request.urlopen(req, timeout=30) as response:
        return json.load(response)['value']


base = 'http://127.0.0.1:19788'
url = base + '/session/' + request('POST', base + '/session', {'capabilities': {'alwaysMatch': {
    'browserName': 'chrome', 'goog:chromeOptions': {'args': [
        '--headless=new', '--no-sandbox', '--disable-dev-shm-usage', '--window-size=1200,900']}}}})['sessionId']


def js(script, *args):
    return request('POST', url + '/execute/sync', {'script': script, 'args': list(args)})


def wait(expression):
    for _ in range(50):
        if js('return !!(' + expression + ')'):
            return
        time.sleep(0.1)
    raise AssertionError('Timed out: ' + expression)


CONTENT = '参考图片上的 layout\n[图片] /tmp/shot.png\n[文件] /tmp/notes.pdf'
store = {'version': 1, 'workspaces': [], 'conversations': [{
    'id': 'chat', 'title': 'chat', 'updatedAt': 1, 'messages': [
        {'role': 'user', 'content': CONTENT, 'time': 1}, {'role': 'assistant', 'content': 'ok', 'time': 2},
        {'role': 'user', 'content': '[图片] /tmp/shot.png', 'time': 3}, {'role': 'assistant', 'content': 'ok', 'time': 4}]}]}
request('POST', url + '/goog/cdp/execute', {'cmd': 'Page.addScriptToEvaluateOnNewDocument', 'params': {'source': (
    "window.gxdeLanguage='en-US';localStorage.setItem('gxde-dev-chat'," + json.dumps(json.dumps(store)) + ');')}})
try:
    request('POST', url + '/url', {'url': 'http://127.0.0.1:19787'})
    wait('window.gxdeDev && document.querySelector(\'[data-session-id="chat"]\')')
    js("""
        const canvas = Object.assign(document.createElement('canvas'), {width: 640, height: 360});
        const paint = canvas.getContext('2d');
        paint.fillStyle = '#48a'; paint.fillRect(0, 0, 640, 360);
        const image = canvas.toDataURL();
        window.sent = [];
        window.gxdeBridge.then(raw => {
            raw.attachmentImage = (path, w, h, done) => done(path.endsWith('.png') ? image : '');
            raw.send = (...args) => sent.push(args);
        });
    """)
    time.sleep(0.1)
    js('document.querySelector(\'[data-session-id="chat"]\').click()')
    wait("document.querySelectorAll('[data-message-attachments] img').length === 2")
    flow = js("return document.querySelector('[data-chat-flow]').innerText")
    assert '/tmp/' not in flow and '参考图片上的 layout' in flow and 'notes.pdf' in flow, flow
    if os.environ.get('GXDE_ATTACHMENTS_SCREENSHOT'):
        with open(os.environ['GXDE_ATTACHMENTS_SCREENSHOT'], 'wb') as out:
            out.write(base64.b64decode(request('GET', url + '/screenshot')))
    js("document.querySelector('[data-message-attachments] button').click()")
    wait("document.querySelector('[role=dialog] img')?.getAnimations().length")
    wait("document.querySelector('[role=dialog] img').getAnimations().length === 0")
    js("document.querySelector('[role=dialog] button').click()")
    assert js("return document.querySelector('[role=dialog] img').getAnimations().length") == 1
    wait("!document.querySelector('[role=dialog]')")
    print('PASS attachments: images show as thumbnails that open, other files as cards')
    js("document.querySelector('[data-chat-flow-kind=user] button[aria-label=\"Edit\"]').click()")
    wait("document.querySelector('[data-chat-flow] textarea')")
    assert js("return document.querySelector('[data-chat-flow] textarea').value") == '参考图片上的 layout'
    js("document.querySelector('[data-chat-flow] textarea').dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',ctrlKey:true,bubbles:true}))")
    wait('window.sent.length')
    assert js('return sent[0][1].at(-1).content') == CONTENT, js('return sent[0]')
    print('PASS attachments: editing the text keeps the attachments')
finally:
    request('DELETE', url)
