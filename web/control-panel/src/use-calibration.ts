import { endpoints } from '../../shared/endpoints.ts'
import { computed, onMounted, onUnmounted, ref } from 'vue'
import { createDeviceApi, type ConfigSnapshot, type DeviceStatus, type SettingsSnapshot } from './device-api.ts'
import { copyMapping, firstNote, hasSameMapping, lastNote, mappingError, noteName, notes, pixelFor, validPixel, type Mapping } from './mapping.ts'

export function useCalibration(initial?: SettingsSnapshot) {
  const api = createDeviceApi()
  const form = ref<Mapping>()
  const applied = ref<Mapping>()
  const device = ref<DeviceStatus>()
  const pending = ref(false)
  const initialized = ref(false)
  const reachable = ref(false)
  const deviceDirty = ref(false)
  const layoutActive = ref(false)
  const selectedNote = ref(60)
  const held = ref<number[]>([])
  const keyboardVisible = ref(false)
  const notice = ref('')
  const error = ref('')
  const localDirty = computed(() => !!form.value && !!applied.value && !hasSameMapping(form.value, applied.value))
  const dirty = computed(() => localDirty.value || deviceDirty.value)
  const canApply = computed(() => !!form.value && reachable.value && !!device.value && !device.value.busy && !pending.value)
  const canTest = computed(() => reachable.value && !!device.value?.led_ready && !pending.value)
  const mapping = computed(() => form.value)
  const appliedPixel = computed(() => applied.value && validPixel(applied.value, selectedNote.value)
    ? pixelFor(applied.value, selectedNote.value) : -1)
  let commandRevision = 0
  let statusTimer: number | undefined
  let keyTimer: number | undefined
  let keySequence: number | undefined
  let readingKeys = false
  let disposed = false
  let pick: { baseline: number | undefined; ready: () => void; resolve: (note: number | null) => void; timer: number } | undefined

  function accept(snapshot: ConfigSnapshot) {
    applied.value = copyMapping(snapshot.config)
    form.value = copyMapping(snapshot.config)
    deviceDirty.value = snapshot.dirty
  }

  async function run(action: () => Promise<void>) {
    if (pending.value) return false
    pending.value = true
    error.value = ''
    notice.value = ''
    commandRevision++
    let succeeded = false
    try { await action(); succeeded = true }
    catch (failure) { error.value = failure instanceof Error ? failure.message : '操作未完成。' }
    finally { pending.value = false; commandRevision++ }
    return succeeded
  }

  async function load() {
    await run(async () => initialize(await api.readSettings()))
    initialized.value = !!form.value
  }

  function initialize({ settings, status }: SettingsSnapshot) {
    accept(settings)
    readStatus(status)
  }

  function readStatus(status: DeviceStatus) {
    device.value = status
    reachable.value = true
    layoutActive.value = status.layout_preview
    syncKeys()
  }

  async function pollStatus() {
    const revision = commandRevision
    try {
      if (!document.hidden) {
        const status = await api.get(endpoints.status)
        if (!pending.value && revision === commandRevision) readStatus(status)
      }
    } catch {
      if (!pending.value && revision === commandRevision) {
        reachable.value = false
        syncKeys()
      }
    } finally {
      if (!disposed) statusTimer = window.setTimeout(pollStatus, 3200)
    }
  }

  function stopPick(note: number | null = null) {
    if (!pick) return
    const current = pick
    pick = undefined
    window.clearTimeout(current.timer)
    current.resolve(note)
  }

  function shouldReadKeys() {
    return !disposed && !document.hidden && reachable.value && device.value?.piano_ready &&
      (keyboardVisible.value || !!pick)
  }

  async function pollKeys() {
    keyTimer = undefined
    if (!shouldReadKeys() || readingKeys) return
    readingKeys = true
    let delay = 140
    const selection = pick
    try {
      const keys = await api.get(endpoints.pianoKey)
      if (!shouldReadKeys()) return
      const newPress = keySequence !== undefined && keySequence !== keys.sequence
      const valid = keys.note >= firstNote && keys.note <= lastNote
      held.value = newPress && valid && !keys.held.includes(keys.note)
        ? [...keys.held, keys.note] : keys.held
      keySequence = keys.sequence
      if (selection && selection === pick) {
        if (selection.baseline === undefined) {
          selection.baseline = keys.sequence
          selection.ready()
        }
        else if (valid && selection.baseline !== keys.sequence) stopPick(keys.note)
      }
    } catch {
      held.value = []
      keySequence = undefined
      delay = 500
    } finally {
      readingKeys = false
      if (shouldReadKeys()) keyTimer = window.setTimeout(pollKeys, delay)
    }
  }

  function syncKeys() {
    if (!shouldReadKeys()) {
      window.clearTimeout(keyTimer)
      keyTimer = undefined
      keySequence = undefined
      held.value = []
      if (document.hidden || !device.value?.piano_ready || !reachable.value) stopPick()
    } else if (keyTimer === undefined && !readingKeys) void pollKeys()
  }

  function setKeyboardVisible(visible: boolean) {
    keyboardVisible.value = visible
    syncKeys()
  }

  function pickPianoKey(ready: () => void) {
    stopPick()
    if (!reachable.value || !device.value?.piano_ready) return Promise.resolve(null)
    return new Promise<number | null>(resolve => {
      pick = { baseline: undefined, ready, resolve, timer: window.setTimeout(() => stopPick(), 12000) }
      syncKeys()
    })
  }

  async function applyMapping() {
    if (!form.value || !localDirty.value) return
    const issue = mappingError(form.value)
    if (issue) throw Error(issue)
    accept(await api.preview(copyMapping(form.value)))
  }

  function toggleLayout() {
    const enabled = !layoutActive.value
    return run(async () => {
      if (enabled) await applyMapping()
      layoutActive.value = !!(await api.test({ layout: enabled })).layout_preview
      notice.value = enabled ? '全键预览已开启。' : '全键预览已关闭。'
    })
  }

  function updateLayout() {
    return run(async () => {
      await applyMapping()
      notice.value = '灯位预览已更新。'
    })
  }

  function testKey(note: number) {
    selectedNote.value = note
    if (!canTest.value || !applied.value || !validPixel(applied.value, note)) return
    const pixel = pixelFor(applied.value, note)
    return run(async () => {
      await api.test({ note, keyboard: true })
      notice.value = noteName(note) + ' · 第 ' + (pixel + 1) + ' 颗灯珠'
    })
  }

  function previewKey(note: number) {
    return run(async () => {
      await applyMapping()
      selectedNote.value = note
      if (applied.value && validPixel(applied.value, note)) {
        await api.test({ note, keyboard: true })
      }
      notice.value = noteName(note) + ' · 灯位预览已更新。'
    })
  }

  function testColors() {
    return run(async () => {
      await applyMapping()
      if (!applied.value) return
      const config = applied.value
      const note = notes.filter(n => validPixel(config, n)).sort((a, b) => Math.abs(a - 60) - Math.abs(b - 60))[0]
      if (note === undefined) throw Error('当前音域没有可试亮的灯位。')
      await api.test({ note, channels: true })
      notice.value = '请核对低音红、中音绿、高音蓝。'
    })
  }

  function save() {
    return run(async () => {
      await applyMapping()
      accept(await api.save())
      notice.value = '校准已保存到设备。'
    })
  }

  function revert() {
    return run(async () => {
      accept(await api.revert())
      notice.value = '已恢复设备上次保存的设置。'
    })
  }

  function beforeLeave(event: BeforeUnloadEvent) {
    if (!localDirty.value) return
    event.preventDefault()
    event.returnValue = ''
  }

  if (initial) {
    initialize(initial)
    initialized.value = true
  }

  onMounted(async () => {
    window.addEventListener('beforeunload', beforeLeave)
    document.addEventListener('visibilitychange', syncKeys)
    if (!initial) await load()
    if (!disposed) void pollStatus()
  })
  onUnmounted(() => {
    disposed = true
    window.clearTimeout(statusTimer)
    syncKeys()
    window.removeEventListener('beforeunload', beforeLeave)
    document.removeEventListener('visibilitychange', syncKeys)
  })

  return {
    mapping, applied, device, pending, initialized, reachable, layoutActive, selectedNote, held,
    notice, error, localDirty, dirty, canApply, canTest, appliedPixel,
    load, setKeyboardVisible, pickPianoKey, stopPick, toggleLayout, updateLayout, testKey, previewKey, testColors, save, revert,
  }
}
