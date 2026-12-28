import { tr } from '../chat/i18n'
/*
 * Heavily referenced DeepSeek Harness ui-conversation ConversationMainPanel,
 * ConversationHeader and ConversationContent (MIT, see src/vendor/dsh/README.md).
 */
import { useEffect, useState } from 'react'
import type { ReactNode } from 'react'
import clsx from 'clsx'
import { t } from '../chat/strings'
import type { Approval } from '../chat/useChat'
import type { Conversation, AccountBilling } from '../ipc/bridge'
import cr from '../vendor/dsh/conversation/ConversationRoot.module.css'
import { ApprovalCard } from './ApprovalCard'
import { ChatView } from './ChatView'
import { TaskBoard } from './TaskBoard'
import { Composer, HeroShell } from './Composer'
import { conversationTopic } from '../chat/topic'
import type { QueuedMessage } from '../chat/useChat'
import type { QueueActions } from './QueueBoard'
import { QueueBoard } from './QueueBoard'
import type { ComposerAttachment } from './Composer'
import local from './ConversationPanel.module.css'

function useColumnWidth(body: HTMLElement | null) {
  useEffect(() => {
    if (body === null) return
    const observer = new ResizeObserver(([entry]) => {
      if (entry !== undefined) body.style.setProperty('--dsh-conversation-column-width', `${entry.contentRect.width}px`)
    })
    observer.observe(body)
    return () => {
      observer.disconnect()
    }
  }, [body])
}

function useComposerHeight(scroller: HTMLElement | null, seat: HTMLElement | null) {
  useEffect(() => {
    if (scroller === null || seat === null) return
    const observer = new ResizeObserver(() => {
      scroller.style.setProperty('--dsh-composer-height', `${seat.offsetHeight}px`)
    })

    observer.observe(seat)
    return () => {
      observer.disconnect()
    }
  }, [scroller, seat])
}

function useScrolled(scroller: HTMLElement | null): boolean {
  const [scrolled, setScrolled] = useState(false)
  useEffect(() => {
    if (scroller === null) return
    const update = () => {
      setScrolled(scroller.scrollTop > 0)
    }
    update()
    scroller.addEventListener('scroll', update, { passive: true })
    return () => {
      scroller.removeEventListener('scroll', update)
    }
  }, [scroller])
  return scrolled
}

export interface ConversationPanelProps {
  accountBilling?: AccountBilling
  workspaceName: string | null
  conversation: Conversation | undefined
  running: boolean
  historyBusy: boolean
  activityAt: number
  /** The current conversation's pending confirmation. */
  approval: Approval | undefined
  draft: string
  onDraftChange: (text: string) => void
  tools: ReactNode
  notice: string | undefined
  focusRequest: number
  /** 回车发送消息；关闭后为 Ctrl+Enter。 */
  sendOnEnter: boolean
  /** The composer's + button: pick files to attach. */
  onAttach?: (() => void) | undefined
  /** Images pasted into the composer. */
  onPasteImages?: ((images: File[]) => void) | undefined
  /** 待发送附件，显示在输入框上方。 */
  attachments?: ComposerAttachment[]
  onRemoveAttachment?: (path: string) => void
  onSend: ((text: string) => void) | undefined
  onStop: () => void
  startedByQueue: boolean
  queue: QueuedMessage[]
  queueHeld: boolean
  queueActions: QueueActions
  onAnswer: (key: string, optionId: string, answers?: Record<string, string>) => void
  onRewind: (index: number) => void
  onRetry: (index: number) => void
  onEdit: (index: number, text: string) => Promise<boolean>
  onFork: (index: number) => void
}

