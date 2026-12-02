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
import { Composer, HeroShell } from './Composer'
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
  /** Another conversation's turn is running. */
  busy: boolean
  activityAt: number
  /** The current conversation's pending confirmation. */
  approval: Approval | undefined
  draft: string
  onDraftChange: (text: string) => void
  tools: ReactNode
  notice: string | undefined
  focusRequest: number
  /** The composer's + button: pick files to attach. */
  onAttach?: (() => void) | undefined
  /** 待发送附件，显示在输入框上方。 */
  attachments?: ComposerAttachment[]
  onRemoveAttachment?: (path: string) => void
  onSend: ((text: string) => void) | undefined
  onStop: () => void
  onAnswer: (key: string, optionId: string, answers?: Record<string, string>) => void
  onRetry: (index: number) => void
  onEdit: (index: number, text: string) => void
  onFork: (index: number) => void
}

export function ConversationPanel({
  accountBilling, workspaceName, conversation, running, busy, activityAt, approval, draft, onDraftChange, tools, notice, focusRequest, onAttach, attachments, onRemoveAttachment, onSend, onStop, onAnswer, onRetry, onEdit, onFork,
}: ConversationPanelProps) {
  const hero = conversation === undefined
  const phase = hero ? 'hero' : 'active'
  const [body, setBody] = useState<HTMLDivElement | null>(null)
  const [scroller, setScroller] = useState<HTMLDivElement | null>(null)
  const [seat, setSeat] = useState<HTMLDivElement | null>(null)
  useColumnWidth(body)
  useComposerHeight(scroller, seat)
  const scrolled = useScrolled(scroller)
  const usage = conversation?.messages.findLast(message => (message.contextUsage?.size ?? 0) > 0)?.contextUsage
  const percent = usage ? Math.min(100, Math.max(0, usage.used / usage.size * 100)) : 0
  const percentText = usage ? `${percent.toLocaleString(undefined, { maximumFractionDigits: 1 })}%` : '—%'
  const cost = conversation?.messages.findLast(message => {
    const reported = message.contextUsage?.cost
    return reported && Number.isFinite(reported.amount) && reported.amount >= 0 && /^[A-Z]{3}$/.test(reported.currency)
  })?.contextUsage?.cost
  const requests = new Map(conversation?.billingRequests?.map(request => [request.id, request] as const))
  const totals = new Map<string, number>()
  let estimated = false
  let unpriced = conversation?.billingIncomplete ?? false
  for (const request of requests.values()) {
    const charge = request.charge
    if (!charge || !Number.isFinite(charge.amount) || charge.amount < 0 || !/^[A-Z]{3}$/.test(charge.currency)) {
      unpriced = true
      continue
    }
    totals.set(charge.currency, (totals.get(charge.currency) ?? 0) + charge.amount)
    estimated ||= charge.source === 'estimated'
  }
  const priceNotes = new Set<string>()
  let stalePricing = false
  for (const request of requests.values()) {
    const rate = request.charge?.pricing
    if (!rate || request.charge?.source !== 'estimated') continue
    stalePricing ||= rate.stale
    const source = rate.origin === 'configured' ? tr("自定义费率")
      : rate.origin === 'builtin' ? tr("内置费率快照")
      : rate.origin === 'cache' ? tr("缓存费率") : tr("官方费率")
    const date = rate.retrievedAt ? new Date(rate.retrievedAt).toLocaleString() : rate.asOf
    priceNotes.add(tr("费率来源：%1", source + (rate.url ? ` ${rate.url}` : ''))
      + (date ? ` · ${tr("费率时间：%1", date)}` : ''))
  }
  const billingText = [...totals].map(([currency, amount]) => new Intl.NumberFormat(undefined, {
    style: 'currency', currency, currencyDisplay: 'code', maximumSignificantDigits: 8,
  }).format(amount)).join(' + ')
  const upstreamAmount = accountBilling?.status === 'available' ? accountBilling.used : undefined
  const accountCostText = upstreamAmount && Number.isFinite(upstreamAmount.amount)
    ? `${tr("账号累计")} ${upstreamAmount.amount.toLocaleString(undefined, { maximumFractionDigits: 6 })} ${upstreamAmount.unit || tr("上游单位")}` : ''
  const remaining = accountBilling?.status === 'available' ? accountBilling.remaining : undefined
  const balanceText = remaining && Number.isFinite(remaining.amount)
    ? tr("账号余额 %1", `${remaining.amount.toLocaleString(undefined, { maximumFractionDigits: 6 })} ${remaining.unit || tr("上游单位")}`) : ''
  const costText = billingText
    ? `${estimated ? tr("估算累计") : tr("会话累计")} ${billingText}${unpriced ? ` · ${tr("部分费用")}` : ''}${stalePricing ? ` · ${tr("使用旧费率")}` : ''}`
    : cost && Number.isFinite(cost.amount) && cost.amount >= 0 && /^[A-Z]{3}$/.test(cost.currency)
    ? `${cost.scope === 'session' ? tr("会话累计") : tr("最近请求")} ${new Intl.NumberFormat(undefined, {
      style: 'currency', currency: cost.currency, currencyDisplay: 'code', maximumSignificantDigits: 8,
    }).format(cost.amount)}` : accountCostText || (conversation ? tr('费用未上报') : '')
  const moneyText = balanceText || costText
  const usageLabel = (usage
    ? tr("上下文已用 %1（%2 / %3 tokens）", percentText, usage.used.toLocaleString(), usage.size.toLocaleString())
    : tr("上下文用量尚未上报")) + (balanceText ? ` · ${balanceText}` : '') + (costText ? ` · ${costText}` : '') + (accountCostText && costText !== accountCostText ? ` · ${accountCostText}` : '') + (priceNotes.size ? `\n${[...priceNotes].join('\n')}` : '')

  return (
    <div className={cr.root} data-phase={phase}>
      <header
        className={clsx(cr.header, local.header)}
        data-scrolled={scrolled ? '' : undefined}
      >
        <div className={cr.headerLeading} />
        <div className={cr.titleRow}>
          {!hero && (
            <div key={conversation.id} className={clsx(cr.titleCluster, local.pageEnter)}>
              <nav className={cr.crumbs}>
                <span className={cr.crumbSeg}>
                  <span className={clsx(cr.crumb, cr.crumbCurrent, local.title)}>{conversation.title || t.untitled}</span>
                </span>
              </nav>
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
                activityAt={activityAt}
                waiting={approval !== undefined}
                scroller={scroller}
                onRetry={busy || running ? undefined : onRetry}
                onEdit={busy || running ? undefined : onEdit}
                onFork={onFork}
              />
            </div>
          )}
          <div ref={setSeat} className={cr.composerSeat} data-composer-seat="">
            <div className={clsx(cr.composerStack, hero && cr.composerHero, approval !== undefined && local.approvalStack)}>
              {hero && <div className={local.pageEnter}>{workspaceName !== null ? <h2 className={local.codeTitle}>Code · {workspaceName}</h2> : <HeroShell />}</div>}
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
                      onSend={busy ? undefined : onSend}
                      onStop={onStop}
                      tools={tools}
                      notice={notice}
                      focusRequest={focusRequest}
                      onAttach={onAttach}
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
