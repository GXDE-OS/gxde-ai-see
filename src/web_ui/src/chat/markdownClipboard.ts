/*
 * Selection -> Markdown serialization for the chat transcript.
 *
 * Copying a rendered reply used to hand the host's HTML flavor to the
 * clipboard, so pasting outside the app produced markup such as
 * `<h2 style="--dsw-elevation-stroke: ...">`. The copy handler in ChatView
 * replaces that flavor with Markdown rebuilt from the selected DOM.
 */

/** Elements that start a new Markdown block when they appear in a selection. */
const BLOCK_TAGS = new Set([
  'ADDRESS', 'ARTICLE', 'ASIDE', 'BLOCKQUOTE', 'DD', 'DETAILS', 'DIV', 'DL', 'DT',
  'FIELDSET', 'FIGCAPTION', 'FIGURE', 'FOOTER', 'FORM', 'H1', 'H2', 'H3', 'H4', 'H5',
  'H6', 'HEADER', 'HR', 'LI', 'MAIN', 'NAV', 'OL', 'P', 'PRE', 'SECTION', 'SUMMARY',
  'TABLE', 'UL',
])

/** Interactive chrome inside a message; never part of the copied text. */
const SKIP_TAGS = new Set(['AUDIO', 'BUTTON', 'CANVAS', 'NOSCRIPT', 'SCRIPT', 'SELECT', 'STYLE', 'SVG', 'TEXTAREA', 'VIDEO'])

const HEADING_LEVEL: Record<string, number> = { H1: 1, H2: 2, H3: 3, H4: 4, H5: 5, H6: 6 }

function isElement(node: Node): node is Element {
  return node.nodeType === Node.ELEMENT_NODE
}

function hasClass(el: Element, name: string): boolean {
  return el.classList.contains(name)
}

function children(parent: Node): Node[] {
  return Array.from(parent.childNodes)
}

function isBlock(node: Node): boolean {
  if (!isElement(node)) return false
  return node.hasAttribute('data-md-code-block') || hasClass(node, 'katex-display') || BLOCK_TAGS.has(node.tagName)
}

/** Longest run of `char` in `text`, used to pick a fence that cannot collide. */
function longestRun(text: string, char: string): number {
  let longest = 0
  let current = 0
  for (const letter of text) {
    current = letter === char ? current + 1 : 0
    longest = Math.max(longest, current)
  }
  return longest
}

/** Wrap inline content in emphasis markers, keeping surrounding whitespace outside. */
function wrap(marker: string, text: string): string {
  const match = /^(\s*)([\s\S]*?)(\s*)$/.exec(text)
  if (match === null || match[2] === '') return text
  return `${match[1]}${marker}${match[2]}${marker}${match[3]}`
}

function inlineCode(text: string): string {
  const fence = '`'.repeat(longestRun(text, '`') + 1)
  const pad = text.startsWith('`') || text.endsWith('`') ? ' ' : ''
  return `${fence}${pad}${text}${pad}${fence}`
}

function fencedCode(lang: string, code: string): string {
  const fence = '`'.repeat(Math.max(3, longestRun(code, '`') + 1))
  const body = code.replace(/\n$/, '')
  return `${fence}${lang === 'text' ? '' : lang}\n${body}\n${fence}`
}

/** KaTeX renders both MathML and a styled HTML copy; keep only the TeX source. */
function math(el: Element): string {
  const tex = el.querySelector('annotation[encoding="application/x-tex"]')?.textContent?.trim()
  if (tex === undefined || tex === '') return inlineChildren(el)
  const display = hasClass(el, 'katex-display') || el.closest('.katex-display') !== null
  return display ? `$$\n${tex}\n$$` : `$${tex}$`
}

function link(el: Element): string {
  const href = el.getAttribute('href') ?? ''
  const text = inlineChildren(el)
  if (href === '' || href === text) return text
  return `[${text}](${href})`
}

function image(el: Element): string {
  const src = el.getAttribute('src') ?? ''
  if (src === '') return ''
  return `![${el.getAttribute('alt') ?? ''}](${src})`
}

function checkbox(el: Element): string {
  if (el.getAttribute('type') !== 'checkbox') return ''
  return el.hasAttribute('checked') ? '[x] ' : '[ ] '
}

function inlineChildren(el: Element): string {
  return children(el).map(inline).join('')
}

