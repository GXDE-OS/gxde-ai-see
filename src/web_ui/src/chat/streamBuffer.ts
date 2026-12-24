// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later

type Kind = 'delta' | 'thought'
interface Piece { kind: Kind; id: string; text: string }

const VISIBLE_MS = 50
const HIDDEN_MS = 1000

/** The host keeps the page visible while its window is hidden or minimised, and says so here. */
const away = () => document.hidden || document.documentElement.hasAttribute('data-gxde-away')

/**
 * Collects streamed text, which arrives every few characters, and hands it on
 * a few times a second: every hand-over renders the reply again. Slow renders
 * space themselves out, so that the page always keeps up.
 */
export class StreamBuffer {
  private pieces: Piece[] = []
  private timer: number | undefined
  private cost = 0
  private readonly apply: (kind: Kind, id: string, text: string) => void
  constructor(apply: (kind: Kind, id: string, text: string) => void) {
    this.apply = apply
    window.addEventListener('gxde-away', this.returned)
  }

  private returned = () => { if (!away()) this.flush() }

  push(kind: Kind, id: string, text: string) {
    const last = this.pieces.findLast(piece => piece.id === id)
    if (last?.kind === kind) last.text += text
    else this.pieces.push({ kind, id, text })
    this.timer ??= window.setTimeout(this.flush, away() ? HIDDEN_MS : Math.min(HIDDEN_MS, Math.max(VISIBLE_MS, this.cost * 3)))
  }

  /** Also called before any other event of a turn, to keep their order. */
  flush = () => {
    window.clearTimeout(this.timer)
    this.timer = undefined
    if (this.pieces.length === 0) return
    const pieces = this.pieces
    this.pieces = []
    const began = performance.now()
    for (const { kind, id, text } of pieces) this.apply(kind, id, text)
    // React has rendered by the time the next task runs.
    window.setTimeout(() => { this.cost = performance.now() - began })
  }

  dispose() {
    window.removeEventListener('gxde-away', this.returned)
    window.clearTimeout(this.timer)
    this.pieces = []
  }
}
