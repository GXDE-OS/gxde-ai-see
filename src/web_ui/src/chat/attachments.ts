import type { Attachment } from '../ipc/bridge'
import { t } from './strings'

export const fileName = (path: string) => path.split('/').filter(Boolean).at(-1) ?? path

export function fileSize(size: number | undefined): string {
  if (size === undefined || !Number.isFinite(size) || size < 0) return ''
  const unit = Math.min(3, Math.floor(Math.log(Math.max(1, size)) / Math.log(1024)))
  return `${(size / 1024 ** unit).toLocaleString(undefined, { maximumFractionDigits: 2 })} ${['B', 'KiB', 'MiB', 'GiB'][unit]}`
}

/** The message as stored and sent: the text, then one marker line per attachment. */
export function joinAttachments(text: string, attachments: Attachment[]): string {
  return [text.trim(), ...attachments.map(item => (item.image ? t.droppedImage(item.path) : t.droppedFile(item.path)))]
    .filter(part => part !== '')
    .join('\n')
}

/** Undo joinAttachments. The same lines count as markers in chatattachments.cpp. */
export function splitAttachments(content: string): { text: string; attachments: Attachment[] } {
  const attachments: Attachment[] = []
  const kept = content.split('\n').filter((line) => {
    const match = /^\[(文件|图片|附件)\] (.*\S)$/.exec(line.trim())
    if (match === null) return true
    const path = match[2]!.trim()
    if (!attachments.some(item => item.path === path)) attachments.push({ path, name: fileName(path), image: match[1] === '图片' })
    return false
  })
  return { text: attachments.length === 0 ? content : kept.join('\n').trim(), attachments }
}
