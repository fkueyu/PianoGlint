<script setup lang="ts">
import { computed, nextTick, onMounted, onUnmounted, ref, shallowRef, watch } from 'vue'
import { NAlert, NConfigProvider, NMessageProvider, NModal, darkTheme, enUS, zhCN } from 'naive-ui'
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
const leaveTarget = ref<{ view: View; push: boolean } | null>(null)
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

async function performNavigate(target: View, push = true) {
  changing.value = true
  try {
    // Keep the current view mounted until the destination can render its settings.
    const snapshot = await api.readSettings()
    if (!push && readLocation() !== target) return true
    if (push) history.pushState(null, '', '/' + target)
    initial.value = snapshot
    page.value = target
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

async function navigate(target: View, push = true) {
  if (target === page.value) return true
  if (changing.value) return false
  navigationError.value = ''
  if (activeView.value?.busy) {
    navigationError.value = '请等当前操作完成后再切换页面。'
    return false
  }
  // Use the same styled dialog pattern as the management page; a native
  // confirm() would ignore the selected interface language and visual style.
  if (activeView.value?.hasLocalEdits) {
    leaveTarget.value = { view: target, push }
    return false
  }
  return performNavigate(target, push)
}

function cancelLeave() {
  const pending = leaveTarget.value
  leaveTarget.value = null
  // A cancelled back/forward navigation must restore the URL of the page we stayed on.
  if (pending && !pending.push && readLocation() !== page.value) {
    history.replaceState(null, '', '/' + page.value)
  }
}

async function confirmLeave() {
  const pending = leaveTarget.value
  leaveTarget.value = null
  if (pending) await performNavigate(pending.view, pending.push)
}

function focusLeaveCancel() {
  nextTick(() => document.querySelector<HTMLElement>('.n-dialog__action .n-button')?.focus())
}

async function restoreHistory() {
  const target = readLocation()
  if (changing.value) return
  if (!(await navigate(target, false)) && !leaveTarget.value && readLocation() === target) {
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
    <NMessageProvider placement="top" :max="1" :duration="3000" :closable="false">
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
    <NModal :show="!!leaveTarget" preset="dialog"
      :title="t('离开当前页面？')" :content="t('有修改尚未应用到设备。离开此页会丢失这些修改，确定切换吗？')"
      :positive-text="t('离开此页')" :negative-text="t('取消')"
      :style="{ width: 'min(360px, calc(100vw - 32px))' }"
      @after-enter="focusLeaveCancel" @negative-click="cancelLeave"
      @positive-click="confirmLeave" @cancel="cancelLeave"
      @update:show="value => !value && cancelLeave()">
    </NModal>
  </NConfigProvider>
</template>
