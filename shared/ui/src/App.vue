<script setup lang="ts">
import { computed, markRaw, nextTick, onBeforeUnmount, onMounted, reactive, ref, watch, watchEffect, type Component } from 'vue'
import AclIcon from './components/AclIcon.vue'
import BottomNav from './components/BottomNav.vue'
import CrashReportDialog from './components/CrashReportDialog.vue'
import BedrockInstallDialog from './components/BedrockInstallDialog.vue'
import OfflineLaunchReminder from './components/OfflineLaunchReminder.vue'
import UpdateDialog from './components/UpdateDialog.vue'
import ResizeEdges from './components/ResizeEdges.vue'
import TitleBar from './components/TitleBar.vue'
import { navigationItems, type NavId } from './navigation'
import { formatDownloadSpeed, javaInstallTaskTitle, useAclClient } from './composables/useAclClient'
import { isDocumentVisible, onDocumentVisibility } from './utils/visibility'
import { uiEffects } from './utils/uiEffects'
import LaunchPage from './pages/LaunchPage.vue'
import DownloadPage from './pages/DownloadPage.vue'
import OnlinePage from './pages/OnlinePage.vue'
import PersonalizePage from './pages/PersonalizePage.vue'
import SkinLibraryPage from './pages/SkinLibraryPage.vue'
import NewsPage from './pages/NewsPage.vue'
import AccountPage from './pages/AccountPage.vue'
import SettingsPage from './pages/SettingsPage.vue'

const pageComponents: Record<NavId, Component> = {
  launch: markRaw(LaunchPage),
  download: markRaw(DownloadPage),
  online: markRaw(OnlinePage),
  personalize: markRaw(PersonalizePage),
  skins: markRaw(SkinLibraryPage),
  news: markRaw(NewsPage),
  account: markRaw(AccountPage),
  settings: markRaw(SettingsPage),
}

const client = useAclClient()
const active = client.activeNav
const displayed = ref<NavId>(active.value)
const visited = ref<NavId[]>([active.value])
const floatDrag = reactive({ x: 0, y: 0 })
let floatDragState: { id: number; x: number; y: number; startX: number; startY: number; moved: boolean } | null = null
let floatSuppressClickUntil = 0

function startFloatDrag(event: PointerEvent): void {
  if (event.button !== 0) {
    return
  }
  const target = event.currentTarget as HTMLElement
  const rect = target.getBoundingClientRect()
  floatDragState = { id: event.pointerId, x: event.clientX, y: event.clientY, startX: event.clientX, startY: event.clientY, moved: false }
  target.setPointerCapture(event.pointerId)
}

function clampFloatToViewport(): void {
  const element = document.querySelector<HTMLElement>('[data-download-float]')
  if (!element) {
    return
  }
  const rect = element.getBoundingClientRect()
  const margin = 8
  let deltaX = 0
  let deltaY = 0
  if (window.innerWidth < 120 || window.innerHeight < 120) {
    return
  }
  if (rect.left < margin) {
    deltaX = margin - rect.left
  } else if (rect.right > window.innerWidth - margin) {
    deltaX = window.innerWidth - margin - rect.right
  }
  if (rect.top < margin) {
    deltaY = margin - rect.top
  } else if (rect.bottom > window.innerHeight - margin) {
    deltaY = window.innerHeight - margin - rect.bottom
  }
  if (deltaX !== 0) {
    floatDrag.x += deltaX
  }
  if (deltaY !== 0) {
    floatDrag.y += deltaY
  }
}

function moveFloatDrag(event: PointerEvent): void {
  if (!floatDragState || floatDragState.id !== event.pointerId) {
    return
  }
  const target = event.currentTarget as HTMLElement
  const rect = target.getBoundingClientRect()
  const margin = 8
  const deltaX = event.clientX - floatDragState.x
  const deltaY = event.clientY - floatDragState.y
  const maxLeft = Math.max(margin, window.innerWidth - rect.width - margin)
  const maxTop = Math.max(margin, window.innerHeight - rect.height - margin)
  const nextLeft = Math.min(Math.max(rect.left + deltaX, margin), maxLeft)
  const nextTop = Math.min(Math.max(rect.top + deltaY, margin), maxTop)
  floatDrag.x += nextLeft - rect.left
  floatDrag.y += nextTop - rect.top
  floatDragState.x = event.clientX
  floatDragState.y = event.clientY
  if (Math.abs(event.clientX - floatDragState.startX) > 4 || Math.abs(event.clientY - floatDragState.startY) > 4) {
    floatDragState.moved = true
  }
}

