import { createContext, useEffect, useState } from 'react'
import type { Bridge } from './bridge'
import { connectBridge } from './bridge'

/** For components deep in the page, such as attachments in the transcript. */
export const BridgeContext = createContext<Bridge | null>(null)

/** The native bridge once connected; null before that and outside the host. */
export function useBridge(): Bridge | null {
  const [bridge, setBridge] = useState<Bridge | null>(null)
  useEffect(() => {
    let alive = true
    void connectBridge().then((connected) => {
      if (alive) setBridge(connected)
    })
    return () => {
      alive = false
    }
  }, [])
  return bridge
}
