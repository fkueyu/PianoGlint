<script setup lang="ts">
import { computed, ref, watch } from 'vue'
import {
  NAlert, NButton, NButtonGroup, NCard, NCollapse, NCollapseItem, NEmpty, NForm, NFormItem,
  NInputNumber, NModal, NSelect, NSkeleton, NSwitch, NTag, NText, useMessage, type SelectOption,
} from 'naive-ui'
import type { DeviceStatus, SettingsSnapshot } from './device-api.ts'
import PianoKeyboard from './components/PianoKeyboard.vue'
import InfoHint from './components/InfoHint.vue'
import {
  automaticPixel, effectiveOverrides, firstNote, lastNote, layoutMap, maxSegments, noteName, notes,
  pixelOrders, pixelFor, pruneAutomaticOverrides, type PixelOrder, type Segment,
} from './mapping.ts'
import { useCalibration } from './use-calibration.ts'
import { t } from './i18n.ts'

const props = defineProps<{ initial?: SettingsSnapshot; navigationPending?: boolean }>()
const emit = defineEmits<{ connection: [status: DeviceStatus | undefined, reachable: boolean] }>()

const {
  mapping, device, pending, initialized, reachable, layoutActive, selectedNote, held, notice, error,
  localDirty, dirty, canApply, canTest, appliedPixel, load, setKeyboardVisible,
  pickPianoKey, stopPick, toggleLayout, updateLayout, testKey, previewKey, testColors, save, revert,
} = useCalibration(props.initial)
watch([device, reachable], ([status, online]) => emit('connection', status, online), { immediate: true })

const restoreOpen = ref(false)
const message = useMessage()
const openPanels = ref<string[]>([])
const advancedPanels = ref<string[]>([])
const listening = ref<Segment>()
defineExpose({ hasLocalEdits: localDirty, busy: computed(() => pending.value || !!listening.value) })
const pickStatus = ref('')
const formDisabled = computed(() => pending.value || !reachable.value)
const pixelIndex = computed(() => mapping.value ? pixelFor(mapping.value, selectedNote.value) : -1)
const layout = computed(() => mapping.value ? layoutMap(mapping.value) : undefined)
const notePixels = computed(() => {
  const result: Record<number, number> = {}
  layout.value?.pixels.forEach((found, pixel) => {
    for (const note of found) result[note] = pixel
  })
  return result
})
const segmentPixels = computed(() => [...(layout.value?.segmentStarts.keys() ?? [])])
const manualIndex = computed(() => !!mapping.value &&
  Object.hasOwn(mapping.value.note_map, selectedNote.value) &&
  mapping.value.note_map[selectedNote.value] !== automaticPixel(mapping.value, selectedNote.value))
const targetNotes = computed(() => mapping.value
  ? notes.filter(note => note >= mapping.value!.note_min && note <= mapping.value!.note_max)
  : notes)
const mappedKeys = computed(() => mapping.value ? effectiveOverrides(mapping.value).length : 0)
const redundantKeys = computed(() => mapping.value
  ? Object.keys(mapping.value.note_map).length - mappedKeys.value
  : 0)
const saveStatus = computed(() => localDirty.value ? '有修改尚未应用' : dirty.value ? '预览已应用 · 尚未保存' : '设置已保存')
const keyboardHint = computed(() => [
  t('每条竖线是琴键对应的灯珠，悬停可看灯珠序号。'),
  layoutActive.value ? t('常亮显示全部映射灯位。点网页琴键或弹实体琴，会临时只显示对应灯位，松开后恢复全键映射。') : '',
].filter(Boolean).join(' '))
const saveTone = computed(() => {
  if (!reachable.value) return 'danger'
  if (pending.value) return 'busy'
  if (localDirty.value || dirty.value) return 'pending'
  return 'saved'
})

