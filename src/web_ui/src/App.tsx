import { useCallback, useEffect, useLayoutEffect, useRef, useState } from 'react'
import clsx from 'clsx'
import { fileName, joinAttachments, splitAttachments } from './chat/attachments'
import { saveImages, useDrop } from './chat/drop'
import { tr } from './chat/i18n'
import { t } from './chat/strings'
import { useAccounts, useModes } from './chat/useBackend'
import { useChat } from './chat/useChat'
import { composerDraftKey, useComposerDraft } from './chat/useComposerDraft'
import { ModelSelect, ModeSelect } from './components/ComposerTools'
import { ConversationPanel } from './components/ConversationPanel'
import { SettingsDialog } from './components/SettingsDialog'
import { Sidebar } from './components/Sidebar'
import type { Attachment, AccountBilling } from './ipc/bridge'
import { BridgeContext, useBridge } from './ipc/useBridge'
import frame from './vendor/dsh/layout/AppFrame.module.css'
import local from './App.module.css'

const SIDEBAR_WIDTH = 240

function useColorScheme() {
  useEffect(() => {
    const query = window.matchMedia('(prefers-color-scheme: dark)')
    const apply = () => {
      const scheme = document.documentElement.dataset.gxdeScheme
      document.body.toggleAttribute('data-ds-dark-theme', scheme ? scheme === 'dark' : query.matches)
    }

    apply()
    query.addEventListener('change', apply)
    return () => {
      query.removeEventListener('change', apply)
    }
  }, [])
}

