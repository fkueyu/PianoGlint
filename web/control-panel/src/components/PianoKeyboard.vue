<script setup lang="ts">
import { computed, onMounted, onUnmounted, ref, watch } from 'vue'
import { noteName, notes } from '../mapping.ts'
import { t } from '../i18n.ts'

const props = defineProps<{
  held: number[]; selected: number; low: number; high: number; disabled: boolean
  missing: number[]; shared: number[]
  notePixels: Record<number, number>; segmentPixels: number[]
}>()
const emit = defineEmits<{ select: [note: number]; visible: [value: boolean] }>()
const viewport = ref<HTMLElement>()
const keyboard = ref<HTMLElement>()
const focusNote = ref(props.selected)
let observer: IntersectionObserver | undefined

let whiteCount = 0
const keys = notes.map(note => {
  const black = [1, 3, 6, 8, 10].includes(note % 12)
  const position = black ? whiteCount - 0.32 : whiteCount++
  const width = black ? 1.23 : 100 / 52
  return {
    note, black, label: noteName(note), width,
    left: position * 100 / 52 + '%',
    center: (position * 100 / 52 + width / 2) + '%',
  }
})
// One marker per mapped key, placed over that key's center. The old row
// spread all LED pixels evenly across the full keyboard, which made a pixel's
// logical key impossible to read without opening its title.
const markers = computed(() => keys
  .filter(key => props.notePixels[key.note] !== undefined)
  .map(key => ({ ...key, pixel: props.notePixels[key.note] })))

function showNote(note: number, center = false) {
  const scroll = viewport.value
  const key = keyboard.value?.querySelector<HTMLElement>(`[data-note="${note}"]`)
  if (!scroll || !key) return
  if (center || key.offsetLeft < scroll.scrollLeft || key.offsetLeft + key.offsetWidth > scroll.scrollLeft + scroll.clientWidth) {
    scroll.scrollLeft = Math.max(0, key.offsetLeft + key.offsetWidth / 2 - scroll.clientWidth / 2)
  }
}

watch(() => props.held, (held, previous) => {
  const note = held.find(value => !previous.includes(value))
  if (note !== undefined) showNote(note)
})
watch(() => props.selected, note => {
  focusNote.value = note
  showNote(note)
})

function moveFocus(event: KeyboardEvent, note: number) {
  if (event.altKey || event.ctrlKey || event.metaKey || event.shiftKey) return
  let next: number
  switch (event.key) {
    case 'ArrowLeft': next = Math.max(props.low, note - 1); break
    case 'ArrowRight': next = Math.min(props.high, note + 1); break
    case 'Home': next = props.low; break
    case 'End': next = props.high; break
    default: return
  }
  event.preventDefault()
  keyboard.value?.querySelector<HTMLElement>(`[data-note="${next}"]`)?.focus({ preventScroll: true })
  showNote(next)
}

onMounted(() => {
  showNote(props.selected, true)
  if (typeof IntersectionObserver === 'undefined') {
    emit('visible', true)
    return
  }
  observer = new IntersectionObserver(([entry]) => emit('visible', entry.isIntersecting))
  if (viewport.value) observer.observe(viewport.value)
})
onUnmounted(() => {
  observer?.disconnect()
  emit('visible', false)
})
</script>

<template>
  <div ref="viewport" class="piano-scroll">
    <div class="piano-layout">
      <div class="key-leds" aria-hidden="true">
        <span v-for="marker in markers" :key="marker.note" class="key-led"
          :class="{ shared: shared.includes(marker.note), segment: segmentPixels.includes(marker.pixel),
            active: selected === marker.note || held.includes(marker.note) }"
          :style="{ left: marker.center }"
          :title="t(marker.label + ' · 第 ' + (marker.pixel + 1) + ' 颗灯珠')" />
      </div>
      <div ref="keyboard" class="piano" role="group" :aria-label="t('88 键灯位测试')">
        <button v-for="key in keys" :key="key.note" type="button" class="piano-key"
          :class="{ black: key.black, selected: selected === key.note, held: held.includes(key.note),
            'missing-pixel': missing.includes(key.note), 'shared-pixel': shared.includes(key.note) }"
          :style="{ left: key.left }" :data-note="key.note"
          :aria-label="t(key.label + (notePixels[key.note] !== undefined ? '，第 ' + (notePixels[key.note] + 1) + ' 颗灯珠' : '') +
            (missing.includes(key.note) ? '，无灯位' : shared.includes(key.note) ? '，共用灯珠' : ''))"
          :title="t(key.label + (notePixels[key.note] !== undefined ? ' · 第 ' + (notePixels[key.note] + 1) + ' 颗灯珠' : ' · 无灯位'))"
          :aria-pressed="selected === key.note" :disabled="disabled || key.note < low || key.note > high"
          :tabindex="key.note === Math.min(high, Math.max(low, focusNote)) ? 0 : -1"
          @focus="focusNote = key.note" @keydown="moveFocus($event, key.note)"
          @click="emit('select', key.note)">
          <span v-if="key.note % 12 === 0">{{ t(key.label) }}</span>
        </button>
      </div>
    </div>
  </div>
</template>
