// SPDX-License-Identifier: GPL-3.0-or-later
import { useContext, useEffect, useRef, useState, type HTMLAttributes, type ReactNode } from 'react'
import { TranscriptViewportContext } from '../chat/transcriptViewport'

/** Holds interaction state or the selection/copy target. */
function inUse(row: HTMLElement): boolean {
  const selection = window.getSelection()
  return row.contains(document.activeElement) || row.querySelector('[aria-expanded="true"], textarea') !== null
    || (selection !== null && !selection.isCollapsed && selection.containsNode(row, true))
}

/** Keep a measured seat, but release expensive Markdown/KaTeX DOM off screen.
 * Expanded rows, editors, focus and text selections stay mounted until closed.
 * Pinned rows, the end of the conversation, are always there: a window in the
 * background draws no frames, so its observer reports nothing until long after
 * the window is back.
 */
export function TranscriptRow({ children, pinned = false, height: estimate = 32, onHeight, ...rest }: {
  children: ReactNode; pinned?: boolean; height?: number; onHeight?: (height: number) => void
} & HTMLAttributes<HTMLDivElement>) {
  const viewport = useContext(TranscriptViewportContext)
  const ref = useRef<HTMLDivElement>(null)
  const [{ visible, height }, setSeat] = useState({ visible: viewport === null || pinned, height: estimate })
  const near = useRef(false)
  const report = useRef(onHeight)
  useEffect(() => { report.current = onHeight })
  const shown = visible || pinned
  useEffect(() => {
    const row = ref.current
    if (!row || !viewport) return
    return viewport.observe(row, now => {
      near.current = now
      if (!now && inUse(row)) return
      const measured = row.getBoundingClientRect().height
      if (!now) report.current?.(measured)
      setSeat(previous => previous.visible === now ? previous : { visible: now, height: measured })
    })
  }, [viewport])
  useEffect(() => {
    const row = ref.current
    if (!pinned || !row || !viewport) return
    // The end has moved on: keep the seat, and the row if it is in view.
    return () => { setSeat({ visible: near.current || inUse(row), height: row.getBoundingClientRect().height }) }
  }, [pinned, viewport])
  return <div ref={ref} {...rest}
    data-transcript-mounted={shown ? '' : undefined}
    style={shown ? undefined : { height }}>
    {shown ? children : <span aria-hidden="true" />}
  </div>
}
