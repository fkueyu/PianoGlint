import assert from 'node:assert/strict'
import test from 'node:test'
import { nextThemeMode, resolveTheme, THEME_MODES, themeLabel } from '../../shared/theme-mode.js'

test('cycles system, light and dark in order', () => {
  assert.deepEqual([...THEME_MODES], ['system', 'light', 'dark'])
  assert.equal(nextThemeMode('system'), 'light')
  assert.equal(nextThemeMode('light'), 'dark')
  assert.equal(nextThemeMode('dark'), 'system')
  assert.equal(nextThemeMode('unknown'), 'system')
})

test('only system mode follows the media preference', () => {
  assert.equal(resolveTheme('system', true), 'dark')
  assert.equal(resolveTheme('system', false), 'light')
  assert.equal(resolveTheme('light', true), 'light')
  assert.equal(resolveTheme('dark', false), 'dark')
  assert.equal(themeLabel('system'), '跟随系统')
  assert.equal(themeLabel('light'), '浅色')
  assert.equal(themeLabel('dark'), '深色')
})
