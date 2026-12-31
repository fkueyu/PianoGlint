<script setup lang="ts">
import { ref } from 'vue'
import { NPopover } from 'naive-ui'

// Secondary explanations live behind a small info icon so the form keeps only
// the hints that change what the user does next. The button's accessible name
// is the hint itself; click toggles the popover and Escape closes it.
defineProps<{ text: string }>()
const open = ref(false)
</script>

<template>
  <NPopover :show="open" trigger="click" placement="top" :show-arrow="true" :delay="0"
    :content-style="{ maxWidth: '280px', fontSize: '13px', lineHeight: '1.6' }"
    @update:show="value => open = value">
    <template #trigger>
      <button type="button" class="info-hint" :aria-label="text" :aria-expanded="open"
        @keydown.esc="open = false">
        <span class="info-hint-glyph" aria-hidden="true">i</span>
      </button>
    </template>
    <span class="info-hint-text">{{ text }}</span>
  </NPopover>
</template>