const noteOptions = computed<SelectOption[]>(() => notes.map(note => ({ label: t(noteName(note)), value: note })))
const targetNoteOptions = computed<SelectOption[]>(() => targetNotes.value.map(note => ({ label: t(noteName(note)), value: note })))
const pixelOrderOptions = computed<SelectOption[]>(() => pixelOrders.map(order => ({ label: t(order), value: order })))
const directionOptions = computed<SelectOption[]>(() => [
  { label: t('向低音端'), value: 1 },
  { label: t('向高音端'), value: -1 },
])

function expandedNames(value: string | number | Array<string | number> | null): string[] {
  return (Array.isArray(value) ? value : value === null ? [] : [value]).map(String)
}

function readInteger(value: number | null | undefined, apply: (number: number) => void) {
  if (value !== undefined && value !== null && Number.isInteger(value)) apply(value)
}

function segmentNoteOptions(segment: Segment) {
  return segment[0] === lastNote
    ? [...noteOptions.value, { label: t('最高键之后'), value: lastNote + 1 }]
    : noteOptions.value
}

watch(localDirty, changed => { if (changed) notice.value = '' })
watch(mapping, () => {
  if (!listening.value) return
  listening.value = undefined
  stopPick()
})
watch(targetNotes, allowed => {
  if (allowed.length && !allowed.includes(selectedNote.value)) selectedNote.value = allowed[0]
})

function assignPixel(index: number | undefined) {
  if (!mapping.value || index === undefined) return
  if (index === automaticPixel(mapping.value, selectedNote.value)) {
    delete mapping.value.note_map[selectedNote.value]
  } else {
    mapping.value.note_map[selectedNote.value] = index
  }
}

function restorePixel() {
  if (mapping.value) delete mapping.value.note_map[selectedNote.value]
}

function cleanAutomaticOverrides() {
  if (!mapping.value) return
  const count = pruneAutomaticOverrides(mapping.value)
  notice.value = count ? '已清理 ' + count + ' 个自动值，保存设置后生效。' : '没有需要清理的自动值。'
}

// A four-step progress strip makes the calibration sequence visible without
// adding a wizard or hiding any controls. Completion is derived from the same
// state as the save bar, so it never claims work the device has not accepted.
const calibrationSteps = computed(() => {
  const overrides = Object.keys(mapping.value?.note_map ?? {}).length
  const states = [
    { key: 'params', label: '整体参数', target: '#overall-title', done: layoutActive.value || dirty.value || localDirty.value },
    { key: 'preview', label: '全键预览', target: '.piano-key[tabindex="0"]', done: layoutActive.value || overrides > 0 },
    { key: 'keys', label: '逐键修正（按需）', target: '#single-title', done: overrides > 0 },
    { key: 'save', label: '应用并保存', target: '.save-bar .n-button--primary-type', done: initialized.value && !dirty.value },
  ]
  let firstTodo = ''
  return states.map(step => {
    if (!step.done && !firstTodo) firstTodo = step.key
    return { ...step, current: step.key === firstTodo }
  })
})

function focusStep(target: string) {
  const el = document.querySelector<HTMLElement>(target)
  if (!el) return
  el.scrollIntoView({ block: 'center' })
  el.focus({ preventScroll: true })
}

function adjacentKey(step: number) {
  const allowed = targetNotes.value
  const index = allowed.indexOf(selectedNote.value)
  return index < 0 ? selectedNote.value : allowed[Math.max(0, Math.min(allowed.length - 1, index + step))]
}

async function capture(segment: Segment) {
  if (listening.value === segment) {
    listening.value = undefined
    pickStatus.value = ''
    stopPick()
    return
  }
  listening.value = segment
  pickStatus.value = '正在准备读取琴键…'
  const note = await pickPianoKey(() => { pickStatus.value = '请弹一下要作为起点的琴键。' })
  if (listening.value !== segment) return
  listening.value = undefined
  if (note === null) {
    pickStatus.value = '没收到琴键，可以再试或从列表选择。'
  } else if (mapping.value?.offsets.includes(segment)) {
    segment[0] = note - 1
    pickStatus.value = '已选 ' + noteName(note) + '。'
  }
}

