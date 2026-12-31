<script setup lang="ts">
import { computed, nextTick, onMounted, onUnmounted, ref, shallowRef, watch } from 'vue'
import { NAlert, NConfigProvider, NMessageProvider, darkTheme, enUS, zhCN } from 'naive-ui'
import CalibrationPage from './CalibrationPage.vue'
import LightingPage from './LightingPage.vue'
import ControlSidebar from './components/ControlSidebar.vue'
import { createDeviceApi, type DeviceStatus, type SettingsSnapshot } from './device-api.ts'
import { language, t } from './i18n.ts'
import { buildThemeOverrides, readThemeTokens } from './ui-theme.ts'
import { setThemeTextResolver, syncThemeToggles } from '../../shared/theme-mode.js'

const views = { lighting: LightingPage, calibration: CalibrationPage }
type View = keyof typeof views
const titles: Record<View, string> = { lighting: '灯光设置', calibration: '灯位校准' }
const api = createDeviceApi()
const page = ref<View>(readLocation())
const initial = shallowRef<SettingsSnapshot>()
const activeView = ref<{ busy: boolean; hasLocalEdits: boolean }>()
const changing = ref(false)
const navigationError = ref('')
const device = shallowRef<DeviceStatus>()
const online = ref(false)
const locale = computed(() => language.value === 'en' ? enUS : zhCN)
const theme = ref(document.documentElement.dataset.theme === 'dark' ? 'dark' : 'light')
const tokens = ref(readThemeTokens(document.documentElement))
const themeOverrides = computed(() => buildThemeOverrides(tokens.value))
setThemeTextResolver(t)

// theme-mode.js writes data-theme and dispatches this event on every change,
// including storage events from other tabs and system preference changes.
function syncTheme() {
  theme.value = document.documentElement.dataset.theme === 'dark' ? 'dark' : 'light'
  tokens.value = readThemeTokens(document.documentElement)
}
watch(language, () => syncThemeToggles())

const connection = computed(() => {
  if (!online.value) return t(!device.value && activeView.value?.busy ? '正在读取钢琴状态' : '钢琴状态未知')
  if (!device.value?.piano_ready) return t('钢琴未连接')
  return (device.value.piano_name?.trim() || t('钢琴')) + ' · USB'
})

watch([page, language], ([name]) => { document.title = t(titles[name]) + ' · PianoGlint' }, { immediate: true })

function readLocation(): View {
  return location.pathname === '/calibration' ? 'calibration' : 'lighting'
}

function updateConnection(status: DeviceStatus | undefined, reachable: boolean) {
  device.value = status
  online.value = reachable
}

async function navigate(target: View, push = true) {
  if (target === page.value) return true
  if (changing.value) return false
  navigationError.value = ''
  if (activeView.value?.busy) {
    navigationError.value = '请等当前操作完成后再切换页面。'
    return false
  }
  if (activeView.value?.hasLocalEdits && !window.confirm(t('有修改尚未应用到设备。离开此页会丢失这些修改，确定切换吗？'))) return false

  changing.value = true
  try {
    // Keep the current view mounted until the destination can render its settings.
    const snapshot = await api.readSettings()
    if (!push && readLocation() !== target) return true
    if (push) history.pushState(null, '', '/' + target)
    initial.value = snapshot
    page.value = target
    changing.value = false
    await nextTick()
    const main = document.querySelector('main.workstation')
    if (main) main.scrollTop = 0
    main?.querySelector('h1')?.focus({ preventScroll: true })
    return true
  } catch (error) {
    navigationError.value = error instanceof Error ? error.message : '无法切换页面，请重试。'
    return false
  } finally {
    changing.value = false
  }
}

async function restoreHistory() {
  const target = readLocation()
  if (changing.value) return
  if (!(await navigate(target, false)) && readLocation() === target) {
    history.replaceState(null, '', '/' + page.value)
  }
}

onMounted(() => {
  window.addEventListener('popstate', restoreHistory)
  window.addEventListener('pianoglint-theme', syncTheme)
})
onUnmounted(() => {
  window.removeEventListener('popstate', restoreHistory)
  window.removeEventListener('pianoglint-theme', syncTheme)
})
</script>

<template>
  <NConfigProvider :theme="theme === 'dark' ? darkTheme : null" :theme-overrides="themeOverrides" :locale="locale">
    <NMessageProvider placement="top" :max="1" :duration="2200" :closable="false">
      <div class="app-shell">
        <ControlSidebar :current="page" :connection="connection" :connected="online"
          :changing="changing" :connecting="!device && !!activeView?.busy" @navigate="navigate" />
        <div class="app-main app-main--panel">
          <NAlert v-if="navigationError" class="shell-width navigation-error" type="warning"
            :title="t(navigationError)" show-icon closable @close="navigationError = ''" />
          <div class="settings-view" :inert="changing" :aria-busy="changing">
            <component :is="views[page]" ref="activeView" :initial="initial" :navigation-pending="changing"
              @connection="updateConnection" />
          </div>
        </div>
      </div>
    </NMessageProvider>
  </NConfigProvider>
</template>
