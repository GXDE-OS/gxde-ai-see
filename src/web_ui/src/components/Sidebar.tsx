/*
 * Markup follows DeepSeek Harness ui-sidebar SidebarRoot and ui-workspace
 * session rows and rename dialog (MIT, see src/vendor/dsh/README.md).
 */
import { useEffect, useRef, useState } from 'react'
import clsx from 'clsx'
import codeIcon from '../assets/icons/code_harness.svg'
import newDialogueIcon from '../assets/icons/new_dialogue.svg'
import settingsIcon from '../assets/icons/settings.svg'
import type { Workspace } from '../chat/useChat'
import { t } from '../chat/strings'
import type { Conversation } from '../ipc/bridge'
import { Button } from '../vendor/dsh/primitives/Button.tsx'
import { HoverCard } from '../vendor/dsh/primitives/HoverCard.tsx'
import { HoverCardGroup } from '../vendor/dsh/primitives/HoverCardGroup.tsx'
import {
  IconEditOutlineRegular, IconEllipsisOutlineRegular, IconQueueOutlineRegular, IconTrashOutlineRegular,
} from '../vendor/dsh/primitives/icons/index.tsx'
import { Menu, MenuItemButton } from '../vendor/dsh/primitives/Menu.tsx'
import { Modal } from '../vendor/dsh/primitives/Modal.tsx'
import { StateDot } from '../vendor/dsh/primitives/StateDot.tsx'
import footer from '../vendor/dsh/settings/AccountMenu.module.css'
import sb from '../vendor/dsh/sidebar/SidebarRoot.module.css'
import wb from '../vendor/dsh/workspace/WorkspaceBrowser.module.css'
import rows from '../vendor/dsh/workspace/Rows.module.css'
import { MaskIcon } from './MaskIcon'
import local from './Sidebar.module.css'

function timeLabel(updatedAt: number, now: number): string {
  const minutes = Math.floor((now - updatedAt) / 60_000)
  if (minutes < 1) return t.timeNow
  if (minutes < 60) return t.minutes(minutes)
  const hours = Math.floor(minutes / 60)
  if (hours < 24) return t.hours(hours)
  const days = Math.floor(hours / 24)
  if (days < 30) return t.days(days)
  if (days < 365) return t.months(Math.floor(days / 30))
  return t.years(Math.floor(days / 365))
}

function useNow(intervalMs: number): number {
  const [now, setNow] = useState(Date.now)
  useEffect(() => {
    const timer = setInterval(() => {
      setNow(Date.now())
    }, intervalMs)
    return () => {
      clearInterval(timer)
    }
  }, [intervalMs])
  return now
}

function preview(conversation: Conversation): string {
  const last = conversation.messages.findLast(message => message.content.trim() !== '')
  return last === undefined ? '' : last.content.replace(/\s+/g, ' ').trim().slice(0, 120)
}

type Modifiers = Pick<MouseEvent, 'ctrlKey' | 'metaKey' | 'shiftKey'>

interface SessionRowProps {
  session: Conversation
  now: number
  selected: boolean
  state: 'ongoing' | 'warning' | null
  deleteCount: number
  onClick: (modifiers: Modifiers) => void
  onRename: () => void
  onDelete: () => void
}

