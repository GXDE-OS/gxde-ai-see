import { tr } from '../chat/i18n'
/*
 * Markup follows DeepSeek Harness ui-sidebar SidebarRoot and ui-workspace
 * session rows and rename dialog (MIT, see src/vendor/dsh/README.md).
 */
import { useEffect, useId, useRef, useState } from 'react'
import clsx from 'clsx'
import chevronIcon from '../assets/icons/chevron_down.svg'
import chatIcon from '../assets/icons/chat.svg'
import codeIcon from '../assets/icons/code_harness.svg'
import memoryIcon from '../assets/icons/memory.svg'
import skillsIcon from '../assets/icons/file_text_spark.svg'
import newDialogueIcon from '../assets/icons/new_dialogue.svg'
import settingsIcon from '../assets/icons/settings.svg'
import type { Workspace } from '../chat/useChat'
import { conversationTopic } from '../chat/topic'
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
  const topic = conversationTopic(session.messages)
  const text = topic?.summary || preview(session)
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
          {topic !== undefined && <div className={local.hoverTopic}>{topic.title}</div>}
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

function RenameDialog({ title, onCancel, onConfirm }: { title: string; onCancel: () => void; onConfirm: (title: string) => void }) {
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
      title={t.renameSession}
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
        aria-label={t.sessionName}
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
  onWorkspaceAction: (deleting: boolean, path: string, name: string, count: number) => void
  onChat: () => void
  onCode: () => void
  onWorkspace: (path: string) => void
  onPickWorkspace: () => void
  sessions: Conversation[]
  currentId: string | null
  onNew: () => void
  onOpen: (id: string) => void
  onRename: (id: string, title: string) => void
  onDelete: (ids: string[]) => void
  runningIds: string[]
  /** Conversations waiting on a tool confirmation. */
  waitingIds: string[]
  onMemory?: () => void
  onSkills?: () => void
  skillsActive?: boolean
  memoryActive?: boolean
  onConversationAction?: () => void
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

type SessionListProps = Pick<SidebarProps, 'sessions' | 'currentId' | 'onOpen' | 'onRename' | 'onDelete' | 'runningIds' | 'waitingIds'>

function SessionList({ sessions, currentId, onOpen, onRename, onDelete, runningIds, waitingIds }: SessionListProps) {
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
            state={waitingIds.includes(session.id) ? 'warning' : runningIds.includes(session.id) ? 'ongoing' : null}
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

function WorkspaceGroup({ path, name, active, onNew, onWorkspaceAction, ...list }: SessionListProps & Workspace & Pick<SidebarProps, 'onWorkspaceAction'> & {
  active: boolean
  onNew: () => void
}) {
  const [menu, setMenu] = useState<DOMRect | null>(null)
  const [expanded, setExpanded] = useState(true)
  const sessionsId = useId()
  useEffect(() => { if (active) setExpanded(true) }, [active, list.currentId])
  return (
    <section className={local.folder}>
      <div className={local.folderHeader} onContextMenu={event => {
        if (!path) return
        event.preventDefault()
        setMenu(new DOMRect(event.clientX, event.clientY, 0, 0))
      }}>
        <button type="button" title={path || name} aria-expanded={expanded} aria-controls={sessionsId} onClick={() => setExpanded(value => !value)}>
          <span className={local.folderChevron} data-expanded={expanded}><MaskIcon src={chevronIcon} size={16} /></span>
          <span className={local.folderName}>{name}</span>
        </button>
        <button type="button" aria-label={tr("在 %1 新建会话", path || name)} title={tr("新建 Code 会话")} onClick={() => { setExpanded(true); onNew() }}>＋</button>
      </div>
      {menu && <Menu open portal autoFocus anchor={null} getAnchorRect={() => menu} onClose={() => setMenu(null)}>
        <MenuItemButton icon={<IconEditOutlineRegular />} onSelect={() => { setMenu(null); onWorkspaceAction(false, path, name, list.sessions.length) }}>{tr("重命名工作区")}</MenuItemButton>
        <MenuItemButton danger icon={<IconTrashOutlineRegular />} onSelect={() => { setMenu(null); onWorkspaceAction(true, path, name, list.sessions.length) }}>{tr("删除工作区")}</MenuItemButton>
      </Menu>}
      <div id={sessionsId} className={local.folderSessions} data-expanded={expanded} inert={!expanded} aria-hidden={!expanded}>
        <div className={local.nested}>{list.sessions.length > 0 && <SessionList {...list} />}</div>
      </div>
    </section>
  )
}

export function Sidebar({ workspace, workspaces, onWorkspace, onChat, onCode, onPickWorkspace, onWorkspaceAction, sessions, onNew, onSettings, onMemory, onSkills, skillsActive = false, memoryActive = false, onConversationAction, ...list }: SidebarProps) {
  const code = workspace !== null
  const managerActive = skillsActive || memoryActive
  return (
    <div className={clsx(sb.root, local.root)}
      onContextMenuCapture={() => { if (managerActive) onConversationAction?.() }}
      onClickCapture={event => {
        if (managerActive && (event.target as HTMLElement).closest('[data-session-id]')) onConversationAction?.()
      }}
      onKeyDownCapture={event => {
        if (managerActive && event.key === 'F2') onConversationAction?.()
      }}
    >
      <div className={local.actions}>
        {([[t.newSession, newDialogueIcon, onNew], [code ? tr("聊天") : 'Code', code ? chatIcon : codeIcon, code ? onChat : onCode], [tr("记忆"), memoryIcon, onMemory], [tr("技能管理"), skillsIcon, onSkills]] as const).map(([label, icon, action]) => (
          <button key={label} type="button" className={clsx(sb.newSession, local.newSession, ((label === tr("技能管理") && skillsActive) || (label === tr("记忆") && memoryActive)) && local.actionSelected)} aria-pressed={label === tr("技能管理") ? skillsActive : label === tr("记忆") ? memoryActive : undefined} disabled={!action} onClick={action}>
            <span className={sb.newSessionLabelMask}>
              <span className={clsx(sb.newSessionContent, local.newSessionContent)}>
                <MaskIcon src={icon} size={18} />
                <span className={clsx(sb.newSessionLabel, sb.wide)}>{label}</span>
              </span>
            </span>
          </button>
        ))}
      </div>
      <div className={sb.regionArea} data-mode-content="">
        <div className={wb.root}>
          <div className={wb.sectionHeader}>
            <span className={clsx(wb.sectionLabel, wb.wide, local.sectionLabel)}>{code ? tr("工作区") : t.sessions}</span>
            {code && <button className={local.pickFolder} onClick={onPickWorkspace} title={tr("打开文件夹")} aria-label={tr("打开文件夹")}>＋</button>}
          </div>
          <div className={wb.listArea} data-drop-new={code ? undefined : ''}>
            <HoverCardGroup className={clsx(wb.treeBody, wb.wide)}>
              <div className={wb.list}>
                {code ? [{ path: '', name: tr("无工作区") }, ...workspaces].map(({ path, name }) => (
                  <WorkspaceGroup key={path} path={path} name={name} onWorkspaceAction={onWorkspaceAction} active={workspace === path} onNew={() => onWorkspace(path)}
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
