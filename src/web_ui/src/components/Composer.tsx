import { tr } from '../chat/i18n'
/*
 * Markup follows DeepSeek Harness ui-conversation InputBar and HeroShell
 * (MIT, see src/vendor/dsh/README.md). The Lexical editor is a textarea here.
 */
import { Component, createRef, useEffect, useRef } from 'react'
import type { KeyboardEvent, MouseEvent, ReactNode } from 'react'
import clsx from 'clsx'
import appIcon from '../assets/app-icon.png'
import fileIcon from '../assets/icons/file_read.svg'
import sendIcon from '../assets/icons/send.svg'
import { pastedImages } from '../chat/drop'
import { t } from '../chat/strings'
import ib from '../vendor/dsh/conversation/InputBar.module.css'
import hs from '../vendor/dsh/conversation/HeroShell.module.css'
import local from './Composer.module.css'
import { MaskIcon } from './MaskIcon'

const STOP_GLYPH = (
  <svg viewBox="0 0 16 16" width="16" height="16" aria-hidden>
    <rect x="3" y="3" width="10" height="10" rx="3" fill="currentColor" />
  </svg>
)

/* The attach control (figma + on the composer's action row). */
const ADD_GLYPH = (
  <svg viewBox="0 0 16 16" width="14" height="14" aria-hidden>
    <path d="M8 3.2v9.6M3.2 8h9.6" fill="none" stroke="currentColor" strokeWidth="1.6" strokeLinecap="round" />
  </svg>
)

const keepFocus = (event: MouseEvent) => {
  event.preventDefault()
}

export interface ComposerAttachment {
  path: string
  name: string
  /** 图片附件的 data URL 缩略图，非图片为空。 */
  size?: number
  thumbnail?: string
}

function fileSize(size: number | undefined): string {
  if (size === undefined || !Number.isFinite(size) || size < 0) return ''
  const unit = Math.min(3, Math.floor(Math.log(Math.max(1, size)) / Math.log(1024)))
  return `${(size / 1024 ** unit).toLocaleString(undefined, { maximumFractionDigits: 2 })} ${['B', 'KiB', 'MiB', 'GiB'][unit]}`
}

export interface ComposerProps {
  variant: 'hero' | 'composer'
  text: string
  onTextChange: (text: string) => void
  running?: boolean
  onSend?: ((text: string) => void) | undefined
  onStop?: () => void
  /** 待发送附件：显示在输入框上方，和 DSH 一样先预览再发。 */
  attachments?: ComposerAttachment[]
  onRemoveAttachment?: (path: string) => void
  /** Pickers on the left of the action row. */
  tools?: ReactNode
  /** Pick local files for the message (the + button). */
  onAttach?: (() => void) | undefined
  /** Images pasted into the input. */
  onPasteImages?: ((images: File[]) => void) | undefined
  /** One line under the card. */
  notice?: string | undefined
  /** Bumped to focus the input with the caret at the end. */
  focusRequest?: number
  /** Enter 发送（Shift+Enter 换行）；关闭后为 Ctrl+Enter 发送。 */
  sendOnEnter?: boolean
}

// Measure before React moves the same input between the welcome page and the footer.
class ComposerFrame extends Component<{ variant: ComposerProps['variant']; attachmentPaths: string; children: ReactNode }> {
  private element = createRef<HTMLDivElement>()
  private motion?: Animation

  getSnapshotBeforeUpdate(previous: Readonly<typeof this.props>) {
    if ((previous.variant !== this.props.variant || previous.attachmentPaths !== this.props.attachmentPaths) && !matchMedia('(prefers-reduced-motion: reduce)').matches) {
      return this.element.current?.getBoundingClientRect()
    }
    return null
  }

  componentDidUpdate(_previous: unknown, _state: unknown, from: DOMRect | null | undefined) {
    const element = this.element.current
    if (from == null || !element) return
    this.motion?.cancel()
    const target = element.getBoundingClientRect()
    const offset = from.top - target.top
    this.motion = element.animate(
      [{ height: `${from.height}px`, transform: `translateY(${offset}px)` }, { height: `${target.height}px`, transform: 'translateY(0)' }],
      { duration: 280, easing: 'cubic-bezier(0.22, 1, 0.36, 1)' },
    )
  }

  componentWillUnmount() { this.motion?.cancel() }

  render() {
    return <div ref={this.element} className={clsx(ib.root, this.props.variant === 'hero' && ib.hero)}>{this.props.children}</div>
  }
}

