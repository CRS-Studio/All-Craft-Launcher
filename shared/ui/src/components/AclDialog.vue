<script setup lang="ts">
import { nextTick, onBeforeUnmount, ref, useId, watch } from 'vue'
import AclIcon from './AclIcon.vue'

const props = withDefaults(
  defineProps<{
    open: boolean
    title: string
    subtitle?: string
    width?: string
  }>(),
  {
    subtitle: '',
    width: '760px',
  },
)

const emit = defineEmits<{
  close: []
}>()

const panel = ref<HTMLElement | null>(null)
const headingId = useId()
let previousFocus: HTMLElement | null = null
const dragOffset = { x: 0, y: 0 }
let dragFrame = 0
let dragState: {
  id: number
  x: number
  y: number
  originLeft: number
  originTop: number
  width: number
  height: number
  startOffsetX: number
  startOffsetY: number
  nextX: number
  nextY: number
} | null = null

function focusableElements(): HTMLElement[] {
  if (!panel.value) {
    return []
  }
  return Array.from(
    panel.value.querySelectorAll<HTMLElement>(
      'button:not([disabled]), [href], input:not([disabled]), select:not([disabled]), textarea:not([disabled]), [tabindex]:not([tabindex="-1"])',
    ),
  ).filter((element) => element.offsetParent !== null)
}

function applyDragOffset(): void {
  if (!panel.value) {
    return
  }
  panel.value.style.setProperty('--drag-x', `${dragOffset.x}px`)
  panel.value.style.setProperty('--drag-y', `${dragOffset.y}px`)
}

function flushDragFrame(): void {
  dragFrame = 0
  if (!dragState) {
    return
  }
  dragOffset.x = dragState.nextX
  dragOffset.y = dragState.nextY
  applyDragOffset()
}

function startDrag(event: PointerEvent): void {
  if (event.button !== 0 || !panel.value) {
    return
  }
  const target = event.target instanceof HTMLElement ? event.target : null
  if (target?.closest('button, input, textarea, select, a')) {
    return
  }
  const rect = panel.value.getBoundingClientRect()
  dragState = {
    id: event.pointerId,
    x: event.clientX,
    y: event.clientY,
    originLeft: rect.left - dragOffset.x,
    originTop: rect.top - dragOffset.y,
    width: rect.width,
    height: rect.height,
    startOffsetX: dragOffset.x,
    startOffsetY: dragOffset.y,
    nextX: dragOffset.x,
    nextY: dragOffset.y,
  }
  ;(event.currentTarget as HTMLElement).setPointerCapture(event.pointerId)
  panel.value.classList.add('is-dragging')
  event.preventDefault()
}

function moveDrag(event: PointerEvent): void {
  if (!dragState || dragState.id !== event.pointerId) {
    return
  }
  const minLeft = Math.min(dragState.originLeft, 8)
  const maxLeft = Math.max(dragState.originLeft, window.innerWidth - dragState.width - 8)
  const minTop = Math.min(dragState.originTop, 8)
  const maxTop = Math.max(dragState.originTop, window.innerHeight - dragState.height - 8)
  const desiredLeft = dragState.originLeft + dragState.startOffsetX + (event.clientX - dragState.x)
  const desiredTop = dragState.originTop + dragState.startOffsetY + (event.clientY - dragState.y)
  dragState.nextX = Math.min(Math.max(desiredLeft, minLeft), maxLeft) - dragState.originLeft
  dragState.nextY = Math.min(Math.max(desiredTop, minTop), maxTop) - dragState.originTop
  if (!dragFrame) {
    dragFrame = requestAnimationFrame(flushDragFrame)
  }
}

function endDrag(event: PointerEvent): void {
  if (!dragState || dragState.id !== event.pointerId) {
    return
  }
  if (dragFrame) {
    cancelAnimationFrame(dragFrame)
    dragFrame = 0
  }
  dragOffset.x = dragState.nextX
  dragOffset.y = dragState.nextY
  dragState = null
  panel.value?.classList.remove('is-dragging')
  applyDragOffset()
}

function close(): void {
  emit('close')
}

function onKeydown(event: KeyboardEvent): void {
  if (event.key === 'Escape') {
    event.preventDefault()
    close()
    return
  }
  if (event.key !== 'Tab') {
    return
  }
  const items = focusableElements()
  if (items.length === 0) {
    event.preventDefault()
    panel.value?.focus()
    return
  }
  const first = items[0]
  const last = items[items.length - 1]
  if (event.shiftKey && (document.activeElement === first || document.activeElement === panel.value)) {
    event.preventDefault()
    last.focus()
  } else if (!event.shiftKey && document.activeElement === last) {
    event.preventDefault()
    first.focus()
  }
}

function restoreFocus(): void {
  if (previousFocus && document.contains(previousFocus)) {
    previousFocus.focus({ preventScroll: true })
  }
  previousFocus = null
}

