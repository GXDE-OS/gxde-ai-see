/*
 * Heavily referenced DeepSeek Harness ui-chat ChatView, UserContent,
 * AssistantMarkdown, AssistantNodeView, MessageIconActions and TurnTailNodeView
 * (MIT, see src/vendor/dsh/README.md).
 */
import { memo, useCallback, useEffect, useLayoutEffect, useMemo, useRef, useState } from 'react'
import type { ClipboardEvent as ReactClipboardEvent, ReactNode } from 'react'
import clsx from 'clsx'
import copyIcon from '../assets/icons/copy.svg'
import { tr } from '../chat/i18n'
import editIcon from '../assets/icons/edit.svg'
import forkIcon from '../assets/icons/fork.svg'
import redoIcon from '../assets/icons/redo.svg'
import { joinAttachments, splitAttachments } from '../chat/attachments'
import { formatClock, useCalendarDay } from '../chat/clock'
import { copySelectionAsMarkdown } from '../chat/markdownClipboard'
import { replyParts } from '../chat/reply'
import { t } from '../chat/strings'
import { messageTopic, partTopic } from '../chat/topic'
import type { ChatMessage } from '../ipc/bridge'
import { writeClipboard } from '../vendor/dsh/primitives/clipboard.ts'
import { Button } from '../vendor/dsh/primitives/Button.tsx'
import {
  IconCheckOutlineRegular, IconChevronDownOutlineRegular,
} from '../vendor/dsh/primitives/icons/index.tsx'
import { Tooltip } from '../vendor/dsh/primitives/Tooltip.tsx'
import cv from '../vendor/dsh/chat/ChatView.module.css'
import mi from '../vendor/dsh/chat/MessageItem.module.css'
import am from '../vendor/dsh/chat/AssistantMarkdown.module.css'
import ma from '../vendor/dsh/chat/MessageIconActions.module.css'
import tt from '../vendor/dsh/chat/TurnTailNodeView.module.css'
import ie from '../vendor/dsh/primitives/InlineEditor.module.css'
import { Markdown } from './Markdown'
import { TranscriptRow } from './TranscriptViewport'
import { TranscriptViewport, TranscriptViewportContext } from '../chat/transcriptViewport'
import { MaskIcon } from './MaskIcon'
import { MessageAttachments } from './MessageAttachments'
import { ProcessFold, TopicHeading } from './ProcessFold'
import pf from './ProcessFold.module.css'
import { ReplyNotice, RunningStatus, ToolRow } from './ReplyRows'
import { Thinking } from './Thinking'
import local from './ChatView.module.css'

const FOLLOW_SLACK = 32
/** Rows at the end that stay mounted; more than fill a window. */
const PINNED_ROWS = 12

interface Action {
  label: string
  icon: ReactNode
  run: () => void
}

function ActionButton({ label, icon, run }: Action) {
  return (
    <Tooltip label={label} side="bottom">
      <button type="button" className={ma.action} aria-label={label} onClick={run}>{icon}</button>
    </Tooltip>
  )
}

interface MessageActionsProps {
  text: string
  time: number | undefined
  clock: 'start' | 'end'
  actions: Action[]
  className?: string
}

function MessageActions({ text, time, clock, actions, className }: MessageActionsProps) {
  const day = useCalendarDay()
  const [copied, setCopied] = useState(false)
  const timer = useRef<number | undefined>(undefined)
  useEffect(() => () => {
    window.clearTimeout(timer.current)
  }, [])
  const onCopy = useCallback(() => {
    if (copied) return
    void writeClipboard(text).then((ok) => {
      if (!ok) return
      setCopied(true)
      timer.current = window.setTimeout(() => {
        setCopied(false)
      }, 1000)
    })
  }, [copied, text])
  const label = copied ? t.copied : t.copy
  const clockEl = time === undefined
    ? null
    : <span className={clock === 'start' ? ma.timeStart : ma.timeEnd}>{formatClock(time, day)}</span>
  return (
    <div className={clsx(ma.actions, className)} data-clock={clock}>
      {clock === 'start' && clockEl}
      {text !== '' && <ActionButton label={label} icon={copied ? <IconCheckOutlineRegular /> : <MaskIcon src={copyIcon} size={16} />} run={onCopy} />}
      {actions.map(action => <ActionButton key={action.label} {...action} />)}
      {clock === 'end' && <span className={ma.endInfo}>{clockEl}</span>}
    </div>
  )
}

