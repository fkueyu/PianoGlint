<script setup lang="ts">
import { onMounted, ref } from 'vue'
import { bindThemeToggle } from '../../../shared/theme-mode.js'
import { t } from '../i18n.ts'

const button = ref<HTMLButtonElement>()

onMounted(() => bindThemeToggle(button.value))
</script>

<template>
  <button ref="button" class="theme-toggle" type="button" data-theme-toggle data-theme-mode="system"
    :aria-label="t('主题：跟随系统（点击切换）')"
    :title="t('主题：跟随系统，点击切换（跟随系统 → 浅色 → 深色）')">
    <span class="theme-icon" aria-hidden="true"></span>
  </button>
</template>
