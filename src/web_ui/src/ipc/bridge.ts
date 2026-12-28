/*
 * IPC with the native side (src/chat/chatbridge.{h,cpp}) over QWebChannel.
 *
 * The host injects qwebchannel.js and sets window.gxdeBridge before any page
 * script runs.  Outside the host (a plain browser on `npm run dev`) there is
 * no bridge and connectBridge() resolves to null.
 */

export type Role = 'system' | 'user' | 'assistant'

export type SubagentState = 'running' | 'completed' | 'error' | 'cancelled'
export interface SubagentActivity {
  id: string
  type: 'thought' | 'tool_call'
  content: string
  displayName?: string
  description?: string
  args?: string
  output?: string
  status: SubagentState
}
export interface SubagentProgress {
  agentName: string
  state?: SubagentState
  recentActivity: SubagentActivity[]
  result?: string
  terminateReason?: string
}

export type ReplyPart =
  | { type: 'text'; text: string }
  | { type: 'reasoning'; text: string; startedAt: number; endedAt?: number }
  | { type: 'tool'; id: string; title: string; kind: string; status: ToolCallStatus; command?: string; directory?: string; subagent?: SubagentProgress; output?: ToolOutput[] }

/** What a tool call showed: its text, or an edit as unified diff lines. */
export type ToolOutput =
  | { type: 'text'; text: string }
  | { type: 'diff'; path: string; lines: string[] }

export interface ProviderBillingPolicy {
  official: boolean
  providerId?: string
  query: 'balance' | 'quota' | 'balance-or-quota' | 'separate-credentials' | 'console' | 'unverified' | 'manual'
  automatic: boolean
}

export interface AccountBilling {
  official?: boolean
  providerId?: string
  quotas?: { id: string; usedPercent: number; window: '5h' | 'week' | 'month' }[]
  accountId: string
  status: 'available' | 'unsupported' | 'unavailable'
  scope: 'apiKey' | 'account'
  used?: { amount: number; unit: string }
  remaining?: { amount: number; unit: string }
}

export interface BillingRequest {
  id: string
  model: string
  accountId?: string
  tokens: { input: number; output: number; cachedRead: number; cachedWrite: number }
  charge?: { amount: number; currency: string; source: 'reported' | 'estimated'; pricing?: {
    currency: string; input: number; output: number; cachedRead?: number; cachedWrite?: number
    origin: 'official' | 'cache' | 'builtin' | 'configured'
    url?: string; retrievedAt?: string; asOf?: string; stale: boolean
  } }
}

export interface UsageCost {
  billing?: { request: BillingRequest }
  amount: number
  currency: string
  scope: 'session' | 'request'
}

export type TaskStatus = 'pending' | 'in_progress' | 'completed' | 'blocked' | 'cancelled'
export interface TaskEntry { content: string; status: TaskStatus }
export interface AcpPlanEntry { content: string; status: string; _meta?: Record<string, unknown> }

export interface ChatMessage {
  role: Role
  /** For a reply, its text alone: this is what the backend replays as history. */
  content: string
  /** Unix epoch ms: sent for the user's, finished for the assistant's. */
  time?: number
  /** A reply's text, reasoning and tool calls in the order they streamed. */
  contextUsage?: { used: number; size: number; cost?: UsageCost }
  parts?: ReplyPart[]
  taskPlan?: TaskEntry[]
  /** Why a reply ended other than end_turn. */
  stopReason?: StopReason
  error?: string
}

/** An AI Core provider account and one of its models. */
export interface Provider {
  accountId: string
  model: string
  effort?: string
}

/** A local file the user picked for the message. */
export interface Attachment {
  /** Absolute path on this machine. */
  path: string
  name: string
  image: boolean
}