function MessageEditor({ text, allowEmpty, onCancel, onSave }: { text: string; allowEmpty: boolean; onCancel: () => void; onSave: (text: string) => void }) {
  const [draft, setDraft] = useState(text)
  const empty = !allowEmpty && draft.trim() === ''
  return (
    <div className={local.editor}>
      <textarea
        className={clsx(ie.editor, local.editorInput)}
        autoFocus
        rows={3}
        aria-label={t.edit}
        value={draft}
        onChange={(event) => {
          setDraft(event.target.value)
        }}
        onKeyDown={(event) => {
          if (event.key === 'Escape') onCancel()
          else if (event.key === 'Enter' && event.ctrlKey && !event.nativeEvent.isComposing && !empty) {
            event.preventDefault()
            onSave(draft)
          }
        }}
      />
      <div className={local.editorButtons}>
        <Button variant="outline" onClick={onCancel}>{t.cancel}</Button>
        <Button variant="primary" disabled={empty} onClick={() => {
          onSave(draft)
        }}>{t.send}</Button>
      </div>
    </div>
  )
}

function UserMessage({ content, time, onEdit, onRewind, onFork }: {
  content: string
  time: number | undefined
  onRewind: (() => void) | undefined
  onEdit: ((text: string) => Promise<boolean>) | undefined
  onFork: () => void
}) {
  const [editing, setEditing] = useState(false)
  const { text, attachments } = useMemo(() => splitAttachments(content), [content])
  if (editing && onEdit !== undefined) {
    return (
      <div className={mi.userRow}>
        {attachments.length > 0 && <MessageAttachments items={attachments} />}
        <MessageEditor
          text={text}
          allowEmpty={attachments.length > 0}
          onCancel={() => {
            setEditing(false)
          }}
          onSave={async (next) => {
            if (await onEdit(joinAttachments(next, attachments))) setEditing(false)
          }}
        />
      </div>
    )
  }
  const actions: Action[] = [
    ...(onRewind === undefined ? [] : [{ label: tr('回退到这里'), icon: <MaskIcon src={redoIcon} size={16} />, run: onRewind }]),
    ...(onEdit === undefined ? [] : [{ label: t.edit, icon: <MaskIcon src={editIcon} size={16} />, run: () => {
      setEditing(true)
    } }]),
    { label: t.branch, icon: <MaskIcon src={forkIcon} size={16} />, run: onFork },
  ]
  return (
    <div className={mi.userRow}>
      <div className={mi.userStack}>
        {attachments.length > 0 && <MessageAttachments items={attachments} />}
        {text !== '' && <div className={clsx(mi.bubble, local.bubble)}>{text}</div>}
      </div>
      <MessageActions text={text} time={time} clock="start" actions={actions} />
    </div>
  )
}

function AssistantMessage({ text, pinned }: { text: string; pinned: boolean }) {
  return (
    <div className={am.root}>
      <div className={am.body}>
        <Markdown text={text} pinned={pinned} />
      </div>
    </div>
  )
}

function TurnTail({ text, time, actions }: { text: string; time: number | undefined; actions: Action[] }) {
  return (
    <div className={tt.root} data-actions-reveal="always">
      <MessageActions text={text} time={time} clock="end" actions={actions} className={tt.actions} />
    </div>
  )
}

type FlowKind = 'user' | 'turn-process' | 'assistant' | 'reasoning' | 'tool' | 'notice' | 'turn-tail'

function FlowItem({ kind, pinned, className, children }: { kind: FlowKind; pinned: boolean; className?: string | undefined; children: ReactNode }) {
  return (
    <TranscriptRow className={clsx(cv.flowItem, className)} data-chat-flow-kind={kind} data-chat-group-part={kind === 'assistant' ? 'response' : undefined} pinned={pinned}>
      {children}
    </TranscriptRow>
  )
}

