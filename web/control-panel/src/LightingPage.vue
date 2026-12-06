<script setup lang="ts">
import { computed, ref, watch } from 'vue'
import {
  ElAlert, ElButton, ElCard, ElCol, ElCollapse, ElCollapseItem,
  ElDialog, ElFooter, ElForm, ElFormItem, ElInputNumber, ElMain, ElOption,
  ElRadioButton, ElRadioGroup, ElRow, ElSelect, ElSkeleton, ElSpace, ElSwitch, ElText,
} from 'element-plus'
import type { DeviceStatus, SettingsSnapshot } from './device-api.ts'
import GradientEditor from './components/GradientEditor.vue'
import LightColor from './components/LightColor.vue'
import LightSlider from './components/LightSlider.vue'
import { colorModes, lightModes, rainbowPalettes, standbyModes, type FollowLighting, type InheritedPalette, type NoteDensityPalette, type RainbowFlow } from './lighting.ts'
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

function percent(value: number) {
  return Math.round(value * 100 / 255) + '%'
}

function readInteger(value: number | undefined, apply: (number: number) => void) {
  if (value !== undefined && Number.isInteger(value)) apply(value)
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
</script>

<template>
  <ElMain class="shell-width workstation lighting-workstation">
    <header v-if="draft" class="lighting-toolbar">
      <div class="page-heading">
        <h1 tabindex="-1">{{ t("灯光设置") }}</h1>
        <ElButton class="preview-toggle" :disabled="!canTest" :loading="operation === 'test'"
          :aria-pressed="!!device?.palette_preview"
          @click="testPalette">{{ t(device?.palette_preview ? '关闭配色预览' : '试亮配色') }}</ElButton>
      </div>
    </header>
    <div v-else class="page-heading"><h1 tabindex="-1">{{ t("灯光设置") }}</h1></div>
    <ElAlert v-if="error" class="page-feedback" :title="t(error)" type="error" show-icon :closable="false">
      <ElButton v-if="unapplied && reachable" link type="primary" :disabled="!!operation" @click="preview">{{ t("重试预览") }}</ElButton>
    </ElAlert>
    <ElAlert v-if="draft && !reachable" class="page-feedback" :title="t('设备离线，请检查 Wi-Fi。')" type="warning" show-icon :closable="false" />
    <ElAlert v-if="device?.layout_preview" class="page-feedback" :title="t('灯位常亮预览已开启，请在灯位校准页关闭后再试亮配色。')"
      type="info" show-icon :closable="false" />

    <ElRow v-if="draft && follow" :gutter="16" class="editor-grid lighting-grid">
      <ElCol :xs="24" :md="14" class="lighting-column">
        <ElCard id="performance-section" tabindex="-1" class="editor lighting-card" shadow="never" aria-labelledby="performance-title">
          <template #header><h2 id="performance-title">{{ t("演奏") }}</h2></template>
          <ElForm class="lighting-form" label-position="left" label-width="108px" @submit.prevent>
            <ElFormItem :label="t('自由演奏亮灯')" for="freeplay">
              <ElSwitch id="freeplay" v-model="draft.freeplay" :disabled="locked" />
            </ElFormItem>
            <LightSlider v-model="draft.brightness" :label="t('总亮度')" :max="255" :display="t(percent(draft.brightness))" :disabled="locked" />
            <ElFormItem :label="t('灯光模式')" for="light-mode">
              <ElSelect id="light-mode" v-model="draft.light_mode" :disabled="locked">
                <ElOption v-for="mode in lightModes" :key="mode.value" :value="mode.value" :label="t(mode.label)" />
              </ElSelect>
              <ElText class="field-help" type="info" size="small">{{ t(activeMode?.detail) }}</ElText>
            </ElFormItem>
          </ElForm>
        </ElCard>
        <ElCard id="palette-section" tabindex="-1" class="editor lighting-card" shadow="never" aria-labelledby="palette-title">
          <template #header><h2 id="palette-title">{{ t("配色") }}</h2></template>
          <ElForm class="lighting-form" label-position="left" label-width="108px" @submit.prevent>
            <ElFormItem :label="t('演奏配色')" for="color-mode">
              <ElSelect id="color-mode" v-model="draft.color_mode" :disabled="locked">
                <ElOption v-for="mode in colorModes" :key="mode.value" :value="mode.value" :label="t(mode.label)" />
              </ElSelect>
            </ElFormItem>
            <ElFormItem v-if="draft.color_mode === 'scale'" :label="t('调式')" for="scale-key">
              <ElSelect id="scale-key" v-model="draft.scale_key" :disabled="locked">
                <ElOption v-for="mode in scaleModes" :key="mode.value" :value="mode.value" :label="t(mode.label)" />
              </ElSelect>
            </ElFormItem>
            <template v-if="draft.color_mode === 'rainbow'">
              <ElFormItem :label="t('调色板')" for="rainbow-palette">
                <ElSelect id="rainbow-palette" v-model="draft.rainbow_palette" :disabled="locked">
                  <ElOption v-for="palette in rainbowPalettes" :key="palette.value" :value="palette.value" :label="t(palette.label)" />
                </ElSelect>
              </ElFormItem>
              <LightSlider :model-value="draft.rainbow_scale" :label="t('色相跨度')" :min="25" :max="200" :step="5"
                :display="t(draft.rainbow_scale + '%')" :disabled="locked"
                @update:model-value="value => draft!.rainbow_scale = value" />
              <LightSlider :model-value="draft.rainbow_offset" :label="t('起始色相')" :max="359" :step="1"
                :display="t(draft.rainbow_offset + '°')" :disabled="locked"
                @update:model-value="value => draft!.rainbow_offset = value" />
              <ElText class="field-help" type="info" size="small">{{ t("100% 表示整个音域走完一轮调色板。") }}</ElText>
              <ElFormItem :label="t('彩虹流动')" for="rainbow-flow">
                <ElSwitch id="rainbow-flow" :model-value="rainbowFlow.enabled" :disabled="locked"
                  @update:model-value="enabled => updateRainbowFlow({ enabled: enabled === true })" />
                <ElText v-if="rainbowFlow.enabled" class="field-help" type="info" size="small">{{ t("100% 时约 8 秒转一圈。") }}</ElText>
              </ElFormItem>
              <LightSlider v-if="rainbowFlow.enabled" :model-value="rainbowFlow.speed" :label="t('流动速度')" :min="25" :max="200"
                :display="t(rainbowFlow.speed + '%')" :disabled="locked" @update:model-value="speed => updateRainbowFlow({ speed })" />
            </template>
            <ElFormItem v-if="['single', 'gradient', 'scale', 'zones', 'note_density', 'velocity_rainbow'].includes(draft.color_mode)" :label="t('灯光颜色')">
              <ElSpace wrap :size="8">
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
              </ElSpace>
              <ElText v-if="draft.color_mode === 'note_density'" class="field-help" type="info" size="small"> {{ t("最近按键越密集，灯光越接近密集时的颜色。") }} </ElText>
              <ElText v-if="draft.color_mode === 'velocity_rainbow'" class="field-help" type="info" size="small"> {{ t("力度从「轻弹」色过渡到「重弹」色。") }} </ElText>
            </ElFormItem>
            <LightSlider v-if="draft.color_mode === 'velocity_rainbow'" :model-value="draft.velocity_curve ?? 0"
              :label="t('力度曲线')" :max="100" :step="5" :display="t((draft.velocity_curve ?? 0) ? draft.velocity_curve + '%' : '线性')"
              :disabled="locked" @update:model-value="value => draft!.velocity_curve = value" />
            <ElText v-if="draft.color_mode === 'velocity_rainbow'" class="field-help" type="info" size="small"> {{ t("曲线越大，轻弹越接近重弹色；0 为线性。") }} </ElText>
            <ElFormItem v-if="draft.color_mode === 'gradient' && draft.gradient_stops && noteRange"
              :label="t('渐变色点')" label-position="top">
              <GradientEditor v-model="draft.gradient_stops" :range="noteRange" :low-color="draft.palette_low"
                :high-color="draft.palette_high" :disabled="locked" />
            </ElFormItem>
            <template v-if="draft.color_mode === 'zones'">
              <ElFormItem v-for="(name, index) in zoneNames.slice(0, 2)" :key="name" :label="t(name + '末键')" :for="'zone-limit-' + index">
                <ElInputNumber :id="'zone-limit-' + index" :model-value="draft.zone_limits[index]"
                  :min="index ? 22 : 21" :max="index ? 107 : 106" :disabled="locked"
                  @update:model-value="value => readInteger(value, number => draft!.zone_limits[index] = number)" />
                <ElText class="note-limit" type="info" size="small">{{ t(noteName(draft.zone_limits[index])) }}</ElText>
              </ElFormItem>
            </template>
          </ElForm>
          <ElCollapse v-model="advanced" class="lighting-advanced">
            <ElCollapseItem name="effects" :title="t('背景与更多灯效')">
              <ElForm class="lighting-form" label-position="left" label-width="108px" @submit.prevent>
                <ElFormItem :label="t('背景灯')" for="background-enabled">
                  <ElSwitch id="background-enabled" v-model="draft.background_enabled" :disabled="locked" />
                  <ElText class="field-help" type="info" size="small">{{ t('关闭后保留颜色和亮度设置。') }}</ElText>
                </ElFormItem>
                <ElFormItem :label="t('背景颜色')">
                  <LightColor v-model="draft.background" :label="t('背景灯')" :disabled="locked || !draft.background_enabled" />
                </ElFormItem>
                <LightSlider v-model="draft.background_level" :label="t('背景亮度')" :max="100"
                  :display="t(draft.background_level + '%')" :disabled="locked || !draft.background_enabled" />
                <template v-if="draft.light_mode === 'custom'">
                  <ElFormItem :label="t('亮度跟随力度')" for="velocity">
                    <ElSwitch id="velocity" v-model="draft.velocity" :disabled="locked" />
                  </ElFormItem>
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
                <ElFormItem :label="t('邻灯每侧范围')" for="neighbor-count">
                  <ElSelect id="neighbor-count" v-model="draft.adjacent" :disabled="locked">
                    <ElOption v-for="count in [0, 1, 2, 3]" :key="count" :value="count" :label="t(count ? count + ' 颗灯珠' : '不启用')" />
                  </ElSelect>
                </ElFormItem>
                <template v-if="draft.adjacent">
                  <LightSlider v-model="draft.adjacent_level" :label="t('邻灯相对亮度')" :max="100"
                    :display="t(draft.adjacent_level + '%')" :disabled="locked" />
                  <ElFormItem :label="t('邻灯配色')" for="neighbor-palette">
                    <ElSelect id="neighbor-palette" :model-value="adjacentPalette.inherit ? 'inherit' : 'custom'" :disabled="locked"
                      @update:model-value="value => updateAdjacentPalette({ inherit: value === 'inherit' })">
                      <ElOption value="inherit" :label="t('跟随琴键颜色')" />
                      <ElOption value="custom" :label="t('自定义颜色')" />
                    </ElSelect>
                    <ElText class="field-help" type="info" size="small">{{ t("弹琴时可查看两侧邻灯的颜色。") }}</ElText>
                  </ElFormItem>
                  <ElFormItem v-if="!adjacentPalette.inherit" :label="t('邻灯颜色')">
                    <LightColor :model-value="adjacentPalette.color" :label="t('邻灯')" :disabled="locked"
                      @update:model-value="color => updateAdjacentPalette({ color })" />
                  </ElFormItem>
                </template>
              </ElForm>
            </ElCollapseItem>
          </ElCollapse>
        </ElCard>
      </ElCol>

      <ElCol :xs="24" :md="10" class="lighting-side">
        <ElCard id="follow-section" tabindex="-1" class="editor lighting-card" shadow="never" aria-labelledby="follow-title">
          <template #header><h2 id="follow-title">{{ t("跟弹提示") }}</h2></template>
          <ElForm class="lighting-form" label-position="left" label-width="108px" @submit.prevent>
            <ElRadioGroup class="follow-source" :model-value="follow.inherit" :disabled="locked" :aria-label="t('跟弹灯光来源')"
              @update:model-value="value => updateFollow({ inherit: value === true })">
              <ElRadioButton :value="true">{{ t("沿用自由演奏") }}</ElRadioButton>
              <ElRadioButton :value="false">{{ t("自定义") }}</ElRadioButton>
            </ElRadioGroup>
            <ElText class="field-help follow-help" type="info" size="small">{{ t(follow.inherit
              ? '提示键沿用自由演奏的配色和亮度。' : '为跟弹提示和错音设置独立颜色。') }}</ElText>
            <template v-if="!follow.inherit">
              <LightSlider :model-value="follow.brightness" :label="t('跟弹亮度')" :max="255" :display="t(percent(follow.brightness))"
                :disabled="locked" @update:model-value="value => updateFollow({ brightness: value })" />
              <ElSpace wrap :size="8">
                <LightColor :model-value="follow.color_a" :label="t('第一组提示')" :disabled="locked" @update:model-value="color => updateFollow({ color_a: color })" />
                <LightColor :model-value="follow.color_b" :label="t('第二组提示')" :disabled="locked" @update:model-value="color => updateFollow({ color_b: color })" />
                <LightColor :model-value="follow.color_wrong" :label="t('错音')" :disabled="locked" @update:model-value="color => updateFollow({ color_wrong: color })" />
              </ElSpace>
            </template>
            <ElFormItem :label="t('左右手标记')">
              <ElSpace wrap :size="8">
                <LightColor v-model="draft.hand_left_color" :label="t('左手')" :disabled="locked" />
                <LightColor v-model="draft.hand_right_color" :label="t('右手')" :disabled="locked" />
              </ElSpace>
              <ElText class="field-help" type="info" size="small">{{ t("音符瀑布、左右手提示和跟弹模式共用。") }}</ElText>
            </ElFormItem>
          </ElForm>
        </ElCard>

        <ElCard id="standby-section" tabindex="-1" class="editor lighting-card" shadow="never" aria-labelledby="standby-title">
          <template #header><h2 id="standby-title">{{ t("灯带待机") }}</h2></template>
          <ElForm class="lighting-form" label-position="left" label-width="108px" @submit.prevent>
            <ElFormItem :label="t('空闲时')" for="standby-mode">
              <ElSelect id="standby-mode" v-model="draft.standby_mode" :disabled="locked">
                <ElOption v-for="mode in standbyModes" :key="mode.value" :value="mode.value" :label="t(mode.label)" />
              </ElSelect>
            </ElFormItem>
            <ElFormItem v-if="draft.standby_mode !== 'disabled'" :label="t('等待时间（秒）')" for="standby-seconds">
              <ElInputNumber id="standby-seconds" :model-value="draft.standby_seconds" :min="5" :max="3600"
                :disabled="locked" @update:model-value="value => readInteger(value, number => draft!.standby_seconds = number)" />
              <ElText class="field-help" type="info" size="small">{{ t("弹琴、踩延音踏板或收到 App 提示时恢复灯光。") }}</ElText>
            </ElFormItem>
            <template v-if="!['disabled', 'off'].includes(draft.standby_mode)">
              <LightSlider :model-value="draft.standby_speed ?? 100" :label="t('动画速度')"
                :min="50" :max="200" :step="25" :display="t((draft.standby_speed ?? 100) + '%')" :disabled="locked"
                @update:model-value="speed => draft!.standby_speed = speed" />
              <LightSlider :model-value="draft.standby_brightness ?? 100" :label="t('待机亮度')"
                :min="5" :max="100" :step="5" :display="t((draft.standby_brightness ?? 100) + '%')" :disabled="locked"
                @update:model-value="level => draft!.standby_brightness = level" />
              <ElText class="field-help" type="info" size="small">{{ t("只影响待机动画；100% 为各效果的原定上限。") }}</ElText>
              <ElText v-if="draft.standby_mode === 'rainbow_cycle'" class="field-help" type="info" size="small"> {{ t("彩虹流转使用「按键彩虹」的调色板与色相跨度，配色来源不参与。") }} </ElText>
              <ElFormItem v-if="draft.standby_mode !== 'rainbow_cycle'" :label="t('配色来源')" for="standby-palette">
                <ElSelect id="standby-palette" :model-value="standbyPalette.inherit ? 'performance' : 'custom'"
                  :disabled="locked" @update:model-value="value => updateStandbyPalette({ inherit: value === 'performance' })">
                  <ElOption value="performance" :label="t('跟随演奏配色')" />
                  <ElOption value="custom" :label="t('自定义颜色')" />
                </ElSelect>
              </ElFormItem>
              <ElFormItem v-if="draft.standby_mode !== 'rainbow_cycle' && !standbyPalette.inherit" :label="t('待机颜色')">
                <LightColor :model-value="standbyPalette.color" :label="t('待机灯')" :disabled="locked"
                  @update:model-value="color => updateStandbyPalette({ color })" />
              </ElFormItem>
              <ElFormItem :label="t('效果预览')">
                <ElButton :loading="operation === 'test'" :disabled="locked || !!device?.palette_preview || !!device?.layout_preview"
                  @click="previewStandby">{{ t("预览待机效果") }}</ElButton>
                <ElText class="field-help" type="info" size="small">{{ t("播放约 10 秒，弹琴可提前结束。") }}</ElText>
              </ElFormItem>
            </template>
          </ElForm>
        </ElCard>
      </ElCol>
    </ElRow>

    <ElButton v-else-if="error" :loading="operation === 'load'" @click="load">{{ t("重新连接") }}</ElButton>
    <ElSkeleton v-else :rows="4" :aria-label="t('正在读取灯光设置')" />
  </ElMain>
  <ElFooter v-if="draft" class="save-bar">
    <div class="shell-width save-content">
      <ElText role="status" type="info" size="small">{{ t(!reachable ? '设备离线，连接后可保存。' : dirty && notice ? saveStatus + ' · ' + notice : notice || saveStatus) }}</ElText>
      <ElSpace>
        <ElButton text :disabled="!dirty || !reachable || !!operation || (remoteDirty && device?.busy)" @click="restoreOpen = true">{{ t("撤回修改") }}</ElButton>
        <ElButton type="primary" :loading="operation === 'save'" :disabled="!canSave" @click="save">{{ t("保存设置") }}</ElButton>
      </ElSpace>
    </div>
  </ElFooter>
  <ElDialog v-model="restoreOpen" :title="t('撤回灯光修改？')" width="min(360px, calc(100vw - 32px))" append-to-body>
    <ElText>{{ t("灯光将恢复到设备上次保存的设置。") }}</ElText>
    <template #footer>
      <ElButton @click="restoreOpen = false">{{ t("取消") }}</ElButton>
      <ElButton type="primary" @click="restoreOpen = false; revert()">{{ t("撤回修改") }}</ElButton>
    </template>
  </ElDialog>
</template>
