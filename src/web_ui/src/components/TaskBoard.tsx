import { useId, useState } from 'react'
import type { TaskEntry } from '../ipc/bridge'
import { tr } from '../chat/i18n'
import { MaskIcon } from './MaskIcon'
import chevron from '../assets/icons/chevron_down.svg'
import styles from './TaskBoard.module.css'

export function TaskBoard({ entries, running }: { entries: TaskEntry[]; running: boolean }) {
  const [expanded, setExpanded] = useState(true)
  const id = useId()
  const count = (status: TaskEntry['status']) => entries.filter(entry => entry.status === status).length
  const labels = {
    in_progress: tr('进行中'), pending: tr('待处理'), blocked: tr('受阻'),
    completed: tr('已完成'), cancelled: tr('已取消'),
  }
  const summary = (Object.keys(labels) as TaskEntry['status'][])
    .filter(status => count(status) > 0)
    .map(status => `${count(status)} ${labels[status]}`).join(' · ')
  return (
    <section className={styles.board} data-task-board data-running={running}>
      <button type="button" className={styles.header} aria-expanded={expanded} aria-controls={id} onClick={() => setExpanded(value => !value)}>
        <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.5" strokeLinecap="round" strokeLinejoin="round" aria-hidden="true">
          <path d="m3 6 1 1 2-2M10 6h10M3 12h3M10 12h10M3 18h3M10 18h10" />
        </svg>
        <strong>{tr('任务')}</strong>
        <span className={styles.summary}>{summary}</span>
        <span className={styles.chevron} data-expanded={expanded}><MaskIcon src={chevron} size={14} /></span>
      </button>
      <div className={styles.collapse} data-expanded={expanded} id={id} inert={!expanded} aria-hidden={!expanded}>
        <div className={styles.clip}>
          <ol className={styles.list}>
            {entries.map((entry, index) => (
              <li key={index} className={styles.task} data-status={entry.status}>
                <span className={styles.marker} title={labels[entry.status]}>
                  {entry.status === 'completed' ? '✓' : entry.status === 'blocked' ? '!' : entry.status === 'cancelled' ? '−' : ''}
                </span>
                <span className={styles.description}>{entry.content}</span>
                <span className={styles.srOnly}>{labels[entry.status]}</span>
              </li>
            ))}
          </ol>
        </div>
      </div>
    </section>
  )
}