function endFloatDrag(event: PointerEvent): void {
  if (floatDragState && floatDragState.id === event.pointerId) {
    floatSuppressClickUntil = floatDragState.moved ? performance.now() + 350 : 0
    floatDragState = null
  }
}

function cancelFloatDrag(event: PointerEvent): void {
  if (floatDragState && floatDragState.id === event.pointerId) {
    floatDragState = null
    floatSuppressClickUntil = 0
  }
}

function openFloatDialog(): void {
  if (performance.now() < floatSuppressClickUntil) {
    floatSuppressClickUntil = 0
    return
  }
  if (client.javaInstallTask.value?.status === 'running') {
    client.javaInstallDialogOpen.value = true
    return
  }
  if (client.activeBedrockInstallId.value) {
    client.bedrockInstallDialogOpen.value = true
    return
  }
  if (client.resourceInstallTask.value) {
    client.navigate('download')
    client.resourceInstallDialogOpen.value = true
    return
  }
  client.navigate('download')
}

const isOnline = client.isOnline
const theme = computed(() => client.config.value.theme)
const iconTheme = computed(() => client.config.value.iconTheme)
const motionEnabled = computed(() => client.config.value.animationsEnabled !== false)
const transparencyEnabled = computed(() => client.config.value.transparencyEnabled !== false)
const backgroundImage = computed(() => client.customWallpaper.value)
const hasBackground = computed(() => backgroundImage.value.length > 0)
watch(
  [theme, hasBackground, backgroundImage],
  () => {
    try {
      window.localStorage.setItem(
        'acl.appearance',
        JSON.stringify({ theme: theme.value, customBackground: hasBackground.value }),
      )
    } catch {
      void 0
    }
  },
  { immediate: true },
)

let unmounted = false
let appReadySent = false
let documentVisible = isDocumentVisible()
let removeVisibilityListener: (() => void) | null = null
let presenceHeartbeatBusy = false
let presenceHeartbeatTimer: number | undefined
let presenceHeartbeatKick: number | undefined

function pulsePresence(): void {
  if (unmounted || presenceHeartbeatBusy) {
    return
  }
  presenceHeartbeatBusy = true
  void client.refreshFriendsOverview(true)
    .catch(() => undefined)
    .finally(() => {
      presenceHeartbeatBusy = false
    })
}

function schedulePresenceHeartbeat(): void {
  window.clearInterval(presenceHeartbeatTimer)
  window.clearTimeout(presenceHeartbeatKick)
  presenceHeartbeatKick = window.setTimeout(() => pulsePresence(), 1200)
  presenceHeartbeatTimer = window.setInterval(() => pulsePresence(), 20000)
}

watch(
  () => client.ready.value,
  (value) => {
    if (!value || appReadySent) {
      return
    }
    window.requestAnimationFrame(() => {
      window.requestAnimationFrame(() => {
        if (appReadySent) {
          return
        }
        appReadySent = true
        void client.notifyAppReady()
      })
    })
  },
  { immediate: true },
)

watchEffect(() => {
  document.documentElement.dataset.theme = theme.value
  document.documentElement.style.colorScheme = theme.value === 'ink' ? 'dark' : 'light'
})

function setActive(id: NavId): void {
  client.navigate(id)
}

function showPage(next: NavId): void {
  if (!pageComponents[next]) {
    return
  }
  if (!visited.value.includes(next)) {
    visited.value.push(next)
  }
  displayed.value = next
  void nextTick(() => {
    if (displayed.value === next) {
      window.dispatchEvent(new CustomEvent('acl:page-display', { detail: { page: next } }))
    }
  })
}

watch(
  active,
  (next) => {
    showPage(next)
  },
  { flush: 'sync' },
)

function prefetchPage(id: NavId): void {
  if (visited.value.includes(id) || !pageComponents[id]) {
    return
  }
  visited.value.push(id)
}