function SessionRow({ session, now, selected, state, deleteCount, onClick, onRename, onDelete }: SessionRowProps) {
  const [menuOpen, setMenuOpen] = useState(false)
  const title = session.title || t.untitled
  const text = preview(session)
  const span = timeLabel(session.updatedAt, now)
  const row = (
    <div
      className={clsx(rows.sessionRow, local.row, selected && [rows.selected, local.selected], menuOpen && rows.menuOpen)}
      role="treeitem"
      aria-selected={selected}
      tabIndex={0}
      data-session-id={session.id}
      onMouseDown={(event) => {
        if (event.shiftKey || event.ctrlKey) event.preventDefault()
      }}

      onClick={onClick}
      onContextMenu={(event) => {
        event.preventDefault()
        setMenuOpen(true)
      }}

      onKeyDown={(event) => {
        if (event.target !== event.currentTarget) return
        if (event.key === 'Enter') onClick(event)
        else if (event.key === 'Delete') onDelete()
        else if (event.key === 'F2') onRename()
      }}
    >
      <span className={rows.slot}>{state !== null && <StateDot state={state} />}</span>
      <span
        className={clsx(rows.title, local.rowTitle)}
        onDoubleClick={(event) => {
          event.stopPropagation()
          onRename()
        }}
      >
        {title}
      </span>
      <span className={clsx(rows.time, local.rowTime)}>{span}</span>
      <span
        className={rows.rowActions}
        onClick={(event) => {
          event.stopPropagation()
        }}
      >
        <Menu
          open={menuOpen}
          onClose={() => {
            setMenuOpen(false)
          }}
          portal
          closeOnPointerLeave
          anchor={(
            <button
              type="button"
              className={rows.iconButton}
              aria-label={t.sessionActions(title)}
              onClick={() => {
                setMenuOpen(open => !open)
              }}
            >
              <IconEllipsisOutlineRegular />
            </button>
          )}
        >
          {deleteCount === 1 && (
            <MenuItemButton
              icon={<IconEditOutlineRegular />}
              onSelect={() => {
                setMenuOpen(false)
                onRename()
              }}
            >
              {t.rename}
            </MenuItemButton>
          )}
          <MenuItemButton
            icon={<IconTrashOutlineRegular />}
            danger
            onSelect={() => {
              setMenuOpen(false)
              onDelete()
            }}
          >
            {deleteCount === 1 ? t.delete : t.deleteSelected(deleteCount)}
          </MenuItemButton>
        </Menu>
      </span>
    </div>
  )

  return (
    <HoverCard
      anchor={row}
      content={(
        <div className={rows.hoverContent}>
          <div className={rows.hoverTitle}>{title}</div>
          <div className={rows.hoverTime}>{span === t.timeNow ? span : t.ago(span)}</div>
          {text !== '' && <div className={local.hoverPreview}>{text}</div>}
        </div>
      )}
      openDelayMs={800}
      grouped
      disabled={menuOpen}
      copyText={title}
      copyLabel={t.copy}
      copiedLabel={t.copied}
    />
  )
}

function RenameDialog({ title, heading = t.renameSession, inputLabel = t.sessionName, onCancel, onConfirm }: { title: string; heading?: string; inputLabel?: string; onCancel: () => void; onConfirm: (title: string) => void }) {
  const [draft, setDraft] = useState(title)
  const composing = useRef(false)
  const trimmed = draft.trim()
  const confirm = () => {
    if (trimmed !== '') onConfirm(trimmed)
  }
  return (
    <Modal
      open
      onClose={onCancel}
      closeLabel={t.close}
      title={heading}
      footer={(
        <>
          <Button variant="outline" onClick={onCancel}>{t.cancel}</Button>
          <Button variant="primary" disabled={trimmed === ''} onClick={confirm}>{t.rename}</Button>
        </>
      )}
    >
      <input
        className={wb.renameInput}
        value={draft}
        aria-label={inputLabel}
        data-modal-autofocus
        onFocus={(event) => {
          event.target.select()
        }}
        onChange={(event) => {
          setDraft(event.target.value)
        }}
        onCompositionStart={() => {
          composing.current = true
        }}
        onCompositionEnd={() => {
          composing.current = false
        }}
        onKeyDown={(event) => {
          if (event.key === 'Enter' && !composing.current) {
            event.preventDefault()
            confirm()
          }
        }}
      />
    </Modal>
  )
}

export interface SidebarProps {
  workspace: string | null
  workspaces: Workspace[]
  onRenameWorkspace: (path: string, name: string) => void
  onDeleteWorkspace: (path: string) => void
  onChat: () => void
  onWorkspace: (path: string) => void
  onPickWorkspace: () => void
  sessions: Conversation[]
  currentId: string | null
  onNew: () => void
  onOpen: (id: string) => void
  onRename: (id: string, title: string) => void
  onDelete: (ids: string[]) => void
  runningId: string | null
  /** Conversations waiting on a tool confirmation. */
  waitingIds: string[]
  onSettings: (() => void) | undefined
}

