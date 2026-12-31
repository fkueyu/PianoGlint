<script setup lang="ts">
import { computed, ref, watch } from 'vue'
import {
  NAlert, NButton, NCard, NCollapse, NCollapseItem, NForm, NFormItem, NInputNumber,
  NModal, NRadioButton, NRadioGroup, NSelect, NSkeleton, NSwitch, NText, useMessage, type SelectOption,
} from 'naive-ui'
import type { DeviceStatus, SettingsSnapshot } from './device-api.ts'
import GradientEditor from './components/GradientEditor.vue'
import LightColor from './components/LightColor.vue'
import LightSlider from './components/LightSlider.vue'
import InfoHint from './components/InfoHint.vue'
import { colorModes, lightModes, rainbowPalettes, standbyModes, type FollowLighting, type InheritedPalette, type Lighting, type NoteDensityPalette, type RainbowFlow } from './lighting.ts'
import { noteName } from './mapping.ts'
import { useLighting } from './use-lighting.ts'
import { t } from './i18n.ts'

const props = defineProps<{ initial?: SettingsSnapshot; navigationPending?: boolean }>()
const emit = defineEmits<{ connection: [status: DeviceStatus | undefined, reachable: boolean] }>()

const { device, draft, reachable, operation, locked, dirty, unapplied, remoteDirty, follow, noteRange, error, notice,
  load, preview, save, revert, testPalette, previewStandby } = useLighting(props.initial, () => props.navigationPending === true)
defineExpose({ hasLocalEdits: unapplied, busy: computed(() => !!operation.value) })
watch([device, reachable], ([status, online]) => emit('connection', status, online), { immediate: true })
const restoreOpen = ref(false)
const message = useMessage()
const advanced = ref<string[]>([])
const names = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B']
const scaleModes = ['大调', '小调'].flatMap((mode, octave) => names.map((name, note) => ({
  label: name + ' ' + mode, value: octave * 12 + note,
})))
const zoneNames = ['低音区', '中音区', '高音区']
const activeMode = computed(() => lightModes.find(mode => mode.value === draft.value?.light_mode))
const hasDuration = computed(() => ['fading', 'velocity', 'pedal', 'pulse'].includes(draft.value?.light_mode ?? ''))
const standbyPalette = computed<InheritedPalette>(() => draft.value?.standby_palette ?? { inherit: true, color: [0, 128, 255] })
const rainbowFlow = computed<RainbowFlow>(() => draft.value?.rainbow_flow ?? { enabled: false, speed: 100 })
const adjacentPalette = computed<InheritedPalette>(() => draft.value?.adjacent_palette ?? { inherit: true, color: [0, 128, 255] })
const noteDensityPalette = computed<NoteDensityPalette>(() => draft.value?.note_density_palette ?? { low: [0, 128, 255], high: [255, 72, 32] })
const canTest = computed(() => !!draft.value && reachable.value && !!device.value && !operation.value &&
  (device.value.palette_preview || (device.value.led_ready && !device.value.busy && !device.value.layout_preview)))
const canSave = computed(() => reachable.value && dirty.value && device.value && !device.value.busy && !operation.value)
const saveStatus = computed(() => {
  if (operation.value === 'save') return '正在保存设置'
  if (operation.value === 'preview') return '正在应用预览'
  if (dirty.value && device.value?.busy) return '练琴结束后可保存'
  if (unapplied.value) return '有修改尚未应用'
  return remoteDirty.value ? '预览已应用 · 尚未保存' : '设置已保存'
})
const saveTone = computed(() => {
  if (!reachable.value) return 'danger'
  if (operation.value === 'save' || operation.value === 'preview') return 'busy'
  if (dirty.value || unapplied.value || remoteDirty.value) return 'pending'
  return 'saved'
})

const lightModeOptions = computed<SelectOption[]>(() => lightModes.map(mode => ({ label: t(mode.label), value: mode.value })))
const colorModeOptions = computed<SelectOption[]>(() => colorModes.map(mode => ({ label: t(mode.label), value: mode.value })))
const scaleModeOptions = computed<SelectOption[]>(() => scaleModes.map(mode => ({ label: t(mode.label), value: mode.value })))
const rainbowPaletteOptions = computed<SelectOption[]>(() => rainbowPalettes.map(palette => ({ label: t(palette.label), value: palette.value })))
const standbyModeOptions = computed<SelectOption[]>(() => standbyModes.map(mode => ({ label: t(mode.label), value: mode.value })))
const neighborCountOptions = computed<SelectOption[]>(() => [0, 1, 2, 3].map(count => ({
  label: t(count ? count + ' 颗灯珠' : '不启用'), value: count,
})))
const neighborPaletteOptions = computed<SelectOption[]>(() => [
  { label: t('跟随琴键颜色'), value: 'inherit' },
  { label: t('自定义颜色'), value: 'custom' },
])
const standbyPaletteOptions = computed<SelectOption[]>(() => [
  { label: t('跟随演奏配色'), value: 'performance' },
  { label: t('自定义颜色'), value: 'custom' },
])

