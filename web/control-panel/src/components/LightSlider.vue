<script setup lang="ts">
import { ElFormItem, ElSlider, ElText } from 'element-plus'

defineProps<{
  label: string
  min?: number
  max: number
  step?: number
  display: string
  disabled?: boolean
}>()
const value = defineModel<number>({ required: true })
</script>

<template>
  <ElFormItem class="light-slider" :label="label">
    <ElSlider v-model="value" :min="min" :max="max" :step="step" :disabled="disabled"
      :show-tooltip="false" :aria-label="label" />
    <ElText class="light-value" type="info">{{ display }}</ElText>
  </ElFormItem>
</template>
