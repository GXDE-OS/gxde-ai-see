// SPDX-License-Identifier: GPL-3.0-or-later
import { useContext, useEffect, useRef, useState, type ReactNode } from 'react'
import { TranscriptViewportContext } from '../chat/transcriptViewport'

/** Keep a measured seat, but release expensive Markdown/KaTeX DOM off screen.
 * Expanded rows, editors, focus and text selections stay mounted until closed.
 */
export function TranscriptRow({ children, className, kind, group }: {
  children: ReactNode; className: string; kind: string; group?: string | undefined
}) {
  const viewport = useContext(TranscriptViewportContext)
  const ref = useRef<HTMLDivElement>(null)
  const [{ visible, height }, setSeat] = useState({ visible: viewport === null, height: 32 })
  useEffect(() => {
    const row = ref.current
    if (!row || !viewport) return
    return viewport.observe(row, near => {
      if (!near) {
        const selection = window.getSelection()
        // Keep interaction state and the selection/copy target intact.
        if (row.contains(document.activeElement) || row.querySelector('[aria-expanded="true"], textarea')
          || (selection && !selection.isCollapsed && selection.containsNode(row, true))) return
      }
      const measured = row.getBoundingClientRect().height
      setSeat(previous => previous.visible === near ? previous : { visible: near, height: measured })
    })
  }, [viewport])
  return <div ref={ref} className={className} data-chat-flow-kind={kind} data-chat-group-part={group}
    data-transcript-mounted={visible ? '' : undefined}
    style={visible ? undefined : { height }}>
    {visible ? children : <span aria-hidden="true" />}
  </div>
}
