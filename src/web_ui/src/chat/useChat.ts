import { useCallback, useEffect, useReducer, useRef, useState } from 'react'
import type {
  Answers, AskQuestion, BillingRequest, Bridge, ChatMessage, Conversation, ConversationStore, PermissionOption, Provider, StopReason, ToolCall, ToolCallStatus, TaskEntry, TaskStatus,
} from '../ipc/bridge'
import { splitAttachments } from './attachments'
import { appendReasoning, appendText, closeReply, updateTool } from './reply'
import { StreamBuffer } from './streamBuffer'
import { t } from './strings'

export interface Approval {
  key: string
  conversationId: string
  toolCall: ToolCall
  options: PermissionOption[]
  questions: AskQuestion[]
}

export interface Workspace {
  path: string
  name: string
}

function folderName(path: string) {
  return path.split('/').filter(Boolean).at(-1) || '/'
}

/** Written during a reply, to be sent once it is done. */
export interface QueuedMessage {
  id: string
  content: string
}

interface Queue {
  items: QueuedMessage[]
  /** The last reply was stopped or failed: wait for the user. */
  held: boolean
}

interface RunningTurn {
  /** Started from the queue, not by the user just now. */
  queued?: boolean
  /** Stopped only to make way for the queue's first message. */
  sendNext?: boolean
  activityAt: number
  checkpoint?: { streamId: string; reply: ChatMessage }
}

interface State {
  workspace: string | null
  workspaces: Workspace[]
  loaded: boolean
  conversations: Conversation[]
  currentId: string | null
  running: Record<string, RunningTurn>
  approvals: Approval[]
  /** By conversation; without empty ones. */
  queues: Record<string, Queue>
  /** The last pick, for conversations not started yet. */
  draftProvider: Provider | undefined
  /** Bumped by every change worth writing to chat.json. */
  revision: number
}

type Action =
  | { type: 'streamState'; id: string; streamId: string; phase: 'start' | 'retry'; time: number }
  | { type: 'load'; store: ConversationStore }
  | { type: 'billing'; id: string; request: BillingRequest }
  | { type: 'open'; id: string | null }
  | { type: 'workspace'; path: string }
  | { type: 'restoreWorkspace'; path: string }
  | { type: 'renameWorkspace'; path: string; name: string }
  | { type: 'deleteWorkspace'; path: string }
  | { type: 'reveal'; id?: string }
  | { type: 'provider'; provider: Provider }
  | { type: 'rename'; id: string; title: string }
  | { type: 'title'; id: string; title?: string }
  | { type: 'remove'; ids: string[] }
  | { type: 'add'; conversation: Conversation }
  | { type: 'truncate'; id: string; index: number; time: number }
  | { type: 'resume'; id: string; time: number }
  | { type: 'start'; conversation: Conversation; queued?: string }
  | { type: 'enqueue'; id: string; message: QueuedMessage }
  | { type: 'dequeue'; id: string; messageId: string }
  | { type: 'sendNext'; id: string; messageId: string }
  | { type: 'stream'; id: string; time: number; update: (reply: ChatMessage, time: number) => ChatMessage }
  | { type: 'activity'; id: string; time: number }
  | { type: 'ask'; approval: Approval }
  | { type: 'drop'; key: string; time: number }
  | { type: 'end'; id: string; time: number; stopReason?: StopReason; error?: string }

const byRecent = (a: Conversation, b: Conversation) => b.updatedAt - a.updatedAt

function updateReply(state: State, id: string, update: (reply: ChatMessage) => ChatMessage): Conversation[] {
  return state.conversations.map((conversation) => {
    const reply = conversation.messages.at(-1)
    if (conversation.id !== id || reply?.role !== 'assistant') return conversation
    return { ...conversation, messages: [...conversation.messages.slice(0, -1), update(reply)] }
  })
}

function setQueue(queues: State['queues'], id: string, change: (queue: Queue) => Queue): State['queues'] {
  const { [id]: queue, ...others } = queues
  const next = change(queue ?? { items: [], held: false })
  return next.items.length === 0 ? others : { ...others, [id]: next }
}

