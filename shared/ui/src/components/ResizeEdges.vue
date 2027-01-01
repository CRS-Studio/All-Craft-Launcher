<script setup lang="ts">
import { getCurrentWindow } from '@tauri-apps/api/window'

type ResizeDirection = 'East' | 'North' | 'NorthEast' | 'NorthWest' | 'South' | 'SouthEast' | 'SouthWest' | 'West'

const handles: Array<{ className: string; direction: ResizeDirection }> = [
  { className: 'resize-edge resize-edge--n', direction: 'North' },
  { className: 'resize-edge resize-edge--s', direction: 'South' },
  { className: 'resize-edge resize-edge--e', direction: 'East' },
  { className: 'resize-edge resize-edge--w', direction: 'West' },
  { className: 'resize-edge resize-edge--ne', direction: 'NorthEast' },
  { className: 'resize-edge resize-edge--nw', direction: 'NorthWest' },
  { className: 'resize-edge resize-edge--se', direction: 'SouthEast' },
  { className: 'resize-edge resize-edge--sw', direction: 'SouthWest' },
]

function beginResize(direction: ResizeDirection, event: PointerEvent): void {
  if (event.button !== 0) {
    return
  }
  if (typeof window === 'undefined' || !('__TAURI_INTERNALS__' in window)) {
    return
  }
  event.preventDefault()
  void getCurrentWindow().startResizeDragging(direction).catch(() => undefined)
}
</script>

<template>
  <div class="resize-layer" aria-hidden="true">
    <div
      v-for="handle in handles"
      :key="handle.direction"
      :class="handle.className"
      @pointerdown="beginResize(handle.direction, $event)"
    />
  </div>
</template>

<style scoped>
.resize-layer {
  position: fixed;
  inset: 0;
  z-index: 180;
  pointer-events: none;
}

.resize-edge {
  position: absolute;
  pointer-events: auto;
}

.resize-edge--n {
  inset: 0 10px auto;
  height: 5px;
  cursor: ns-resize;
}

.resize-edge--s {
  inset: auto 10px 0;
  height: 5px;
  cursor: ns-resize;
}

.resize-edge--e {
  inset: 10px 0 10px auto;
  width: 5px;
  cursor: ew-resize;
}

.resize-edge--w {
  inset: 10px auto 10px 0;
  width: 5px;
  cursor: ew-resize;
}

.resize-edge--ne {
  top: 0;
  right: 0;
  width: 12px;
  height: 12px;
  cursor: nesw-resize;
}

.resize-edge--nw {
  top: 0;
  left: 0;
  width: 12px;
  height: 12px;
  cursor: nwse-resize;
}

.resize-edge--se {
  right: 0;
  bottom: 0;
  width: 12px;
  height: 12px;
  cursor: nwse-resize;
}

.resize-edge--sw {
  bottom: 0;
  left: 0;
  width: 12px;
  height: 12px;
  cursor: nesw-resize;
}
</style>