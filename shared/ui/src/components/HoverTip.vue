<script setup lang="ts">
import { nextTick, onBeforeUnmount, reactive, ref } from 'vue'

const props = withDefaults(
  defineProps<{
    text: string
    align?: 'end' | 'center' | 'start'
  }>(),
  {
    align: 'end',
  },
)

const trigger = ref<HTMLElement | null>(null)
const bubble = ref<HTMLElement | null>(null)
const state = reactive<{ visible: boolean; style: Record<string, string> }>({
  visible: false,
  style: {},
})

function place(): void {
  const host = trigger.value
  if (!host) {
    return
  }
  const rect = host.getBoundingClientRect()
  const width = bubble.value?.offsetWidth || 240
  const height = bubble.value?.offsetHeight || 40
  let left = props.align === 'start' ? rect.left : props.align === 'center' ? rect.left + rect.width / 2 - width / 2 : rect.right - width
  left = Math.max(8, Math.min(left, window.innerWidth - width - 8))
  let top = rect.top - height - 9
  if (top < 8) {
    top = rect.bottom + 9
  }
  if (top + height > window.innerHeight - 8) {
    top = Math.max(8, window.innerHeight - height - 8)
  }
  state.style = { left: `${left}px`, top: `${top}px` }
}

function show(): void {
  state.visible = true
  void nextTick(place)
  window.addEventListener('scroll', hide, true)
  window.addEventListener('resize', hide)
}

function hide(): void {
  state.visible = false
  window.removeEventListener('scroll', hide, true)
  window.removeEventListener('resize', hide)
}

onBeforeUnmount(hide)
</script>

<template>
  <span
    ref="trigger"
    class="hover-tip"
    @mouseenter="show"
    @mouseleave="hide"
    @focusin="show"
    @focusout="hide"
  >
    <slot />
    <Teleport to="body">
      <span
        v-if="text"
        ref="bubble"
        class="hover-tip__bubble"
        :class="{ 'is-visible': state.visible }"
        :style="state.style"
        role="tooltip"
      >{{ text }}</span>
    </Teleport>
  </span>
</template>

<style scoped>
.hover-tip {
  display: inline-flex;
  align-items: center;
  max-width: 100%;
}

.hover-tip__bubble {
  position: fixed;
  z-index: 2400;
  width: max-content;
  max-width: 260px;
  padding: 7px 10px;
  border: 1px solid var(--border-strong);
  border-radius: 8px;
  background: var(--surface-overlay);
  color: var(--text);
  box-shadow: 0 8px 22px var(--shadow);
  font-size: 11.5px;
  font-weight: 450;
  line-height: 1.55;
  text-align: left;
  white-space: normal;
  opacity: 0;
  visibility: hidden;
  transform: translateY(4px);
  pointer-events: none;
  transition:
    opacity 130ms ease,
    transform 130ms ease,
    visibility 0s linear 130ms;
}

.hover-tip__bubble.is-visible {
  opacity: 1;
  visibility: visible;
  transform: translateY(0);
  transition-delay: 140ms, 140ms, 0s;
}
</style>