watch(
  () => props.open,
  async (open) => {
    if (open) {
      if (dragFrame) {
        cancelAnimationFrame(dragFrame)
        dragFrame = 0
      }
      dragOffset.x = 0
      dragOffset.y = 0
      dragState = null
      previousFocus = document.activeElement instanceof HTMLElement ? document.activeElement : null
      await nextTick()
      applyDragOffset()
      const preferred = panel.value?.querySelector<HTMLElement>('[data-autofocus]:not([disabled])')
      if (preferred && preferred.offsetParent !== null) {
        preferred.focus({ preventScroll: true })
      } else {
        panel.value?.focus({ preventScroll: true })
      }
      return
    }
    restoreFocus()
  },
)

onBeforeUnmount(() => {
  if (dragFrame) {
    cancelAnimationFrame(dragFrame)
    dragFrame = 0
  }
  restoreFocus()
})
</script>

<template>
  <Teleport to="body">
    <Transition name="acl-dialog">
      <div v-if="open" class="acl-dialog" @mousedown.self="close">
        <section
          ref="panel"
          class="acl-dialog__panel"
          :style="{ width }"
          role="dialog"
          aria-modal="true"
          :aria-labelledby="headingId"
          tabindex="-1"
          @keydown="onKeydown"
        >
          <header class="acl-dialog__head" @pointerdown="startDrag" @pointermove="moveDrag" @pointerup="endDrag" @pointercancel="endDrag">
            <div class="acl-dialog__heading">
              <h2 :id="headingId" class="acl-dialog__title">{{ title }}</h2>
              <p v-if="subtitle" class="acl-dialog__subtitle">{{ subtitle }}</p>
            </div>
            <button class="acl-dialog__close" type="button" aria-label="关闭对话框" @pointerdown.stop @mousedown.stop @click.stop="close">
              <AclIcon name="dismiss_16_regular" :size="14" />
            </button>
          </header>
          <div class="acl-dialog__body">
            <slot />
          </div>
          <footer v-if="$slots.footer" class="acl-dialog__foot">
            <slot name="footer" />
          </footer>
        </section>
      </div>
    </Transition>
  </Teleport>
</template>

<style scoped>
.acl-dialog {
  position: fixed;
  inset: 0;
  z-index: 1000;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 32px 24px;
  background: color-mix(in srgb, #0b130d 44%, transparent);
}

.acl-dialog__panel {
  display: flex;
  flex-direction: column;
  max-width: 100%;
  max-height: 100%;
  border: 1px solid var(--border-strong);
  border-radius: var(--radius-lg);
  background: var(--surface-overlay);
  box-shadow: 0 28px 70px -34px rgba(5, 12, 7, 0.55);
  outline: none;
  overflow: hidden;
  transform: translate(var(--drag-x, 0px), var(--drag-y, 0px));
  transform-origin: center;
}

.acl-dialog__panel.is-dragging {
  will-change: transform;
}

.acl-dialog__panel.is-dragging .acl-dialog__head {
  cursor: grabbing;
}

.acl-dialog__head {
  display: flex;
  cursor: grab;
  touch-action: none;
  user-select: none;
  align-items: flex-start;
  justify-content: space-between;
  gap: 16px;
  padding: 18px 20px 14px;
  border-bottom: 1px solid var(--border);
}

.acl-dialog__heading {
  min-width: 0;
}

.acl-dialog__title {
  color: var(--text);
  font-family: var(--font-display);
  font-size: 18px;
  font-weight: 740;
  line-height: 1.25;
  letter-spacing: -0.02em;
}

.acl-dialog__subtitle {
  margin-top: 4px;
  color: var(--text-3);
  font-size: 12px;
  line-height: 1.5;
}

.acl-dialog__close {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  justify-content: center;
  width: 32px;
  height: 32px;
  border-radius: var(--radius-sm);
  color: var(--text-2);
  transition:
    background 120ms ease,
    color 120ms ease;
}

.acl-dialog__close:hover {
  background: var(--surface-2);
  color: var(--text);
}

.acl-dialog__body {
  min-height: 0;
  padding: 18px 20px 20px;
  overflow: auto;
  user-select: text;
}

.acl-dialog__foot {
  display: flex;
  align-items: center;
  justify-content: flex-end;
  gap: 8px;
  padding: 12px 20px;
  border-top: 1px solid var(--border);
  background: var(--surface-2);
}

.acl-dialog-enter-active,
.acl-dialog-leave-active {
  transition: opacity 180ms ease;
  will-change: opacity;
}

.acl-dialog-enter-active .acl-dialog__panel {
  transition: transform 250ms cubic-bezier(0.34, 1.32, 0.64, 1);
}

.acl-dialog-leave-active .acl-dialog__panel {
  transition: transform 140ms ease;
}

.acl-dialog-enter-from,
.acl-dialog-leave-to {
  opacity: 0;
}

.acl-dialog-enter-from .acl-dialog__panel {
  transform: translate(var(--drag-x, 0px), calc(var(--drag-y, 0px) + 12px)) scale(0.95);
}

.acl-dialog-leave-to .acl-dialog__panel {
  transform: translate(var(--drag-x, 0px), var(--drag-y, 0px)) scale(0.985);
}
</style>