export interface Conversation {
  billingIncomplete?: boolean
  billingRequests?: BillingRequest[]
  /** Absent for chat, empty for Code without a folder, otherwise the workspace path. */
  workspace?: string
  id: string
  title: string
  updatedAt: number
  messages: ChatMessage[]
  /** Unset: AI Core's default account. */
  provider?: Provider
  /** The title is a stand-in, waiting for the model to summarize the first reply. */
  autoTitle?: boolean
}

/** chat.json, shared with the earlier native window. */
export interface ConversationStore {
  version?: number
  current?: number
  workspaces?: { path: string; name?: string; sessions: Conversation[] }[]
  conversations?: Conversation[]
}

export interface ChatMode {
  id: string
  label: string
}

export type ToolCallStatus = 'pending' | 'in_progress' | 'completed' | 'failed'

/** ACP PermissionOption */
export interface PermissionOption {
  optionId: string
  name: string
  kind: 'allow_once' | 'allow_always' | 'reject_once' | 'reject_always'
}

export interface AskQuestion {
  type: 'text' | 'choice' | 'yesno'
  header: string
  question: string
  multiSelect: boolean
  placeholder?: string
  options?: { label: string; description?: string }[]
}

export type Answers = Record<string, string>

/** ACP ToolCall, as far as the UI reads it */
export interface ToolCall {
  toolCallId: string
  title?: string
  kind?: string
  content?: unknown[]
  locations?: { path: string }[]
  [key: string]: unknown
}

export type StopReason =
  | 'end_turn'
  | 'max_tokens'
  | 'max_turn_requests'
  | 'refusal'
  | 'cancelled'
  | (string & {})

/** Native → page notifications, keyed by signal name. */
export interface BridgeEvents {
  plan: [conversationId: string, entries: AcpPlanEntry[]]
  busyChanged: []
  modeChanged: []
  settingFailed: [error: string]
  streamState: [conversationId: string, streamId: string, phase: 'start' | 'retry']
  delta: [conversationId: string, text: string]
  contextUsage: [conversationId: string, used: number, size: number, cost?: UsageCost]
  thought: [conversationId: string, text: string]
  toolCall: [
    conversationId: string,
    toolCallId: string,
    title: string,
    kind: string,
    status: ToolCallStatus,
    /** ACP ToolCallContent; null when the update left it unchanged. */
    content: unknown[] | null,
    rawInput?: unknown,
  ]
  permissionRequested: [
    conversationId: string,
    key: string,
    toolCall: ToolCall,
    options: PermissionOption[],
    questions: AskQuestion[],
  ]
  permissionDropped: [key: string]
  finished: [conversationId: string, stopReason: StopReason]
  failed: [conversationId: string, error: string]
  activity: [conversationId: string]
  accountsChanged: []
  askRequested: [text: string, files: string[]]
  turnRevealRequested: [conversationId?: string]
  coreRestarted: []
  /** Drops the page cannot read, such as local files, at page coordinates. */
  urlsDropped: [urls: string[], x: number, y: number]
}

/** Chat settings kept outside AI Core. */
export interface ChatSettings {
  /** JSON array text, as the user wrote it. */
  mcpServers: string
  systemPrompt: string
  /** 回车发送消息；关闭后为 Ctrl+Enter。 */
  sendOnEnter: boolean
  /** 拖拽时是否唤起传送门面板（「传送门快捷入口」）。 */
  portalEnabled: boolean
  /** 启动时恢复上次的 Chat / Code 模式；默认开启。 */
  restoreLastMode: boolean
  /** 上次退出时的模式与工作区，由原生配置维护。 */
  lastMode?: 'chat' | 'code'
  lastWorkspace?: string
}

/* ---- the raw QWebChannel object ---- */

interface QtSignal<A extends unknown[]> {
  connect(callback: (...args: A) => void): void
  disconnect(callback: (...args: A) => void): void
}

/** Every invokable takes an optional trailing callback for its return value. */
type QtMethod<A extends unknown[], R = void> = (...args: [...A, ((result: R) => void)?]) => void

type RawSignals = { [K in keyof BridgeEvents]: QtSignal<BridgeEvents[K]> }

