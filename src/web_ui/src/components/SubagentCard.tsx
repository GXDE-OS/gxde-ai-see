import { useId, useState } from 'react'
import type { ReplyPart } from '../ipc/bridge'
import { tr } from '../chat/i18n'
import { MaskIcon } from './MaskIcon'
import { Markdown } from './Markdown'
import chevron from '../assets/icons/chevron_down.svg'
import css from './SubagentCard.module.css'

function formatArguments(args: string): string {
  try {
    const value: unknown = JSON.parse(args)
    if (value !== null && typeof value === 'object' && 'command' in value && typeof value.command === 'string') return value.command
    return JSON.stringify(value, null, 2)
  } catch { return args }
}

export function SubagentCard({ part, turnRunning }: { part: Extract<ReplyPart, { type: 'tool' }>; turnRunning: boolean }) {
  const [open, setOpen] = useState(false)
  const id = useId()
  const agent = part.subagent!
  const state = !turnRunning && (!agent.state || agent.state === 'running') ? 'cancelled' : agent.state ?? 'running'
  const labels = { running: tr('进行中'), completed: tr('已完成'), error: tr('失败'), cancelled: tr('已取消') }
  const latest = agent.recentActivity.at(-1)
  return (
    <section className={css.card} data-subagent={agent.agentName} data-state={state}>
      <button type="button" className={css.header} aria-expanded={open} aria-controls={id} onClick={() => setOpen(value => !value)}>
        <span className={css.dot} aria-hidden>{state === 'completed' ? '✓' : state === 'error' ? '!' : state === 'cancelled' ? '−' : ''}</span>
        <strong>{tr('子 Agent')} · {agent.agentName}</strong>
        <span className={css.status}>{labels[state]}</span>
        <span className={css.chevron} data-open={open}><MaskIcon src={chevron} size={14} /></span>
      </button>
      {!open && latest && <div className={css.preview}>{latest.description || latest.displayName || latest.content}</div>}
      <div id={id} className={css.body} data-open={open} inert={!open} aria-hidden={!open}>
        <div className={css.clip}>
          <div className={css.details}>
            {agent.recentActivity.map((activity, index) => activity.type === 'tool_call'
              ? <details className={css.activity} key={`${activity.id}-${index}`} data-status={activity.status}>
                  <summary>{activity.displayName || activity.content}<span>{labels[activity.status]}</span></summary>
                  {activity.description && <p>{activity.description}</p>}
                  {activity.args && <pre>{formatArguments(activity.args)}</pre>}
                  {activity.output && <pre>{activity.output}</pre>}
                </details>
              : <div className={css.thought} key={`${activity.id}-${index}`}>{activity.content}</div>)}
            {agent.result && <div className={css.result}><Markdown text={agent.result} /></div>}
            {agent.terminateReason && state !== 'completed' && <div className={css.reason}>{agent.terminateReason}</div>}
          </div>
        </div>
      </div>
    </section>
  )
}