/** One reply's rows; a fragment, since flow items must stay direct children of the column. */
const Reply = memo(function Reply({ message, last, live, following, onFold, onRetry, onFork }: {
  message: ChatMessage
  last: boolean
  live: boolean
  /** Whether the reader is at the end rather than looking at something above. */
  following: boolean
  onFold: () => void
  onRetry: (() => void) | undefined
  onFork: () => void
}) {
  const { parts, stopReason, error } = useMemo(() => replyParts(message), [message])
  // Once finished, everything but the closing answer folds into one line. Someone
  // who scrolled up to read it meanwhile keeps it open.
  const [open, setOpen] = useState(false)
  const [toggled, setToggled] = useState(false)
  const [wasLive, setWasLive] = useState(live)
  if (wasLive !== live) {
    setWasLive(live)
    setToggled(false)
    setOpen(!live && !following)
  }
  const answer = parts.findLastIndex(part => part.type === 'text')
  const steps = parts.filter(part => (part.type === 'tool' && partTopic(part) === undefined) || (part.type === 'reasoning' && part.text.trim() !== '')).length
  const topic = messageTopic(message)
  const folds = !live && steps + (topic === undefined ? 0 : 1) > 1 && steps > 0
  const text = parts.flatMap(part => part.type === 'text' ? [part.text] : []).join('\n\n')
  const actions: Action[] = [
    ...(onRetry === undefined ? [] : [{ label: t.retry, icon: <MaskIcon src={redoIcon} size={16} />, run: onRetry }]),
    { label: t.branch, icon: <MaskIcon src={forkIcon} size={16} />, run: onFork },
  ]
  return (
    <>
      {folds && (
        <FlowItem kind="turn-process" pinned={last}>
          <ProcessFold steps={steps} topic={topic?.title} open={open} onToggle={() => {
            onFold()
            setToggled(true)
            setOpen(!open)
          }} />
        </FlowItem>
      )}
      {parts.map((part, at) => {
        if (folds && !open && at !== answer) return null
        const className = folds && toggled && at !== answer ? pf.row : undefined
        const pinned = last && parts.length - at <= PINNED_ROWS
        if (part.type === 'reasoning') {
          return (
            <FlowItem key={at} kind="reasoning" pinned={pinned} className={className}>
              <Thinking text={part.text} running={live && part.endedAt === undefined} />
            </FlowItem>
          )
        }
        const heading = partTopic(part)
        if (heading !== undefined) {
          return <FlowItem key={at} kind="tool" pinned={pinned} className={className}><TopicHeading topic={heading} /></FlowItem>
        }
        if (part.type === 'tool') {
          return <FlowItem key={at} kind="tool" pinned={pinned} className={className}><div className={cv.callRow}><ToolRow part={part} turnRunning={live} /></div></FlowItem>
        }
        return <FlowItem key={at} kind="assistant" pinned={pinned} className={className}><AssistantMessage text={part.text} pinned={pinned} /></FlowItem>
      })}
      {!live && (stopReason !== undefined || error !== undefined) && (
        <FlowItem kind="notice" pinned={last}><ReplyNotice stopReason={stopReason} error={error} /></FlowItem>
      )}
      {!live && <FlowItem kind="turn-tail" pinned={last}><TurnTail text={text} time={message.time} actions={actions} /></FlowItem>}
    </>
  )
})

function useFollowTail(scroller: HTMLElement | null, content: HTMLElement | null): [boolean, (behavior?: ScrollBehavior) => void, () => void] {
  const [following, setFollowing] = useState(true)
  const followingRef = useRef(true)
  const previousHeight = useRef(0)

  useEffect(() => {
    if (scroller === null) return
    scroller.scrollTo({ top: scroller.scrollHeight })
    previousHeight.current = scroller.scrollHeight
    const onScroll = () => {
      // Mounting virtual rows changes the height before ResizeObserver runs.
      // Such layout scroll events must not cancel tail following.
      const height = scroller.scrollHeight
      if (followingRef.current && height !== previousHeight.current) {
        previousHeight.current = height
        scroller.scrollTo({ top: height })
        return
      }
      previousHeight.current = height
      const next = scroller.scrollHeight - scroller.scrollTop - scroller.clientHeight <= FOLLOW_SLACK
      followingRef.current = next
      setFollowing(next)
    }
    scroller.addEventListener('scroll', onScroll, { passive: true })
    return () => {
      scroller.removeEventListener('scroll', onScroll)
    }
  }, [scroller])

  useEffect(() => {
    if (scroller === null || content === null) return
    const observer = new ResizeObserver(() => {
      if (followingRef.current) scroller.scrollTo({ top: scroller.scrollHeight })
    })
    observer.observe(content)
    return () => {
      observer.disconnect()
    }
  }, [scroller, content])

  const returnToBottom = useCallback((behavior: ScrollBehavior = 'smooth') => {
    followingRef.current = true
    setFollowing(true)
    scroller?.scrollTo({ top: scroller.scrollHeight, behavior })
  }, [scroller])

  /** Let content grow in place, then follow again only if this is still the end. */
  const holdPlace = useCallback(() => {
    followingRef.current = false
    requestAnimationFrame(() => requestAnimationFrame(() => {
      if (scroller === null) return
      previousHeight.current = scroller.scrollHeight
      const next = scroller.scrollHeight - scroller.scrollTop - scroller.clientHeight <= FOLLOW_SLACK
      followingRef.current = next
      setFollowing(next)
    }))
  }, [scroller])

  return [following, returnToBottom, holdPlace]
}