interface RawBridge extends RawSignals {
  openHistoryDialog: QtMethod<[number, boolean, number]>
  rewindHistory: QtMethod<[number, string, string, number, boolean]>
  openWorkspaceDialog: QtMethod<[number, boolean, string, string, number]>
  openSettings?: QtMethod<[]>
  openSkills?: QtMethod<[string, number, boolean]>
  closePanel?: QtMethod<[boolean]>
  openMemory?: QtMethod<[number, boolean]>
  readonly busy: boolean
  mode: string
  replied: QtSignal<[callId: number, result: unknown, error: string]>

  ready: QtMethod<[]>
  modes: QtMethod<[], ChatMode[]>
  retry: QtMethod<[conversationId: string, messageCount: number]>
  send: QtMethod<[conversationId: string, history: ChatMessage[], providerAccountId: string, model: string, effort: string, workspace: string, code: boolean]>
  summarizeTitle: QtMethod<[callId: number, question: string, answer: string, providerAccountId: string, model: string]>
  cancel: QtMethod<[conversationId: string]>
  forget: QtMethod<[conversationId: string]>
  resetSessions: QtMethod<[]>
  setEffort: QtMethod<[conversationId: string, effort: string]>
  answerPermission: QtMethod<[key: string, optionId: string, answers: Answers]>
  loadConversations: QtMethod<[], ConversationStore>
  saveConversations: QtMethod<[store: ConversationStore], boolean>
  listAccounts: QtMethod<[callId: number]>
  accountBilling: QtMethod<[callId: number, accountId: string]>
  currentAccount: QtMethod<[callId: number]>
  listSearchKeys: QtMethod<[callId: number]>
  updateSearchKey: QtMethod<[callId: number, provider: string, key: string]>
  saveAccount: QtMethod<[callId: number, account: object, apiKey: string]>
  deleteAccount: QtMethod<[callId: number, id: string]>
  activateAccount: QtMethod<[callId: number, id: string, model: string]>
  settings: QtMethod<[], ChatSettings>
  saveSettings: QtMethod<[settings: ChatSettings], string>
  saveUiState: QtMethod<[mode: string, workspace: string]>
  workspaceExists: QtMethod<[path: string], boolean>
  saveImage: QtMethod<[base64: string], string>
  pickWorkspace: QtMethod<[callId: number], string>
  pickAttachments: QtMethod<[callId: number, workspace: string], Attachment[]>
  attachmentSize: QtMethod<[path: string], number>
  attachmentPreview: QtMethod<[path: string], string>
  attachmentImage: QtMethod<[path: string, maxWidth: number, maxHeight: number], string>
  fetchAccountModels: QtMethod<[callId: number, accountId: string, baseUrl: string, protocol: string, apiKey: string]>
}

declare global {
  interface Window {
    gxdeBridge?: Promise<RawBridge>
  }
}

/* ---- typed client ---- */

export class Bridge {
  private readonly raw: RawBridge
  private nextCallId = 1
  private readonly pending = new Map<
    number,
    { resolve: (value: unknown) => void; reject: (error: Error) => void }
  >()

  constructor(raw: RawBridge) {
    this.raw = raw
    raw.replied.connect((callId, result, error) => {
      const call = this.pending.get(callId)
      if (!call) return
      this.pending.delete(callId)
      if (error) call.reject(new Error(error))
      else call.resolve(result)
    })
  }

  /** Subscribe to a native signal; returns the unsubscribe function. */
  on<K extends keyof BridgeEvents>(
    event: K,
    callback: (...args: BridgeEvents[K]) => void,
  ): () => void {
    const signal = this.raw[event] as QtSignal<BridgeEvents[K]>
    if (!signal) return () => {}
    signal.connect(callback)
    return () => signal.disconnect(callback)
  }

  /**
   * Tell the host the page is listening; queued askRequested events follow.
   * Call once, after subscribing to askRequested.
   */
  ready(): void {
    this.raw.ready()
  }