function isEditableTarget(target: EventTarget | null): boolean {
  if (!(target instanceof HTMLElement)) {
    return false
  }
  const tag = target.tagName
  return tag === 'INPUT' || tag === 'TEXTAREA' || tag === 'SELECT' || target.isContentEditable
}

const activeDownloadTask = computed(() => {
  const javaTask = client.javaInstallTask.value
  if (javaTask?.status === 'running') {
    return {
      kind: 'java' as const,
      title: javaInstallTaskTitle(javaTask),
      label: javaTask.label || '准备安装',
      percent: javaTask.percent,
      speedBytesPerSecond: javaTask.speedBytesPerSecond,
    }
  }
  const bedrockId = client.activeBedrockInstallId.value
  if (bedrockId) {
    const progress = client.bedrockInstallProgress.value[bedrockId]
    const bedrockLabel = progress?.label
      || (progress?.phase === 'probing' ? '正在连接下载源'
        : progress?.phase === 'verifying' ? '正在校验安装包'
        : progress?.phase === 'authorizing' ? '正在验证游戏授权'
        : progress?.phase === 'extracting' ? '正在安装游戏文件'
        : progress?.phase === 'installing' ? '正在完成安装'
        : '正在下载游戏文件')
    return {
      kind: 'bedrock' as const,
      title: `Minecraft 基岩版 ${bedrockId}`,
      label: bedrockLabel,
      percent: progress?.percent ?? 0,
      speedBytesPerSecond: progress?.speedBytesPerSecond ?? 0,
    }
  }
  const resourceTask = client.resourceInstallTask.value
  if (resourceTask) {
    const progress = resourceTask.progressKey ? client.resourceInstallProgress.value[resourceTask.progressKey] : undefined
    return {
      kind: 'resource' as const,
      title: resourceTask.title || '资源下载',
      label: progress?.label || '正在准备资源',
      percent: progress?.percent ?? 0,
      speedBytesPerSecond: progress?.speedBytesPerSecond ?? 0,
    }
  }
  return null
})
const downloadFloatTitle = computed(() => activeDownloadTask.value?.title ?? '')
const downloadFloatPercent = computed(() => Math.min(100, Math.max(0, Math.round(activeDownloadTask.value?.percent ?? 0))))
const downloadFloatSpeed = computed(() => formatDownloadSpeed(activeDownloadTask.value?.speedBytesPerSecond ?? 0))
watch(() => activeDownloadTask.value?.kind ?? '', (kind) => {
  if (kind && !floatDragState) {
    void nextTick(() => window.requestAnimationFrame(clampFloatToViewport))
  }
})

function handleGlobalKeydown(event: KeyboardEvent): void {
  if (event.key === 'Escape' && client.downloadQuitPrompt.value) {
    client.downloadQuitPrompt.value = false
    return
  }
  if (event.key === 'Escape' && client.trayQuitPrompt.value) {
    client.trayQuitPrompt.value = false
    return
  }
  if (isEditableTarget(event.target)) {
    return
  }
  if (event.altKey && !event.ctrlKey && !event.metaKey && !event.shiftKey) {
    if (document.querySelector('[role="dialog"][aria-modal="true"]')) {
      return
    }
    if (event.key === 'ArrowLeft' || event.code === 'ArrowLeft') {
      if (client.goBack()) {
        event.preventDefault()
      }
      return
    }
    const match = /^Digit([1-9])$/.exec(event.code)
    const index = match ? Number(match[1]) - 1 : -1
    if (index >= 0 && index < navigationItems.length) {
      event.preventDefault()
      client.navigate(navigationItems[index].id)
    }
  }
}

function syncBackgroundWorkClass(): void {
  if (typeof document === 'undefined') {
    return
  }
  const active = documentVisible && document.hasFocus()
  document.documentElement.classList.toggle('acl-background-paused', !active)
}

function pauseBackgroundWork(): void {
  syncBackgroundWorkClass()
}

function resumeBackgroundWork(): void {
  syncBackgroundWorkClass()
}

