// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later

const MIN_CHUNK = 800

/**
 * Cut Markdown into pieces that render the same apart as together, so that a
 * growing reply only parses its last piece again. A cut depends on the text
 * before it alone: pieces never change once another one follows.
 */
export function markdownChunks(text: string): string[] {
  // References may be defined anywhere in the document.
  if (text.length < MIN_CHUNK * 2 || /^ {0,3}\[[^\]\n]+\]:/m.test(text)) return [text]
  const chunks: string[] = []
  let start = 0
  let fence = ''
  let math = false
  let blank = false
  let heading = false
  for (let at = 0; at < text.length;) {
    const newline = text.indexOf('\n', at)
    // The last line may still change its meaning.
    if (newline === -1) break
    const line = text.slice(at, newline)
    if (fence !== '') {
      const close = /^[\s>]*(`{3,}|~{3,})\s*$/.exec(line)?.[1]
      if (close !== undefined && close[0] === fence[0] && close.length >= fence.length) fence = ''
    } else if (math) {
      if (/^[\s>]*\${2,}\s*$/.test(line)) math = false
    } else {
      // An HTML block may span blank lines: leave the rest in one piece.
      if (/^ {0,3}<[!?a-z/]/i.test(line)) break
      // Headings, code, tables and paragraphs at the margin end what came before; list items may not.
      if (blank && !heading && at - start >= MIN_CHUNK && /^(#{1,6} |```|~~~|\$\$|[^\s#>*+\-_=<\d])/.test(line)) {
        chunks.push(text.slice(start, at))
        start = at
      }
      fence = /^(?:[\s>]|[-*+] |\d+[.)] )*(`{3,}(?=[^`]*$)|~{3,})/.exec(line)?.[1] ?? ''
      math = fence === '' && /^(?:[\s>]|[-*+] |\d+[.)] )*\${2,}[^$]*$/.test(line)
    }
    blank = line.trim() === ''
    // What follows a heading or a rule is spaced by it.
    if (!blank) heading = /^(#|\s*[-*_=]{3,}\s*$)/.test(line)
    at = newline + 1
  }
  chunks.push(text.slice(start))
  return chunks
}
