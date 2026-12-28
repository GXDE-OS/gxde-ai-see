import { useRef } from 'react'
import { flushSync } from 'react-dom'
import clsx from 'clsx'
import chevronIcon from '../assets/icons/chevron_down.svg'
import { tr } from '../chat/i18n'
import type { Topic } from '../chat/topic'
import { MaskIcon } from './MaskIcon'
import css from './ProcessFold.module.css'

/** Slide the rows below the fold to where the change puts them. */
function slideRows(row: Element | null | undefined, change: () => void) {
  const tops = new Map<Element, number>()
  for (let next = row?.nextElementSibling; next; next = next.nextElementSibling) {
    const { top, bottom } = next.getBoundingClientRect()
    if (top > innerHeight) break
    if (bottom > 0) tops.set(next, top)
  }
  flushSync(change)
  if (matchMedia('(prefers-reduced-motion: reduce)').matches) return
  for (const [element, top] of tops) {
    if (!element.isConnected) continue
    const offset = Math.max(-innerHeight, Math.min(innerHeight, top - element.getBoundingClientRect().top))
    if (offset !== 0) element.animate([{ transform: `translateY(${offset}px)` }, { transform: 'none' }], { duration: 260, easing: 'cubic-bezier(0.22, 1, 0.36, 1)' })
  }
}

/** Stands for the thoughts and tool calls of a finished reply; its rows follow it in the transcript. */
export function ProcessFold({ steps, topic, open, onToggle }: { steps: number; topic: string | undefined; open: boolean; onToggle: () => void }) {
  const button = useRef<HTMLButtonElement>(null)
  return (
    <button ref={button} type="button" className={css.toggle} aria-expanded={open} data-process-fold onClick={() => {
      slideRows(button.current?.closest('[data-chat-flow-kind]'), onToggle)
    }}>
      <span className={css.steps}>{tr("工作过程 · %1 步", steps)}</span>
      {topic !== undefined && <span className={css.topic} title={topic}>· {topic}</span>}
      <span className={clsx(css.chevron, open && css.open)}><MaskIcon src={chevronIcon} size={16} /></span>
    </button>
  )
}

/** Where the model moved on to something else; heads the steps after it. */
export function TopicHeading({ topic }: { topic: Topic }) {
  return (
    <div className={css.heading} data-topic-heading>
      <div className={css.headingTitle}>{topic.title}</div>
      {topic.summary !== '' && <div className={css.headingSummary}>{topic.summary}</div>}
    </div>
  )
}