function handleWindowFocusChange(): void {
  syncBackgroundWorkClass()
  if (documentVisible && document.hasFocus()) {
    window.clearTimeout(presenceHeartbeatKick)
    presenceHeartbeatKick = window.setTimeout(() => pulsePresence(), 350)
  }
}

function handleSettingsOpen(): void {
  client.navigate('settings')
}

onMounted(() => {
  documentVisible = isDocumentVisible()
  void client.init()
  void client.loadCustomWallpaper()
  window.addEventListener('keydown', handleGlobalKeydown)
  window.addEventListener('resize', clampFloatToViewport)
  window.addEventListener('blur', handleWindowFocusChange)
  window.addEventListener('focus', handleWindowFocusChange)
  window.addEventListener('acl:settings-open', handleSettingsOpen)
  syncBackgroundWorkClass()
  schedulePresenceHeartbeat()
  removeVisibilityListener = onDocumentVisibility((visible) => {
    if (documentVisible === visible) return
    documentVisible = visible
    if (!visible) {
      pauseBackgroundWork()
      return
    }
    resumeBackgroundWork()
    presenceHeartbeatKick = window.setTimeout(() => pulsePresence(), 300)
  })
})

onBeforeUnmount(() => {
  unmounted = true
  window.removeEventListener('keydown', handleGlobalKeydown)
  window.removeEventListener('resize', clampFloatToViewport)
  window.removeEventListener('blur', handleWindowFocusChange)
  window.removeEventListener('focus', handleWindowFocusChange)
  window.removeEventListener('acl:settings-open', handleSettingsOpen)
  document.documentElement.classList.remove('acl-background-paused')
  removeVisibilityListener?.()
  removeVisibilityListener = null
  window.clearInterval(presenceHeartbeatTimer)
  window.clearTimeout(presenceHeartbeatKick)
  presenceHeartbeatTimer = undefined
  presenceHeartbeatKick = undefined
})

</script>

