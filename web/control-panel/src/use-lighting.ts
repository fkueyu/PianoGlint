import { endpoints } from '../../shared/endpoints.ts'
import { computed, onMounted, onUnmounted, ref, watch } from 'vue'
import { createDeviceApi, type ConfigSnapshot, type DeviceStatus, type SettingsSnapshot } from './device-api.ts'
import { copyLighting, defaultFollow, lightingChanges, lightingError, type DeviceConfig } from './lighting.ts'

export function useLighting(initial: SettingsSnapshot | undefined, navigationPending: () => boolean) {
  const api = createDeviceApi()
  const config = ref<DeviceConfig>()
  const device = ref<DeviceStatus>()
  const draft = ref<ReturnType<typeof copyLighting>>()
  const reachable = ref(false)
  const remoteDirty = ref(false)
  const operation = ref<'load' | 'preview' | 'test' | 'save' | 'revert'>()
  const notice = ref('')
  const error = ref('')
  const patch = computed(() => config.value && draft.value ? lightingChanges(draft.value, config.value) : {})
  const unapplied = computed(() => Object.keys(patch.value).length > 0)
  const locked = computed(() => !reachable.value || (!!operation.value && operation.value !== 'preview'))
  const dirty = computed(() => unapplied.value || remoteDirty.value)
  const follow = computed(() => draft.value?.follow ?? (config.value ? defaultFollow(config.value) : undefined))
  const noteRange = computed(() => config.value && { low: config.value.note_min, high: config.value.note_max })
  let statusTimer: number | undefined
  let previewTimer: number | undefined
  let disposed = false
  let revision = 0
  let paletteRevision = 0

  function accept(snapshot: ConfigSnapshot, resetDraft = false) {
    config.value = snapshot.config
    remoteDirty.value = snapshot.dirty
    if (resetDraft) draft.value = copyLighting(snapshot.config)
  }

  function initialize({ settings, status }: SettingsSnapshot) {
    accept(settings, true)
    device.value = status
    reachable.value = true
  }

  async function run(kind: NonNullable<typeof operation.value>, action: () => Promise<void>) {
    if (operation.value) return false
    window.clearTimeout(previewTimer)
    operation.value = kind
    error.value = ''
    notice.value = ''
    const startedAt = revision
    let succeeded = false
    try {
      await action()
      succeeded = true
    } catch (failure) {
      error.value = failure instanceof Error ? failure.message : '操作未完成。'
    } finally {
      operation.value = undefined
      if (revision !== startedAt || kind === 'test') schedulePreview()
    }
    return succeeded
  }

  async function load() {
    let snapshot: SettingsSnapshot | undefined
    await run('load', async () => { snapshot = await api.readSettings() })
    if (snapshot) initialize(snapshot)
  }

  async function pollStatus() {
    const previewRevision = paletteRevision
    try {
      if (document.hidden) return
      const status = await api.get(endpoints.status)
      if (previewRevision !== paletteRevision) status.palette_preview = device.value?.palette_preview
      device.value = status
      reachable.value = true
    } catch {
      reachable.value = false
    } finally {
      if (!disposed) statusTimer = window.setTimeout(pollStatus, 3200)
    }
  }

  async function applyPreview() {
    if (!draft.value || !unapplied.value) return
    const issue = lightingError(draft.value)
    if (issue) throw Error(issue)
    accept(await api.preview(patch.value))
  }

  function preview() {
    if (navigationPending() || !reachable.value || !unapplied.value) return
    return run('preview', applyPreview)
  }

  function schedulePreview() {
    window.clearTimeout(previewTimer)
    if (!disposed && !navigationPending() && !operation.value && unapplied.value) previewTimer = window.setTimeout(preview, 300)
  }

  watch(draft, () => {
    revision++
    if (unapplied.value) notice.value = ''
    schedulePreview()
  }, { deep: true })
  watch(reachable, online => {
    if (online) schedulePreview()
  })
  watch(navigationPending, schedulePreview)

  function save() {
    return run('save', async () => {
      await applyPreview()
      accept(await api.save(), true)
      notice.value = '灯光设置已保存。'
    })
  }

  function revert() {
    return run('revert', async () => {
      if (remoteDirty.value) accept(await api.revert(), true)
      else if (config.value) draft.value = copyLighting(config.value)
      notice.value = '已恢复设备上次保存的设置。'
    })
  }

  function testPalette() {
    return run('test', async () => {
      const enabled = !device.value?.palette_preview
      if (enabled) {
        await applyPreview()
        if (!config.value?.brightness) throw Error('请先提高总亮度。')
      }
      const result = await api.test({ palette: enabled })
      paletteRevision++
      if (device.value) device.value = { ...device.value, palette_preview: result.palette_preview }
    })
  }

  function previewStandby() {
    return run('test', async () => {
      await applyPreview()
      if (!draft.value || draft.value.standby_mode === 'disabled' || draft.value.standby_mode === 'off') {
        throw Error('请先选择一种待机灯效。')
      }
      if (draft.value.light_mode === 'disabled') throw Error('演奏灯光为关闭状态，无法预览待机效果。')
      await api.test({ standby: true })
      notice.value = '正在预览待机效果，约 10 秒后自动恢复。'
    })
  }

  function beforeLeave(event: BeforeUnloadEvent) {
    if (!unapplied.value) return
    event.preventDefault()
    event.returnValue = ''
  }

  if (initial) initialize(initial)

  onMounted(async () => {
    window.addEventListener('beforeunload', beforeLeave)
    if (!initial) await load()
    if (!disposed) void pollStatus()
  })

  onUnmounted(() => {
    disposed = true
    window.removeEventListener('beforeunload', beforeLeave)
    window.clearTimeout(statusTimer)
    window.clearTimeout(previewTimer)
  })

  return { device, draft, dirty, unapplied, remoteDirty, locked, operation, reachable, follow, noteRange, notice, error,
    load, preview, save, revert, testPalette, previewStandby }
}