function reduce(state: State, action: Action): State {
  switch (action.type) {
    case 'enqueue':
      return { ...state, queues: setQueue(state.queues, action.id, queue => ({ ...queue, items: [...queue.items, action.message] })) }
    case 'dequeue':
      return { ...state, queues: setQueue(state.queues, action.id, queue => ({ ...queue, items: queue.items.filter(item => item.id !== action.messageId) })) }
    case 'sendNext': {
      const turn = state.running[action.id]
      return { ...state,
        running: turn ? { ...state.running, [action.id]: { ...turn, sendNext: true } } : state.running,
        queues: setQueue(state.queues, action.id, queue => ({ held: false,
          items: [...queue.items.filter(item => item.id === action.messageId), ...queue.items.filter(item => item.id !== action.messageId)] })),
      }
    }
    case 'truncate':
      return { ...state, revision: state.revision + 1,
        conversations: state.conversations.map(item => item.id === action.id
          ? { ...item, messages: item.messages.slice(0, action.index), updatedAt: action.time } : item),
      }
    case 'resume': {
      if (state.running[action.id]) return state
      const conversations = updateReply(state, action.id, reply => {
        const { error: _error, stopReason: _stopReason, time: _time, ...content } = reply
        return content
      })
      return { ...state, conversations, running: { ...state.running, [action.id]: { activityAt: action.time } }, revision: state.revision + 1,
        queues: setQueue(state.queues, action.id, queue => ({ ...queue, held: false })) }
    }
    case 'streamState': {
      const turn = state.running[action.id]
      if (!turn) return state
      if (action.phase === 'start') {
        const reply = state.conversations.find(conversation => conversation.id === action.id)?.messages.at(-1)
        return reply?.role === 'assistant' ? { ...state, running: { ...state.running, [action.id]: { ...turn, checkpoint: { streamId: action.streamId, reply } } } } : state
      }
      const checkpoint = turn.checkpoint
      if (!checkpoint || checkpoint.streamId !== action.streamId) return state
      return { ...state, running: { ...state.running, [action.id]: { ...turn, activityAt: action.time } }, conversations: updateReply(state, action.id, () => checkpoint.reply) }
    }
    case 'load': {
      const folders = action.store.workspaces ?? []
      const code = folders.flatMap(folder => folder.sessions.map(session => ({ ...session, workspace: folder.path })))
      return { ...state, loaded: true, workspaces: folders.filter(folder => folder.path).map(({ path, name }) => ({ path, name: name || folderName(path) })),
        conversations: [...(action.store.conversations ?? []), ...code].sort(byRecent) }
    }
    case 'workspace': {
      const add = !!action.path && !state.workspaces.some(folder => folder.path === action.path)
      return { ...state, workspace: action.path, currentId: null,
        workspaces: add ? [...state.workspaces, { path: action.path, name: folderName(action.path) }] : state.workspaces,
        revision: state.revision + Number(add) }
    }
    case 'restoreWorkspace': {
      const add = !!action.path && !state.workspaces.some(folder => folder.path === action.path)
      const latest = state.conversations.filter(item => item.workspace === action.path).sort(byRecent)[0]
      return { ...state, workspace: action.path, currentId: latest?.id ?? null,
        workspaces: add ? [...state.workspaces, { path: action.path, name: folderName(action.path) }] : state.workspaces,
        revision: state.revision + Number(add) }
    }
    case 'renameWorkspace':
      return { ...state, workspaces: state.workspaces.map(folder => folder.path === action.path
        ? { ...folder, name: action.name } : folder), revision: state.revision + 1 }
    case 'deleteWorkspace': {
      const active = state.workspace === action.path
      return { ...state,
        workspaces: state.workspaces.filter(folder => folder.path !== action.path),
        conversations: state.conversations.filter(session => session.workspace !== action.path),
        running: Object.fromEntries(Object.entries(state.running).filter(([id]) => !state.conversations.some(session => session.id === id && session.workspace === action.path))),
        queues: Object.fromEntries(Object.entries(state.queues).filter(([id]) => !state.conversations.some(session => session.id === id && session.workspace === action.path))),
        approvals: state.approvals.filter(approval => !state.conversations.some(session => session.id === approval.conversationId && session.workspace === action.path)),
        workspace: active ? '' : state.workspace,
        currentId: active ? null : state.currentId,
        revision: state.revision + 1,
      }
    }
    case 'open':
    case 'reveal': {
      const id = action.type === 'open' ? action.id : action.id ?? Object.keys(state.running)[0] ?? state.currentId
      const session = state.conversations.find(item => item.id === id)
      return { ...state, currentId: id, workspace: session?.workspace ?? null }
    }
    case 'provider':
      if (state.currentId === null) return { ...state, draftProvider: action.provider }
      return {
        ...state,
        draftProvider: action.provider,
        conversations: state.conversations.map(conversation =>
          conversation.id === state.currentId ? { ...conversation, provider: action.provider } : conversation),
        revision: state.revision + 1,
      }
    case 'rename':
      return {
        ...state,
        conversations: state.conversations.map(conversation =>
          conversation.id === action.id ? { ...conversation, title: action.title, autoTitle: false } : conversation),
        revision: state.revision + 1,
      }
    case 'title':
      return {
        ...state,
        conversations: state.conversations.map(conversation =>
          conversation.id === action.id && conversation.autoTitle === true
            ? { ...conversation, title: action.title ?? conversation.title, autoTitle: false }
            : conversation),
        revision: state.revision + 1,
      }
    case 'remove':
      return {
        ...state,
        conversations: state.conversations.filter(conversation => !action.ids.includes(conversation.id)),
        running: Object.fromEntries(Object.entries(state.running).filter(([id]) => !action.ids.includes(id))),
        queues: Object.fromEntries(Object.entries(state.queues).filter(([id]) => !action.ids.includes(id))),
        approvals: state.approvals.filter(approval => !action.ids.includes(approval.conversationId)),
        currentId: state.currentId !== null && action.ids.includes(state.currentId) ? null : state.currentId,
        revision: state.revision + 1,
      }
    case 'add':
    case 'start': {
      if (state.running[action.conversation.id]) return state
      const others = state.conversations.filter(conversation => conversation.id !== action.conversation.id)
      const next = {
        ...state,
        conversations: [action.conversation, ...others],
        // A queued message goes out wherever the user is by now.
        currentId: action.type === 'start' && action.queued !== undefined ? state.currentId : action.conversation.id,
        revision: state.revision + 1,
      }
      return action.type === 'add' ? next : { ...next,
        running: { ...state.running, [action.conversation.id]: { activityAt: action.conversation.updatedAt, queued: action.queued !== undefined } },
        queues: setQueue(state.queues, action.conversation.id, queue => ({ held: false, items: queue.items.filter(item => item.id !== action.queued) })),
      }
    }
    case 'billing':
      if (!state.running[action.id]) return state
      return {
        ...state,
        conversations: state.conversations.map(conversation => {
          const requests = conversation.billingRequests ?? []
          if (conversation.id !== action.id || requests.some(request => request.id === action.request.id)) return conversation
          return { ...conversation,
            billingIncomplete: conversation.billingIncomplete || (requests.length === 0 && conversation.messages.some(message => message.contextUsage)),
            billingRequests: [...requests, action.request],
          }
        }),
        revision: state.revision + 1,
      }
    case 'stream':
      if (!state.running[action.id]) return state
      return { ...state, conversations: updateReply(state, action.id, reply => action.update(reply, action.time)) }
    case 'activity':
      return state.running[action.id] ? { ...state, running: { ...state.running, [action.id]: { ...state.running[action.id], activityAt: action.time } } } : state
    case 'ask':
      if (!state.running[action.approval.conversationId]) return state
      return { ...state, approvals: [...state.approvals, action.approval] }
    case 'drop': {
      const id = state.approvals.find(approval => approval.key === action.key)?.conversationId
      return { ...state, approvals: state.approvals.filter(approval => approval.key !== action.key),
        running: id && state.running[id] ? { ...state.running, [id]: { ...state.running[id], activityAt: action.time } } : state.running }
    }
    case 'end': {
      const turn = state.running[action.id]
      if (!turn) return state
      const snapshot = action.error ? turn.checkpoint?.reply : undefined
      const { [action.id]: _ended, ...running } = state.running
      const conversations = updateReply(state, action.id, reply =>
        closeReply(snapshot ?? reply, action.time, action.stopReason, action.error)).map(conversation => conversation.id === action.id ? { ...conversation, updatedAt: action.time } : conversation)
      return {
        ...state,
        conversations: conversations.sort(byRecent),
        running,
        queues: setQueue(state.queues, action.id, queue => ({ ...queue,
          held: action.error !== undefined || (action.stopReason !== 'end_turn' && turn.sendNext !== true) })),
        approvals: state.approvals.filter(approval => approval.conversationId !== action.id),
        revision: state.revision + 1,
      }
    }
  }
}