<template>
  <div class="app-shell" :data-theme="theme" :data-icons="iconTheme" :data-motion="motionEnabled ? 'on' : 'off'" :data-transparency="transparencyEnabled ? 'on' : 'off'" :data-compact="uiEffects.compact ? 'on' : 'off'" :data-calm="uiEffects.calmBackground ? 'on' : 'off'" :data-contrast="uiEffects.highContrast ? 'on' : 'off'" :data-bg-blur="uiEffects.customBackgroundBlur ? 'on' : 'off'" :class="{ 'has-background': hasBackground }">
    <div
      v-if="hasBackground"
      class="app-backdrop"
      :style="{ backgroundImage: `url(&quot;${backgroundImage}&quot;)` }"
      aria-hidden="true"
    />
    <ResizeEdges />
    <TitleBar />
    <Transition name="network">
      <div v-if="!isOnline" class="network-banner" role="status" aria-live="polite">
        <AclIcon name="globe_20_regular" :size="14" />
        <span>当前无网络</span>
      </div>
    </Transition>
    <main class="app-main">
      <div class="page-stage">
        <template v-for="id in visited" :key="id">
          <div
            class="page-layer"
            :class="{ 'is-active': displayed === id }"
            :data-page="id"
            :inert="displayed !== id"
            :aria-hidden="displayed !== id"
          >
            <component :is="pageComponents[id]" />
          </div>
        </template>
      </div>
    </main>
    <BottomNav :active="active" @change="setActive" @prefetch="prefetchPage" />
    <Transition name="download-float">
      <button
        v-if="activeDownloadTask && !client.javaInstallDialogOpen.value && !client.resourceInstallDialogOpen.value && !client.bedrockInstallDialogOpen.value"
        class="download-float"
        type="button"
        data-download-float
        :style="{ transform: `translate(${floatDrag.x}px, ${floatDrag.y}px)` }"
        @pointerdown="startFloatDrag"
        @pointermove="moveFloatDrag"
        @pointerup="endFloatDrag"
        @pointercancel="cancelFloatDrag"
        @click="openFloatDialog"
      >
        <span class="download-float__head">
          <span class="download-float__title">{{ downloadFloatTitle }}</span>
          <strong>{{ downloadFloatPercent }}%</strong>
        </span>
        <span class="download-float__track">
          <span :style="{ transform: `scaleX(${downloadFloatPercent / 100})` }" />
        </span>
        <span class="download-float__meta">
          <span>{{ activeDownloadTask.label }}</span>
          <span>{{ downloadFloatSpeed }}</span>
        </span>
      </button>
    </Transition>
    <Transition name="download-complete">
      <section v-if="client.downloadCompleteNotice.value" class="download-complete" role="status" data-download-complete>
        <span class="download-complete__icon"><AclIcon name="checkmark_16_regular" :size="15" /></span>
        <span class="download-complete__copy">
          <strong>{{ client.downloadCompleteNotice.value.title }}</strong>
          <span>{{ client.downloadCompleteNotice.value.detail }}</span>
        </span>
        <button class="download-complete__close" type="button" aria-label="关闭" @click="client.dismissDownloadCompleteNotice()">
          <AclIcon name="dismiss_16_regular" :size="13" />
        </button>
      </section>
    </Transition>
    <Transition name="app-toast">
      <div v-if="client.appToast.value" :key="client.appToast.value.id" class="app-toast" role="status" data-app-toast>
        {{ client.appToast.value.text }}
      </div>
    </Transition>
    <OfflineLaunchReminder />
    <CrashReportDialog />
    <UpdateDialog />
    <BedrockInstallDialog />
    <div v-if="client.downloadQuitPrompt.value" class="quit-mask" role="dialog" aria-modal="true" aria-label="退出确认" @click.self="client.downloadQuitPrompt.value = false">
      <section class="quit-dialog">
        <h2>游戏正在下载</h2>
        <p>关闭启动器将会取消下载</p>
        <footer>
          <button class="quit-button" type="button" @click="client.downloadQuitPrompt.value = false">取消</button>
          <button class="quit-primary" type="button" @click="client.confirmQuitDuringDownload()">确定</button>
        </footer>
      </section>
    </div>
    <div v-if="client.trayQuitPrompt.value" class="quit-mask" role="dialog" aria-modal="true" aria-label="退出确认" @click.self="client.trayQuitPrompt.value = false">
      <section class="quit-dialog">
        <h2>{{ client.quitPromptTitle.value }}</h2>
        <p>是否退出？</p>
        <footer>
          <button class="quit-button" type="button" @click="client.trayQuitPrompt.value = false">取消</button>
          <button class="quit-primary" type="button" @click="client.stopNetworkingAndQuit()">退出</button>
        </footer>
      </section>
    </div>
  </div>
</template>

<style scoped>
.app-shell {
  position: relative;
  width: 100%;
  height: 100%;
  overflow: hidden;
  background-color: var(--bg);
  background-image:
    radial-gradient(ellipse 60% 58% at 0% 0%, var(--glow-a) 0%, var(--glow-a) 35%, color-mix(in srgb, var(--glow-a) 60%, transparent) 55%, color-mix(in srgb, var(--glow-a) 25%, transparent) 72%, transparent 90%),
    radial-gradient(ellipse 30% 56% at 79% 110%, var(--glow-b) 0%, color-mix(in srgb, var(--glow-b) 78%, transparent) 34%, color-mix(in srgb, var(--glow-b) 34%, transparent) 58%, transparent 82%);
  background-repeat: no-repeat;
  color: var(--text);
  border-radius: 12px;
}

html.acl-maximized .app-shell {
  border-radius: 0;
}

.app-shell::before {
  position: absolute;
  inset: 0;
  background-image: radial-gradient(circle at center, var(--bg-pattern) 0.9px, transparent 1.1px);
  background-position: 0 0;
  background-size: 18px 18px;
  opacity: 0.24;
  content: "";
  pointer-events: none;
}

.app-shell[data-calm="on"] {
  background-image: none !important;
}

.app-shell[data-calm="on"]::before,
.app-shell[data-calm="on"] .app-backdrop {
  display: none;
}

.app-shell.has-background {
  --text-3: color-mix(in srgb, var(--text) 62%, var(--bg));
}

.app-backdrop {
  position: absolute;
  inset: 0;
  z-index: 0;
  background-position: center;
  background-size: cover;
  pointer-events: none;
  transform: scale(1.005);
  transition: filter 240ms ease, transform 240ms ease;
}

