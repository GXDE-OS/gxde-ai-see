/*
 * Message Markdown after LibreChat's Markdown, MarkdownComponents and
 * CodeBlock (MIT, Copyright (c) 2026 LibreChat).
 */
import { isValidElement, memo, useCallback, useContext, useEffect, useMemo, useRef, useState } from 'react'
import type { ReactElement, ReactNode } from 'react'
import clsx from 'clsx'
import ReactMarkdown from 'react-markdown'
import type { Components, Options } from 'react-markdown'
import rehypeHighlight from 'rehype-highlight'
import rehypeKatex from 'rehype-katex'
import remarkGfm from 'remark-gfm'
import remarkMath from 'remark-math'
import 'katex/dist/katex.min.css'
import copyIcon from '../assets/icons/copy.svg'
import unwrapIcon from '../assets/icons/unwrap.svg'
import wrapIcon from '../assets/icons/wrap.svg'
import { markdownChunks } from '../chat/markdownChunks'
import { t } from '../chat/strings'
import { writeClipboard } from '../vendor/dsh/primitives/clipboard.ts'
import { IconCheckOutlineRegular } from '../vendor/dsh/primitives/icons/index.tsx'
import { TranscriptViewportContext } from '../chat/transcriptViewport'
import { MaskIcon } from './MaskIcon'
import { TranscriptRow } from './TranscriptViewport'
import css from './Markdown.module.css'

const REMARK: Options['remarkPlugins'] = [remarkGfm, remarkMath]
const REHYPE: Options['rehypePlugins'] = [rehypeKatex, [rehypeHighlight, { detect: false }]]

function CodeBlock({ lang, children }: { lang: string; children: ReactNode }) {
  const code = useRef<HTMLElement>(null)
  const [copied, setCopied] = useState(false)
  const [wrapped, setWrapped] = useState(false)
  const timer = useRef<number | undefined>(undefined)
  useEffect(() => () => {
    window.clearTimeout(timer.current)
  }, [])
  const copy = useCallback(() => {
    void writeClipboard(code.current?.textContent ?? '').then((ok) => {
      if (!ok) return
      setCopied(true)
      window.clearTimeout(timer.current)
      timer.current = window.setTimeout(() => {
        setCopied(false)
      }, 1000)
    })
  }, [])
  return (
    <div className={css.codeBlock} data-md-code-block="" data-md-lang={lang}>
      <div className={css.codeBar} data-md-skip="">
        <span className={css.codeLang}>{lang}</span>
        <span className={css.codeTools}>
          <button
            type="button"
            className={css.codeButton}
            aria-label={wrapped ? t.unwrap : t.wrap}
            aria-pressed={wrapped}
            onClick={() => {
              setWrapped(on => !on)
            }}
          >
            <MaskIcon src={wrapped ? unwrapIcon : wrapIcon} size={14} />
          </button>
          <button type="button" className={css.codeButton} aria-label={copied ? t.copied : t.copy} onClick={copy}>
            {copied ? <IconCheckOutlineRegular size={14} /> : <MaskIcon src={copyIcon} size={14} />}
          </button>
        </span>
      </div>
      <div className={css.codeBody} data-wrapped={wrapped || undefined} dir="ltr">
        <code ref={code} className={clsx('hljs', `language-${lang}`)}>{children}</code>
      </div>
    </div>
  )
}

type CodeElement = ReactElement<{ className?: string; children?: ReactNode }>

const COMPONENTS: Components = {
  pre({ children }) {
    if (!isValidElement(children)) return <pre>{children}</pre>
    const { className, children: code } = (children as CodeElement).props
    const lang = /language-([\w+#-]+)/.exec(className ?? '')?.[1] ?? 'text'
    return <CodeBlock lang={lang}>{code}</CodeBlock>
  },
  a({ href, children }) {
    return <a href={href} target="_blank" rel="noreferrer">{children}</a>
  },
  p({ children }) {
    return <p dir="auto" className={css.paragraph}>{children}</p>
  },
  table({ children }) {
    return (
      <div className={css.tableWrapper}>
        <table>{children}</table>
      </div>
    )
  },
}

/** A piece that is done is not parsed again while the reply grows. */
const Chunk = memo(function Chunk({ text }: { text: string }) {
  return <ReactMarkdown remarkPlugins={REMARK} rehypePlugins={REHYPE} components={COMPONENTS}>{text}</ReactMarkdown>
})

/** Near enough to keep the scroll bar steady until the piece has been seen. */
const estimate = (chunk: string) => chunk.split('\n').length * 24

export const Markdown = memo(function Markdown({ text, compact = false, pinned = false }: { text: string; compact?: boolean; pinned?: boolean }) {
  const chunks = useMemo(() => markdownChunks(text), [text])
  const viewport = useContext(TranscriptViewportContext)
  return (
    <div className={clsx(css.root, compact && css.compact)}>
      {chunks.length === 1 ? <Chunk text={text} /> : chunks.map((chunk, at) => (
        <TranscriptRow key={at} className={css.chunk} pinned={pinned && chunks.length - at <= 3} height={viewport?.heights.get(chunk) ?? estimate(chunk)}
          onHeight={(height) => { if (at < chunks.length - 1) viewport?.heights.set(chunk, height) }}>
          <Chunk text={chunk} />
        </TranscriptRow>
      ))}
    </div>
  )
})
