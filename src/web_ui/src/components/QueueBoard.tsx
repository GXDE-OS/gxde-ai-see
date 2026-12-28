import editIcon from '../assets/icons/edit.svg'
import sendIcon from '../assets/icons/send.svg'
import { splitAttachments } from '../chat/attachments'
import { tr } from '../chat/i18n'
import { t } from '../chat/strings'
import type { QueuedMessage } from '../chat/useChat'
import { IconTrashOutlineRegular } from '../vendor/dsh/primitives/icons/index.tsx'
import { MaskIcon } from './MaskIcon'
import css from './QueueBoard.module.css'

export interface QueueActions {
  /** Send it next: right away, or by stopping the reply in progress. */
  onSendNow: (id: string) => void
  /** Take it back into the composer. */
  onEdit: (id: string) => void
  onRemove: (id: string) => void
}

/** Messages waiting for the reply in progress, above the composer. */
export function QueueBoard({ items, held, running, onSendNow, onEdit, onRemove }: { items: QueuedMessage[]; held: boolean; running: boolean } & QueueActions) {
  return (
    <section className={css.board} data-queue data-held={held || undefined} aria-label={tr("消息队列")}>
      <div className={css.header} role="status">
        <span>{held ? tr("队列已暂停 · %1 条", items.length) : tr("排队中 · %1 条", items.length)}</span>
        {held && !running && <button type="button" className={css.resume} onClick={() => { onSendNow(items[0]!.id) }}>{tr("继续发送")}</button>}
      </div>
      <ol className={css.list}>
        {items.map((item) => {
          const { text, attachments } = splitAttachments(item.content)
          const names = attachments.map(file => file.name).join(', ')
          return (
            <li key={item.id} className={css.item} data-queued>
              <span className={css.text} title={text || names}>{text || names}</span>
              {text !== '' && attachments.length > 0 && <span className={css.files} title={names}>{tr("附件 %1", attachments.length)}</span>}
              <span className={css.actions}>
                <button type="button" aria-label={running ? tr("停止当前回复并立即发送") : t.send} title={running ? tr("停止当前回复并立即发送") : t.send} onClick={() => { onSendNow(item.id) }}>
                  <MaskIcon src={sendIcon} size={14} />
                </button>
                <button type="button" aria-label={t.edit} title={t.edit} onClick={() => { onEdit(item.id) }}><MaskIcon src={editIcon} size={14} /></button>
                <button type="button" aria-label={t.delete} title={t.delete} onClick={() => { onRemove(item.id) }}><IconTrashOutlineRegular size={14} /></button>
              </span>
            </li>
          )
        })}
      </ol>
    </section>
  )
}