.app-backdrop::after {
  position: absolute;
  inset: 0;
  background: linear-gradient(
    180deg,
    color-mix(in srgb, var(--bg) 2%, transparent),
    color-mix(in srgb, var(--bg) 8%, transparent)
  );
  content: "";
  transition: background 240ms ease;
}

.app-shell[data-bg-blur="on"] .app-backdrop {
  filter: blur(3px) saturate(0.94) brightness(0.97);
  transform: scale(1.012);
}

.app-shell[data-bg-blur="on"] .app-backdrop::after {
  background:
    radial-gradient(circle at 24% 12%, color-mix(in srgb, var(--accent) 11%, transparent), transparent 52%),
    linear-gradient(
      180deg,
      color-mix(in srgb, var(--bg) 8%, transparent),
      color-mix(in srgb, var(--bg) 5%, transparent)
    );
}

.app-main {
  position: relative;
  width: 100%;
  height: 100%;
  padding: 44px 0 0;
}

.page-stage {
  position: relative;
  width: 100%;
  height: 100%;
}

.page-layer {
  position: absolute;
  inset: 0;
  z-index: 1;
  opacity: 0;
  pointer-events: none;
  visibility: hidden;
  contain: layout style paint;
  transform: translate3d(0, 6px, 0);
  backface-visibility: hidden;
  transition: opacity 150ms ease, transform 180ms cubic-bezier(0.22, 1, 0.36, 1), visibility 0s linear 0s;
}

.page-layer.is-active {
  z-index: 70;
  opacity: 1;
  pointer-events: auto;
  visibility: visible;
  transform: translate3d(0, 0, 0);
  transition: opacity 150ms ease, transform 180ms cubic-bezier(0.22, 1, 0.36, 1), visibility 0s linear 0s;
}