function expandedNames(value: string | number | Array<string | number> | null): string[] {
  return (Array.isArray(value) ? value : value === null ? [] : [value]).map(String)
}

function percent(value: number) {
  return Math.round(value * 100 / 255) + '%'
}

function readInteger(value: number | null | undefined, apply: (number: number) => void) {
  if (value !== undefined && value !== null && Number.isInteger(value)) apply(value)
}

function updateFollow(changes: Partial<FollowLighting>) {
  if (draft.value && follow.value) draft.value.follow = { ...follow.value, ...changes }
}

function updateStandbyPalette(changes: Partial<InheritedPalette>) {
  if (draft.value) draft.value.standby_palette = { ...standbyPalette.value, ...changes }
}

function updateRainbowFlow(changes: Partial<RainbowFlow>) {
  if (draft.value) draft.value.rainbow_flow = { ...rainbowFlow.value, ...changes }
}

function updateAdjacentPalette(changes: Partial<InheritedPalette>) {
  if (draft.value) draft.value.adjacent_palette = { ...adjacentPalette.value, ...changes }
}

function updateNoteDensityPalette(changes: Partial<NoteDensityPalette>) {
  if (draft.value) draft.value.note_density_palette = { ...noteDensityPalette.value, ...changes }
}

// The save bar's live region already announces the new state; the toast is the
// visual receipt for the button press, so it only appears on success.
async function saveSettings() {
  if (await save()) message.success(t('灯光设置已保存。'))
}
</script>