export function ConversationPanel({
  accountBilling, workspaceName, conversation, running, historyBusy, activityAt, approval, draft, onDraftChange, tools, notice, focusRequest, sendOnEnter, onAttach, onPasteImages, attachments, onRemoveAttachment, onSend, onStop, startedByQueue, queue, queueHeld, queueActions, onAnswer, onRetry, onEdit, onRewind, onFork,
}: ConversationPanelProps) {
  const hero = conversation === undefined
  const phase = hero ? 'hero' : 'active'
  const [body, setBody] = useState<HTMLDivElement | null>(null)
  const [scroller, setScroller] = useState<HTMLDivElement | null>(null)
  const [seat, setSeat] = useState<HTMLDivElement | null>(null)
  useColumnWidth(body)
  useComposerHeight(scroller, seat)
  const scrolled = useScrolled(scroller)
  const topic = conversation && conversationTopic(conversation.messages)
  const usage = conversation?.messages.findLast(message => (message.contextUsage?.size ?? 0) > 0)?.contextUsage
  const percent = usage ? Math.min(100, Math.max(0, usage.used / usage.size * 100)) : 0
  const percentText = usage ? `${percent.toLocaleString(undefined, { maximumFractionDigits: 1 })}%` : '—%'
  const officialBilling = accountBilling?.official === true && accountBilling.status === 'available' ? accountBilling : undefined
  const format = (value: { amount: number; unit: string }) =>
    `${value.amount.toLocaleString(undefined, { maximumFractionDigits: 6 })} ${value.unit || tr("上游单位")}`
  const balance = officialBilling?.remaining
  const balanceText = balance && Number.isFinite(balance.amount) ? tr("账号余额 %1", format(balance)) : ''
  const used = officialBilling?.used
  const accountCostText = used && Number.isFinite(used.amount) ? tr("账号累计 %1", format(used)) : ''
  const quotaTexts = (officialBilling?.quotas ?? []).filter(quota => Number.isFinite(quota.usedPercent) && quota.usedPercent >= 0 && quota.usedPercent <= 100)
    .map(quota => `${tr(quota.window === '5h' ? "5小时额度" : quota.window === 'week' ? "每周额度" : "每月额度")} · ${tr("套餐已用 %1%", quota.usedPercent.toLocaleString(undefined, { maximumFractionDigits: 1 }))}`)
  const moneyText = balanceText || accountCostText || quotaTexts[0] || ''
  const usageLabel = (usage
    ? tr("上下文已用 %1（%2 / %3 tokens）", percentText, usage.used.toLocaleString(), usage.size.toLocaleString())
    : tr("上下文用量尚未上报")) + [balanceText, accountCostText, ...quotaTexts].filter(Boolean).map(text => ` · ${text}`).join('')

  const tasks = conversation?.messages.findLast(message => message.taskPlan !== undefined)?.taskPlan ?? []

  return (
    <div className={cr.root} data-phase={phase}>
      <header
        className={clsx(cr.header, local.header)}
        data-scrolled={scrolled ? '' : undefined}
      >
        <div className={cr.headerLeading} />
        <div className={cr.titleRow}>
          {!hero && (
            <div key={conversation.id} className={clsx(cr.titleCluster, local.titleCluster, local.pageEnter)}>
              <nav className={cr.crumbs}>
                <span className={cr.crumbSeg}>
                  <span className={clsx(cr.crumb, cr.crumbCurrent, local.title)}>{conversation.title || t.untitled}</span>
                </span>
              </nav>
              {topic !== undefined && (
                <div key={topic.title} className={local.topic} title={topic.summary || topic.title} data-topic>{topic.title}</div>
              )}
            </div>
          )}
          <span className={local.contextUsage} role="img" aria-label={usageLabel} title={usageLabel} tabIndex={0}>
            <svg width="18" height="18" viewBox="0 0 20 20" fill="none" aria-hidden="true">
              <circle cx="10" cy="10" r="8" stroke="currentColor" strokeOpacity=".22" strokeWidth="1.8" />
              {percent > 0 && (
                <circle cx="10" cy="10" r="8" stroke="currentColor" strokeWidth="1.8" strokeLinecap="round"
                  pathLength="100" strokeDasharray={`${percent} 100`} transform="rotate(-90 10 10)" />
              )}
            </svg>
            <span>{percentText}</span>
            {moneyText && <span>{moneyText}</span>}
          </span>
        </div>
      </header>
      <div ref={setBody} className={cr.body} data-conversation-content="" data-content-phase={phase}>
        <div ref={setScroller} className={cr.scrollBody} data-conversation-scroll="">
          {!hero && (
            <div key={conversation.id} className={clsx(cr.viewArea, local.pageEnter)}>
              <ChatView
                messages={conversation.messages}
                running={running}
                startedByQueue={startedByQueue}
                activityAt={activityAt}
                waiting={approval !== undefined}
                scroller={scroller}
                onRetry={running || historyBusy ? undefined : onRetry}
                onEdit={running ? undefined : onEdit}
                onRewind={running || historyBusy ? undefined : onRewind}
                onFork={onFork}
              />
            </div>
          )}
          <div ref={setSeat} className={cr.composerSeat} data-composer-seat="">
            <div className={clsx(cr.composerStack, hero && cr.composerHero, approval !== undefined && local.approvalStack)}>
              {hero && <div className={local.pageEnter}>{workspaceName !== null ? <h2 className={local.codeTitle}>Code · {workspaceName}</h2> : <HeroShell />}</div>}
              {tasks.length > 0 && <TaskBoard key={conversation?.id} entries={tasks} running={running} />}
              {queue.length > 0 && <QueueBoard key={`queue-${conversation?.id}`} items={queue} held={queueHeld} running={running} {...queueActions} />}
              {approval !== undefined
                ? (
                    <>
                      <div className={local.pendingTools}>{tools}</div>
                      {notice && <div role="status">{notice}</div>}
                      <ApprovalCard
                        key={approval.key}
                        approval={approval}
                        onAnswer={(optionId, answers) => {
                          onAnswer(approval.key, optionId, answers)
                        }}
                      />
                    </>
                  )
                : (
                    <Composer
                      variant={hero ? 'hero' : 'composer'}
                      text={draft}
                      onTextChange={onDraftChange}
                      running={running}
                      onSend={historyBusy ? undefined : onSend}
                      onStop={onStop}
                      tools={tools}
                      notice={notice}
                      focusRequest={focusRequest}
                      sendOnEnter={sendOnEnter}
                      onAttach={onAttach}
                      onPasteImages={onPasteImages}
                      attachments={attachments}
                      onRemoveAttachment={onRemoveAttachment}
                    />
                  )}
            </div>
          </div>
        </div>
      </div>
    </div>
  )
}
