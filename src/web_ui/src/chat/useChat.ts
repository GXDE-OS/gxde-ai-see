import { useCallback, useEffect, useReducer, useRef } from 'react'
import type {
  Answers, AskQuestion, BillingRequest, Bridge, ChatMessage, Conversation, ConversationStore, PermissionOption, Provider, StopReason, ToolCall, ToolCallStatus,
} from '../ipc/bridge'
import { appendReasoning, appendText, closeReply, updateTool } from './reply'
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

interface State {
  checkpoint: { conversationId: string; streamId: string; reply: ChatMessage } | null
  workspace: string | null
  workspaces: Workspace[]
  loaded: boolean
  conversations: Conversation[]
  currentId: string | null
  running: string | null
  /** Last sign of life from the running turn. */
  activityAt: number
  approvals: Approval[]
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
  | { type: 'renameWorkspace'; path: string; name: string }
  | { type: 'deleteWorkspace'; path: string }
  | { type: 'reveal' }
  | { type: 'provider'; provider: Provider }
  | { type: 'rename'; id: string; title: string }
  | { type: 'title'; id: string; title?: string }
  | { type: 'remove'; ids: string[] }
  | { type: 'add'; conversation: Conversation }
  | { type: 'resume'; id: string; time: number }
  | { type: 'start'; conversation: Conversation }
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

function reduce(state: State, action: Action): State {
  switch (action.type) {
    case 'resume': {
      const conversations = updateReply(state, action.id, reply => {
        const { error: _error, stopReason: _stopReason, time: _time, ...content } = reply
        return content
      })
      return { ...state, conversations, running: action.id, activityAt: action.time, checkpoint: null, revision: state.revision + 1 }
    }
    case 'streamState': {
      if (state.running !== action.id) return state
      if (action.phase === 'start') {
        const reply = state.conversations.find(conversation => conversation.id === action.id)?.messages.at(-1)
        return reply?.role === 'assistant' ? { ...state, checkpoint: { conversationId: action.id, streamId: action.streamId, reply } } : state
      }
      const checkpoint = state.checkpoint
      if (!checkpoint || checkpoint.conversationId !== action.id || checkpoint.streamId !== action.streamId) return state
      return { ...state, activityAt: action.time, conversations: updateReply(state, action.id, () => checkpoint.reply) }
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
    case 'renameWorkspace':
      return { ...state, workspaces: state.workspaces.map(folder => folder.path === action.path
        ? { ...folder, name: action.name } : folder), revision: state.revision + 1 }
    case 'deleteWorkspace': {
      const active = state.workspace === action.path
      return { ...state,
        workspaces: state.workspaces.filter(folder => folder.path !== action.path),
        conversations: state.conversations.filter(session => session.workspace !== action.path),
        workspace: active ? '' : state.workspace,
        currentId: active ? null : state.currentId,
        revision: state.revision + 1,
      }
    }
    case 'open':
    case 'reveal': {
      const id = action.type === 'open' ? action.id : state.running ?? state.currentId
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
        currentId: state.currentId !== null && action.ids.includes(state.currentId) ? null : state.currentId,
        revision: state.revision + 1,
      }
    case 'add':
    case 'start': {
      const others = state.conversations.filter(conversation => conversation.id !== action.conversation.id)
      const next = {
        ...state,
        conversations: [action.conversation, ...others],
        currentId: action.conversation.id,
        revision: state.revision + 1,
      }
      return action.type === 'add' ? next : { ...next, running: action.conversation.id, activityAt: action.conversation.updatedAt }
    }
    case 'billing':
      if (state.running !== action.id) return state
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
      if (state.running !== action.id) return state
      return { ...state, conversations: updateReply(state, action.id, reply => action.update(reply, action.time)) }
    case 'activity':
      return state.running === action.id ? { ...state, activityAt: action.time } : state
    case 'ask':
      return { ...state, approvals: [...state.approvals, action.approval] }
    case 'drop':
      // Time spent waiting on the user is not the model going quiet.
      return { ...state, approvals: state.approvals.filter(approval => approval.key !== action.key), activityAt: action.time }
    case 'end': {
      const snapshot = action.error && state.checkpoint?.conversationId === action.id ? state.checkpoint.reply : undefined
      const conversations = updateReply(state, action.id, reply =>
        closeReply(snapshot ?? reply, action.time, action.stopReason, action.error)).map(conversation => conversation.id === action.id ? { ...conversation, updatedAt: action.time } : conversation)
      return {
        ...state,
        conversations: conversations.sort(byRecent),
        running: state.running === action.id ? null : state.running,
        checkpoint: state.checkpoint?.conversationId === action.id ? null : state.checkpoint,
        approvals: state.approvals.filter(approval => approval.conversationId !== action.id),
        revision: state.revision + 1,
      }
    }
  }
}

const INITIAL: State = {
  checkpoint: null, workspace: null, workspaces: [], loaded: false, conversations: [], currentId: null, running: null, activityAt: 0, approvals: [], draftProvider: undefined, revision: 0,
}

export interface Chat {
  workspace: string | null
  workspaces: Workspace[]
  renameWorkspace: (path: string, name: string) => void
  deleteWorkspace: (path: string) => void
  openWorkspace: (path: string) => void
  conversations: Conversation[]
  current: Conversation | undefined
  /** The conversation whose turn is streaming, wherever it is. */
  runningId: string | null
  /** The current conversation's turn is streaming. */
  running: boolean
  activityAt: number
  approvals: Approval[]
  /** The current conversation's pick, or the one a new conversation will take. */
  provider: Provider | undefined
  setProvider: (provider: Provider) => void
  open: (id: string | null) => void
  rename: (id: string, title: string) => void
  remove: (ids: string[]) => void
  /** Undefined outside the host. */
  send: ((text: string, title?: string) => void) | undefined
  /** Answer the user message before index again. */
  retry: (index: number) => void
  /** Replace the user message at index and answer from there. */
  edit: (index: number, text: string) => void
  /** Copy the conversation up to index into a new one. */
  fork: (index: number) => void
  answer: (key: string, optionId: string, answers?: Answers) => void
  stop: () => void
}

export function useChat(bridge: Bridge | null): Chat {
  const [state, dispatch] = useReducer(reduce, INITIAL)

  useEffect(() => {
    if (bridge === null) return
    let alive = true
    const now = Date.now
    const unsubscribe = [
      bridge.on('streamState', (id, streamId, phase) => {
        dispatch({ type: 'streamState', id, streamId, phase, time: now() })
      }),
      bridge.on('delta', (id, text) => {
        dispatch({ type: 'stream', id, time: now(), update: (reply, time) => appendText(reply, text, time) })
      }),
      bridge.on('contextUsage', (id, used, size, cost) => {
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
        dispatch({ type: 'stream', id, time: now(), update: (reply, time) => appendReasoning(reply, text, time) })
      }),
      bridge.on('toolCall', (id, toolCallId, title, kind, status: ToolCallStatus, content, rawInput) => {
        dispatch({ type: 'stream', id, time: now(), update: (reply, time) => updateTool(reply, toolCallId, title, kind, status, content, time, rawInput) })
      }),
      bridge.on('activity', (id) => {
        dispatch({ type: 'activity', id, time: now() })
      }),
      bridge.on('permissionRequested', (conversationId, key, toolCall, options, questions) => {
        dispatch({ type: 'ask', approval: { key, conversationId, toolCall, options, questions } })
      }),
      bridge.on('permissionDropped', (key) => {
        dispatch({ type: 'drop', key, time: now() })
      }),
      bridge.on('finished', (id, stopReason) => {
        dispatch({ type: 'end', id, time: now(), stopReason })
      }),
      bridge.on('failed', (id, error) => {
        dispatch({ type: 'end', id, time: now(), error })
      }),
      bridge.on('turnRevealRequested', () => {
        dispatch({ type: 'reveal' })
      }),
    ]
    void bridge.loadConversations().then((store) => {
      if (alive) dispatch({ type: 'load', store })
    })
    return () => {
      alive = false
      for (const off of unsubscribe) off()
    }
  }, [bridge])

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
      if (autoTitle !== true || id === state.running || titling.current.has(id)) continue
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
  const start = useCallback((base: Conversation, history: ChatMessage[]) => {
    if (bridge === null) return
    const time = Date.now()
    dispatch({ type: 'start', conversation: { ...base, updatedAt: time, messages: [...history, { role: 'assistant', content: '' }] } })
    bridge.send(base.id, history.map(({ role, content }) => ({ role, content })), base.provider, base.workspace)
  }, [bridge])

  const send = useCallback((text: string, title?: string) => {
    const content = text.trim()
    if (!state.loaded || content === '') return
    const time = Date.now()
    const base: Conversation = current ?? {
      id: crypto.randomUUID(),
      title: title ?? content.split('\n', 1)[0]!.slice(0, 24),
      autoTitle: true,
      updatedAt: time,
      messages: [],
      ...(state.workspace !== null ? { workspace: state.workspace } : {}),
      ...(state.draftProvider === undefined ? {} : { provider: state.draftProvider }),
    }
    start(base, [...base.messages, { role: 'user', content, time }])
  }, [current, start, state.draftProvider, state.loaded, state.workspace])

  const retry = useCallback((index: number) => {
    if (current === undefined || state.running !== null) return
    if (index === current.messages.length - 1 && current.messages[index]?.error !== undefined) {
      if (!bridge) return
      dispatch({ type: 'resume', id: current.id, time: Date.now() })
      bridge.retry(current.id, current.messages.length)
      return
    }
    const history = current.messages.slice(0, index)
    if (history.at(-1)?.role === 'user') start(current, history)
  }, [bridge, current, start, state.running])

  const edit = useCallback((index: number, text: string) => {
    const content = text.trim()
    if (current === undefined || state.running !== null || content === '') return
    start(current, [...current.messages.slice(0, index), { role: 'user', content, time: Date.now() }])
  }, [current, start, state.running])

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
    bridge?.cancel()
  }, [bridge])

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
    runningId: state.running,
    running: current !== undefined && state.running === current.id,
    activityAt: state.activityAt,
    approvals: state.approvals,
    provider: current === undefined ? state.draftProvider : current.provider,
    setProvider,
    open,
    rename,
    remove,
    send: bridge === null ? undefined : send,
    retry,
    edit,
    fork,
    answer,
    stop,
  }
}