<template>
  <main class="shell-width workstation lighting-workstation">
    <header v-if="draft" class="lighting-toolbar">
      <div class="page-heading">
        <h1 tabindex="-1">{{ t("灯光设置") }}</h1>
        <NButton class="preview-toggle" :disabled="!canTest" :loading="operation === 'test'"
          :aria-pressed="!!device?.palette_preview"
          @click="testPalette">{{ t(device?.palette_preview ? '关闭配色预览' : '试亮配色') }}</NButton>
      </div>
    </header>
    <div v-else class="page-heading"><h1 tabindex="-1">{{ t("灯光设置") }}</h1></div>
    <NAlert v-if="error" class="page-feedback" :title="t(error)" type="error" show-icon :closable="false">
      <NButton v-if="unapplied && reachable" text type="primary" :disabled="!!operation" @click="preview">{{ t("重试预览") }}</NButton>
    </NAlert>
    <NAlert v-if="draft && !reachable" class="page-feedback" :title="t('设备离线，请检查 Wi-Fi。')" type="warning" show-icon :closable="false" />
    <NAlert v-if="device?.layout_preview" class="page-feedback" :title="t('灯位常亮预览已开启，请在灯位校准页关闭后再试亮配色。')"
      type="info" show-icon :closable="false" />

    <div v-if="draft && follow" class="editor-grid lighting-grid">
      <div class="lighting-column">
        <NCard id="performance-section" tabindex="-1" class="editor lighting-card" aria-labelledby="performance-title">
          <template #header><h2 id="performance-title">{{ t("演奏") }}</h2></template>
          <NForm class="lighting-form" label-placement="left" :label-width="108" @submit.prevent>
            <NFormItem :label="t('自由演奏亮灯')">
              <NSwitch id="freeplay" :value="draft.freeplay" :disabled="locked" :aria-label="t('自由演奏亮灯')"
                @update:value="value => draft!.freeplay = value === true" />
            </NFormItem>
            <LightSlider v-model="draft.brightness" :label="t('总亮度')" :max="255" :display="t(percent(draft.brightness))" :disabled="locked" />
            <NFormItem :label="t('灯光模式')" :label-props="{ for: 'light-mode' }">
              <NSelect :value="draft.light_mode" :options="lightModeOptions" :disabled="locked" :input-props="{ id: 'light-mode' }"
                @update:value="value => draft!.light_mode = String(value) as Lighting['light_mode']" />
              <NText class="field-help" depth="3">{{ t(activeMode?.detail) }}</NText>
            </NFormItem>
          </NForm>
        </NCard>
        <NCard id="palette-section" tabindex="-1" class="editor lighting-card" aria-labelledby="palette-title">
          <template #header><h2 id="palette-title">{{ t("配色") }}</h2></template>
          <NForm class="lighting-form" label-placement="left" :label-width="108" @submit.prevent>
            <NFormItem :label="t('演奏配色')" :label-props="{ for: 'color-mode' }">
              <NSelect :value="draft.color_mode" :options="colorModeOptions" :disabled="locked" :input-props="{ id: 'color-mode' }"
                @update:value="value => draft!.color_mode = String(value) as Lighting['color_mode']" />
            </NFormItem>
            <NFormItem v-if="draft.color_mode === 'scale'" :label="t('调式')" :label-props="{ for: 'scale-key' }">
              <NSelect :value="draft.scale_key" :options="scaleModeOptions" :disabled="locked" :input-props="{ id: 'scale-key' }"
                @update:value="value => draft!.scale_key = Number(value)" />
            </NFormItem>
            <template v-if="draft.color_mode === 'rainbow'">
              <NFormItem :label="t('调色板')" :label-props="{ for: 'rainbow-palette' }">
                <NSelect :value="draft.rainbow_palette" :options="rainbowPaletteOptions" :disabled="locked" :input-props="{ id: 'rainbow-palette' }"
                  @update:value="value => draft!.rainbow_palette = String(value) as Lighting['rainbow_palette']" />
              </NFormItem>
              <LightSlider :model-value="draft.rainbow_scale" :label="t('色相跨度')" :min="25" :max="200" :step="5"
                :display="t(draft.rainbow_scale + '%')" :disabled="locked" :hint="t('100% 表示整个音域走完一轮调色板。')"
                @update:model-value="value => draft!.rainbow_scale = value" />
              <LightSlider :model-value="draft.rainbow_offset" :label="t('起始色相')" :max="359" :step="1"
                :display="t(draft.rainbow_offset + '°')" :disabled="locked"
                @update:model-value="value => draft!.rainbow_offset = value" />
              <NFormItem :label="t('彩虹流动')">
                <NSwitch id="rainbow-flow" :value="rainbowFlow.enabled" :disabled="locked" :aria-label="t('彩虹流动')"
                  @update:value="enabled => updateRainbowFlow({ enabled: enabled === true })" />
                <InfoHint v-if="rainbowFlow.enabled" :text="t('100% 时约 8 秒转一圈。')" />
              </NFormItem>
              <LightSlider v-if="rainbowFlow.enabled" :model-value="rainbowFlow.speed" :label="t('流动速度')" :min="25" :max="200"
                :display="t(rainbowFlow.speed + '%')" :disabled="locked" @update:model-value="speed => updateRainbowFlow({ speed })" />
            </template>
            <NFormItem v-if="['single', 'gradient', 'scale', 'zones', 'note_density', 'velocity_rainbow'].includes(draft.color_mode)" :label="t('灯光颜色')">
              <div class="swatch-row">
                <LightColor v-if="draft.color_mode === 'single'" v-model="draft.color_a" :label="t('琴键灯')" :disabled="locked" />
                <template v-else-if="['gradient', 'scale', 'velocity_rainbow'].includes(draft.color_mode)">
                  <LightColor v-model="draft.palette_low" :label="t(draft.color_mode === 'scale' ? '调内音' : draft.color_mode === 'velocity_rainbow' ? '轻弹' : '低音')" :disabled="locked" />
                  <LightColor v-model="draft.palette_high" :label="t(draft.color_mode === 'scale' ? '调外音' : draft.color_mode === 'velocity_rainbow' ? '重弹' : '高音')" :disabled="locked" />
                </template>
                <template v-else-if="draft.color_mode === 'note_density'">
                  <LightColor :model-value="noteDensityPalette.low" :label="t('稀疏时')" :disabled="locked"
                    @update:model-value="low => updateNoteDensityPalette({ low })" />
                  <LightColor :model-value="noteDensityPalette.high" :label="t('密集时')" :disabled="locked"
                    @update:model-value="high => updateNoteDensityPalette({ high })" />
                </template>
                <template v-else>
                  <LightColor v-for="(name, index) in zoneNames" :key="name" v-model="draft.zone_colors[index]" :label="t(name)" :disabled="locked" />
                </template>
              </div>
              <InfoHint v-if="draft.color_mode === 'note_density'" :text="t('最近按键越密集，灯光越接近密集时的颜色。')" />
              <InfoHint v-if="draft.color_mode === 'velocity_rainbow'" :text="t('力度从「轻弹」色过渡到「重弹」色。')" />
            </NFormItem>
            <LightSlider v-if="draft.color_mode === 'velocity_rainbow'" :model-value="draft.velocity_curve ?? 0"
              :label="t('力度曲线')" :max="100" :step="5" :display="t((draft.velocity_curve ?? 0) ? draft.velocity_curve + '%' : '线性')"
              :disabled="locked" :hint="t('曲线越大，轻弹越接近重弹色；0 为线性。')"
              @update:model-value="value => draft!.velocity_curve = value" />
            <NFormItem v-if="draft.color_mode === 'gradient' && draft.gradient_stops && noteRange"
              :label="t('渐变色点')" label-placement="top">
              <GradientEditor v-model="draft.gradient_stops" :range="noteRange" :low-color="draft.palette_low"
                :high-color="draft.palette_high" :disabled="locked" />
            </NFormItem>
            <template v-if="draft.color_mode === 'zones'">
              <NFormItem v-for="(name, index) in zoneNames.slice(0, 2)" :key="name" :label="t(name + '末键')"
                :label-props="{ for: 'zone-limit-' + index }">
                <NInputNumber :input-props="{ id: 'zone-limit-' + index }" :value="draft.zone_limits[index]"
                  :min="index ? 22 : 21" :max="index ? 107 : 106" :disabled="locked"
                  @update:value="value => readInteger(value, number => draft!.zone_limits[index] = number)" />
                <NText class="note-limit" depth="3">{{ t(noteName(draft.zone_limits[index])) }}</NText>
              </NFormItem>
            </template>
          </NForm>
          <NCollapse class="lighting-advanced" :expanded-names="advanced" @update:expanded-names="advanced = expandedNames($event)">
            <NCollapseItem name="effects" :title="t('背景与更多灯效')">
              <NForm class="lighting-form" label-placement="left" :label-width="108" @submit.prevent>
                <NFormItem :label="t('背景灯')">
                  <NSwitch id="background-enabled" :value="draft.background_enabled" :disabled="locked" :aria-label="t('背景灯')"
                    @update:value="value => draft!.background_enabled = value === true" />
                  <InfoHint :text="t('关闭后保留颜色和亮度设置。')" />
                </NFormItem>
                <NFormItem :label="t('背景颜色')">
                  <LightColor v-model="draft.background" :label="t('背景灯')" :disabled="locked || !draft.background_enabled" />
                </NFormItem>
                <LightSlider v-model="draft.background_level" :label="t('背景亮度')" :max="100"
                  :display="t(draft.background_level + '%')" :disabled="locked || !draft.background_enabled" />
                <template v-if="draft.light_mode === 'custom'">
                  <NFormItem :label="t('亮度跟随力度')">
                    <NSwitch id="velocity" :value="draft.velocity" :disabled="locked" :aria-label="t('亮度跟随力度')"
                      @update:value="value => draft!.velocity = value === true" />
                  </NFormItem>
                  <LightSlider v-model="draft.fade_ms" :label="t('松键淡出')" :max="2000" :step="50"
                    :display="t(draft.fade_ms ? draft.fade_ms + ' ms' : '松键即灭')" :disabled="locked" />
                </template>
                <LightSlider v-if="hasDuration" v-model="draft.mode_ms"
                  :label="t(draft.light_mode === 'pulse' ? '扩散时长' : draft.light_mode === 'fading' ? '渐隐时长' : '衰减时长')"
                  :min="200" :max="10000" :display="t(draft.mode_ms + ' ms')" :disabled="locked" />
                <LightSlider v-if="draft.light_mode === 'pulse'" v-model="draft.pulse_radius" :label="t('脉冲每侧范围')"
                  :min="1" :max="10" :display="t(draft.pulse_radius + ' 颗')" :disabled="locked" />
                <LightSlider v-if="draft.light_mode === 'pulse'" v-model="draft.pulse_flicker" :label="t('脉冲闪烁')"
                  :max="100" :step="5" :display="t(draft.pulse_flicker ? draft.pulse_flicker + '%' : '关闭')" :disabled="locked" />
                <NFormItem :label="t('邻灯每侧范围')" :label-props="{ for: 'neighbor-count' }">
                  <NSelect :value="draft.adjacent" :options="neighborCountOptions" :disabled="locked" :input-props="{ id: 'neighbor-count' }"
                    @update:value="value => draft!.adjacent = Number(value)" />
                </NFormItem>
                <template v-if="draft.adjacent">
                  <LightSlider v-model="draft.adjacent_level" :label="t('邻灯相对亮度')" :max="100"
                    :display="t(draft.adjacent_level + '%')" :disabled="locked" />
                  <NFormItem :label="t('邻灯配色')" :label-props="{ for: 'neighbor-palette' }">
                    <NSelect :value="adjacentPalette.inherit ? 'inherit' : 'custom'" :options="neighborPaletteOptions" :disabled="locked"
                      :input-props="{ id: 'neighbor-palette' }"
                      @update:value="value => updateAdjacentPalette({ inherit: value === 'inherit' })" />
                    <InfoHint :text="t('弹琴时可查看两侧邻灯的颜色。')" />
                  </NFormItem>
                  <NFormItem v-if="!adjacentPalette.inherit" :label="t('邻灯颜色')">
                    <LightColor :model-value="adjacentPalette.color" :label="t('邻灯')" :disabled="locked"
                      @update:model-value="color => updateAdjacentPalette({ color })" />
                  </NFormItem>
                </template>
              </NForm>
            </NCollapseItem>
          </NCollapse>
        </NCard>
      </div>

      <div class="lighting-side">
        <NCard id="follow-section" tabindex="-1" class="editor lighting-card" aria-labelledby="follow-title">
          <template #header><h2 id="follow-title">{{ t("跟弹提示") }}</h2></template>
          <NForm class="lighting-form" label-placement="left" :label-width="108" @submit.prevent>
            <NRadioGroup class="follow-source" :value="follow.inherit ? 'inherit' : 'custom'" :disabled="locked" :aria-label="t('跟弹灯光来源')"
              @update:value="value => updateFollow({ inherit: value === 'inherit' })">
              <NRadioButton value="inherit">{{ t("沿用自由演奏") }}</NRadioButton>
              <NRadioButton value="custom">{{ t("自定义") }}</NRadioButton>
            </NRadioGroup>
            <NText class="field-help follow-help" depth="3">{{ t(follow.inherit
              ? '提示键沿用自由演奏的配色和亮度。' : '为跟弹提示和错音设置独立颜色。') }}</NText>
            <template v-if="!follow.inherit">
              <LightSlider :model-value="follow.brightness" :label="t('跟弹亮度')" :max="255" :display="t(percent(follow.brightness))"
                :disabled="locked" @update:model-value="value => updateFollow({ brightness: value })" />
              <div class="swatch-row">
                <LightColor :model-value="follow.color_a" :label="t('第一组提示')" :disabled="locked" @update:model-value="color => updateFollow({ color_a: color })" />
                <LightColor :model-value="follow.color_b" :label="t('第二组提示')" :disabled="locked" @update:model-value="color => updateFollow({ color_b: color })" />
                <LightColor :model-value="follow.color_wrong" :label="t('错音')" :disabled="locked" @update:model-value="color => updateFollow({ color_wrong: color })" />
              </div>
            </template>
            <NFormItem :label="t('左右手标记')">
              <div class="swatch-row">
                <LightColor v-model="draft.hand_left_color" :label="t('左手')" :disabled="locked" />
                <LightColor v-model="draft.hand_right_color" :label="t('右手')" :disabled="locked" />
              </div>
              <InfoHint :text="t('音符瀑布、左右手提示和跟弹模式共用。')" />
            </NFormItem>
          </NForm>
        </NCard>

        <NCard id="standby-section" tabindex="-1" class="editor lighting-card" aria-labelledby="standby-title">
          <template #header><h2 id="standby-title">{{ t("灯带待机") }}</h2></template>
          <NForm class="lighting-form" label-placement="left" :label-width="108" @submit.prevent>
            <NFormItem :label="t('空闲时')" :label-props="{ for: 'standby-mode' }">
              <NSelect :value="draft.standby_mode" :options="standbyModeOptions" :disabled="locked" :input-props="{ id: 'standby-mode' }"
                @update:value="value => draft!.standby_mode = String(value) as Lighting['standby_mode']" />
            </NFormItem>
            <NFormItem v-if="draft.standby_mode !== 'disabled'" :label="t('等待时间（秒）')" :label-props="{ for: 'standby-seconds' }">
              <NInputNumber :input-props="{ id: 'standby-seconds' }" :value="draft.standby_seconds" :min="5" :max="3600"
                :disabled="locked" @update:value="value => readInteger(value, number => draft!.standby_seconds = number)" />
              <InfoHint :text="t('弹琴、踩延音踏板或收到 App 提示时恢复灯光。')" />
            </NFormItem>
            <template v-if="!['disabled', 'off'].includes(draft.standby_mode)">
              <LightSlider :model-value="draft.standby_speed ?? 100" :label="t('动画速度')"
                :min="50" :max="200" :step="25" :display="t((draft.standby_speed ?? 100) + '%')" :disabled="locked"
                @update:model-value="speed => draft!.standby_speed = speed" />
              <LightSlider :model-value="draft.standby_brightness ?? 100" :label="t('待机亮度')"
                :min="5" :max="100" :step="5" :display="t((draft.standby_brightness ?? 100) + '%')" :disabled="locked"
                :hint="t('只影响待机动画；100% 为各效果的原定上限。')"
                @update:model-value="level => draft!.standby_brightness = level" />
              <InfoHint v-if="draft.standby_mode === 'rainbow_cycle'" :text="t('彩虹流转使用「按键彩虹」的调色板与色相跨度，配色来源不参与。')" />
              <NFormItem v-if="draft.standby_mode !== 'rainbow_cycle'" :label="t('配色来源')" :label-props="{ for: 'standby-palette' }">
                <NSelect :value="standbyPalette.inherit ? 'performance' : 'custom'" :options="standbyPaletteOptions"
                  :disabled="locked" :input-props="{ id: 'standby-palette' }"
                  @update:value="value => updateStandbyPalette({ inherit: value === 'performance' })" />
              </NFormItem>
              <NFormItem v-if="draft.standby_mode !== 'rainbow_cycle' && !standbyPalette.inherit" :label="t('待机颜色')">
                <LightColor :model-value="standbyPalette.color" :label="t('待机灯')" :disabled="locked"
                  @update:model-value="color => updateStandbyPalette({ color })" />
              </NFormItem>
              <NFormItem :label="t('效果预览')">
                <NButton :loading="operation === 'test'" :disabled="locked || !!device?.palette_preview || !!device?.layout_preview"
                  @click="previewStandby">{{ t("预览待机效果") }}</NButton>
                <InfoHint :text="t('播放约 10 秒，弹琴可提前结束。')" />
              </NFormItem>
            </template>
          </NForm>
        </NCard>
      </div>
    </div>

    <NButton v-else-if="error" :loading="operation === 'load'" @click="load">{{ t("重新连接") }}</NButton>
    <div v-else class="editor-grid lighting-grid" role="status" :aria-label="t('正在读取灯光设置')">
      <div class="lighting-column">
        <div class="skeleton-card">
          <NSkeleton text width="18%" :animated="false" />
          <NSkeleton height="36px" :animated="false" />
          <NSkeleton height="36px" :animated="false" />
          <NSkeleton height="36px" :animated="false" />
        </div>
        <div class="skeleton-card">
          <NSkeleton text width="14%" :animated="false" />
          <NSkeleton height="36px" :animated="false" />
          <NSkeleton height="36px" :animated="false" />
          <NSkeleton height="36px" :animated="false" />
          <NSkeleton height="36px" :animated="false" />
        </div>
      </div>
      <div class="lighting-side">
        <div class="skeleton-card">
          <NSkeleton text width="22%" :animated="false" />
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
  <footer v-if="draft" class="save-bar">
    <div class="shell-width save-content">
      <span class="save-status" role="status" :data-tone="saveTone"><i class="save-dot" aria-hidden="true"></i>{{ t(!reachable ? '设备离线，连接后可保存。' : dirty && notice ? saveStatus + ' · ' + notice : notice || saveStatus) }}</span>
      <div class="save-actions">
        <NButton text :disabled="!dirty || !reachable || !!operation || (remoteDirty && device?.busy)" @click="restoreOpen = true">{{ t("撤回修改") }}</NButton>
        <NButton type="primary" :loading="operation === 'save'" :disabled="!canSave" @click="saveSettings">{{ t("保存设置") }}</NButton>
      </div>
    </div>
  </footer>
  <NModal v-model:show="restoreOpen" preset="dialog" :title="t('撤回灯光修改？')"
    :positive-text="t('撤回修改')" :negative-text="t('取消')"
    :style="{ width: 'min(360px, calc(100vw - 32px))' }"
    @positive-click="restoreOpen = false; revert()">
    <p class="dialog-text">{{ t("灯光将恢复到设备上次保存的设置。") }}</p>
  </NModal>
</template>
