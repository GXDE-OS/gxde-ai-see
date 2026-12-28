/*
 * A stand-in for the native bridge on `npm run dev` in a plain browser.
 * Replies are canned: they exercise streaming, reasoning, tool calls and
 * confirmations, not a model.  window.gxdeDev.emit() fires host-only signals.
 */
import type { BridgeEvents, ChatMessage, ChatSettings, ConversationStore } from './bridge'

type Listener = (...args: unknown[]) => void
type Callback = ((result: unknown) => void) | undefined

const STORE = 'gxde-dev-chat'
const ACCOUNTS = 'gxde-dev-accounts'
const SETTINGS = 'gxde-dev-settings'
const UI = 'gxde-dev-ui'

const MODES = [
  { id: 'default', label: '每次确认' },
  { id: 'autoEdit', label: '自动允许编辑' },
  { id: 'yolo', label: '全部自动允许' },
  { id: 'plan', label: '规划' },
]

const PRESETS = [{
  id: 'deepseek',
  label: 'DeepSeek',
  protocol: 'openai',
  baseUrl: [{ url: 'https://api.deepseek.com', label: '中国大陆', documentationUrl: 'https://platform.deepseek.com/api_keys' }],
  models: [{ id: 'deepseek-flash' }, { id: 'deepseek-v4-pro' }],
}]

interface AccountState {
  accounts: Record<string, unknown>[]
  activeAccountId?: string
}

function read<T>(key: string, fallback: T): T {
  try {
    const text = localStorage.getItem(key)
    return text === null ? fallback : JSON.parse(text) as T
  }
  catch {
    return fallback
  }
}

function write(key: string, value: unknown) {
  try {
    localStorage.setItem(key, JSON.stringify(value))
  }
  catch {
    // Private windows may refuse; the session still works.
  }
}

const sleep = (ms: number) => new Promise(resolve => setTimeout(resolve, ms))

