// SPDX-License-Identifier: GPL-3.0-or-later
import { createContext } from 'react'

/** One observer per transcript, including replies with thousands of tool rows. */
export class TranscriptViewport {
  /** Of pieces of long replies, for when the whole reply comes back. */
  readonly heights = new Map<string, number>()
  private observer?: IntersectionObserver
  private callbacks = new Map<Element, (visible: boolean) => void>()
  private root: HTMLElement | null
  constructor(root: HTMLElement | null) { this.root = root }
  observe(element: Element, callback: (visible: boolean) => void) {
    this.observer ??= new IntersectionObserver(entries => {
      for (const entry of entries) this.callbacks.get(entry.target)?.(entry.isIntersecting)
    }, { root: this.root, rootMargin: '800px 0px' })
    this.callbacks.set(element, callback)
    this.observer.observe(element)
    return () => {
      this.observer?.unobserve(element)
      this.callbacks.delete(element)
      if (this.callbacks.size === 0) {
        this.observer?.disconnect()
        this.observer = undefined
      }
    }
  }
}

export const TranscriptViewportContext = createContext<TranscriptViewport | null>(null)

