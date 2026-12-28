#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Browser regression for messages queued during a reply.

Start `npm run dev -- --host 127.0.0.1 --port 19787` in src/web_ui and
`chromedriver --port=19788 --allowed-ips=127.0.0.1`, then run this script.
"""
import json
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


store = {'version': 1, 'workspaces': [], 'conversations': [
    {'id': i, 'title': i, 'updatedAt': 1, 'messages': []} for i in ['left', 'right']]}
request('POST', url + '/goog/cdp/execute', {'cmd': 'Page.addScriptToEvaluateOnNewDocument', 'params': {'source': (
    "window.gxdeLanguage='en-US';localStorage.setItem('gxde-dev-chat'," + json.dumps(json.dumps(store)) + ');')}})


def emit(name, *args):
    js('window.gxdeDev.emit(arguments[0],...arguments[1])', name, list(args))
    time.sleep(0.15)


def submit(text):
    js("""
        const input = document.querySelector('textarea');
        Object.getOwnPropertyDescriptor(HTMLTextAreaElement.prototype, 'value').set.call(input, arguments[0]);
        input.dispatchEvent(new Event('input', {bubbles: true}));
    """, text)
    time.sleep(0.1)
    js("document.querySelector('textarea').dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',ctrlKey:true,bubbles:true}))")
    time.sleep(0.15)


def open_session(id):
    js('document.querySelector(`[data-session-id="${arguments[0]}"]`).click()', id)
    time.sleep(0.2)


def sent():
    return js('return window.sent.map(([id, history]) => [id, history.at(-1).content])')


def queued():
    return js("return [...document.querySelectorAll('[data-queued]')].map(row => row.firstChild.textContent)")


def press(row, label):
    js("document.querySelectorAll('[data-queued]')[arguments[0]].querySelector(`button[aria-label=\"${arguments[1]}\"]`).click()", row, label)
    time.sleep(0.15)


def reply(id, reason='end_turn'):
    emit('delta', id, 'ok')
    emit('finished', id, reason)


try:
    request('POST', url + '/url', {'url': 'http://127.0.0.1:19787'})
    wait('window.gxdeDev && document.querySelector(\'[data-session-id="left"]\')')
    js("window.sent=[];window.cancelled=[];window.gxdeBridge.then(raw=>{raw.send=(...a)=>sent.push(a);raw.cancel=id=>cancelled.push(id)})")
    open_session('left')
    for text in ['one', 'two', 'three', 'four']:
        submit(text)
    assert sent() == [['left', 'one']] and queued() == ['two', 'three', 'four'], (sent(), queued())
    press(1, 'Delete')
    reply('left')
    assert sent()[1:] == [['left', 'two']] and queued() == ['four'], (sent(), queued())
    assert js("return window.sent[1][1].map(m => m.content)") == ['one', 'ok', 'two']
    print('PASS queue: messages go out in order, one per finished reply')
    open_session('right')
    assert queued() == []
    reply('left')
    assert sent()[2:] == [['left', 'four']]
    assert js("return document.querySelector('[data-session-id=right]').ariaSelected") == 'true', 'the queue took over the view'
    print('PASS queue: a conversation in the background goes on without taking the view')
    open_session('left')
    submit('five')
    submit('six')
    emit('finished', 'left', 'cancelled')
    assert len(sent()) == 3 and queued() == ['five', 'six'] and js("return !!document.querySelector('[data-held]')")
    press(0, 'Edit')
    assert js("return document.querySelector('textarea').value") == 'five' and queued() == ['six']
    js("document.querySelector('[data-held] button').click()")
    time.sleep(0.15)
    assert sent()[3:] == [['left', 'six']] and queued() == [], sent()
    print('PASS queue: stopping holds the queue until it is resumed; editing takes a message back')
    submit('seven')
    submit('eight')
    press(1, 'Stop the current reply and send now')
    assert js('return cancelled') == ['left'] and len(sent()) == 4
    emit('finished', 'left', 'cancelled')
    assert sent()[4:] == [['left', 'eight']] and queued() == ['seven'], (sent(), queued())
    emit('failed', 'left', 'broken')
    assert len(sent()) == 5 and queued() == ['seven'], 'sent into a failure'
    print('PASS queue: sending now stops the reply first; a failure holds the rest')
finally:
    request('DELETE', url)