export function installDevBridge() {
  const listeners = new Map<string, Set<Listener>>()
  const emit = (name: string, ...args: unknown[]) => {
    for (const listener of listeners.get(name) ?? []) listener(...args)
  }
  const signal = (name: string) => ({
    connect: (listener: Listener) => {
      if (!listeners.has(name)) listeners.set(name, new Set())
      listeners.get(name)!.add(listener)
    },
    disconnect: (listener: Listener) => {
      listeners.get(name)?.delete(listener)
    },
  })

  let mode = 'default'
  const turns = new Map<string, { id: string; cancelled: boolean }>()
  const answerOwners = new Map<string, string>()
  const searchKeys = new Set<string>()
  const answers = new Map<string, (optionId: string) => void>()
  const asks: [string, string[]][] = []
  let ready = false
  const accounts = () => read<AccountState>(ACCOUNTS, { accounts: [] })
  const reply = (callId: number, work: () => unknown) => {
    setTimeout(() => {
      try {
        emit('replied', callId, work(), '')
      }
      catch (error) {
        emit('replied', callId, null, error instanceof Error ? error.message : String(error))
      }
    }, 150)
  }

  async function run(id: string, history: ChatMessage[], answeredBy: string) {
    if (turns.has(id)) return
    const self = { id, cancelled: false }
    turns.set(id, self)
    emit('busyChanged')
    const question = history.at(-1)?.content ?? ''
    const alive = () => turns.get(id) === self && !self.cancelled
    for (const piece of ['开发模式：', '没有连接 GXDE AI Core，', '这是一段模拟的思考。']) {
      await sleep(250)
      if (!alive()) return
      emit('thought', id, piece)
      emit('activity', id)
    }
    const toolId = crypto.randomUUID()
    emit('toolCall', id, toolId, `cat ${question.split('\n')[0]!.slice(0, 20) || 'README.md'}`, 'read', 'pending', null)
    if (mode === 'default') {
      const key = crypto.randomUUID()
      answerOwners.set(key, id)
      emit('permissionRequested', id, key, { toolCallId: toolId, title: '模拟工具调用', kind: 'execute', content: [{ type: 'content', content: { type: 'text', text: `echo ${JSON.stringify(question.slice(0, 40))}` } }] }, [
        { optionId: 'allow', name: '允许', kind: 'allow_once' },
        { optionId: 'always', name: '总是允许', kind: 'allow_always' },
        { optionId: 'reject', name: '拒绝', kind: 'reject_once' },
      ], [])
      const answer = await new Promise<string>((resolve) => {
        answers.set(key, resolve)
      })
      answers.delete(key)
      answerOwners.delete(key)
      if (!alive()) return
      const rejected = answer === 'reject' || answer === ''
      emit('toolCall', id, toolId, '', '', rejected ? 'failed' : 'completed', [{ type: 'content', content: { type: 'text', text: rejected ? '用户拒绝了这次工具调用。' : question } }])
    }
    else {
      emit('toolCall', id, toolId, '', '', 'in_progress', null)
      await sleep(400)
      if (!alive()) return
      emit('toolCall', id, toolId, '', '', mode === 'plan' ? 'failed' : 'completed', mode === 'plan'
        ? [{ type: 'content', content: { type: 'text', text: '规划模式下不能修改源代码。' } }]
        : [{ type: 'diff', path: 'README.md', oldText: '# 标题\n\n旧的一行\n结尾\n', newText: '# 标题\n\n新的一行\n又加一行\n结尾\n' }])
    }
    const text = `开发模式的模拟回复，没有经过模型（所选：${answeredBy}）。\n\n你说的是：\n\n> ${question.replace(/\n/g, '\n> ')}\n\n\`\`\`ts\nconsole.log('dev bridge')\n\`\`\``
    for (let at = 0; at < text.length; at += 6) {
      await sleep(30)
      if (!alive()) return
      emit('delta', id, text.slice(at, at + 6))
    }
    turns.delete(id)
    emit('busyChanged')
    emit('finished', id, 'end_turn')
  }

  const cancelTurn = (id: string) => {
    const turn = turns.get(id)
    if (!turn) return
    turn.cancelled = true
    turns.delete(id)
    for (const [key, answer] of answers) {
      if (answerOwners.get(key) !== id) continue
      emit('permissionDropped', key)
      answer('')
    }
    emit('busyChanged')
    emit('finished', id, 'cancelled')
  }

  const raw = {
    get busy() {
      return turns.size > 0
    },
    get mode() {
      return mode
    },
    set mode(next: string) {
      mode = next
      emit('modeChanged')
    },
    ready: () => {
      ready = true
      for (const [text, files] of asks.splice(0)) emit('askRequested', text, files)
    },
    modes: (done: Callback) => done?.(MODES),
    send: (id: string, history: ChatMessage[], accountId: string, model: string) => {
      const state = accounts()
      const account = state.accounts.find(item => item.id === (accountId || state.activeAccountId))
      void run(id, history, `${String(account?.name ?? '?')} · ${model || String(account?.model ?? '?')}`)
    },
    retry: (id: string, _messageCount: number) => {
      void run(id, [], 'retry')
    },
    summarizeTitle: (callId: number, question: string) => {
      reply(callId, () => `模拟标题：${question.slice(0, 10)}`)
    },
    cancel: cancelTurn,
    forget: cancelTurn,
    resetSessions: () => undefined,
    setEffort: () => undefined,
    answerPermission: (key: string, optionId: string) => answers.get(key)?.(optionId),
    loadConversations: (done: Callback) => done?.(read<ConversationStore>(STORE, { version: 1, conversations: [] })),
    saveConversations: (store: ConversationStore, done: Callback) => {
      write(STORE, store)
      done?.(true)
    },
    listAccounts: (callId: number) => {
      reply(callId, () => ({ presets: PRESETS, ...accounts() }))
    },
    accountBilling: (id: number, accountId: string) => reply(id, () => ({ accountId, status: 'unsupported', scope: 'account' })),
    currentAccount: (callId: number) => {
      reply(callId, () => {
        const state = accounts()
        return { account: state.accounts.find(account => account.id === state.activeAccountId) ?? null }
      })
    },
    listSearchKeys: (id: number) => reply(id, () => ({
      providers: ['gemini', 'dashscope', 'deepseek', 'exa', 'perplexity'].map(id => ({ id, saved: searchKeys.has(id) })),
    })),
    updateSearchKey: (id: number, provider: string, key: string) => reply(id, () => {
      if (key) searchKeys.add(provider)
      else searchKeys.delete(provider)
      return { saved: searchKeys.has(provider) }
    }),
    saveAccount: (callId: number, account: Record<string, unknown>) => {
      reply(callId, () => {
        const state = accounts()
        const saved = { ...account, id: account.id ?? crypto.randomUUID() }
        const others = state.accounts.filter(item => item.id !== saved.id)
        write(ACCOUNTS, { ...state, accounts: [...others, saved] })
        setTimeout(() => emit('accountsChanged'))
        return { account: saved }
      })
    },
    deleteAccount: (callId: number, id: string) => {
      reply(callId, () => {
        const state = accounts()
        if (id === state.activeAccountId) throw new Error('Cannot delete the active account')
        write(ACCOUNTS, { ...state, accounts: state.accounts.filter(item => item.id !== id) })
        setTimeout(() => emit('accountsChanged'))
        return {}
      })
    },
    activateAccount: (callId: number, id: string, model: string) => {
      reply(callId, () => {
        const state = accounts()
        const list = state.accounts.map(item => item.id === id && model !== '' ? { ...item, model } : item)
        write(ACCOUNTS, { accounts: list, activeAccountId: id })
        setTimeout(() => emit('accountsChanged'))
        return {}
      })
    },
    settings: (done: Callback) => {
      const ui = read<{ mode?: 'chat' | 'code'; workspace?: string }>(UI, {})
      done?.({
        mcpServers: '', systemPrompt: '', sendOnEnter: true, portalEnabled: true, restoreLastMode: true,
        ...read<Partial<ChatSettings>>(SETTINGS, {}),
        lastMode: ui.mode ?? 'chat',
        lastWorkspace: ui.workspace ?? '',
      })
    },
    saveSettings: (settings: ChatSettings, done: Callback) => {
      const mcp = settings.mcpServers.trim()
      let valid = mcp === ''
      try {
        valid ||= Array.isArray(JSON.parse(mcp))
      }
      catch {
        valid = false
      }
      if (valid) write(SETTINGS, { ...settings, mcpServers: mcp })
      done?.(valid ? '' : 'MCP 配置不是合法的 JSON 数组')
    },
    saveUiState: (mode: string, workspace: string) => write(UI, { mode, workspace }),
    workspaceExists: (path: string, done: Callback) => {
      const store = read<{ workspaces?: { path?: string }[] }>(STORE, {})
      done?.(path !== '' && (store.workspaces ?? []).some(folder => folder.path === path))
    },
    saveImage: (_base64: string, done: Callback) => done?.(`/tmp/gxde-dev-${crypto.randomUUID()}.png`),
    attachmentSize: (_path: string, done: Callback) => done?.(34330),
    attachmentPreview: (_path: string, done: Callback) => done?.(''),
    attachmentImage: (_path: string, _maxWidth: number, _maxHeight: number, done: Callback) => done?.(''),
    fetchAccountModels: (callId: number, _accountId: string, _baseUrl: string, _protocol: string, _apiKey: string) => {
      reply(callId, () => ({ models: PRESETS[0]!.models.map(item => item.id) }))
    },
    openHistoryDialog: (id: number, code: boolean, count: number) => reply(id, () => {
      const confirmed = window.confirm(`Remove ${count} messages from this point?`)
      return { confirmed, files: confirmed && code && window.confirm('Also revert workspace file changes?') }
    }),
    rewindHistory: (id: number) => reply(id, () => ({ files: [] })),
    openWorkspaceDialog: (id: number, deleting: boolean, path: string, name: string, count: number) => {
      reply(id, () => deleting
        ? (window.confirm(`永久删除「${name}」内的全部 ${count} 个会话？\n${path}`) ? name : '')
        : window.prompt('重命名工作区', name)?.trim() || '')
    },
    pickWorkspace: (callId: number) => reply(callId, () => window.prompt('工作区文件夹', '/tmp/project') || ''),
    pickAttachments: (callId: number, workspace: string) => {
      reply(callId, () => [
        { path: `${(workspace || '/tmp').replace(/\/$/, '')}/gxde-dev-attachment.pdf`, name: 'gxde-dev-attachment.pdf', image: false },
      ])
    },
  }
  const signals = [
    'plan', 'streamState', 'busyChanged', 'modeChanged', 'settingFailed', 'delta', 'thought', 'contextUsage', 'toolCall', 'permissionRequested', 'permissionDropped', 'finished',
    'failed', 'activity', 'accountsChanged', 'askRequested', 'turnRevealRequested', 'coreRestarted', 'urlsDropped', 'replied',
  ] satisfies (keyof BridgeEvents | 'replied')[]
  for (const name of signals) Object.defineProperty(raw, name, { value: signal(name) })

  window.gxdeBridge = Promise.resolve(raw as unknown as NonNullable<Window['gxdeBridge']> extends Promise<infer R> ? R : never)
  Object.assign(window, {
    gxdeDev: {
      emit: <K extends keyof BridgeEvents>(name: K, ...args: BridgeEvents[K]) => {
        if (name === 'askRequested' && !ready) asks.push(args as [string, string[]])
        else emit(name, ...args)
      },
    },
  })
}
