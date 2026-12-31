<script setup lang="ts">
import { computed } from 'vue'
import { ElButton, ElOption, ElSelect, ElText } from 'element-plus'
import { maxGradientStops, toHex, type GradientStop, type RGB } from '../lighting.ts'
import { noteName, notes } from '../mapping.ts'
import LightColor from './LightColor.vue'
import { t } from '../i18n.ts'

const props = defineProps<{ range: { low: number; high: number }; lowColor: RGB; highColor: RGB; disabled: boolean }>()
const stops = defineModel<GradientStop[]>({ required: true })
const inside = (note: number) => note > props.range.low && note < props.range.high

const anchors = computed<GradientStop[]>(() => [
  [props.range.low, props.lowColor],
  ...stops.value.filter(([note]) => inside(note)),
  [props.range.high, props.highColor],
])
const ramp = computed(() => {
  const span = props.range.high - props.range.low
  if (!span) return toHex(props.lowColor)
  const colors = anchors.value.map(([note, color]) => `${toHex(color)} ${(note - props.range.low) * 100 / span}%`)
  return `linear-gradient(90deg, ${colors.join(', ')})`
})
const availableNotes = computed(() => notes.filter(note => inside(note) && !stops.value.some(([used]) => used === note)))

function changeStop(index: number, stop: GradientStop) {
  stops.value = stops.value.map((value, at) => at === index ? stop : value).sort(([a], [b]) => a - b)
}

function addStop() {
  const pairs = anchors.value.slice(1).map((right, index) => ({
    left: anchors.value[index], right,
  }))
  const gap = ({ left, right }: typeof pairs[number]) => right[0] - left[0]
  const pair = pairs.sort((a, b) => gap(b) - gap(a))[0]
  if (!pair || gap(pair) < 2 || stops.value.length >= maxGradientStops) return
  const [left, low] = pair.left
  const [right, high] = pair.right
  const note = Math.floor((left + right) / 2)
  const color = low.map((channel, index) => Math.round(channel + (high[index] - channel) * (note - left) / (right - left))) as RGB
  stops.value = [...stops.value, [note, color] as GradientStop].sort(([a], [b]) => a - b)
}

function removeStop(index: number) {
  stops.value = stops.value.filter((_, at) => at !== index)
}
</script>

<template>
  <div class="gradient-editor">
    <div class="gradient-ramp" :style="{ background: ramp }" aria-hidden="true"></div>
    <div class="gradient-range">
      <ElText size="small" type="info">{{ t(noteName(range.low)) }}</ElText>
      <ElText v-if="range.high !== range.low" size="small" type="info">{{ t(noteName(range.high)) }}</ElText>
    </div>
    <div v-for="([note, color], index) in stops" :key="note" class="gradient-stop">
      <ElSelect :model-value="note" filterable :disabled="disabled" :aria-label="t('渐变色点 ' + (index + 1) + ' 的琴键')"
        @update:model-value="value => changeStop(index, [value, color])">
        <ElOption v-for="key in [...availableNotes, note].sort((a, b) => a - b)" :key="key" :value="key"
          :label="t(noteName(key) + (inside(key) ? '' : '（音域外）'))" />
      </ElSelect>
      <LightColor :model-value="color" :label="t(noteName(note) + ' 颜色')" :disabled="disabled"
        @update:model-value="value => changeStop(index, [note, value])" />
      <ElButton text type="danger" :disabled="disabled" :aria-label="t('移除 ' + noteName(note) + ' 色点')" @click="removeStop(index)">{{ t("移除") }}</ElButton>
    </div>
    <ElButton v-if="availableNotes.length" :disabled="disabled || stops.length >= maxGradientStops"
      @click="addStop">{{ t("添加色点") }}</ElButton>
    <ElText v-if="stops.length >= maxGradientStops" class="field-help" size="small" type="info">{{ t("最多 6 个色点。") }}</ElText>
  </div>
</template>

<style scoped>
.gradient-editor { width: 100%; line-height: 1.4 }
.gradient-ramp { height: 12px; border-radius: var(--pgl-radius-sm); box-shadow: inset 0 0 0 1px var(--pgl-control-border) }
.gradient-range { display: flex; justify-content: space-between; margin: 4px 0 8px }
.gradient-stop { display: flex; flex-wrap: wrap; align-items: center; gap: var(--pgl-action-gap); margin-bottom: var(--pgl-action-gap) }
.gradient-stop .el-select { flex: 1 1 86px; max-width: 140px; min-width: 0 }
.gradient-stop .el-button { padding-inline: 6px }
</style>
