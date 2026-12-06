<script setup lang="ts">
import { computed, ref, watch } from 'vue'
import {
  ElAlert, ElButton, ElCard, ElCol, ElCollapse, ElCollapseItem,
  ElDialog, ElEmpty, ElFooter, ElForm, ElFormItem,
  ElInputNumber, ElMain, ElOption, ElRow, ElSelect,
  ElSkeleton, ElSpace, ElSwitch, ElTag, ElText,
} from 'element-plus'
import type { DeviceStatus, SettingsSnapshot } from './device-api.ts'
import PianoKeyboard from './components/PianoKeyboard.vue'
import {
  automaticPixel, effectiveOverrides, firstNote, lastNote, layoutMap, maxSegments, noteName, notes,
  pixelOrders, pixelFor, pruneAutomaticOverrides, type Segment,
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

</script>

<template>

  <ElMain class="shell-width workstation">
    <div class="page-heading">
      <h1 tabindex="-1">{{ t("灯位校准") }}</h1>
      <ElSpace v-if="mapping" wrap>
        <ElButton :aria-pressed="layoutActive"
          :disabled="layoutActive ? !reachable || pending : !canApply || !canTest"
          @click="toggleLayout">{{ t(layoutActive ? '关闭全键预览' : '全键预览') }}</ElButton>
        <ElButton v-if="layoutActive && localDirty" :disabled="!canApply" @click="updateLayout">{{ t("更新预览") }}</ElButton>
      </ElSpace>
    </div>

    <ElAlert v-if="error" class="page-feedback" :title="t(error)" type="error" show-icon :closable="false" />
    <ElCard v-if="mapping" class="keyboard-card" shadow="never" :aria-label="t('琴键预览')">
      <template #header>
        <div class="keyboard-heading">
          <ElSpace>
            <strong class="selected-note">{{ t(noteName(selectedNote)) }}</strong>
            <ElText type="info" size="small">
              {{ t(appliedPixel >= 0 ? '当前第 ' + (appliedPixel + 1) + ' 颗灯珠' : '当前无有效灯位') }}
            </ElText>
          </ElSpace>
          <ElTag v-if="layoutActive" size="small" type="success" effect="light">{{ t("全键映射") }}</ElTag>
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
      <ElText class="card-help" type="info" size="small">{{ t("每条竖线是琴键对应的灯珠，悬停可看灯珠序号。") }} {{ t(layoutActive
        ? '常亮显示全部映射灯位。点网页琴键或弹实体琴，会临时只显示对应灯位，松开后恢复全键映射。'
        : '点网页琴键试灯。弹实体琴时，屏幕会同步高亮。') }} {{ t("也可用左右方向键选键，回车试亮。") }}</ElText>
    </ElCard>

    <ElRow v-if="mapping && initialized" class="editor-grid" :gutter="16">
      <ElCol :xs="24" :sm="12">
        <ElCard class="editor" shadow="never" aria-labelledby="overall-title">
          <template #header><h2 id="overall-title">{{ t("整体校准") }}</h2></template>
          <ElForm class="setting-form" label-position="left" label-width="112px" @submit.prevent>
            <ElFormItem :label="t('灯珠数量')" for="led-count">
              <ElInputNumber id="led-count" v-model="mapping.count" :min="1" :max="512" :disabled="formDisabled" />
            </ElFormItem>
            <ElFormItem :label="t('起始灯珠')" for="start-pixel">
              <ElInputNumber id="start-pixel" v-model="mapping.start" :min="0" :max="Math.max(0, mapping.count - 1)"
                :disabled="formDisabled" />
            </ElFormItem>
            <ElFormItem :label="t('反转灯带方向')" for="strip-reverse">
              <ElSwitch id="strip-reverse" v-model="mapping.reverse" :disabled="formDisabled" />
            </ElFormItem>
          </ElForm>
          <ElText class="card-help" type="info" size="small">{{ t("起始灯珠是最低键对应的灯珠序号（从 0 开始）。改每米灯珠数只拉伸高音端，不会移动它；反转方向后需改成灯带另一端。") }}</ElText>
          <ElCollapse v-model="advancedPanels" class="advanced">
            <ElCollapseItem name="strip" :title="t('灯带规格与音域')">
              <ElForm class="setting-form" label-position="left" label-width="112px" @submit.prevent>
                <ElFormItem :label="t('每米灯珠数')" for="led-density">
                  <ElInputNumber id="led-density" v-model="mapping.density" :min="30" :max="300" :disabled="formDisabled" />
                </ElFormItem>
                <ElFormItem :label="t('最低琴键')" for="lowest-note">
                  <ElSelect id="lowest-note" v-model="mapping.note_min" :disabled="formDisabled">
                    <ElOption v-for="note in notes" :key="note" :value="note" :label="t(noteName(note))" />
                  </ElSelect>
                </ElFormItem>
                <ElFormItem :label="t('最高琴键')" for="highest-note">
                  <ElSelect id="highest-note" v-model="mapping.note_max" :disabled="formDisabled">
                    <ElOption v-for="note in notes" :key="note" :value="note" :label="t(noteName(note))" />
                  </ElSelect>
                </ElFormItem>
                <ElFormItem :label="t('灯带色序')" for="pixel-order">
                  <ElSelect id="pixel-order" v-model="mapping.pixel_order" :disabled="formDisabled">
                    <ElOption v-for="order in pixelOrders" :key="order" :value="order" :label="t(order)" />
                  </ElSelect>
                </ElFormItem>
              </ElForm>
              <div class="section-actions">
                <ElButton :disabled="!canTest || !canApply" @click="testColors">{{ t("校验红绿蓝") }}</ElButton>
              </div>
            </ElCollapseItem>
          </ElCollapse>
        </ElCard>
      </ElCol>

      <ElCol :xs="24" :sm="12">
        <ElCard class="editor" shadow="never" aria-labelledby="single-title">
          <template #header>
            <div class="section-heading">
              <h2 id="single-title">{{ t("逐键校准") }}</h2>
              <ElSpace wrap :size="4">
                <ElTag v-if="mappedKeys" size="small" type="info" effect="plain">{{ t(mappedKeys) }} {{ t("键独立设置") }}</ElTag>
                <ElTag v-if="redundantKeys" size="small" type="warning" effect="plain">{{ t(redundantKeys) }} {{ t("个自动值") }}</ElTag>
              </ElSpace>
            </div>
          </template>
          <ElForm class="setting-form" label-position="left" label-width="112px" @submit.prevent>
            <ElFormItem :label="t('琴键')" for="note-select">
              <ElSelect id="note-select" v-model="selectedNote" :disabled="formDisabled">
                <ElOption v-for="note in targetNotes" :key="note" :value="note" :label="t(noteName(note))" />
              </ElSelect>
            </ElFormItem>
            <ElFormItem :label="t('灯珠索引')" for="pixel-index">
              <ElInputNumber id="pixel-index" :model-value="pixelIndex" :min="-1" :max="Math.max(0, mapping.count - 1)"
                :disabled="formDisabled" @change="assignPixel" />
            </ElFormItem>
          </ElForm>
          <ElText class="card-help" type="info" size="small">{{ t("索引从 0 开始，−1 表示忽略。独立灯位覆盖整体和分段修正。") }}</ElText>
          <ElSpace v-if="redundantKeys" class="section-actions" wrap>
            <ElText type="info" size="small">{{ t("有") }} {{ t(redundantKeys) }} {{ t("条记录与自动映射相同，没有改变当前灯位。") }}</ElText>
            <ElButton text type="warning" :disabled="formDisabled" @click="cleanAutomaticOverrides">{{ t("清理自动值") }}</ElButton>
          </ElSpace>
          <ElSpace class="section-actions key-actions" wrap>
            <ElSpace wrap>
              <ElButton text :disabled="formDisabled" @click="selectedNote = adjacentKey(-1)">{{ t("上一键") }}</ElButton>
              <ElButton text :disabled="formDisabled" @click="selectedNote = adjacentKey(1)">{{ t("下一键") }}</ElButton>
              <ElButton text :disabled="formDisabled || !manualIndex" @click="restorePixel">{{ t("恢复自动灯位") }}</ElButton>
            </ElSpace>
            <ElSpace wrap>
              <ElButton :disabled="!canApply || !canTest" @click="previewKey(selectedNote)">{{ t("预览此键") }}</ElButton>
              <ElButton type="primary" :disabled="!canApply || !canTest" @click="previewKey(adjacentKey(1))">{{ t("应用并试下一键") }}</ElButton>
            </ElSpace>
          </ElSpace>
        </ElCard>
      </ElCol>

      <ElCol :span="24">
        <ElCard class="editor segments" shadow="never">
          <ElCollapse v-model="openPanels">
            <ElCollapseItem name="segments">
              <template #title>
                <ElSpace><h2>{{ t("分段修正") }}</h2><ElTag size="small" type="info" effect="plain">{{ t(mapping.offsets.length) }} {{ t("段") }}</ElTag></ElSpace>
              </template>
              <ElText class="card-help" type="info" size="small">{{ t("从起始琴键到最高音一起移动，多段修正会叠加。") }}</ElText>
              <ElEmpty v-if="!mapping.offsets.length" :image-size="44" description="还没有分段修正" />
              <ElForm label-position="top" @submit.prevent>
                <ElRow v-for="(segment, index) in mapping.offsets" :key="index" class="segment-row" :gutter="12">
                  <ElCol :xs="12" :sm="6">
                    <ElFormItem :label="t('起始键')" :for="'segment-note-' + index">
                      <ElSelect :id="'segment-note-' + index" :model-value="segment[0] + 1" :disabled="formDisabled"
                        @update:model-value="segment[0] = Number($event) - 1">
                        <ElOption v-for="note in notes" :key="note" :value="note" :label="t(noteName(note))" />
                        <ElOption v-if="segment[0] === lastNote" :value="lastNote + 1" :label="t('最高键之后')" />
                      </ElSelect>
                    </ElFormItem>
                  </ElCol>
                  <ElCol :xs="12" :sm="6">
                    <ElFormItem :label="t('移动方向')" :for="'segment-direction-' + index">
                      <ElSelect :id="'segment-direction-' + index" :model-value="segment[1] < 0 ? -1 : 1" :disabled="formDisabled"
                        @update:model-value="chooseDirection(segment, Number($event))">
                        <ElOption :value="1" :label="t('向低音端')" />
                        <ElOption :value="-1" :label="t('向高音端')" />
                      </ElSelect>
                    </ElFormItem>
                  </ElCol>
                  <ElCol :xs="12" :sm="6">
                    <ElFormItem :label="t('灯珠数')" :for="'segment-amount-' + index">
                      <ElInputNumber :id="'segment-amount-' + index" :model-value="Math.abs(segment[1])" :min="0" :max="512"
                        :disabled="formDisabled" @change="segment[1] = ($event ?? 0) * (segment[1] < 0 ? -1 : 1)" />
                    </ElFormItem>
                  </ElCol>
                  <ElCol :xs="12" :sm="6" class="segment-buttons">
                    <ElSpace wrap>
                      <ElButton text :disabled="formDisabled || !device?.piano_ready" @click="capture(segment)">
                        {{ t(listening === segment ? '取消选键' : '弹琴选键') }}
                      </ElButton>
                      <ElButton text type="danger" :disabled="formDisabled" :aria-label="t('移除第 ' + (index + 1) + ' 段')" @click="removeSegment(index)">{{ t("移除") }}</ElButton>
                    </ElSpace>
                  </ElCol>
                </ElRow>
              </ElForm>
              <div class="section-actions">
                <ElButton :disabled="formDisabled || mapping.offsets.length >= maxSegments" @click="addSegment">{{ t("添加一段") }}</ElButton>
              </div>
              <ElText role="status" type="info" size="small">{{ t(pickStatus) }}</ElText>
            </ElCollapseItem>
          </ElCollapse>
        </ElCard>
      </ElCol>
    </ElRow>

    <ElButton v-else-if="error" :disabled="pending" @click="load">{{ t("重新连接") }}</ElButton>
    <ElSkeleton v-else-if="!mapping" :rows="4" :aria-label="t('正在读取灯位设置')" />
  </ElMain>

  <ElFooter v-if="mapping" class="save-bar">
    <div class="shell-width save-content">
      <ElText role="status" type="info" size="small">{{ t(!reachable ? '设备离线，连接后可保存。' : dirty && notice ? saveStatus + ' · ' + notice : notice || saveStatus) }}</ElText>
      <ElSpace>
        <ElButton text :disabled="!dirty || !canApply" @click="restoreOpen = true">{{ t("撤回修改") }}</ElButton>
        <ElButton type="primary" :disabled="!dirty || !canApply" @click="save">{{ t("保存设置") }}</ElButton>
      </ElSpace>
    </div>
  </ElFooter>

  <ElDialog v-model="restoreOpen" :title="t('撤回未保存设置？')" width="min(360px, calc(100vw - 32px))"
    :close-on-click-modal="false" align-center>
    <ElText>{{ t("灯位会恢复到设备上次保存的设置。") }}</ElText>
    <template #footer>
      <ElSpace>
        <ElButton @click="restoreOpen = false">{{ t("取消") }}</ElButton>
        <ElButton type="primary" @click="restoreOpen = false; revert()">{{ t("撤回修改") }}</ElButton>
      </ElSpace>
    </template>
  </ElDialog>
</template>
