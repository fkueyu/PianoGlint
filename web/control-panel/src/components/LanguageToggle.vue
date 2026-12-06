<script setup lang="ts">
import { computed } from 'vue'
import { language, toggleLanguage, t } from '../i18n.ts'

const label = computed(() => language.value === 'zh' ? 'EN' : '中')
const title = computed(() => t(language.value === 'zh' ? '切换到英文' : '切换到中文'))
</script>

<template>
  <button class="lang-toggle" type="button" data-language-toggle
    :aria-label="t(title)" :title="t(title)" @click="toggleLanguage">{{ t(label) }}</button>
</template>
