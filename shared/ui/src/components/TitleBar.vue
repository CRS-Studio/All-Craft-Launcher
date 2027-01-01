<script setup lang="ts">
import { onBeforeUnmount, onMounted, ref } from 'vue'
import { invoke } from '@tauri-apps/api/core'
import { getCurrentWindow } from '@tauri-apps/api/window'
import AclIcon from './AclIcon.vue'
import { useAclClient } from '../composables/useAclClient'

const client = useAclClient()

const maximized = ref(false)
let unlistenResize: (() => void) | null = null

function runtimeAvailable(): boolean {
  return typeof window !== 'undefined' && '__TAURI_INTERNALS__' in window
}

async function syncMaximized(): Promise<void> {
  if (!runtimeAvailable()) {
    return
  }
  try {
    const value = await getCurrentWindow().isMaximized()
    maximized.value = value
    document.documentElement.classList.toggle('acl-maximized', value)
  } catch {
    maximized.value = false
    document.documentElement.classList.remove('acl-maximized')
  }
}

function goBack(): void {
  if (client.canGoBack.value) {
    client.goBack()
  }
}

async function minimize(): Promise<void> {
  if (!runtimeAvailable()) {
    return
  }
  try {
    await invoke('window_minimize')
  } catch {
    return
  }
}

async function toggleMaximize(): Promise<void> {
  if (!runtimeAvailable()) {
    return
  }
  try {
    await invoke('window_toggle_maximize')
  } catch {
    return
  }
  await syncMaximized()
}

async function close(): Promise<void> {
  if (!runtimeAvailable()) {
    return
  }
  try {
    await invoke('window_close')
  } catch {
    return
  }
}

onMounted(async () => {
  if (!runtimeAvailable()) {
    return
  }
  await syncMaximized()
  try {
    unlistenResize = await getCurrentWindow().onResized(() => {
      void syncMaximized()
    })
  } catch {
    unlistenResize = null
  }
})

onBeforeUnmount(() => {
  if (unlistenResize) {
    unlistenResize()
    unlistenResize = null
  }
})
</script>

<template>
  <header class="titlebar">
    <div class="titlebar__lead">
      <button
        class="titlebar__back"
        :class="{ 'is-idle': !client.canGoBack.value }"
        type="button"
        aria-label="返回上一页"
        title="返回上一页"
        data-page-back
        :disabled="!client.canGoBack.value"
        :aria-hidden="!client.canGoBack.value ? 'true' : undefined"
        :tabindex="client.canGoBack.value ? 0 : -1"
        @click="goBack"
        @dblclick.stop
      >
        <AclIcon name="arrow_left_20_regular" :size="16" />
      </button>
      <div class="titlebar__drag" data-tauri-drag-region @dblclick="toggleMaximize">
        <img class="titlebar__logo" src="/logo/acl-logo-128.png" alt="" draggable="false" data-tauri-drag-region />
        <span class="titlebar__title" data-tauri-drag-region>ACL</span>
      </div>
    </div>
    <div class="titlebar__controls">
      <button class="titlebar__control" type="button" aria-label="最小化" title="最小化" @click="minimize">
        <AclIcon name="subtract_16_regular" :size="16" />
      </button>
      <button
        class="titlebar__control"
        type="button"
        :aria-label="maximized ? '还原' : '最大化'"
        :title="maximized ? '还原' : '最大化'"
        @click="toggleMaximize"
      >
        <AclIcon :name="maximized ? 'square_multiple_16_regular' : 'square_16_regular'" :size="15" />
      </button>
      <button class="titlebar__control titlebar__control--close" type="button" aria-label="关闭" title="关闭" @click="close">
        <AclIcon name="dismiss_16_regular" :size="16" />
      </button>
    </div>
  </header>
</template>

<style scoped>
.titlebar {
  position: absolute;
  inset: 0 0 auto;
  z-index: 190;
  display: flex;
  align-items: stretch;
  justify-content: space-between;
  height: 44px;
  border-bottom: 1px solid color-mix(in srgb, var(--border) 70%, transparent);
  color: var(--text);
}

.titlebar__lead {
  display: flex;
  flex: 1;
  align-items: center;
  min-width: 0;
}

.titlebar__back {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  justify-content: center;
  width: 28px;
  height: 28px;
  margin-left: 8px;
  border-radius: 8px;
  color: var(--text-2);
  transition:
    opacity 160ms var(--ease-out),
    background 120ms ease,
    color 120ms ease,
    transform 120ms var(--ease-out);
}

.titlebar__back:hover:not(:disabled) {
  background: var(--window-control-hover);
  color: var(--text);
}

.titlebar__back:active:not(:disabled) {
  transform: scale(0.92);
}

.titlebar__back.is-idle {
  opacity: 0;
  pointer-events: none;
}

.titlebar__drag {
  display: flex;
  flex: 1;
  align-items: center;
  gap: 8px;
  min-width: 0;
  padding-left: 6px;
}

.titlebar__logo {
  width: 22px;
  height: 22px;
  filter: drop-shadow(0 1px 2px rgba(30, 58, 34, 0.16));
  pointer-events: none;
}

.titlebar__title {
  font-family: var(--font-display);
  font-size: 13px;
  font-weight: 720;
  letter-spacing: -0.012em;
  color: var(--text);
  white-space: nowrap;
}

.titlebar__controls {
  display: flex;
  align-items: stretch;
  padding-right: 2px;
}

.titlebar__control {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 44px;
  color: var(--text-2);
  transition:
    background 120ms ease,
    color 120ms ease,
    transform 120ms var(--ease-out);
}

.titlebar__control:hover {
  background: var(--window-control-hover);
  color: var(--text);
}

.titlebar__control:active {
  transform: scale(0.94);
}

.titlebar__control--close:hover {
  background: var(--danger);
  color: var(--danger-contrast);
}
</style>