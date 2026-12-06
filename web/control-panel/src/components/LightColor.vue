<script setup lang="ts">
import { ElColorPicker, ElText } from 'element-plus'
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
    <ElColorPicker :model-value="toHex(color)" color-format="hex" :clearable="false" :disabled="disabled"
      :aria-label="label" @update:model-value="update" />
    <span>{{ label }}<ElText type="info" size="small" tag="small">{{ toHex(color) }}</ElText></span>
  </div>
</template>
