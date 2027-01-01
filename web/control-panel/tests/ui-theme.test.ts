import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import test from 'node:test'
import { buildThemeOverrides, THEME_TOKENS, type ThemeTokens } from '../src/ui-theme.ts'

const css = readFileSync(new URL('../../shared/theme.css', import.meta.url), 'utf8').replace(/\/\*[\s\S]*?\*\//g, '')

function block(selector: string) {
  const start = css.indexOf(selector)
  assert.ok(start >= 0, `missing ${selector}`)
  const open = css.indexOf('{', start)
  const close = css.indexOf('}', open)
  const vars: Record<string, string> = {}
  for (const match of css.slice(open + 1, close).matchAll(/--pgl-([a-z0-9-]+)\s*:\s*([^;]+);/g)) {
    vars[match[1]] = match[2].trim()
  }
  return vars
}

const light = block(':root')
const dark = { ...light, ...block(':root[data-theme="dark"]') }

function resolve(vars: Record<string, string>, theme: 'light' | 'dark') {
  const tokens = {} as ThemeTokens
  for (const name of THEME_TOKENS) {
    const value = (theme === 'dark' ? dark : light)[name]
    assert.ok(value, `--pgl-${name} must be defined for ${theme}`)
    tokens[name] = value
  }
  return tokens
}

function luminance(hex: string) {
  const [r, g, b] = [1, 3, 5].map(start => Number.parseInt(hex.slice(start, start + 2), 16) / 255)
  const linear = (channel: number) => channel <= 0.03928 ? channel / 12.92 : ((channel + 0.055) / 1.055) ** 2.4
  return 0.2126 * linear(r) + 0.7152 * linear(g) + 0.0722 * linear(b)
}

function contrast(a: string, b: string) {
  const [high, low] = [luminance(a), luminance(b)].sort((x, y) => y - x)
  return (high + 0.05) / (low + 0.05)
}

test('every theme token exists in both light and dark themes', () => {
  for (const name of THEME_TOKENS) {
    assert.ok(light[name], `light --pgl-${name}`)
    // Tokens shared across themes (radii, type, spacing) only need the light value.
    if (dark[name] !== light[name]) assert.ok(dark[name], `dark --pgl-${name}`)
  }
})

test('Naive theme overrides mirror the shared tokens', () => {
  const lightTokens = resolve(light, 'light')
  const darkTokens = resolve(dark, 'dark')
  const lightOverrides = buildThemeOverrides(lightTokens)
  const darkOverrides = buildThemeOverrides(darkTokens)

  assert.equal(lightOverrides.common?.cardColor, lightTokens.surface)
  assert.equal(lightOverrides.common?.bodyColor, lightTokens.canvas)
  assert.equal(lightOverrides.common?.primaryColor, lightTokens.action)
  assert.equal(lightOverrides.Button?.colorPrimary, lightTokens.primary)
  assert.equal(lightOverrides.Button?.textColorPrimary, lightTokens['on-action'])
  assert.equal(lightOverrides.Alert?.colorError, lightTokens['danger-fill'])
  assert.equal(lightOverrides.Radio?.buttonColorActive, lightTokens['accent-fill'])
  // The segmented control draws its keyboard focus ring through this shadow;
  // 'none' would leave keyboard users without any visible focus.
  assert.notEqual(lightOverrides.Radio?.buttonBoxShadowFocus, 'none')
  assert.ok(String(lightOverrides.Radio?.buttonBoxShadowFocus).includes(lightTokens.action))
  assert.equal(lightOverrides.Form?.labelTextColor, lightTokens.muted)
  assert.equal(lightOverrides.InternalSelection?.boxShadowFocus, lightTokens['focus-glow'])
  assert.equal(lightOverrides.Message?.colorSuccess, lightTokens.surface)
  assert.equal(lightOverrides.Message?.iconColorSuccess, lightTokens.success)
  assert.equal(lightOverrides.Message?.boxShadowSuccess, lightTokens['shadow-popover'])

  assert.equal(darkOverrides.common?.cardColor, darkTokens.surface)
  assert.notEqual(darkOverrides.common?.cardColor, lightOverrides.common?.cardColor)
  assert.equal(darkOverrides.Button?.colorPrimary, darkTokens.primary)
  assert.equal(darkOverrides.common?.baseColor, darkTokens['on-action'])
})

test('text and control tokens keep 4.5:1 contrast in both themes', () => {
  for (const [theme, vars] of [['light', light], ['dark', dark]] as const) {
    const pairs: Array<[string, string, string]> = [
      ['ink', 'canvas', '--pgl-ink on canvas'],
      ['ink', 'surface', '--pgl-ink on surface'],
      ['text', 'canvas', '--pgl-text on canvas'],
      ['text', 'surface', '--pgl-text on surface'],
      ['muted', 'canvas', '--pgl-muted on canvas'],
      ['muted', 'surface', '--pgl-muted on surface'],
      ['muted', 'inset', '--pgl-muted on inset'],
      ['action', 'surface', '--pgl-action on surface'],
      ['action', 'accent-fill', '--pgl-action on accent fill'],
      ['success', 'success-fill', '--pgl-success on success fill'],
      ['attention', 'attention-fill', '--pgl-attention on attention fill'],
      ['danger', 'danger-fill', '--pgl-danger on danger fill'],
      ['on-action', 'primary', '--pgl-on-action on primary'],
      ['on-action', 'primary-hover', '--pgl-on-action on primary hover'],
      ['on-action', 'primary-active', '--pgl-on-action on primary active'],
      ['danger', 'surface', '--pgl-danger on surface'],
      ['success', 'surface', '--pgl-success on surface'],
      ['attention', 'surface', '--pgl-attention on surface'],
      ['on-danger', 'danger', '--pgl-on-danger on danger'],
    ]
    for (const [foreground, background, label] of pairs) {
      const ratio = contrast(vars[foreground], vars[background])
      assert.ok(ratio >= 4.5, `${theme}: ${label} is ${ratio.toFixed(2)}:1, expected >= 4.5`)
    }
  }
})

test('Naive prose matches the management page baseline while controls stay 14 px', () => {
  const tokens = resolve(light, 'light')
  const overrides = buildThemeOverrides(tokens)
  assert.equal(light['text-base'], '16px')
  assert.equal(light['leading-base'], '1.7')
  assert.equal(light['text-body'], '14px')
  assert.equal(overrides.common?.fontSize, tokens['text-base'])
  assert.equal(overrides.common?.lineHeight, tokens['leading-base'])
  assert.equal(overrides.Card?.lineHeight, tokens['leading-base'])
  assert.equal(overrides.Dialog?.fontSize, tokens['text-base'])
  assert.equal(overrides.Dialog?.lineHeight, tokens['leading-base'])
  for (const size of [
    overrides.Button?.fontSizeMedium, overrides.Input?.fontSizeMedium,
    overrides.InternalSelection?.fontSizeMedium, overrides.InternalSelectMenu?.optionFontSizeMedium,
    overrides.Collapse?.titleFontSize,
  ]) assert.equal(size, tokens['text-body'])
})

test('dark theme overrides every visual token and separates danger from primary', () => {
  const visual = Object.keys(light).filter(name =>
    !/^(text-|leading-|space-|radius-|control-height|action-height|heading-top|hint-gap|action-gap|section-gap|brand-|sidebar-width|page-|font-)/.test(name))
  for (const name of visual) assert.ok(dark[name], `dark --pgl-${name} must be defined`)
  for (const name of ['canvas', 'surface', 'inset', 'divider', 'primary', 'danger', 'chart-lane', 'chart-note', 'chart-grid']) {
    assert.notEqual(dark[name], light[name], `dark --pgl-${name} should change`)
  }
  // Danger is a distinct deep crimson in light and a lighter rose in dark,
  // never the same hue/step as the primary CTA.
  assert.notEqual(light.danger, light.primary)
  assert.notEqual(dark.danger, dark.primary)
  assert.match(dark.danger, /^#[0-9a-f]{6}$/)
})

test('reduced motion shortens every transition, including Naive UI components', () => {
  const rule = css.slice(css.indexOf('@media (prefers-reduced-motion: reduce)'))
  assert.match(rule, /\*,\s*\*::before,\s*\*::after/)
  assert.match(rule, /transition-duration:\s*\.01ms !important/)
  assert.match(rule, /animation-duration:\s*\.01ms !important/)
})

test('control boundaries keep 3:1 against surfaces in both themes', () => {
  for (const [theme, vars] of [['light', light], ['dark', dark]] as const) {
    const pairs: Array<[string, string, string]> = [
      ['input-border', 'surface', '--pgl-input-border on surface'],
      ['input-border-hover', 'surface', '--pgl-input-border-hover on surface'],
      ['control-border', 'surface', '--pgl-control-border on surface'],
      ['button-border', 'surface', '--pgl-button-border on surface'],
    ]
    for (const [foreground, background, label] of pairs) {
      const ratio = contrast(vars[foreground], vars[background])
      assert.ok(ratio >= 3, `${theme}: ${label} is ${ratio.toFixed(2)}:1, expected >= 3`)
    }
  }
})