const INITIAL: State = {
  workspace: null, workspaces: [], loaded: false, conversations: [], currentId: null, running: {}, approvals: [], queues: {}, draftProvider: undefined, revision: 0,
}

export interface Chat {
  workspace: string | null
  workspaces: Workspace[]
  renameWorkspace: (path: string, name: string) => void
  deleteWorkspace: (path: string) => void
  openWorkspace: (path: string) => void
  conversations: Conversation[]
  current: Conversation | undefined
  /** All conversations whose turns are streaming, including those in the background. */
  runningIds: string[]
  /** The current conversation's turn is streaming. */
  running: boolean
  activityAt: number
  historyBusy: boolean
  historyError: string | undefined
  /** True once the startup mode has been decided; gates the first paint. */
  restored: boolean
  /** One-off hint when the remembered workspace is gone. */
  restoreNotice: string | undefined
  rewind: (index: number) => Promise<string | undefined>
  approvals: Approval[]
  /** The current conversation's pick, or the one a new conversation will take. */
  provider: Provider | undefined
  setProvider: (provider: Provider) => void
  open: (id: string | null) => void
  rename: (id: string, title: string) => void
  remove: (ids: string[]) => void
  /** Undefined outside the host. */
  send: ((text: string, title?: string) => void) | undefined
  /** The current conversation's messages waiting for its reply to finish. */
  queue: QueuedMessage[]
  /** The queue waits for the user, after a stopped or failed reply. */
  queueHeld: boolean
  /** The current reply was started by the queue. */
  startedByQueue: boolean
  enqueue: (text: string) => void
  dequeue: (messageId: string) => void
  /** Send a queued message now, stopping the reply in progress. */
  sendQueued: (messageId: string) => void
  /** Answer the user message before index again. */
  retry: (index: number) => void
  /** Replace the user message at index and answer from there. */
  edit: (index: number, text: string) => Promise<boolean>
  /** Copy the conversation up to index into a new one. */
  fork: (index: number) => void
  answer: (key: string, optionId: string, answers?: Answers) => void
  stop: () => void
}