  get busy(): boolean {
    return this.raw.busy
  }

  get mode(): string {
    return this.raw.mode
  }

  set mode(modeId: string) {
    this.raw.mode = modeId
  }

  setMode(modeId: string): void {
    this.raw.mode = modeId
  }

  modes(): Promise<ChatMode[]> {
    return this.invoke(this.raw.modes)
  }

  /**
   * Answer the last message of history, which must be the user's.  Replies
   * stream in as delta / thought / toolCall and end with finished or failed.
   */
  retry(conversationId: string, messageCount: number): void {
    this.raw.retry(conversationId, messageCount)
  }

  send(conversationId: string, history: ChatMessage[], provider?: Provider, workspace?: string): void {
    this.raw.send(conversationId, history, provider?.accountId ?? '', provider?.model ?? '', provider?.effort ?? '', workspace ?? '', workspace !== undefined)
  }

  /** Rejects when the model gave no usable title. */
  summarizeTitle(question: string, answer: string, provider?: Provider): Promise<string> {
    return this.request((id) => {
      this.raw.summarizeTitle(id, question, answer, provider?.accountId ?? '', provider?.model ?? '')
    }) as Promise<string>
  }

  historyDialog(code: boolean, count: number): Promise<{ confirmed: boolean; files: boolean }> {
    return this.request(id => this.raw.openHistoryDialog(id, code, count)) as Promise<{ confirmed: boolean; files: boolean }>
  }

  rewindHistory(conversationId: string, workspace: string, messageIndex: number, files: boolean): Promise<{ files: string[] }> {
    return this.request(id => this.raw.rewindHistory(id, conversationId, workspace, messageIndex, files)) as Promise<{ files: string[] }>
  }

  workspaceDialog(deleting: boolean, path: string, name: string, count: number): Promise<string> {
    return this.request(id => this.raw.openWorkspaceDialog(id, deleting, path, name, count)) as Promise<string>
  }

  openNativeMemory(sidebarWidth: number): void {
    this.raw.openMemory?.(sidebarWidth, !window.matchMedia('(prefers-reduced-motion: reduce)').matches)
  }

  openNativeSkills(workspace: string, sidebarWidth: number): void {
    this.raw.openSkills?.(workspace, sidebarWidth, !window.matchMedia('(prefers-reduced-motion: reduce)').matches)
  }

  closeNativePanel(): void {
    this.raw.closePanel?.(!window.matchMedia('(prefers-reduced-motion: reduce)').matches)
  }

  openNativeSettings(): boolean {
    if (!this.raw.openSettings) return false
    this.raw.openSettings()
    return true
  }

  cancel(conversationId: string): void {
    this.raw.cancel(conversationId)
  }

  forget(conversationId: string): void {
    this.raw.forget(conversationId)
  }

  resetSessions(): void {
    this.raw.resetSessions()
  }

  /** An empty optionId rejects. */
  setEffort(conversationId: string, effort: string): void {
    this.raw.setEffort(conversationId, effort)
  }

  answerPermission(key: string, optionId: string, answers: Answers = {}): void {
    this.raw.answerPermission(key, optionId, answers)
  }

  loadConversations(): Promise<ConversationStore> {
    return this.invoke(this.raw.loadConversations)
  }

  saveConversations(store: ConversationStore): Promise<boolean> {
    return this.invoke(this.raw.saveConversations, store)
  }

  /* AI Core provider accounts: shapes are AI Core's own JSON */

  listAccounts(): Promise<unknown> {
    return this.request((id) => this.raw.listAccounts(id))
  }

  accountBilling(accountId: string): Promise<AccountBilling> {
    return this.request(id => this.raw.accountBilling(id, accountId)) as Promise<AccountBilling>
  }

  currentAccount(): Promise<unknown> {
    return this.request((id) => this.raw.currentAccount(id))
  }

