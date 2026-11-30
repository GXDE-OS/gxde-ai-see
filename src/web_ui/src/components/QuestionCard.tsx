import { tr } from '../chat/i18n'
import { useState } from 'react'
import type { Approval } from '../chat/useChat'
import type { Answers } from '../ipc/bridge'
import { t } from '../chat/strings'
import css from './ApprovalCard.module.css'

export function QuestionCard({ approval, onAnswer }: {
  approval: Approval
  onAnswer: (optionId: string, answers?: Answers) => void
}) {
  const [selected, setSelected] = useState<Record<number, string[]>>({})
  const [custom, setCustom] = useState<Record<number, string>>({})
  const answers: Answers = {}
  approval.questions.forEach((_, index) => {
    const answer = [...(selected[index] ?? []), custom[index]?.trim()].filter(Boolean).join(', ')
    if (answer) answers[index] = answer
  })

  return (
    <form className={css.card} aria-label={tr("回答小埃的问题")} onSubmit={event => {
      event.preventDefault()
      if (Object.keys(answers).length) onAnswer('ask_user/submit', answers)
    }}>
      <div className={css.questions}>
        {approval.questions.map((question, index) => {
          const options = question.type === 'yesno'
            ? [{ label: 'Yes', description: tr("是") }, { label: 'No', description: tr("否") }]
            : question.options ?? []
          return (
            <fieldset key={index}>
              <legend>{question.header}</legend>
              <div className={css.questionText}>{question.question}</div>
              {options.map(({ label, description }) => (
                <label key={label} className={css.option}>
                  <input type={question.multiSelect ? 'checkbox' : 'radio'} name={`choice-${index}`}
                    checked={selected[index]?.includes(label) ?? false}
                    onChange={event => {
                      const previous = selected[index] ?? []
                      const values = event.target.checked ? [...previous, label] : previous.filter(value => value !== label)
                      setSelected({ ...selected, [index]: question.multiSelect ? values : [label] })
                      if (!question.multiSelect) setCustom({ ...custom, [index]: '' })
                    }} />
                  <span className={css.optionText}>
                    <span>{question.type === 'yesno' ? description : label}</span>
                    {question.type !== 'yesno' && description && <small>{description}</small>}
                  </span>
                </label>
              ))}
              <textarea aria-label={question.type === 'text' ? question.question : tr("其他回答")}
                placeholder={question.placeholder || (question.type === 'text' ? tr("输入回答") : tr("其他回答"))}
                value={custom[index] ?? ''} onChange={event => {
                  setCustom({ ...custom, [index]: event.target.value })
                  if (!question.multiSelect) setSelected({ ...selected, [index]: [] })
                }} />
            </fieldset>
          )
        })}
      </div>
      <div className={css.actions}>
        <button type="button" className={`${css.action} ${css.warning}`} onClick={() => onAnswer('')}>{t.cancel}</button>
        <button type="submit" className={`${css.action} ${css.recommend}`} disabled={!Object.keys(answers).length}>{tr("提交回答")}</button>
      </div>
    </form>
  )
}
