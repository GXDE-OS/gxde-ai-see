import { useCallback, useState } from 'react'
import type { Attachment } from '../ipc/bridge'

interface ComposerDraft {
  text: string
  attachments: Attachment[]
  title?: string
}

const EMPTY: ComposerDraft = { text: '', attachments: [] }

/** Keep the chat composer separate from Code, including Code without a folder. */
export const composerDraftKey = (id: string | undefined | null, workspace: string | null) =>
  JSON.stringify(id ? ['conversation', id] : ['new', workspace])

export function useComposerDraft(key: string) {
  const [drafts, setDrafts] = useState<Record<string, ComposerDraft>>({})
  const update = useCallback((target: string, change: (draft: ComposerDraft) => ComposerDraft) => {
    setDrafts(current => ({ ...current, [target]: change(current[target] ?? EMPTY) }))
  }, [])
  const setText = useCallback((text: string) => {
    update(key, draft => ({ ...draft, text }))
  }, [key, update])
  const insert = useCallback((text: string, target = key) => {
    update(target, draft => ({ ...draft,
      text: draft.text === '' || draft.text.endsWith('\n') ? draft.text + text : `${draft.text}\n${text}`,
    }))
  }, [key, update])
  const addAttachments = useCallback((files: Attachment[], target = key) => {
    if (files.length === 0) return
    update(target, draft => {
      const known = new Set(draft.attachments.map(item => item.path))
      const added = files.filter(item => {
        if (known.has(item.path)) return false
        known.add(item.path)
        return true
      })
      return added.length ? { ...draft, attachments: [...draft.attachments, ...added] } : draft
    })
  }, [key, update])
  const removeAttachment = useCallback((path: string) => {
    update(key, draft => ({ ...draft, attachments: draft.attachments.filter(item => item.path !== path) }))
  }, [key, update])
  const replace = useCallback((target: string, draft: ComposerDraft) => {
    update(target, () => draft)
  }, [update])
  const clear = useCallback(() => {
    setDrafts(current => {
      const { [key]: _sent, ...others } = current
      return others
    })
  }, [key])

  return { ...(drafts[key] ?? EMPTY), setText, insert, addAttachments, removeAttachment, replace, clear }
}
