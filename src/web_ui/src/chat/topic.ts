import type { ChatMessage, ReplyPart } from '../ipc/bridge'

export interface Topic {
  title: string
  summary: string
}

/**
 * AI Core's update_topic calls: the model naming what it is working on. They
 * arrive as ordinary tool calls, told apart by their (untranslated) title.
 */
export function partTopic(part: ReplyPart): Topic | undefined {
  if (part.type !== 'tool' || part.kind !== 'think' || part.status === 'failed') return undefined
  const title = /^Update topic to: "(.+)"$/s.exec(part.title)?.[1]?.replace(/\s+/g, ' ').trim()
  if (!title) return undefined
  const output = part.output?.find(block => block.type === 'text')?.text ?? ''
  const summary = /\*\*Summary:\*\*\s*(.+?)\s*(?:\n\s*> \[!STRATEGY\]|$)/s.exec(output)?.[1] ?? ''
  return { title, summary }
}

/* Messages never change in place, so finished ones are read once. */
const cache = new WeakMap<ChatMessage, { topic: Topic | undefined }>()

export function messageTopic(message: ChatMessage): Topic | undefined {
  let entry = cache.get(message)
  if (entry === undefined) {
    let topic: Topic | undefined
    for (let at = (message.parts?.length ?? 0) - 1; at >= 0 && topic === undefined; at--) topic = partTopic(message.parts![at]!)
    entry = { topic }
    cache.set(message, entry)
  }
  return entry.topic
}

/** What the conversation was last about. */
export function conversationTopic(messages: ChatMessage[]): Topic | undefined {
  for (let at = messages.length - 1; at >= 0; at--) {
    const topic = messageTopic(messages[at]!)
    if (topic !== undefined) return topic
  }
  return undefined
}