export function Composer({ variant, text, onTextChange, running = false, onSend, onStop, attachments = [], onRemoveAttachment, tools, onAttach, onPasteImages, notice, focusRequest = 0, sendOnEnter = true }: ComposerProps) {
  const textarea = useRef<HTMLTextAreaElement>(null)
  useEffect(() => {
    const input = textarea.current
    if (focusRequest === 0 || input === null) return
    input.focus()
    input.setSelectionRange(input.value.length, input.value.length)
  }, [focusRequest])

  const empty = text.trim() === ''
  const canSend = !empty || attachments.length > 0
  const submit = () => {
    if (running || !canSend || onSend === undefined) return
    onSend(text)
    onTextChange('')
  }
  const onKeyDown = (event: KeyboardEvent<HTMLTextAreaElement>) => {
    if (event.key !== 'Enter' || event.nativeEvent.isComposing) return
    if (!event.ctrlKey && !(sendOnEnter && !event.shiftKey)) return
    event.preventDefault()
    submit()
  }
  const placeholder = sendOnEnter
    ? (variant === 'hero' ? t.placeholderHeroEnter : t.placeholderEnter)
    : (variant === 'hero' ? t.placeholderHero : t.placeholder)

  return (
    <ComposerFrame variant={variant} attachmentPaths={JSON.stringify(attachments.map(item => item.path))}>
      <div
        className={clsx(ib.card, local.card)}
        data-composer-card
        onMouseDown={(event) => {
          if (event.target !== textarea.current && (event.target as Element).closest('button') === null) {
            event.preventDefault()
            textarea.current?.focus()
          }
        }}
      >
        {attachments.length > 0 && (
          <div className={local.attachments} data-composer-attachments>
            {attachments.map(item => (
              <div key={item.path} className={local.chip} title={item.path} data-attachment-card>
                {item.thumbnail !== undefined && item.thumbnail !== ''
                  ? <img className={local.chipThumb} src={item.thumbnail} alt="" />
                  : <span className={local.chipGlyph}><MaskIcon src={fileIcon} size={24} /></span>}
                <span className={local.chipDetails}><span className={local.chipName}>{item.name}</span><span className={local.chipSize}>{fileSize(item.size) || tr("文件")}</span></span>
                {onRemoveAttachment !== undefined && (
                  <button
                    type="button"
                    className={local.chipRemove}
                    aria-label={`${t.removeAttachment} ${item.name}`}
                    onMouseDown={keepFocus}
                    onClick={event => {
                      const card = event.currentTarget.closest<HTMLElement>('[data-attachment-card]')
                      if (!card || window.matchMedia('(prefers-reduced-motion: reduce)').matches) {
                        onRemoveAttachment(item.path)
                        return
                      }
                      event.currentTarget.disabled = true
                      const animation = card.animate(
                        [{ opacity: 1, transform: 'scale(1)' }, { opacity: 0, transform: 'scale(0.94)' }],
                        { duration: 140, easing: 'ease-out', fill: 'forwards' },
                      )
                      void animation.finished.then(() => {
                        if (card.isConnected) onRemoveAttachment(item.path)
                      }, () => {})
                    }}
                  >
                    ×
                  </button>
                )}
              </div>
            ))}
          </div>
        )}
        <div className={ib.scroll}>
          <div className={ib.grow}>
            <textarea
              ref={textarea}
              className={clsx(ib.input, local.textarea)}
              rows={1}
              autoFocus
              value={text}
              aria-label={placeholder}
              onChange={(event) => {
                onTextChange(event.target.value)
              }}
              onKeyDown={onKeyDown}
              onPaste={(event) => {
                const images = pastedImages(event.clipboardData)
                if (onPasteImages === undefined || images.length === 0) return
                event.preventDefault()
                onPasteImages(images)
              }}
            />
            {text === '' && <div aria-hidden className={ib.placeholder}>{placeholder}</div>}
          </div>
        </div>
        <div className={clsx(ib.row, local.toolbar)}>
          <div className={clsx(ib.tools, local.tools)}>
            {onAttach !== undefined && (
              <button
                type="button"
                className={ib.add}
                aria-label={t.attach}
                title={t.attachHint}
                onMouseDown={keepFocus}
                onClick={onAttach}
              >
                {ADD_GLYPH}
              </button>
            )}
            {tools}
          </div>
          <div className={ib.trailing}>
            {running
              ? (
                  <button type="button" className={clsx(ib.primary, local.send)} aria-label={t.stop} onMouseDown={keepFocus} onClick={onStop}>
                    {STOP_GLYPH}
                  </button>
                )
              : (
                  <button
                    type="button"
                    className={clsx(ib.primary, local.send)}
                    aria-label={t.send}
                    disabled={!canSend || onSend === undefined}
                    onMouseDown={keepFocus}
                    onClick={submit}
                  >
                    <MaskIcon src={sendIcon} size={18} />
                  </button>
                )}
          </div>
        </div>
      </div>
      <div className={ib.dock} data-composer-dock>
        {notice !== undefined && <span className={local.notice}>{notice}</span>}
      </div>
    </ComposerFrame>
  )
}

export function HeroShell() {
  return (
    <div className={hs.root}>
      <div className={hs.stack}>
        <div className={hs.headline}>
          <span className={hs.fishHitbox}>
            <img className={clsx(hs.fish, local.heroIcon)} src={appIcon} alt="" />
          </span>
          <span className={hs.titleGroup}>
            <span>{t.heroHeadline}</span>
          </span>
        </div>
        <div className={hs.body} />
      </div>
    </div>
  )
}