function inline(node: Node): string {
  if (node.nodeType === Node.TEXT_NODE) return node.textContent ?? ''
  if (!isElement(node)) return ''
  const el = node
  const tag = el.tagName
  if (SKIP_TAGS.has(tag)) return ''
  if (hasClass(el, 'katex')) return math(el)
  // The styled twin of MathML would duplicate every formula.
  if (hasClass(el, 'katex-html')) return ''
  if (el.hasAttribute('data-md-skip')) return ''
  switch (tag) {
    case 'BR':
      return '\n'
    case 'HR':
      return '\n\n---\n\n'
    case 'STRONG':
    case 'B':
      return wrap('**', inlineChildren(el))
    case 'EM':
    case 'I':
      return wrap('*', inlineChildren(el))
    case 'DEL':
    case 'S':
      return wrap('~~', inlineChildren(el))
    case 'CODE':
      return inlineCode(el.textContent ?? '')
    case 'A':
      return link(el)
    case 'IMG':
      return image(el)
    case 'INPUT':
      return checkbox(el)
    default:
      return inlineChildren(el)
  }
}

function quote(text: string): string {
  return text.split('\n').map(line => (line === '' ? '>' : `> ${line}`)).join('\n')
}

function table(el: Element): string {
  const rows = Array.from(el.querySelectorAll('tr')).map(row =>
    Array.from(row.children).map(cell => inlineChildren(cell)
      .replace(/\s*\n\s*/g, ' ')
      .replace(/\|/g, '\\|')
      .trim()))
  const header = rows[0]
  if (header === undefined) return ''
  const width = Math.max(...rows.map(row => row.length))
  const pad = (row: string[]): string[] => [...row, ...Array<string>(width - row.length).fill('')]
  const lines = [pad(header), Array<string>(width).fill('---'), ...rows.slice(1).map(pad)]
  return lines.map(row => `| ${row.join(' | ')} |`).join('\n')
}

function list(el: Element, ordered: boolean): string {
  const items = Array.from(el.children).filter(child => child.tagName === 'LI')
  const parsed = ordered ? Number.parseInt(el.getAttribute('start') ?? '1', 10) : 1
  const start = Number.isNaN(parsed) ? 1 : parsed
  return items.map((item, index) => {
    const marker = ordered ? `${start + index}. ` : '- '
    const body = blocks(item).replace(/^\[([ x])\]\s*/, '[$1] ')
    const indent = ' '.repeat(marker.length)
    const lines = body.split('\n').map((line, at) => (at === 0 || line === '' ? line : indent + line))
    return `${marker}${lines.join('\n')}`
  }).join('\n')
}

function block(el: Element): string {
  if (el.hasAttribute('data-md-code-block')) {
    return fencedCode(el.getAttribute('data-md-lang') ?? 'text', el.querySelector('code')?.textContent ?? '')
  }
  if (hasClass(el, 'katex-display')) return math(el)
  const level = HEADING_LEVEL[el.tagName]
  if (level !== undefined) return `${'#'.repeat(level)} ${inlineChildren(el).trim()}`
  switch (el.tagName) {
    case 'P':
      return inlineChildren(el)
    case 'HR':
      return '---'
    case 'PRE':
      return fencedCode('text', el.textContent ?? '')
    case 'UL':
      return list(el, false)
    case 'OL':
      return list(el, true)
    case 'LI':
      return `- ${blocks(el)}`
    case 'BLOCKQUOTE':
      return quote(blocks(el))
    case 'TABLE':
      return table(el)
    default:
      return blocks(el)
  }
}

/**
 * Serialize a container's children as Markdown blocks, grouping stray inline
 * runs (a selection can start mid-paragraph) into paragraphs.
 */
function blocks(parent: Node): string {
  const out: string[] = []
  let run = ''
  const flush = (): void => {
    const text = run.replace(/[ \t]+$/gm, '').trim()
    if (text !== '') out.push(text)
    run = ''
  }
  for (const child of children(parent)) {
    if (isBlock(child)) {
      flush()
      const text = block(child as Element).trim()
      if (text !== '') out.push(text)
    } else {
      run += inline(child)
    }
  }
  flush()
  return out.join('\n\n')
}

/**
 * Rebuild the user's current selection inside `scope` as Markdown.
 * @returns null when nothing is selected, the selection is elsewhere, or it
 *          carries no text (for example a selection over an image only).
 */
export function markdownFromSelection(scope: Element): string | null {
  const selection = window.getSelection()
  if (selection === null || selection.rangeCount === 0 || selection.isCollapsed) return null
  const range = selection.getRangeAt(0)
  if (!range.intersectsNode(scope)) return null
  const holder = document.createElement('div')
  holder.appendChild(range.cloneContents())
  const markdown = blocks(holder).trim()
  return markdown === '' ? null : markdown
}

/**
 * Replace the clipboard flavor of a `copy` event with Markdown.
 * @returns true when the event was taken over, so callers can skip their own
 *          fallback. Leaves untouched selections to the host's default copy.
 */
export function copySelectionAsMarkdown(event: ClipboardEvent, scope: Element): boolean {
  const data = event.clipboardData
  if (data === null) return false
  const markdown = markdownFromSelection(scope)
  if (markdown === null) return false
  try {
    data.setData('text/plain', markdown)
  } catch {
    // A host that rejects custom data keeps its default copy.
    return false
  }
  event.preventDefault()
  return true
}
