import catalog from '../../../../translations/translation.conf?raw'

declare global {
  interface Window { gxdeTranslations?: Record<string, string>; gxdeLanguage?: string }
}

// Shared with the GXDE Mail QSettings/QTranslator loader.
const locales: Record<string, string> = {
  ar: 'ar_sa', en: 'en_us', es: 'es_es', fr: 'fr_fr', ja: 'ja_jp',
  ko: 'ko_kr', ru: 'ru_ru', zh: 'zh_cn',
}
const language = (window.gxdeLanguage ?? navigator.language).toLowerCase()
const locale = /^zh-(tw|hk|mo|hant)/.test(language) ? 'zh_hk' : locales[language.split('-')[0]!] ?? 'en_us'
const entries: Record<string, Record<string, string>> = Object.create(null)
let section = ''
for (const line of catalog.split(/\r?\n/)) {
  if (line.startsWith('[') && line.endsWith(']')) {
    section = line.slice(1, -1).replace(/%U([\da-f]{4})|%([\da-f]{2})/gi,
      (_, unicode: string, byte: string) => String.fromCharCode(parseInt(unicode ?? byte, 16)))
    entries[section] = Object.create(null)
  } else {
    const match = /^(\w+)\s*=\s*(".*")\s*$/.exec(line)
    if (match && section) entries[section]![match[1]!] = JSON.parse(match[2]!)
  }
}

export function tr(source: string, ...args: (string | number)[]): string {
  const translated = window.gxdeTranslations?.[source] ?? entries[source]?.[locale] ?? entries[source]?.en_us ?? source
  return translated.replace(/%(\d+)/g, (marker, n: string) => String(args[Number(n) - 1] ?? marker))
}

document.documentElement.lang = locale.replace('_', '-')
document.documentElement.dir = tr('QT_LAYOUT_DIRECTION') === 'RTL' ? 'rtl' : 'ltr'
