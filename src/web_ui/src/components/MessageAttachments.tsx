import { useCallback, useContext, useEffect, useLayoutEffect, useRef, useState } from 'react'
import clsx from 'clsx'
import fileIcon from '../assets/icons/file_read.svg'
import { fileSize } from '../chat/attachments'
import { tr } from '../chat/i18n'
import type { Attachment, Bridge } from '../ipc/bridge'
import { BridgeContext } from '../ipc/useBridge'
import { ImageLightbox } from '../vendor/dsh/primitives/ImageLightbox.tsx'
import { MaskIcon } from './MaskIcon'
import css from './MessageAttachments.module.css'

interface Preview {
  /** Data URL; empty for anything but a readable image. */
  image: string
  size: number
}

/* Rows unmount while scrolled away; keep the latest previews so they come back at once. */
const CACHED = 48
const cache = new Map<string, Preview>()

async function loadPreview(bridge: Bridge, path: string): Promise<Preview> {
  // Twice the displayed size, for high-density screens.
  const [image, size] = await Promise.all([bridge.attachmentImage(path, 640, 360), bridge.attachmentSize(path)])
  const preview = { image, size }
  cache.delete(path)
  cache.set(path, preview)
  if (cache.size > CACHED) cache.delete(cache.keys().next().value!)
  return preview
}

const reducedMotion = () => matchMedia('(prefers-reduced-motion: reduce)').matches

/** Grow the open lightbox out of its thumbnail, or shrink it back into it. */
async function zoom(thumbnail: HTMLElement, closing: boolean): Promise<void> {
  const dialog = [...document.querySelectorAll<HTMLElement>('body > [role="dialog"]')].at(-1)
  const image = dialog?.querySelector('img')
  if (!dialog || !image || reducedMotion()) return
  if (!closing) {
    // Without its pixels the image has no size to grow to yet.
    dialog.style.visibility = 'hidden'
    await image.decode().catch(() => {})
    dialog.style.visibility = ''
  }
  const from = thumbnail.getBoundingClientRect()
  const to = image.getBoundingClientRect()
  if (to.width === 0 || to.height === 0) return
  const x = from.left + from.width / 2 - to.left - to.width / 2
  const y = from.top + from.height / 2 - to.top - to.height / 2
  const timing: KeyframeAnimationOptions = {
    duration: closing ? 180 : 260, easing: 'cubic-bezier(0.22, 1, 0.36, 1)', direction: closing ? 'reverse' : 'normal', fill: 'both',
  }
  const small = { transform: `translate(${x}px, ${y}px) scale(${Math.min(from.width / to.width, from.height / to.height)})` }
  const animations = [image.animate([small, { transform: 'none' }], timing)]
  for (const other of image.parentElement!.children) {
    if (other !== image) animations.push(other.animate([{ opacity: 0 }, { opacity: 1 }], timing))
  }
  await Promise.all(animations.map(animation => animation.finished)).catch(() => {})
  // A held transform would keep the image on its own layer; closing removes it anyway.
  if (!closing) for (const animation of animations) animation.cancel()
}

function AttachmentView({ item }: { item: Attachment }) {
  const bridge = useContext(BridgeContext)
  const [preview, setPreview] = useState(() => cache.get(item.path))
  // Only what appears for the first time moves; rows scrolled back into view do not.
  const [fresh] = useState(preview === undefined)
  const [opened, setOpened] = useState('')
  const thumbnail = useRef<HTMLButtonElement>(null)
  const closing = useRef(false)
  useLayoutEffect(() => {
    if (opened === '' || thumbnail.current === null) return
    closing.current = false
    void zoom(thumbnail.current, false)
  }, [opened])
  const close = useCallback(() => {
    if (closing.current) return
    closing.current = true
    const done = () => { setOpened('') }
    if (thumbnail.current === null) done()
    else void zoom(thumbnail.current, true).then(done, done)
  }, [])
  useEffect(() => {
    if (bridge === null || preview !== undefined) return
    let alive = true
    void loadPreview(bridge, item.path).then((loaded) => {
      if (alive) setPreview(loaded)
    })
    return () => {
      alive = false
    }
  }, [bridge, item.path, preview])

  if (preview === undefined && item.image) return <div className={css.loading} aria-hidden />
  if (preview !== undefined && preview.image !== '') {
    return (
      <>
        <button ref={thumbnail} type="button" className={clsx(css.image, fresh && css.enter)} title={item.path} aria-label={`${tr("图片")} ${item.name}`} onClick={() => {
          void bridge?.attachmentImage(item.path, 2560, 1600).then(image => { setOpened(image || preview.image) })
        }}>
          <img src={preview.image} alt="" />
        </button>
        {opened !== '' && <ImageLightbox src={opened} alt={item.name} labels={{ dialog: tr("图片"), close: tr("关闭") }} onClose={close} />}
      </>
    )
  }
  return (
    <div className={clsx(css.file, fresh && css.enter)} title={item.path}>
      <span className={css.glyph}><MaskIcon src={fileIcon} size={24} /></span>
      <span className={css.details}>
        <span className={css.name}>{item.name}</span>
        <span className={css.size}>{fileSize(preview?.size) || tr("文件")}</span>
      </span>
    </div>
  )
}

/** What a sent message carries: images as thumbnails that open, other files as cards. */
export function MessageAttachments({ items }: { items: Attachment[] }) {
  return (
    <div className={css.root} data-message-attachments>
      {items.map(item => <AttachmentView key={item.path} item={item} />)}
    </div>
  )
}
