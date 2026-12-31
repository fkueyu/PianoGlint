<script setup lang="ts">
import { NFormItem, NSlider, NText } from 'naive-ui'
import InfoHint from './InfoHint.vue'

defineProps<{
  label: string
  min?: number
  max: number
  step?: number
  display: string
  disabled?: boolean
  hint?: string
}>()
const value = defineModel<number>({ required: true })
</script>

<template>
  <NFormItem class="light-slider" :label="label">
    <NSlider :value="value" :min="min" :max="max" :step="step" :disabled="disabled"
      :tooltip="false" :aria-label="label" @update:value="next => value = next" />
    <NText class="light-value" depth="3">{{ display }}</NText>
    <InfoHint v-if="hint" :text="hint" />
  </NFormItem>
</template>
