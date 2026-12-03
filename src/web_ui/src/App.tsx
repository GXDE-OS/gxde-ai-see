import { useCallback, useEffect, useLayoutEffect, useRef, useState } from 'react'
import clsx from 'clsx'
import { useDrop } from './chat/drop'
import { tr } from './chat/i18n'
import { t } from './chat/strings'
import { useAccounts, useModes } from './chat/useBackend'
import { useChat } from './chat/useChat'
import { ModelSelect, ModeSelect } from './components/ComposerTools'
import { ConversationPanel } from './components/ConversationPanel'
import { SettingsDialog } from './components/SettingsDialog'
import { Sidebar } from './components/Sidebar'
import type { Attachment, AccountBilling } from './ipc/bridge'
import { useBridge } from './ipc/useBridge'
import frame from './vendor/dsh/layout/AppFrame.module.css'
import local from './App.module.css'

const SIDEBAR_WIDTH = 280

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

const fileName = (path: string) => path.split('/').filter(Boolean).at(-1) ?? path

export function App() {
  useColorScheme()
  const bridge = useBridge()
  const chat = useChat(bridge)
  const frameElement = useRef<HTMLDivElement>(null)
  const code = chat.workspace !== null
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
  /** 草稿按会话保存；还没发出去的「新对话」按工作区分开。 */
  const draftKey = chat.current?.id ?? `new:${chat.workspace ?? ''}`
  const [drafts, setDrafts] = useState<Record<string, string>>({})
  const draft = drafts[draftKey] ?? ''
  const setDraft = useCallback((text: string) => {
    setDrafts(current => ({ ...current, [draftKey]: text }))
  }, [draftKey])
  const setDraftFor = useCallback((key: string, text: string) => {
    setDrafts(current => ({ ...current, [key]: text }))
  }, [])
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
  const [attachments, setAttachments] = useState<Attachment[]>([])
  const [thumbnails, setThumbnails] = useState<Record<string, { thumbnail: string; size: number }>>({})
  // Title for the conversation an ask from the panel starts.
  const [askTitle, setAskTitle] = useState<string | undefined>(undefined)
  const [settingsOpen, setSettingsOpen] = useState(false)
  const openSettings = () => {
    if (bridge && !bridge.openNativeSettings()) setSettingsOpen(true)
  }
  const [notice, setNotice] = useState<string | undefined>(undefined)
  const [focusRequest, setFocusRequest] = useState(0)

  const { open: openChat, send: sendChat } = chat
  const open = useCallback((id: string | null) => {
    setAskTitle(undefined)
    setAttachments([])
    openChat(id)
  }, [openChat])

  const openWorkspace = (path: string) => {
    setAskTitle(undefined)
    setAttachments([])
    chat.openWorkspace(path)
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

  const insert = useCallback((text: string) => {
    setDrafts(current => {
      const value = current[draftKey] ?? ''
      return { ...current, [draftKey]: value === '' || value.endsWith('\n') ? value + text : `${value}\n${text}` }
    })
    setFocusRequest(n => n + 1)
  }, [draftKey])

  const addAttachments = useCallback((files: Attachment[]) => {
    if (files.length === 0) return
    setAttachments(current => {
      const known = new Set(current.map(item => item.path))
      const added = files.filter(item => !known.has(item.path))
      return added.length === 0 ? current : [...current, ...added]
    })
    setFocusRequest(n => n + 1)
  }, [])

  const removeAttachment = useCallback((path: string) => {
    setAttachments(current => current.filter(item => item.path !== path))
  }, [])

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
      openChat(null)
      setDraftFor(`new:${chat.workspace ?? ''}`, text)
      setAttachments(files.map(file => ({ path: file, name: fileName(file), image: false })))
      const title = text === '' ? fileName(files[0] ?? '') : text.replace(/\s+/g, ' ').trim().slice(0, 24)
      setAskTitle(title === '' ? undefined : title)
      setFocusRequest(n => n + 1)
    })
    // Asks queued before the page listened arrive now.
    bridge.ready()
    return off
  }, [bridge, openChat, addAttachments, setDraftFor, chat.workspace])

  useEffect(() => bridge?.on('turnRevealRequested', () => {
    const running = chat.conversations.find(item => item.id === chat.runningId)
    if (running && (running.workspace ?? null) !== chat.workspace) {
      setAttachments([])
      setAskTitle(undefined)
    }
  }), [bridge, chat.conversations, chat.runningId, chat.workspace])

  useEffect(() => bridge?.on('settingFailed', setNotice), [bridge])

  const { refresh: refreshAccounts } = accounts
  useEffect(() => bridge?.on('coreRestarted', () => {
    // Asking for the accounts starts AI Core again.
    refreshAccounts()
    setNotice(t.coreRestarted)
  }), [bridge, refreshAccounts])

  const send = sendChat && ((text: string) => {
    setNotice(undefined)
    // 附件仍然按界面约定写成标记行，native 侧发送时转成真正的 ACP 附件
    const content = [text.trim(), ...attachments.map(item => (item.image ? t.droppedImage(item.path) : t.droppedFile(item.path)))]
      .filter(part => part !== '')
      .join('\n')
    sendChat(content, chat.current === undefined ? askTitle : undefined)
    setAskTitle(undefined)
    setAttachments([])
  })

  const approval = chat.approvals.find(item => item.conversationId === chat.current?.id)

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
            if (path === chat.workspace) {
              setAttachments([])
              setAskTitle(undefined)
            }
            chat.deleteWorkspace(path)
          }}
          onPickWorkspace={() => void pickWorkspace()}
          sessions={chat.conversations}
          currentId={chat.current?.id ?? null}
          onNew={() => chat.workspace === null ? open(null) : openWorkspace(chat.workspace)}
          onChat={() => open(null)}
          onOpen={open}
          onRename={chat.rename}
          onDelete={chat.remove}
          runningId={chat.runningId}
          waitingIds={chat.approvals.map(item => item.conversationId)}
          onSettings={bridge === null ? undefined : openSettings}
        />
      </div>
      <div className={clsx(frame.centerCol, local.centerCol)}>
        <ConversationPanel
          accountBilling={automaticBilling && accountBilling?.accountId === accountId ? accountBilling : undefined}
          workspaceName={chat.workspace === null ? null : chat.workspaces.find(folder => folder.path === chat.workspace)?.name ?? tr('无工作区')}
          conversation={chat.current}
          running={chat.running}
          busy={chat.runningId !== null && !chat.running}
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
          notice={notice}
          focusRequest={focusRequest}
          sendOnEnter={sendOnEnter}
          onAttach={bridge === null ? undefined : pickAttachments}
          attachments={attachments.map(item => ({ path: item.path, name: item.name, thumbnail: thumbnails[item.path]?.thumbnail ?? '', size: thumbnails[item.path]?.size }))}
          onRemoveAttachment={removeAttachment}
          onSend={send}
          onStop={chat.stop}
          onAnswer={chat.answer}
          onRetry={chat.retry}
          onEdit={chat.edit}
          onFork={chat.fork}
        />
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