function Footer({ onSettings }: { onSettings: (() => void) | undefined }) {
  return (
    <div className={sb.footArea}>
      <div className={clsx(sb.settingsArea, local.footer)}>
        <button type="button" className={clsx(footer.trigger, local.footerButton)} disabled={onSettings === undefined} onClick={onSettings}>
          <MaskIcon src={settingsIcon} size={16} />
          <span className={footer.label}>{t.settings}</span>
        </button>
      </div>
    </div>
  )
}

type SessionListProps = Pick<SidebarProps, 'sessions' | 'currentId' | 'onOpen' | 'onRename' | 'onDelete' | 'runningId' | 'waitingIds'>

function SessionList({ sessions, currentId, onOpen, onRename, onDelete, runningId, waitingIds }: SessionListProps) {
  const now = useNow(60_000)
  const [picked, setPicked] = useState<string[]>([])
  const rangeStart = useRef<string | null>(null)
  const [renaming, setRenaming] = useState<Conversation | null>(null)

  const alive = picked.filter(id => sessions.some(session => session.id === id))
  const selection = alive.length > 0 ? alive : currentId && sessions.some(item => item.id === currentId) ? [currentId] : []

  const singleIndex = selection.length === 1 ? sessions.findIndex(session => session.id === selection[0]) : -1

  const onRowClick = (id: string, event: Modifiers) => {
    if (event.ctrlKey || event.metaKey) {
      setPicked(selection.includes(id) ? selection.filter(other => other !== id) : [...selection, id])
      rangeStart.current = id
      return
    }

    const start = sessions.findIndex(session => session.id === (rangeStart.current ?? currentId))
    if (event.shiftKey && start !== -1) {
      const end = sessions.findIndex(session => session.id === id)
      setPicked(sessions.slice(Math.min(start, end), Math.max(start, end) + 1).map(session => session.id))
      return
    }

    setPicked([])
    rangeStart.current = id
    onOpen(id)
  }

  const deletion = (id: string) => selection.length > 1 && selection.includes(id) ? selection : [id]

  return (
    <>
      <div className={local.sessionList} role="tree" aria-label={t.sessions} data-single={singleIndex >= 0 || undefined}>
        {singleIndex >= 0 && (
          <div
            aria-hidden="true"
            className={local.indicator}
            style={{ transform: `translateY(calc(${singleIndex} * (var(--row-height) + var(--row-gap))))` }}
          />
        )}
        {sessions.length === 0 && (
          <div className={wb.emptyState}>
            <IconQueueOutlineRegular size={24} />
            <div>{t.noSessions}</div>
          </div>
        )}
        {sessions.map(session => (
          <SessionRow
            key={session.id}
            session={session}
            now={now}
            selected={selection.includes(session.id)}
            state={waitingIds.includes(session.id) ? 'warning' : session.id === runningId ? 'ongoing' : null}
            deleteCount={deletion(session.id).length}
            onClick={(event) => {
              onRowClick(session.id, event)
            }}
            onRename={() => {
              setRenaming(session)
            }}
            onDelete={() => {
              onDelete(deletion(session.id))
              setPicked([])
            }}
          />
        ))}
      </div>
      {renaming !== null && (
        <RenameDialog
          key={renaming.id}
          title={renaming.title}
          onCancel={() => {
            setRenaming(null)
          }}
          onConfirm={(title) => {
            onRename(renaming.id, title)
            setRenaming(null)
          }}
        />
      )}
    </>
  )
}

