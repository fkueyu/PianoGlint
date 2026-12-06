import { ref } from 'vue'
import { readLanguage, storeLanguage, translateString } from '../../shared/ui-language.js'

export type Language = 'zh' | 'en'

/** Shared reactive language for every component in the Vue front end. */
export const language = ref<Language>(readLanguage() === 'en' ? 'en' : 'zh')

/**
 * Translate a source string at render time. Reading `language.value` inside a
 * template/computed makes the component re-render when the language changes,
 * so no DOM walker or first-paint hiding is needed.
 */
export function t(value: unknown): string {
  const text = typeof value === 'string' ? value : String(value ?? '')
  return language.value === 'en' ? translateString(text) : text
}

export function setLanguage(next: Language) {
  language.value = next
  storeLanguage(next)
}

export function toggleLanguage() {
  setLanguage(language.value === 'zh' ? 'en' : 'zh')
}
