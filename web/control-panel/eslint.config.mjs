// Lint the control panel sources and the management page scripts. The page is
// shipped as one concatenated script, so cross-file references are declared in
// siblings; no-undef is therefore off for those files only.
import js from '@eslint/js'
import globals from 'globals'

const shared = {
  'no-unused-vars': ['error', { args: 'none', caughtErrors: 'none' }],
  'no-empty': ['error', { allowEmptyCatch: true }],
  'no-constant-condition': ['error', { checkLoops: false }],
  eqeqeq: ['error', 'smart'],
}

export default [
  { ignores: ['dist/', 'node_modules/'] },
  js.configs.recommended,
  {
    // TypeScript is covered by vue-tsc; eslint handles the plain JS.
    files: ['src/**/*.js', 'tests/**/*.js', 'scripts/**/*.mjs'],
    languageOptions: {
      ecmaVersion: 'latest',
      sourceType: 'module',
      globals: { ...globals.browser, ...globals.node },
    },
    rules: shared,
  },
  {
    files: ['lint-page.tmp.js'],
    languageOptions: {
      ecmaVersion: 'latest',
      sourceType: 'script',
      globals: { ...globals.browser },
    },
    rules: {
      ...shared,
      'no-undef': 'off', // cross-file globals resolve after concatenation
      'no-redeclare': 'off', // status() shadows window.status deliberately
      'preserve-caught-error': 'off',
    },
  },
]
