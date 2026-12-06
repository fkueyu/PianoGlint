// Shared light/dark/system theme controller.
//
// The resolved theme is written to <html data-theme="light|dark"> before the
// stylesheets load by a small inline boot script in both pages. This module
// keeps the stored preference, follows the system setting, and updates every
// [data-theme-toggle] button. It is inlined into the management page by
// tools/build_management.py and imported by the Vue control panel.
export const THEME_KEY = 'pianoglint.theme'
export const THEME_MODES = ['system', 'light', 'dark']
const THEME_LABELS = { system: '跟随系统', light: '浅色', dark: '深色' }
let themeText = value => value

/** Let a front end resolve theme titles in its own i18n layer. */
export function setThemeTextResolver(resolver) {
  themeText = typeof resolver === 'function' ? resolver : value => value
  syncThemeToggles()
}

function documentRoot() {
  return typeof document !== 'undefined' ? document.documentElement : null
}

export function prefersDark() {
  try {
    return Boolean(typeof window !== 'undefined' && window.matchMedia &&
      window.matchMedia('(prefers-color-scheme: dark)').matches)
  } catch {
    return false
  }
}

export function readThemeMode() {
  try {
    const value = localStorage.getItem(THEME_KEY)
    if (THEME_MODES.includes(value)) return value
  } catch {}
  return 'system'
}

export function resolveTheme(mode = readThemeMode(), dark = prefersDark()) {
  return mode === 'dark' || (mode === 'system' && dark) ? 'dark' : 'light'
}

export function themeLabel(mode = readThemeMode()) {
  return THEME_LABELS[mode] || THEME_LABELS.system
}

export function applyThemeMode(mode = readThemeMode()) {
  const resolved = resolveTheme(mode)
  const root = documentRoot()
  if (root) {
    root.dataset.theme = resolved
    root.dataset.themeMode = mode
  }
  try {
    const meta = typeof document !== 'undefined' && document.querySelector?.('meta[name="color-scheme"]')
    if (meta) meta.content = resolved
  } catch {}
  try {
    if (typeof window !== 'undefined' && typeof window.dispatchEvent === 'function' && typeof CustomEvent === 'function') {
      window.dispatchEvent(new CustomEvent('pianoglint-theme', { detail: { mode, resolved } }))
    }
  } catch {}
  return resolved
}

export function setThemeMode(mode) {
  if (!THEME_MODES.includes(mode)) mode = 'system'
  try { localStorage.setItem(THEME_KEY, mode) } catch {}
  applyThemeMode(mode)
  return mode
}

export function nextThemeMode(mode = readThemeMode()) {
  return THEME_MODES[(THEME_MODES.indexOf(mode) + 1) % THEME_MODES.length]
}

export function cycleThemeMode() {
  return setThemeMode(nextThemeMode())
}

export function updateThemeToggle(button) {
  if (!button) return
  const mode = readThemeMode()
  const label = themeLabel(mode)
  button.dataset.themeMode = mode
  button.setAttribute('aria-label', themeText('主题：' + label + '（点击切换）'))
  button.title = themeText('主题：' + label + '，点击切换（跟随系统 → 浅色 → 深色）')
}

export function bindThemeToggle(button) {
  if (!button || button.dataset.themeBound) return
  button.dataset.themeBound = 'true'
  updateThemeToggle(button)
  button.addEventListener('click', () => {
    cycleThemeMode()
    syncThemeToggles()
  })
}

export function syncThemeToggles(root = typeof document !== 'undefined' ? document : null) {
  if (!root || typeof root.querySelectorAll !== 'function') return
  for (const button of root.querySelectorAll('[data-theme-toggle]')) updateThemeToggle(button)
}

export function bindThemeToggles(root = typeof document !== 'undefined' ? document : null) {
  if (!root || typeof root.querySelectorAll !== 'function') return
  for (const button of root.querySelectorAll('[data-theme-toggle]')) bindThemeToggle(button)
}

let initialized = false

export function initThemeMode() {
  applyThemeMode()
  if (initialized || typeof window === 'undefined') return readThemeMode()
  initialized = true
  try {
    const media = window.matchMedia ? window.matchMedia('(prefers-color-scheme: dark)') : null
    if (media && media.addEventListener) {
      media.addEventListener('change', () => {
        if (readThemeMode() === 'system') applyThemeMode('system')
      })
    }
  } catch {}
  try {
    window.addEventListener('storage', event => {
      if (event.key === THEME_KEY) {
        applyThemeMode()
        syncThemeToggles()
      }
    })
    window.addEventListener('pianoglint-theme', () => syncThemeToggles())
  } catch {}
  return readThemeMode()
}
