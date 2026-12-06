// SPDX-License-Identifier: GPL-3.0-or-later
import { createContext } from 'react'

/** One observer per transcript, including replies with thousands of tool rows. */
export class TranscriptViewport {
  private observer?: IntersectionObserver
  private callbacks = new Map<Element, (visible: boolean) => void>()
  private root: HTMLElement | null
  constructor(root: HTMLElement | null) { this.root = root }
  private visibilityChanged = () => {
    for (const [element, callback] of this.callbacks) {
      if (document.hidden) callback(false)
      else {
        this.observer?.unobserve(element)
        this.observer?.observe(element)
      }
    }
  }
  observe(element: Element, callback: (visible: boolean) => void) {
    this.observer ??= new IntersectionObserver(entries => {
      for (const entry of entries) this.callbacks.get(entry.target)?.(entry.isIntersecting && !document.hidden)
    }, { root: this.root, rootMargin: '800px 0px' })
    if (this.callbacks.size === 0) document.addEventListener('visibilitychange', this.visibilityChanged)
    this.callbacks.set(element, callback)
    this.observer.observe(element)
    return () => {
      this.observer?.unobserve(element)
      this.callbacks.delete(element)
      if (this.callbacks.size === 0) {
        this.observer?.disconnect()
        this.observer = undefined
        document.removeEventListener('visibilitychange', this.visibilityChanged)
      }
    }
  }
}

export const TranscriptViewportContext = createContext<TranscriptViewport | null>(null)