.network-banner {
  position: fixed;
  top: 47px;
  left: 50%;
  z-index: 75;
  display: inline-flex;
  align-items: center;
  gap: 6px;
  height: 30px;
  padding: 0 13px;
  border: 1px solid color-mix(in srgb, #c2410c 30%, var(--border));
  border-radius: 999px;
  background: color-mix(in srgb, var(--surface) 92%, #c2410c);
  color: var(--text);
  font-size: 11.5px;
  font-weight: 680;
  box-shadow: 0 10px 24px -14px var(--shadow);
  transform: translateX(-50%);
}

.network-enter-active,
.network-leave-active {
  transition: opacity 160ms ease, transform 160ms ease;
}

.network-enter-from,
.network-leave-to {
  opacity: 0;
  transform: translate(-50%, -6px);
}


.download-float {
  position: fixed;
  right: 20px;
  bottom: 96px;
  z-index: 96;
  display: flex;
  flex-direction: column;
  gap: 7px;
  width: min(268px, calc(100vw - 16px));
  max-width: calc(100vw - 16px);
  padding: 11px 12px;
  border: 1px solid color-mix(in srgb, var(--accent) 24%, var(--border));
  border-radius: 13px;
  background: var(--surface-overlay);
  color: var(--text);
  text-align: left;
  box-shadow: 0 20px 40px -24px var(--shadow);
}

.download-float:hover {
  border-color: color-mix(in srgb, var(--accent) 40%, var(--border));
}

.download-float__head,
.download-float__meta {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
}

.download-float__title {
  min-width: 0;
  overflow: hidden;
  font-size: 11.5px;
  font-weight: 700;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.download-float__head strong {
  flex-shrink: 0;
  color: var(--accent-strong);
  font-size: 11.5px;
  font-weight: 750;
}

.download-float__track {
  display: block;
  height: 6px;
  overflow: hidden;
  border-radius: 999px;
  background: color-mix(in srgb, var(--border) 72%, transparent);
}

.download-float__track span {
  position: relative;
  display: block;
  width: 100%;
  height: 100%;
  overflow: hidden;
  border-radius: inherit;
  background: linear-gradient(90deg, var(--accent), color-mix(in srgb, var(--accent) 80%, #fff));
  transform-origin: left center;
  will-change: transform;
  transition: transform 500ms cubic-bezier(0.22, 0.8, 0.36, 1);
}

.download-float__track span::after {
  content: '';
  position: absolute;
  inset: 0;
  width: 52%;
  background: linear-gradient(100deg, transparent, rgba(255, 255, 255, 0.4), transparent);
  transform: translateX(-140%);
  display: none;
  pointer-events: none;
}

.download-float__meta {
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 600;
}

.download-float__meta span {
  min-width: 0;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.download-float-enter-active,
.download-float-leave-active {
  transition: opacity 200ms ease, transform 260ms cubic-bezier(0.34, 1.3, 0.64, 1);
}

.download-float-enter-from,
.download-float-leave-to {
  opacity: 0;
  transform: translateY(12px) scale(0.94);
}

.download-complete {
  position: fixed;
  top: 56px;
  right: 20px;
  z-index: 98;
  display: flex;
  align-items: center;
  gap: 10px;
  width: min(320px, calc(100vw - 40px));
  padding: 11px 12px;
  border: 1px solid color-mix(in srgb, var(--accent) 24%, var(--border));
  border-radius: 13px;
  background: var(--surface-overlay);
  color: var(--text);
  box-shadow: 0 20px 42px -24px var(--shadow);
}

.download-complete__icon {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  flex: 0 0 auto;
  width: 28px;
  height: 28px;
  border-radius: 9px;
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.download-complete__copy {
  display: flex;
  flex-direction: column;
  gap: 2px;
  flex: 1;
  min-width: 0;
}

.download-complete__copy strong {
  font-size: 12px;
  font-weight: 750;
}

.download-complete__copy span {
  overflow: hidden;
  color: var(--text-2);
  font-size: 11px;
  font-weight: 600;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.download-complete__close {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  flex: 0 0 auto;
  width: 24px;
  height: 24px;
  border-radius: 7px;
  color: var(--text-3);
}

.download-complete__close:hover {
  background: var(--surface-2);
  color: var(--text);
}

.download-complete-enter-active,
.download-complete-leave-active {
  transition: opacity 180ms ease, transform 220ms var(--ease-out);
}

.download-complete-enter-from,
.download-complete-leave-to {
  opacity: 0;
  transform: translateY(-8px) scale(0.98);
}

.app-toast {
  position: fixed;
  left: 50%;
  bottom: 102px;
  z-index: 150;
  padding: 9px 16px;
  border-radius: 999px;
  background: color-mix(in srgb, #1e2923 92%, transparent);
  color: #fff;
  font-size: 12px;
  font-weight: 650;
  box-shadow: 0 16px 32px -18px rgba(0, 0, 0, 0.5);
  transform: translateX(-50%);
  pointer-events: none;
}

.app-toast-enter-active,
.app-toast-leave-active {
  transition: opacity 160ms ease, transform 180ms var(--ease-out);
}

.app-toast-enter-from,
.app-toast-leave-to {
  opacity: 0;
  transform: translate(-50%, 6px);
}

.quit-mask {
  position: fixed;
  inset: 0;
  z-index: 110;
  display: flex;
  align-items: center;
  justify-content: center;
  background: rgba(15, 23, 42, 0.36);
  backdrop-filter: blur(3px);
}

.quit-dialog {
  width: min(340px, calc(100vw - 48px));
  padding: 19px 19px 16px;
  border: 1px solid var(--border);
  border-radius: 15px;
  background: var(--surface);
  box-shadow: 0 30px 70px -30px rgba(0, 0, 0, 0.48);
}

.quit-dialog h2 {
  margin: 0;
  color: var(--text);
  font-size: 14.5px;
  font-weight: 750;
}

.quit-dialog p {
  margin: 6px 0 17px;
  color: var(--text-2);
  font-size: 12.5px;
}

.quit-dialog footer {
  display: flex;
  justify-content: flex-end;
  gap: 8px;
}

.quit-button,
.quit-primary {
  height: 33px;
  padding: 0 15px;
  border-radius: 9px;
  font: inherit;
  font-size: 12.5px;
  font-weight: 700;
  cursor: pointer;
}

.quit-button {
  border: 1px solid var(--border);
  background: var(--surface);
  color: var(--text-2);
}

.quit-primary {
  border: 0;
  background: var(--accent);
  color: #fff;
}
</style>