function addSegment() {
  if (!mapping.value || mapping.value.offsets.length >= maxSegments) return
  mapping.value.offsets.push([selectedNote.value - 1, 1])
  const segment = mapping.value.offsets.at(-1)
  if (device.value?.piano_ready && segment) void capture(segment)
}

function removeSegment(index: number) {
  if (!mapping.value) return
  if (listening.value === mapping.value.offsets[index]) {
    listening.value = undefined
    pickStatus.value = ''
    stopPick()
  }
  mapping.value.offsets.splice(index, 1)
}

function chooseDirection(segment: Segment, direction: number) {
  segment[1] = direction * Math.max(1, Math.abs(segment[1]))
}

// The save bar's live region already announces the new state; the toast is the
// visual receipt for the button press, so it only appears on success.
async function saveSettings() {
  if (await save()) message.success(t('校准已保存到设备。'))
}

</script>

<template>

  <main class="shell-width workstation">
    <div class="page-heading">
      <h1 tabindex="-1">{{ t("灯位校准") }}</h1>
      <div v-if="mapping" class="heading-actions">
        <NButton :aria-pressed="layoutActive"
          :disabled="layoutActive ? !reachable || pending : !canApply || !canTest"
          @click="toggleLayout">{{ t(layoutActive ? '关闭全键预览' : '全键预览') }}</NButton>
        <NButton v-if="layoutActive && localDirty" :disabled="!canApply" @click="updateLayout">{{ t("更新预览") }}</NButton>
      </div>
    </div>

    <NAlert v-if="error" class="page-feedback" :title="t(error)" type="error" show-icon :closable="false" />
    <nav v-if="mapping" class="calibration-steps" :aria-label="t('校准步骤')">
      <button v-for="(step, index) in calibrationSteps" :key="step.key" type="button" class="calibration-step"
        :data-state="step.done ? 'done' : step.current ? 'current' : 'todo'"
        :aria-current="step.current ? 'step' : undefined" @click="focusStep(step.target)">
        <span class="step-index" aria-hidden="true">{{ step.done ? '✓' : index + 1 }}</span>
        <span>{{ t(step.label) }}</span>
      </button>
    </nav>
    <NCard v-if="mapping" class="keyboard-card" :aria-label="t('琴键预览')">
      <template #header>
        <div class="keyboard-heading">
          <div class="keyboard-meta">
            <strong class="selected-note">{{ t(noteName(selectedNote)) }}</strong>
            <NText depth="3">
              {{ t(appliedPixel >= 0 ? '当前第 ' + (appliedPixel + 1) + ' 颗灯珠' : '当前无有效灯位') }}
            </NText>
            <InfoHint :text="keyboardHint" />
          </div>
          <NTag v-if="layoutActive" size="small" type="success" :bordered="false">{{ t("全键映射") }}</NTag>
        </div>
      </template>
      <PianoKeyboard v-if="layout" :held="held" :selected="selectedNote" :low="mapping.note_min" :high="mapping.note_max"
        :missing="layout.missing" :shared="layout.shared" :note-pixels="notePixels" :segment-pixels="segmentPixels"
        :disabled="!reachable" @select="testKey" @visible="setKeyboardVisible" />
      <div v-if="layout" class="strip-legend">
        <span>{{ t(mapping.count) }} {{ t("颗灯珠") }}{{ t(localDirty ? ' · 草稿' : '') }}</span>
        <span v-if="localDirty">{{ t(pixelIndex >= 0 && pixelIndex < mapping.count ? '修改后第 ' + (pixelIndex + 1) + ' 颗' : '修改后无灯位') }}</span>
        <span v-if="layout.missing.length" class="missing-key">{{ t(layout.missing.length) }} {{ t("键无灯位") }}</span>
        <span v-if="layout.shared.length" class="shared-key">{{ t(layout.shared.length) }} {{ t("键共用灯珠") }}</span>
        <span v-if="layout.segmentStarts.size" class="segment-key">{{ t("分段起点") }}</span>
      </div>
      <NText class="card-help" depth="3">{{ t("点网页琴键试灯。弹实体琴时，屏幕会同步高亮。") }} {{ t("也可用左右方向键选键，回车试亮。") }}</NText>
    </NCard>

    <div v-if="mapping && initialized" class="editor-grid calibration-grid">
      <NCard class="editor" aria-labelledby="overall-title">
        <template #header>
          <div class="title-with-hint">
            <h2 id="overall-title" tabindex="-1">{{ t("整体校准") }}</h2>
            <InfoHint :text="t('起始灯珠是最低键对应的灯珠序号（从 0 开始）。改每米灯珠数只拉伸高音端，不会移动它；反转方向后需改成灯带另一端。')" />
          </div>
        </template>
        <NForm class="setting-form" label-placement="left" :label-width="112" @submit.prevent>
          <NFormItem :label="t('灯珠数量')" :label-props="{ for: 'led-count' }">
            <NInputNumber :input-props="{ id: 'led-count' }" :value="mapping.count" :min="1" :max="512" :disabled="formDisabled"
              @update:value="value => readInteger(value, number => mapping!.count = number)" />
          </NFormItem>
          <NFormItem :label="t('起始灯珠')" :label-props="{ for: 'start-pixel' }">
            <NInputNumber :input-props="{ id: 'start-pixel' }" :value="mapping.start" :min="0" :max="Math.max(0, mapping.count - 1)"
              :disabled="formDisabled" @update:value="value => readInteger(value, number => mapping!.start = number)" />
          </NFormItem>
          <NFormItem :label="t('反转灯带方向')">
            <NSwitch :value="mapping.reverse" :disabled="formDisabled" :aria-label="t('反转灯带方向')"
              @update:value="value => mapping!.reverse = value === true" />
          </NFormItem>
        </NForm>
        <NCollapse :expanded-names="advancedPanels" class="advanced" @update:expanded-names="advancedPanels = expandedNames($event)">
          <NCollapseItem name="strip" :title="t('灯带规格与音域')">
            <NForm class="setting-form" label-placement="left" :label-width="112" @submit.prevent>
              <NFormItem :label="t('每米灯珠数')" :label-props="{ for: 'led-density' }">
                <NInputNumber :input-props="{ id: 'led-density' }" :value="mapping.density" :min="30" :max="300"
                  :disabled="formDisabled" @update:value="value => readInteger(value, number => mapping!.density = number)" />
              </NFormItem>
              <NFormItem :label="t('最低琴键')" :label-props="{ for: 'lowest-note' }">
                <NSelect :input-props="{ id: 'lowest-note' }" :value="mapping.note_min" :options="noteOptions"
                  :disabled="formDisabled" @update:value="value => mapping!.note_min = Number(value)" />
              </NFormItem>
              <NFormItem :label="t('最高琴键')" :label-props="{ for: 'highest-note' }">
                <NSelect :input-props="{ id: 'highest-note' }" :value="mapping.note_max" :options="noteOptions"
                  :disabled="formDisabled" @update:value="value => mapping!.note_max = Number(value)" />
              </NFormItem>
              <NFormItem :label="t('灯带色序')" :label-props="{ for: 'pixel-order' }">
                <NSelect :input-props="{ id: 'pixel-order' }" :value="mapping.pixel_order" :options="pixelOrderOptions"
                  :disabled="formDisabled" @update:value="value => mapping!.pixel_order = String(value) as PixelOrder" />
              </NFormItem>
            </NForm>
            <div class="section-actions">
              <NButton :disabled="!canTest || !canApply" @click="testColors">{{ t("校验红绿蓝") }}</NButton>
            </div>
          </NCollapseItem>
        </NCollapse>
      </NCard>

      <NCard class="editor" aria-labelledby="single-title">
        <template #header>
          <div class="section-heading">
            <div class="title-with-hint">
              <h2 id="single-title" tabindex="-1">{{ t("逐键校准") }}</h2>
              <InfoHint :text="t('索引从 0 开始，−1 表示忽略。独立灯位覆盖整体和分段修正。')" />
            </div>
            <div class="section-tags">
              <NTag v-if="mappedKeys" size="small" type="info">{{ t(mappedKeys) }} {{ t("键独立设置") }}</NTag>
              <NTag v-if="redundantKeys" size="small" type="warning">{{ t(redundantKeys) }} {{ t("个自动值") }}</NTag>
            </div>
          </div>
        </template>
        <NForm class="setting-form" label-placement="left" :label-width="112" @submit.prevent>
          <NFormItem :label="t('琴键')" :label-props="{ for: 'note-select' }">
            <NSelect :input-props="{ id: 'note-select' }" :value="selectedNote" :options="targetNoteOptions"
              :disabled="formDisabled" @update:value="value => selectedNote = Number(value)" />
          </NFormItem>
          <NFormItem :label="t('灯珠索引')" :label-props="{ for: 'pixel-index' }">
            <NInputNumber :input-props="{ id: 'pixel-index' }" :value="pixelIndex" :min="-1" :max="Math.max(0, mapping.count - 1)"
              :disabled="formDisabled" @update:value="value => readInteger(value, assignPixel)" />
          </NFormItem>
        </NForm>
        <div v-if="redundantKeys" class="section-actions">
          <NText depth="3">{{ t("有") }} {{ t(redundantKeys) }} {{ t("条记录与自动映射相同，没有改变当前灯位。") }}</NText>
          <NButton text type="warning" :disabled="formDisabled" @click="cleanAutomaticOverrides">{{ t("清理自动值") }}</NButton>
        </div>
        <div class="section-actions key-actions">
          <NButtonGroup class="action-group">
            <NButton text :disabled="formDisabled" @click="selectedNote = adjacentKey(-1)">{{ t("上一键") }}</NButton>
            <NButton text :disabled="formDisabled" @click="selectedNote = adjacentKey(1)">{{ t("下一键") }}</NButton>
            <NButton text :disabled="formDisabled || !manualIndex" @click="restorePixel">{{ t("恢复自动灯位") }}</NButton>
          </NButtonGroup>
          <NButtonGroup class="action-group">
            <NButton :disabled="!canApply || !canTest" @click="previewKey(selectedNote)">{{ t("预览此键") }}</NButton>
            <NButton type="primary" :disabled="!canApply || !canTest" @click="previewKey(adjacentKey(1))">{{ t("应用并试下一键") }}</NButton>
          </NButtonGroup>
        </div>
      </NCard>

      <NCard class="editor segments calibration-segments">
        <NCollapse :expanded-names="openPanels" @update:expanded-names="openPanels = expandedNames($event)">
          <NCollapseItem name="segments">
            <template #header>
              <div class="segments-heading">
                <h2>{{ t("分段修正") }}</h2>
                <InfoHint :text="t('从起始琴键到最高音一起移动，多段修正会叠加。')" />
                <NTag size="small" type="info">{{ t(mapping.offsets.length) }} {{ t("段") }}</NTag>
              </div>
            </template>
            <NEmpty v-if="!mapping.offsets.length" size="small" :description="t('还没有分段修正')" />
            <NForm label-placement="top" @submit.prevent>
              <div v-for="(segment, index) in mapping.offsets" :key="index" class="segment-row">
                <NFormItem :label="t('起始键')" :label-props="{ for: 'segment-note-' + index }">
                  <NSelect :input-props="{ id: 'segment-note-' + index }" :value="segment[0] + 1" :options="segmentNoteOptions(segment)"
                    :disabled="formDisabled" @update:value="value => segment[0] = Number(value) - 1" />
                </NFormItem>
                <NFormItem :label="t('移动方向')" :label-props="{ for: 'segment-direction-' + index }">
                  <NSelect :input-props="{ id: 'segment-direction-' + index }" :value="segment[1] < 0 ? -1 : 1"
                    :options="directionOptions" :disabled="formDisabled"
                    @update:value="value => chooseDirection(segment, Number(value))" />
                </NFormItem>
                <NFormItem :label="t('灯珠数')" :label-props="{ for: 'segment-amount-' + index }">
                  <NInputNumber :input-props="{ id: 'segment-amount-' + index }" :value="Math.abs(segment[1])" :min="0" :max="512"
                    :disabled="formDisabled"
                    @update:value="value => readInteger(value, amount => segment[1] = amount * (segment[1] < 0 ? -1 : 1))" />
                </NFormItem>
                <NButtonGroup class="segment-buttons">
                  <NButton text :disabled="formDisabled || !device?.piano_ready" @click="capture(segment)">
                    {{ t(listening === segment ? '取消选键' : '弹琴选键') }}
                  </NButton>
                  <NButton text type="error" :disabled="formDisabled" :aria-label="t('移除第 ' + (index + 1) + ' 段')" @click="removeSegment(index)">{{ t("移除") }}</NButton>
                </NButtonGroup>
              </div>
            </NForm>
            <div class="section-actions">
              <NButton :disabled="formDisabled || mapping.offsets.length >= maxSegments" @click="addSegment">{{ t("添加一段") }}</NButton>
            </div>
            <NText role="status" depth="3">{{ t(pickStatus) }}</NText>
          </NCollapseItem>
        </NCollapse>
      </NCard>
    </div>

    <NButton v-else-if="error" :disabled="pending" @click="load">{{ t("重新连接") }}</NButton>
    <div v-else-if="!mapping" class="skeleton-stack" role="status" :aria-label="t('正在读取灯位设置')">
      <div class="skeleton-card">
        <NSkeleton text width="22%" :animated="false" />
        <NSkeleton height="96px" :animated="false" />
        <NSkeleton text width="48%" :animated="false" />
      </div>
      <div class="editor-grid calibration-grid">
        <div class="skeleton-card">
          <NSkeleton text width="26%" :animated="false" />
          <NSkeleton height="36px" :animated="false" />
          <NSkeleton height="36px" :animated="false" />
          <NSkeleton height="36px" :animated="false" />
        </div>
        <div class="skeleton-card">
          <NSkeleton text width="20%" :animated="false" />
          <NSkeleton height="36px" :animated="false" />
          <NSkeleton height="36px" :animated="false" />
        </div>
      </div>
    </div>
  </main>

  <footer v-if="mapping" class="save-bar">
    <div class="shell-width save-content">
      <span class="save-status" role="status" :data-tone="saveTone"><i class="save-dot" aria-hidden="true"></i>{{ t(!reachable ? '设备离线，连接后可保存。' : dirty && notice ? saveStatus + ' · ' + notice : notice || saveStatus) }}</span>
      <div class="save-actions">
        <NButton text :disabled="!dirty || !canApply" @click="restoreOpen = true">{{ t("撤回修改") }}</NButton>
        <NButton type="primary" :disabled="!dirty || !canApply" @click="saveSettings">{{ t("保存设置") }}</NButton>
      </div>
    </div>
  </footer>

  <NModal v-model:show="restoreOpen" preset="dialog" :title="t('撤回未保存设置？')"
    :positive-text="t('撤回修改')" :negative-text="t('取消')"
    :style="{ width: 'min(360px, calc(100vw - 32px))' }"
    @positive-click="restoreOpen = false; revert()">
    <p class="dialog-text">{{ t("灯位会恢复到设备上次保存的设置。") }}</p>
  </NModal>
</template>
