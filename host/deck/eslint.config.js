// The app's lint: ESLint's recommended rules, for its Node side (the deck,
// the menu bar app, its scripts and tests) and its pages (public/).
// `npm run lint` from here.
import js from '@eslint/js'
import globals from 'globals'

export default [
  { ignores: ['node_modules/', 'dist/', 'build/'] },
  js.configs.recommended,
  {
    files: ['**/*.js'],
    languageOptions: { ecmaVersion: 'latest', sourceType: 'module', globals: { ...globals.node } },
    rules: {
      'no-unused-vars': ['error', { argsIgnorePattern: '^_', caughtErrors: 'none' }],
      'no-empty': ['error', { allowEmptyCatch: true }],
    },
  },
  {
    files: ['public/**/*.js'],
    languageOptions: { globals: { ...globals.browser } },
  },
  {
    files: ['desktop-preload.cjs'],
    languageOptions: { sourceType: 'commonjs', globals: { ...globals.node } },
  },
]