  /** An empty apiKey keeps the stored key of an existing account. */
  listSearchKeys(): Promise<{ providers: { id: string; saved: boolean }[] }> {
    return this.request(id => this.raw.listSearchKeys(id)) as Promise<{ providers: { id: string; saved: boolean }[] }>
  }

  updateSearchKey(provider: string, key: string): Promise<unknown> {
    return this.request(id => this.raw.updateSearchKey(id, provider, key))
  }

  saveAccount(account: object, apiKey = ''): Promise<unknown> {
    return this.request((id) => this.raw.saveAccount(id, account, apiKey))
  }

  deleteAccount(accountId: string): Promise<unknown> {
    return this.request((id) => this.raw.deleteAccount(id, accountId))
  }

  activateAccount(accountId: string, model: string): Promise<unknown> {
    return this.request((id) => this.raw.activateAccount(id, accountId, model))
  }

  settings(): Promise<ChatSettings> {
    return this.invoke(this.raw.settings)
  }

  /** Resolves to why nothing was saved, or '' on success. */
  saveSettings(settings: ChatSettings): Promise<string> {
    return this.invoke(this.raw.saveSettings, settings)
  }

  /** Remember the mode for the next start; written whenever it changes. */
  saveUiState(mode: 'chat' | 'code', workspace: string): void {
    this.raw.saveUiState(mode, workspace)
  }

  /** Whether a remembered workspace is still a readable directory. */
  workspaceExists(path: string): Promise<boolean> {
    return this.invoke(this.raw.workspaceExists, path)
  }

  /** Store image bytes (base64) in the cache; resolves to the path, '' on failure. */
  saveImage(base64: string): Promise<string> {
    return this.invoke(this.raw.saveImage, base64)
  }

  /** 按账号（或尚未保存的表单值）从上游（供应商 API）拉取模型列表。 */
  fetchAccountModels(accountId: string, baseUrl = '', protocol = '', apiKey = ''): Promise<unknown> {
    return this.request((id) => {
      this.raw.fetchAccountModels(id, accountId, baseUrl, protocol, apiKey)
    })
  }

  /** 图片附件的 data URL 缩略图；不是图片时返回 ''。 */
  attachmentSize(path: string): Promise<number> {
    return this.invoke(this.raw.attachmentSize, path)
  }

  attachmentPreview(path: string): Promise<string> {
    return this.invoke(this.raw.attachmentPreview, path)
  }

  /** Like attachmentPreview, scaled down to fit the given pixels. */
  attachmentImage(path: string, maxWidth: number, maxHeight: number): Promise<string> {
    return this.invoke(this.raw.attachmentImage, path, maxWidth, maxHeight)
  }

  pickWorkspace(): Promise<string> {
    return this.request(id => this.raw.pickWorkspace(id)) as Promise<string>
  }

  /** Let the user pick local files; resolves to [] when the dialog was cancelled. */
  pickAttachments(workspace: string): Promise<Attachment[]> {
    return this.request((id) => {
      this.raw.pickAttachments(id, workspace)
    }) as Promise<Attachment[]>
  }

  /** Methods that return their value directly (through the QWebChannel callback). */
  private invoke<A extends unknown[], R>(method: QtMethod<A, R>, ...args: A): Promise<R> {
    return new Promise((resolve) => {
      ;(method as (...a: unknown[]) => void).apply(this.raw, [...args, resolve])
    })
  }

  /** Methods that answer later with replied(callId, …). */
  private request(start: (callId: number) => void): Promise<unknown> {
    const callId = this.nextCallId++
    return new Promise((resolve, reject) => {
      this.pending.set(callId, { resolve, reject })
      start(callId)
    })
  }
}

let connection: Promise<Bridge | null> | undefined

/** The bridge to the native side, or null when not running inside the host. */
export function connectBridge(): Promise<Bridge | null> {
  connection ??= window.gxdeBridge
    ? window.gxdeBridge.then((raw) => new Bridge(raw))
    : Promise.resolve(null)
  return connection
}
