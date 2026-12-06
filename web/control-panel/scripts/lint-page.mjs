// Lint the management page script. The page ships as one concatenated script,
// so lint the joined result instead of the individual sources (cross-file
// references only resolve after joining). Keep this order in sync with
// tools/build_management.py.
import { execFileSync } from 'node:child_process'
import { readFileSync, rmSync, writeFileSync } from 'node:fs'
import { fileURLToPath } from 'node:url'

const order = ['qr.js', 'index.js', 'device.js', 'presets.js', 'connection.js', 'library.js', 'scenes.js', 'monitor.js', 'practice.js', 'panels.js']
const root = new URL('..', import.meta.url)
const shared = readFileSync(new URL('../../shared/theme-mode.js', import.meta.url), 'utf8')
  .replace(/^export /gm, '')
const uiLanguage = readFileSync(new URL('../../shared/ui-language.js', import.meta.url), 'utf8')
  .replace(/^export /gm, '')
const joined = '/* exported setThemeTextResolver, storeLanguage */\n' + shared + uiLanguage + order.map(name => readFileSync(new URL(`../../management/${name}`, import.meta.url), 'utf8')).join('')
const target = fileURLToPath(new URL('../lint-page.tmp.js', import.meta.url))
writeFileSync(target, joined)
try {
  execFileSync('npx', ['eslint', '--no-warn-ignored', 'lint-page.tmp.js'], { cwd: root, stdio: 'inherit' })
} finally {
  rmSync(target, { force: true })
}
