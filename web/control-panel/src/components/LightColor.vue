<script setup lang="ts">
import { NColorPicker } from 'naive-ui'
import { fromHex, toHex, type RGB } from '../lighting.ts'

defineProps<{ label: string; disabled?: boolean }>()
const color = defineModel<RGB>({ required: true })

function update(value: string | null) {
  const next = value && fromHex(value)
  if (next) color.value = next
}
</script>

<template>
  <div class="light-color">
    <NColorPicker :value="toHex(color)" :modes="['hex']" :show-alpha="false" :show-preview="false"
      :disabled="disabled" :aria-label="label" @update:value="update" />
    <span>{{ label }}<small>{{ toHex(color) }}</small></span>
  </div>
</template>