function WorkspaceGroup({ path, name, active, onNew, onRenameWorkspace, onDeleteWorkspace, ...list }: SessionListProps & Workspace & Pick<SidebarProps, 'onRenameWorkspace' | 'onDeleteWorkspace'> & {
  active: boolean
  onNew: () => void
}) {
  const [menu, setMenu] = useState<DOMRect | null>(null)
  const [dialog, setDialog] = useState<'rename' | 'delete' | null>(null)
  const [expanded, setExpanded] = useState(true)
  useEffect(() => { if (active) setExpanded(true) }, [active, list.currentId])
  return (
    <section className={local.folder}>
      <div className={local.folderHeader} onContextMenu={event => {
        if (!path) return
        event.preventDefault()
        setMenu(new DOMRect(event.clientX, event.clientY, 0, 0))
      }}>
        <button type="button" title={path || name} aria-expanded={expanded} onClick={() => setExpanded(!expanded)}>
          <span aria-hidden="true">{expanded ? '▾' : '▸'}</span> {name}
        </button>
        <button type="button" aria-label={`在 ${path || name} 新建会话`} title="新建 Code 会话" onClick={() => { setExpanded(true); onNew() }}>＋</button>
      </div>
      {menu && <Menu open portal autoFocus anchor={null} getAnchorRect={() => menu} onClose={() => setMenu(null)}>
        <MenuItemButton icon={<IconEditOutlineRegular />} onSelect={() => { setMenu(null); setDialog('rename') }}>重命名工作区</MenuItemButton>
        <MenuItemButton danger icon={<IconTrashOutlineRegular />} onSelect={() => { setMenu(null); setDialog('delete') }}>删除工作区</MenuItemButton>
      </Menu>}
      {dialog === 'rename' && <RenameDialog title={name} heading="重命名工作区" inputLabel="工作区名称"
        onCancel={() => setDialog(null)} onConfirm={value => { onRenameWorkspace(path, value); setDialog(null) }} />}
      {dialog === 'delete' && <Modal open title="删除工作区？" closeLabel={t.close} onClose={() => setDialog(null)}
        footer={<>
          <Button variant="outline" data-modal-autofocus onClick={() => setDialog(null)}>{t.cancel}</Button>
          <Button onClick={() => onDeleteWorkspace(path)}>确认删除</Button>
        </>}>
        <p>删除「{name}」将永久删除该工作区内的全部 {list.sessions.length} 个会话，无法撤销。磁盘上的文件夹和文件会保留。</p>
        <p>{path}</p>
      </Modal>}
      {expanded && list.sessions.length > 0 && <div className={local.nested}><SessionList {...list} /></div>}
    </section>
  )
}

export function Sidebar({ workspace, workspaces, onWorkspace, onChat, onPickWorkspace, onRenameWorkspace, onDeleteWorkspace, sessions, onNew, onSettings, ...list }: SidebarProps) {
  const code = workspace !== null
  return (
    <div className={clsx(sb.root, local.root)}>
      {([[t.newSession, newDialogueIcon, onNew], [code ? '聊天' : 'Code', code ? newDialogueIcon : codeIcon, code ? onChat : () => onWorkspace('')]] as const).map(([label, icon, action]) => (
        <button key={label} type="button" className={clsx(sb.newSession, local.newSession)} onClick={action}>
          <span className={sb.newSessionLabelMask}>
            <span className={clsx(sb.newSessionContent, local.newSessionContent)}>
              <MaskIcon src={icon} size={18} />
              <span className={clsx(sb.newSessionLabel, sb.wide)}>{label}</span>
            </span>
          </span>
        </button>
      ))}
      <div className={sb.regionArea}>
        <div className={wb.root}>
          <div className={wb.sectionHeader}>
            <span className={clsx(wb.sectionLabel, wb.wide, local.sectionLabel)}>{code ? '工作区' : t.sessions}</span>
            {code && <button className={local.pickFolder} onClick={onPickWorkspace} title="打开文件夹" aria-label="打开文件夹">＋</button>}
          </div>
          <div className={wb.listArea} data-drop-new={code ? undefined : ''}>
            <HoverCardGroup className={clsx(wb.treeBody, wb.wide)}>
              <div className={wb.list}>
                {code ? [{ path: '', name: '无工作区' }, ...workspaces].map(({ path, name }) => (
                  <WorkspaceGroup key={path} path={path} name={name} onRenameWorkspace={onRenameWorkspace} onDeleteWorkspace={onDeleteWorkspace} active={workspace === path} onNew={() => onWorkspace(path)}
                    sessions={sessions.filter(item => item.workspace === path)} {...list} />
                )) : <SessionList sessions={sessions.filter(item => item.workspace === undefined)} {...list} />}
              </div>
            </HoverCardGroup>
          </div>
        </div>
      </div>
      <Footer onSettings={onSettings} />
    </div>
  )
}