export function useChat(bridge: Bridge | null): Chat {
  const [state, dispatch] = useReducer(reduce, INITIAL)
  const historyPending = useRef(new Set<string>())
  const [historyStatus, setHistoryStatus] = useState<Record<string, { pending: boolean; error?: string }>>({})

  useEffect(() => {
    if (bridge === null) return
    let alive = true
    const now = Date.now
    const activity = new Map<string, number>()
    const buffer = new StreamBuffer((kind, id, text) => {
      const append = kind === 'delta' ? appendText : appendReasoning
      dispatch({ type: 'stream', id, time: now(), update: (reply, time) => append(reply, text, time) })
    })
    const unsubscribe = [
      bridge.on('streamState', (id, streamId, phase) => {
        buffer.flush()
        dispatch({ type: 'streamState', id, streamId, phase, time: now() })
      }),
      bridge.on('plan', (id, entries) => {
        buffer.flush()
        const statuses: TaskStatus[] = ['pending', 'in_progress', 'completed', 'blocked', 'cancelled']
        const taskPlan: TaskEntry[] = entries.filter(entry => entry && typeof entry.content === 'string').map(entry => {
          const value = entry._meta?.['gxde-ai-core/taskStatus'] ?? entry.status
          const status = statuses.includes(value as TaskStatus) ? value as TaskStatus : 'pending'
          return { content: entry.content, status }
        })
        dispatch({ type: 'stream', id, time: now(), update: reply => ({ ...reply, taskPlan }) })
      }),
      bridge.on('delta', (id, text) => {
        buffer.push('delta', id, text)
      }),
      bridge.on('contextUsage', (id, used, size, cost) => {
        buffer.flush()
        const request = cost?.billing?.request
        if (request?.id) dispatch({ type: 'billing', id, request })
        dispatch({ type: 'stream', id, time: now(), update: reply => {
          const reportedCost = cost && Number.isFinite(cost.amount) && cost.amount >= 0 && /^[A-Z]{3}$/.test(cost.currency)
            ? cost : reply.contextUsage?.cost
          const context = used >= 0 && size > 0 ? { used, size } : reply.contextUsage ?? { used: 0, size: 0 }
          return { ...reply, contextUsage: { ...context, cost: reportedCost } }
        } })
      }),
      bridge.on('thought', (id, text) => {
        buffer.push('thought', id, text)
      }),
      bridge.on('toolCall', (id, toolCallId, title, kind, status: ToolCallStatus, content, rawInput) => {
        buffer.flush()
        dispatch({ type: 'stream', id, time: now(), update: (reply, time) => updateTool(reply, toolCallId, title, kind, status, content, time, rawInput) })
      }),
      bridge.on('activity', (id) => {
        // Sent with every few characters, and each one renders the page.
        const time = now()
        if (time - (activity.get(id) ?? 0) < 1000) return
        activity.set(id, time)
        dispatch({ type: 'activity', id, time })
      }),
      bridge.on('permissionRequested', (conversationId, key, toolCall, options, questions) => {
        buffer.flush()
        dispatch({ type: 'ask', approval: { key, conversationId, toolCall, options, questions } })
      }),
      bridge.on('permissionDropped', (key) => {
        dispatch({ type: 'drop', key, time: now() })
      }),
      bridge.on('finished', (id, stopReason) => {
        buffer.flush()
        dispatch({ type: 'end', id, time: now(), stopReason })
      }),
      bridge.on('failed', (id, error) => {
        buffer.flush()
        dispatch({ type: 'end', id, time: now(), error })
      }),
      bridge.on('turnRevealRequested', (id) => {
        dispatch({ type: 'reveal', ...(id ? { id } : {}) })
      }),
    ]
    void bridge.loadConversations().then((store) => {
      if (alive) dispatch({ type: 'load', store })
    })
    return () => {
      alive = false
      for (const off of unsubscribe) off()
      buffer.dispose()
    }
  }, [bridge])

  const [restore, setRestore] = useState<{ done: boolean; notice?: string }>({ done: false })

  /* 启动时恢复上次的模式；等会话加载完再决定，避免先渲染 Chat 再跳到 Code。 */
  useEffect(() => {
    if (bridge === null || !state.loaded || restore.done) return
    let alive = true
    void bridge.settings().then(async (settings) => {
      const workspace = settings.lastWorkspace ?? ''
      if (settings.restoreLastMode === false || settings.lastMode !== 'code') {
        if (alive) setRestore({ done: true })
        return
      }
      const usable = workspace === '' || await bridge.workspaceExists(workspace).catch(() => false)
      if (!alive) return
      if (usable) dispatch({ type: 'restoreWorkspace', path: workspace })
      setRestore({ done: true, notice: usable ? undefined : t.restoreWorkspaceMissing(workspace) })
    }, () => {
      if (alive) setRestore({ done: true })
    })
    return () => { alive = false }
  }, [bridge, state.loaded, restore.done])

  /* 模式一变化就写盘，异常退出也能恢复；启动恢复完成前不写，避免覆盖记录。 */
  const savedUi = useRef<string | null>(null)
  useEffect(() => {
    if (bridge === null || !state.loaded || !restore.done) return
    const mode = state.workspace === null ? 'chat' : 'code'
    const key = `${mode}\n${state.workspace ?? ''}`
    if (savedUi.current === key) return
    savedUi.current = key
    bridge.saveUiState(mode, state.workspace ?? '')
  }, [bridge, restore.done, state.loaded, state.workspace])

  const saved = useRef(0)
  useEffect(() => {
    if (bridge === null || !state.loaded || state.revision === saved.current) return
    saved.current = state.revision
    void bridge.saveConversations({
      version: 1,
      conversations: state.conversations.filter(item => item.workspace === undefined),
      workspaces: [{ path: '' }, ...state.workspaces].map(folder => ({ ...folder, sessions: state.conversations.filter(item => item.workspace === folder.path) })),
    })
  }, [bridge, state])

  const titling = useRef(new Set<string>())
  useEffect(() => {
    if (bridge === null) return
    for (const { id, autoTitle, messages, provider } of state.conversations) {
      if (autoTitle !== true || state.running[id] !== undefined || titling.current.has(id)) continue
      const [question, reply] = messages.slice(-2)
      if (question?.role !== 'user' || reply?.role !== 'assistant') continue
      // Interrupted or failed: the next good reply gets its turn.
      if (reply.time === undefined || reply.stopReason !== undefined || reply.error !== undefined || reply.content.trim() === '') continue
      titling.current.add(id)
      void bridge.summarizeTitle(question.content, reply.content, provider).then(
        (title) => {
          dispatch({ type: 'title', id, title })
        },
        () => {
          dispatch({ type: 'title', id })
        },
      )
    }
  }, [bridge, state.conversations, state.running])

  const current = state.conversations.find(conversation => conversation.id === state.currentId)

  // Answers the last message of history, which must be the user's.
  const start = useCallback((base: Conversation, history: ChatMessage[], queued?: string) => {
    if (bridge === null || state.running[base.id] || historyPending.current.has(base.id)) return
    const time = Date.now()
    dispatch({ type: 'start', ...(queued === undefined ? {} : { queued }), conversation: { ...base, updatedAt: time, messages: [...history, { role: 'assistant', content: '' }] } })
    bridge.send(base.id, history.map(({ role, content }) => ({ role, content })), base.provider, base.workspace)
  }, [bridge, state.running])

  useEffect(() => {
    for (const [id, { items, held }] of Object.entries(state.queues)) {
      const conversation = state.conversations.find(item => item.id === id)
      if (held || state.running[id] || conversation === undefined) continue
      start(conversation, [...conversation.messages, { role: 'user', content: items[0]!.content, time: Date.now() }], items[0]!.id)
    }
  }, [start, state.conversations, state.queues, state.running])

  const currentId = current?.id
  const enqueue = useCallback((text: string) => {
    const content = text.trim()
    if (currentId !== undefined && content !== '') dispatch({ type: 'enqueue', id: currentId, message: { id: crypto.randomUUID(), content } })
  }, [currentId])
  const dequeue = useCallback((messageId: string) => {
    if (currentId !== undefined) dispatch({ type: 'dequeue', id: currentId, messageId })
  }, [currentId])
  const sendQueued = useCallback((messageId: string) => {
    if (currentId === undefined || historyPending.current.has(currentId)) return
    dispatch({ type: 'sendNext', id: currentId, messageId })
    if (state.running[currentId]) bridge?.cancel(currentId)
  }, [bridge, currentId, state.running])

  const send = useCallback((text: string, title?: string) => {
    const content = text.trim()
    if (!state.loaded || content === '') return
    const time = Date.now()
    const { text: words, attachments } = splitAttachments(content)
    const base: Conversation = current ?? {
      id: crypto.randomUUID(),
      title: title ?? (words || attachments[0]!.name).split('\n', 1)[0]!.slice(0, 24),
      autoTitle: true,
      updatedAt: time,
      messages: [],
      ...(state.workspace !== null ? { workspace: state.workspace } : {}),
      ...(state.draftProvider === undefined ? {} : { provider: state.draftProvider }),
    }
    start(base, [...base.messages, { role: 'user', content, time }])
  }, [current, start, state.draftProvider, state.loaded, state.workspace])

  const prepareHistory = useCallback(async (conversation: Conversation, index: number): Promise<boolean> => {
    const id = conversation.id
    if (!bridge || state.running[id] || historyPending.current.has(id)) return false
    historyPending.current.add(id)
    setHistoryStatus(status => ({ ...status, [id]: { pending: true } }))
    try {
      const answer = await bridge.historyDialog(!!conversation.workspace, conversation.messages.length - index)
      if (!answer.confirmed) return false
      if (conversation.workspace) {
        await bridge.rewindHistory(id, conversation.workspace, index, answer.files)
      }
      bridge.forget(id)
      return true
    } catch (error) {
      setHistoryStatus(status => ({ ...status, [id]: { pending: false, error: String(error) } }))
      return false
    } finally {
      historyPending.current.delete(id)
      setHistoryStatus(status => ({ ...status, [id]: { ...status[id], pending: false } }))
    }
  }, [bridge, state.running])

  const retry = useCallback(async (index: number) => {
    if (current === undefined || state.running[current.id] || historyPending.current.has(current.id)) return
    if (index === current.messages.length - 1 && current.messages[index]?.error !== undefined) {
      if (!bridge) return
      dispatch({ type: 'resume', id: current.id, time: Date.now() })
      bridge.retry(current.id, current.messages.length)
      return
    }
    const history = current.messages.slice(0, index)
    if (history.at(-1)?.role !== 'user') return
    if (current.workspace !== undefined && !await prepareHistory(current, index - 1)) return
    start(current, history)
  }, [bridge, current, start, state.running, prepareHistory])

  const edit = useCallback(async (index: number, text: string) => {
    const content = text.trim()
    if (current === undefined || state.running[current.id] || historyPending.current.has(current.id) || content === '') return false
    if (current.workspace !== undefined && !await prepareHistory(current, index)) return false
    start(current, [...current.messages.slice(0, index), { role: 'user', content, time: Date.now() }])
    return true
  }, [current, start, state.running, prepareHistory])

  const rewind = useCallback(async (index: number) => {
    if (!current || current.messages[index]?.role !== 'user' || !await prepareHistory(current, index)) return undefined
    const text = current.messages[index]!.content
    dispatch({ type: 'truncate', id: current.id, index, time: Date.now() })
    return text
  }, [current, prepareHistory])

  const fork = useCallback((index: number) => {
    if (current === undefined) return
    dispatch({
      type: 'add',
      conversation: {
        id: crypto.randomUUID(),
        ...(current.workspace !== undefined ? { workspace: current.workspace } : {}),
        title: t.forkTitle(current.title || t.untitled),
        updatedAt: Date.now(),
        messages: current.messages.slice(0, index + 1),
        ...(current.provider === undefined ? {} : { provider: current.provider }),
      },
    })
  }, [current])

  const open = useCallback((id: string | null) => {
    dispatch({ type: 'open', id })
  }, [])

  const rename = useCallback((id: string, title: string) => {
    dispatch({ type: 'rename', id, title })
  }, [])

  const remove = useCallback((ids: string[]) => {
    for (const id of ids) bridge?.forget(id)
    dispatch({ type: 'remove', ids })
  }, [bridge])

  const answer = useCallback((key: string, optionId: string, answers?: Answers) => {
    bridge?.answerPermission(key, optionId, answers)
    dispatch({ type: 'drop', key, time: Date.now() })
  }, [bridge])

  const stop = useCallback(() => {
    if (current) bridge?.cancel(current.id)
  }, [bridge, current])

  const setProvider = useCallback((provider: Provider) => {
    if (current && current.provider?.effort !== provider.effort) {
      bridge?.setEffort(current.id, provider.effort ?? '')
    }
    dispatch({ type: 'provider', provider })
  }, [bridge, current])

  return {
    workspace: state.workspace,
    workspaces: state.workspaces,
    renameWorkspace: (path, name) => dispatch({ type: 'renameWorkspace', path, name }),
    deleteWorkspace: path => {
      if (!path) return
      for (const session of state.conversations) {
        if (session.workspace === path) bridge?.forget(session.id)
      }
      dispatch({ type: 'deleteWorkspace', path })
    },
    openWorkspace: path => { if (state.loaded) dispatch({ type: 'workspace', path }) },
    conversations: state.conversations,
    current,
    runningIds: Object.keys(state.running),
    running: current !== undefined && state.running[current.id] !== undefined,
    historyBusy: !!current && historyStatus[current.id]?.pending === true,
    historyError: current ? historyStatus[current.id]?.error : undefined,
    restored: restore.done,
    restoreNotice: restore.notice,
    rewind,
    activityAt: current ? state.running[current.id]?.activityAt ?? 0 : 0,
    approvals: state.approvals,
    provider: current === undefined ? state.draftProvider : current.provider,
    setProvider,
    open,
    rename,
    remove,
    send: bridge === null ? undefined : send,
    queue: (current && state.queues[current.id]?.items) ?? [],
    queueHeld: !!current && state.queues[current.id]?.held === true,
    startedByQueue: !!current && state.running[current.id]?.queued === true,
    enqueue,
    dequeue,
    sendQueued,
    retry,
    edit,
    fork,
    answer,
    stop,
  }
}