export function App() {
  useColorScheme()
  const bridge = useBridge()
  const chat = useChat(bridge)
  const frameElement = useRef<HTMLDivElement>(null)
  const [panel, setPanel] = useState<'chat' | 'skills' | 'memory'>('chat')
  const showChatPanel = useCallback(() => {
    setPanel('chat')
    bridge?.closeNativePanel()
  }, [bridge])
  const code = chat.workspace !== null
  /* 等启动模式恢复完成再渲染，避免先显示 Chat 再跳到 Code。 */
  const ready = bridge === null || chat.restored
  const previousMode = useRef(code)
  useLayoutEffect(() => {
    if (previousMode.current === code) return
    previousMode.current = code
    if (window.matchMedia('(prefers-reduced-motion: reduce)').matches) return
    const panels = frameElement.current?.querySelectorAll<HTMLElement>('[data-mode-content], [data-phase]')
    const animations = Array.from(panels ?? [], panel => panel.animate(
      [
        { opacity: 0, transform: `translateX(${code ? 12 : -12}px)` },
        { opacity: 1, transform: 'translateX(0)' },
      ],
      { duration: 240, easing: 'cubic-bezier(0.22, 1, 0.36, 1)' },
    ))
    return () => animations.forEach(animation => animation.cancel())
  }, [code])

  const accounts = useAccounts(bridge)
  const accountId = chat.provider?.accountId || accounts.list?.activeAccountId || ''
  const [accountBilling, setAccountBilling] = useState<AccountBilling | undefined>()
  const automaticBilling = accounts.list?.billingPolicies?.[accountId]?.automatic === true
    && accounts.list?.billingPolicies?.[accountId]?.official === true
  const billedRequests = chat.current?.billingRequests?.length ?? 0
  useEffect(() => {
    if (!bridge || !accountId || !automaticBilling) {
      setAccountBilling(undefined)
      return
    }
    let alive = true
    let pending = false
    const refresh = () => {
      if (pending) return
      pending = true
      void bridge.accountBilling(accountId).then(value => {
        if (alive) setAccountBilling(value)
      }, () => {
        if (alive) setAccountBilling(undefined)
      }).finally(() => { pending = false })
    }
    refresh()
    const timer = window.setInterval(refresh, 60_000)
    window.addEventListener('focus', refresh)
    return () => {
      alive = false
      window.clearInterval(timer)
      window.removeEventListener('focus', refresh)
    }
  }, [bridge, accountId, billedRequests, automaticBilling])
  const modes = useModes(bridge)
  const draftKey = composerDraftKey(chat.current?.id, chat.workspace)
  const composer = useComposerDraft(draftKey)
  const { text: draft, attachments, title: askTitle, setText: setDraft,
    insert: insertDraft, addAttachments: addDraftAttachments, removeAttachment,
    replace: replaceDraft, clear: clearDraft } = composer
  const lastChat = useRef<string | null>(null)
  const lastCode = useRef<{ id: string | null; workspace: string }>({ id: null, workspace: '' })
  useEffect(() => {
    if (chat.workspace === null) lastChat.current = chat.current?.id ?? null
    else lastCode.current = { id: chat.current?.id ?? null, workspace: chat.workspace }
  }, [chat.current?.id, chat.workspace])
  const [sendOnEnter, setSendOnEnter] = useState(true)
  useEffect(() => {
    if (bridge === null) return
    let alive = true
    const load = () => {
      void bridge.settings().then((settings) => {
        if (alive) setSendOnEnter(settings.sendOnEnter !== false)
      })
    }
    load()
    // 原生设置窗口保存后回到页面，重新读一次。
    window.addEventListener('focus', load)
    return () => {
      alive = false
      window.removeEventListener('focus', load)
    }
  }, [bridge])
  const [thumbnails, setThumbnails] = useState<Record<string, { thumbnail: string; size: number }>>({})
  const [settingsOpen, setSettingsOpen] = useState(false)
  const openSettings = () => {
    if (bridge && !bridge.openNativeSettings()) setSettingsOpen(true)
  }
  const [notice, setNotice] = useState<string | undefined>(undefined)
  const [focusRequest, setFocusRequest] = useState(0)

  const { open: openChat, send: sendChat } = chat
  const open = useCallback((id: string | null) => {
    showChatPanel()
    openChat(id)
    return composerDraftKey(id, null)
  }, [openChat, showChatPanel])

  const openWorkspace = (path: string) => { showChatPanel(); chat.openWorkspace(path) }
  const switchToChat = () => open(chat.conversations.some(item => item.id === lastChat.current) ? lastChat.current : null)
  const switchToCode = () => {
    const previous = lastCode.current
    if (previous.id && chat.conversations.some(item => item.id === previous.id)) open(previous.id)
    else openWorkspace(previous.workspace === '' || chat.workspaces.some(item => item.path === previous.workspace) ? previous.workspace : '')
  }

  const pickWorkspace = async () => {
    if (!bridge) return
    try {
      const path = await bridge.pickWorkspace()
      if (path) openWorkspace(path)
    } catch (error) {
      setNotice(String(error))
    }
  }

  const insert = useCallback((text: string, target?: string) => {
    insertDraft(text, target)
    setFocusRequest(n => n + 1)
  }, [insertDraft])

  const addAttachments = useCallback((files: Attachment[], target?: string) => {
    addDraftAttachments(files, target)
    if (files.length) setFocusRequest(n => n + 1)
  }, [addDraftAttachments])

  useDrop(bridge, open, insert, addAttachments)

  /** The composer's + button: pick local files and add them to the message. */
  const pickAttachments = useCallback(() => {
    if (bridge === null) return
    void bridge.pickAttachments(chat.workspace ?? '').then((picked: Attachment[]) => {
      addAttachments(picked)
    }, () => {
      // A cancelled or failed dialog just leaves the message as it was.
    })
  }, [bridge, chat.workspace, addAttachments])

  /* 修复黏贴图片不起作用的毛病 */
  const pasteImages = useCallback((images: File[]) => {
    if (bridge === null) return
    void saveImages(bridge, images).then(files => { addAttachments(files, draftKey) }, (error: unknown) => {
      setNotice(String(error))
    })
  }, [bridge, addAttachments, draftKey])

  /* 图片附件的小缩略图，显示在输入框上方；非图片返回空 */
  useEffect(() => {
    if (bridge === null || attachments.length === 0) {
      setThumbnails({})
      return
    }
    let alive = true
    void Promise.all(attachments.map(async (item) => [item.path, { thumbnail: await bridge.attachmentPreview(item.path).catch(() => ''), size: await bridge.attachmentSize(item.path).catch(() => -1) }] as const))
      .then((entries) => {
        if (alive) setThumbnails(Object.fromEntries(entries))
      })
    return () => {
      alive = false
    }
  }, [attachments, bridge])

  useEffect(() => {
    if (bridge === null) return
    const off = bridge.on('askRequested', (text, files) => {
      showChatPanel()
      openChat(null)
      const title = text === '' ? fileName(files[0] ?? '') : text.replace(/\s+/g, ' ').trim().slice(0, 24)
      replaceDraft(composerDraftKey(null, null), { text,
        attachments: files.map(file => ({ path: file, name: fileName(file), image: false })),
        title: title === '' ? undefined : title,
      })
      setFocusRequest(n => n + 1)
    })
    // Asks queued before the page listened arrive now.
    bridge.ready()
    return off
  }, [bridge, openChat, replaceDraft, showChatPanel])

  useEffect(() => bridge?.on('settingFailed', setNotice), [bridge])
  useEffect(() => bridge?.on('turnRevealRequested', showChatPanel), [bridge, showChatPanel])

  const { refresh: refreshAccounts } = accounts
  useEffect(() => bridge?.on('coreRestarted', () => {
    // Asking for the accounts starts AI Core again.
    refreshAccounts()
    setNotice(t.coreRestarted)
  }), [bridge, refreshAccounts])

  const send = sendChat && ((text: string) => {
    setNotice(undefined)
    // 附件仍然按界面约定写成标记行，native 侧发送时转成真正的 ACP 附件
    const content = joinAttachments(text, attachments)
    if (chat.running) chat.enqueue(content)
    else sendChat(content, chat.current === undefined ? askTitle : undefined)
    clearDraft()
  })

  /** Put a sent or queued message back into the composer. */
  const restoreMessage = (content: string) => {
    const message = splitAttachments(content)
    if (message.text !== '') insert(message.text)
    addAttachments(message.attachments)
  }

  const approval = chat.approvals.find(item => item.conversationId === chat.current?.id)

  if (!ready) {
    return <div ref={frameElement} className={clsx(frame.frame, local.frame)} aria-busy="true" />
  }

  return (
    <div ref={frameElement} className={clsx(frame.frame, local.frame)} style={{ gridTemplateColumns: `${SIDEBAR_WIDTH}px minmax(0, 1fr) 0px` }}>
      <div className={clsx(frame.sidebarCol, local.sidebarCol)}>
        <Sidebar
          workspace={chat.workspace}
          workspaces={chat.workspaces}
          onWorkspace={openWorkspace}
          onWorkspaceAction={async (deleting, path, name, count) => {
            const answer = await bridge?.workspaceDialog(deleting, path, name, count)
            if (!answer) return
            if (!deleting) {
              chat.renameWorkspace(path, answer)
              return
            }
            chat.deleteWorkspace(path)
          }}
          onPickWorkspace={() => void pickWorkspace()}
          sessions={chat.conversations}
          currentId={panel === 'chat' ? chat.current?.id ?? null : null}
          onNew={() => chat.workspace === null ? open(null) : openWorkspace(chat.workspace)}
          onChat={switchToChat}
          onCode={switchToCode}
          onOpen={open}
          onRename={chat.rename}
          onDelete={chat.remove}
          runningIds={chat.runningIds}
          waitingIds={chat.approvals.map(item => item.conversationId)}
          skillsActive={panel === 'skills'}
          memoryActive={panel === 'memory'}
          onConversationAction={showChatPanel}
          onSkills={bridge === null ? undefined : () => { setPanel('skills'); bridge.openNativeSkills(chat.workspace ?? '', SIDEBAR_WIDTH) }}
          onMemory={bridge === null ? undefined : () => { setPanel('memory'); bridge.openNativeMemory(SIDEBAR_WIDTH) }}
          onSettings={bridge === null ? undefined : openSettings}
        />
      </div>
      <div className={clsx(frame.centerCol, local.centerCol)} data-panel={panel}>
        <div className={local.conversation} inert={panel !== 'chat'} aria-hidden={panel !== 'chat'}>
        <BridgeContext value={bridge}>
        <ConversationPanel
          accountBilling={automaticBilling && accountBilling?.accountId === accountId ? accountBilling : undefined}
          workspaceName={chat.workspace === null ? null : chat.workspaces.find(folder => folder.path === chat.workspace)?.name ?? tr('无工作区')}
          conversation={chat.current}
          running={chat.running}
          historyBusy={chat.historyBusy}
          activityAt={chat.activityAt}
          approval={approval}
          draft={draft}
          onDraftChange={setDraft}
          tools={(
            <>
              <ModeSelect {...modes} />
              <ModelSelect
                accounts={accounts}
                provider={chat.provider}
                onSelect={chat.setProvider}
                onManage={openSettings}
              />
            </>
          )}
          notice={chat.historyError ?? chat.restoreNotice ?? notice}
          focusRequest={focusRequest}
          sendOnEnter={sendOnEnter}
          onAttach={bridge === null ? undefined : pickAttachments}
          onPasteImages={bridge === null ? undefined : pasteImages}
          attachments={attachments.map(item => ({ path: item.path, name: item.name, thumbnail: thumbnails[item.path]?.thumbnail ?? '', size: thumbnails[item.path]?.size }))}
          onRemoveAttachment={removeAttachment}
          onSend={send}
          onStop={chat.stop}
          startedByQueue={chat.startedByQueue}
          queue={chat.queue}
          queueHeld={chat.queueHeld}
          queueActions={{
            onSendNow: chat.sendQueued,
            onRemove: chat.dequeue,
            onEdit: (id) => {
              const message = chat.queue.find(item => item.id === id)
              if (message === undefined) return
              chat.dequeue(id)
              restoreMessage(message.content)
            },
          }}
          onAnswer={chat.answer}
          onRewind={index => { void chat.rewind(index).then(text => {
            if (text !== undefined) restoreMessage(text)
          }) }}
          onRetry={chat.retry}
          onEdit={chat.edit}
          onFork={chat.fork}
        />
        </BridgeContext>
        </div>
      </div>
      <div className={frame.rightbarCol} />
      {settingsOpen && bridge !== null && (
        <SettingsDialog
          bridge={bridge}
          accounts={accounts}
          onClose={() => {
            setSettingsOpen(false)
          }}
        />
      )}
    </div>
  )
}
