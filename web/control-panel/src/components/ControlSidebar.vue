<script setup lang="ts">
import logo from '../assets/logo.png'
import LanguageToggle from './LanguageToggle.vue'
import { t } from '../i18n.ts'
import ThemeToggle from './ThemeToggle.vue'

defineProps<{
  current: 'lighting' | 'calibration'
  connection: string
  connected: boolean
  changing: boolean
  connecting: boolean
}>()
const emit = defineEmits<{ navigate: [page: 'lighting' | 'calibration'] }>()

const pages = [
  { id: 'lighting', icon: 'lights', label: '灯光设置', href: '/lighting' },
  { id: 'calibration', icon: 'calibration', label: '灯位校准', href: '/calibration' },
  { id: 'scenes', icon: 'scenes', label: '预设与踏板', href: '/#scenes' },
  { id: 'practice', icon: 'practice', label: '录音与曲库', href: '/#practice' },
  { id: 'connections', icon: 'connections', label: '连接', href: '/#connections' },
  { id: 'device', icon: 'device', label: '设备与备份', href: '/#device' },
]

function followLink(event: MouseEvent, page: string) {
  if (page !== 'lighting' && page !== 'calibration') return
  if (event.button !== 0 || event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return
  event.preventDefault()
  emit('navigate', page)
}
</script>

<template>
  <aside class="app-sidebar" :aria-busy="changing">
    <div class="mast-brand"><img class="mast-logo" :src="logo" alt="" width="26" height="26"><b>PianoGlint</b></div>
    <small class="mast-status" :title="t(connection)" role="status">{{ t(connection) }}</small>
    <nav class="nav" :aria-label="t('设备设置导航')">
      <a v-for="page in pages" :key="page.id" :data-icon="page.icon" :href="page.href"
        :aria-current="page.id === current ? 'page' : undefined"
        @click="followLink($event, page.id)">{{ t(page.label) }}</a>
    </nav>
    <div class="sidebottom">
      <span class="connectiondot" :class="{ on: connected }"></span>
      <span role="status">{{ t(connected ? '设备在线' : connecting ? '正在连接' : '设备离线') }}</span>
      <span class="side-actions">
        <LanguageToggle />
        <ThemeToggle />
      </span>
    </div>
  </aside>
</template>