export interface ChatViewProps {
  messages: ChatMessage[]
  running: boolean
  /** The reply answers a queued message, which must not move a reader. */
  startedByQueue: boolean
  activityAt: number
  /** Time spent waiting on a confirmation is not the model going quiet. */
  waiting: boolean
  scroller: HTMLElement | null
  /** Undefined while any turn runs. */
  onRetry: ((index: number) => void) | undefined
  onRewind: ((index: number) => void) | undefined
  onEdit: ((index: number, text: string) => Promise<boolean>) | undefined
  onFork: (index: number) => void
}

export function ChatView({ messages, running, startedByQueue, activityAt, waiting, scroller, onRetry, onEdit, onRewind, onFork }: ChatViewProps) {
  const viewport = useMemo(() => new TranscriptViewport(scroller), [scroller])
  const [column, setColumn] = useState<HTMLDivElement | null>(null)
  const [following, returnToBottom, holdPlace] = useFollowTail(scroller, column)

  // Copying rendered replies must paste as Markdown, not the host's HTML flavor.
  const onCopy = useCallback((event: ReactClipboardEvent<HTMLDivElement>) => {
    copySelectionAsMarkdown(event.nativeEvent, event.currentTarget)
  }, [])

  // Sending brings the reader back to the end, wherever they had scrolled.
  const sent = messages.filter(message => message.role === 'user').length
  const byQueue = useRef(startedByQueue)
  useLayoutEffect(() => {
    byQueue.current = startedByQueue
  }, [startedByQueue])
  useLayoutEffect(() => {
    if (!byQueue.current) returnToBottom('instant')
  }, [sent, returnToBottom])

  return (
    <div className={cv.frame}>
      <div className={cv.root} data-chat-following-tail={following ? '' : undefined}>
        <div className={cv.scroll}>
          <TranscriptViewportContext.Provider value={viewport}>
            <div ref={setColumn} className={cv.column} data-chat-flow="" onCopy={onCopy}>
              {messages.map((message, index) => {
                if (message.role === 'user') {
                  return (
                    <FlowItem key={index} kind="user" pinned={index >= messages.length - 2}>
                      <UserMessage
                        content={message.content}
                        time={message.time}
                        onRewind={onRewind && (() => onRewind(index))}
                        onEdit={onEdit && ((text: string) => onEdit(index, text))}
                        onFork={() => {
                          onFork(index)
                        }}
                      />
                    </FlowItem>
                  )
                }
                if (message.role !== 'assistant') return null
                return (
                  <Reply
                    key={index}
                    message={message}
                    last={index === messages.length - 1}
                    live={running && index === messages.length - 1}
                    following={index !== messages.length - 1 || following}
                    onFold={holdPlace}
                    onRetry={onRetry && messages[index - 1]?.role === 'user' && (message.error === undefined || index === messages.length - 1) ? () => {
                      onRetry(index)
                    } : undefined}
                    onFork={() => {
                      onFork(index)
                    }}
                  />
                )
              })}
              {running && !waiting && <RunningStatus startedAt={messages.findLast(message => message.role === 'user')?.time} activityAt={activityAt} />}
            </div>
          </TranscriptViewportContext.Provider>
          <div className={cv.turnSpacer} aria-hidden="true" />
        </div>
      </div>
      {!following && (
        <div className={clsx(cv.toBottomSlot, local.toBottomSlot)}>
          <button type="button" className={clsx(cv.toBottom, local.toBottom)} aria-label={t.toBottom} onClick={() => {
            returnToBottom()
          }}>
            <IconChevronDownOutlineRegular />
          </button>
        </div>
      )}
    </div>
  )
}
