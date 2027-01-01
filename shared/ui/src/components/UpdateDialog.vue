<script setup lang="ts">
import { computed } from 'vue'
import { useAclClient } from '../composables/useAclClient'
import { updateChannelLabel } from '../updates'

const client = useAclClient()
const result = computed(() => client.appUpdate.value)
const required = computed(() => client.updateDialogReason.value === 'feedback')
const channel = computed(() => result.value?.channel ?? 'stable')
const busy = computed(() => client.appUpdatePhase.value === 'downloading' || client.appUpdatePhase.value === 'installing')
const primaryLabel = computed(() => {
  if (client.appUpdatePhase.value === 'downloading') return '正在下载'
  if (client.appUpdatePhase.value === 'installing') return '正在启动安装'
  return '立即更新'
})
const versionText = computed(() => {
  const current = result.value?.currentVersion || client.bootstrapInfo.value?.version || ''
  const latest = result.value?.latestVersion || current
  return current ? `当前版本 ${current}，最新版本 ${latest}` : latest
})
const publishedLabel = computed(() => {
  const raw = result.value?.publishedAt || ''
  if (!raw) return ''
  const date = new Date(raw)
  if (Number.isNaN(date.getTime())) return raw
  const month = String(date.getMonth() + 1).padStart(2, '0')
  const day = String(date.getDate()).padStart(2, '0')
  return `${date.getFullYear()}-${month}-${day}`
})

function closeDialog(): void {
  if (busy.value) {
    return
  }
  client.dismissUpdateDialog()
}

function onMaskClick(): void {
  if (required.value) {
    return
  }
  closeDialog()
}

async function download(): Promise<void> {
  if (busy.value) {
    return
  }
  if (!client.appUpdate.value?.downloadUrl) {
    client.showAppToast('更新包地址尚未配置，请前往官网下载')
    return
  }
  await client.installAppUpdate()
}
</script>

<template>
  <Transition name="update-dialog">
    <div
      v-if="client.updateDialogOpen.value && result"
      class="update-mask"
      role="dialog"
      aria-modal="true"
      :aria-label="required ? '需要更新' : '发现新版本'"
      data-update-dialog
      @click.self="onMaskClick"
    >
      <section class="update-popup">
        <header class="update-popup__head">
          <div>
            <h2>{{ required ? '请先更新正式版' : '发现新版本' }}</h2>
            <p>
              {{ required ? '当前版本过旧，更新到最新正式版后才能反馈问题' : `ACL ${result.latestVersion} 已发布` }}
            </p>
          </div>
        </header>

        <div class="update-popup__versions">
          <span class="update-popup__channel">{{ updateChannelLabel(channel) }}</span>
          <strong>{{ versionText }}</strong>
          <span v-if="publishedLabel" class="update-popup__date">{{ publishedLabel }}</span>
        </div>

        <p v-if="result.notes" class="update-popup__notes">{{ result.notes }}</p>
        <p v-else class="update-popup__notes">修复了已知问题并改进了使用体验。</p>

        <div v-if="busy" class="update-popup__progress" role="status">
          <span class="update-popup__progress-track" aria-hidden="true"><span /></span>
          <p>{{ client.appUpdatePhase.value === 'downloading' ? '正在下载更新包，请保持网络连接' : '下载完成，正在启动安装程序' }}</p>
        </div>
        <p v-else-if="client.appUpdateError.value" class="update-popup__error" role="alert">{{ client.appUpdateError.value }}</p>

        <footer class="update-popup__actions">
          <button v-if="!required" class="update-popup__later" type="button" :disabled="busy" @click="closeDialog">稍后</button>
          <button v-else class="update-popup__later" type="button" :disabled="busy" @click="closeDialog">关闭</button>
          <button class="update-popup__primary" type="button" data-update-download :disabled="busy" @click="download">
            {{ primaryLabel }}
          </button>
        </footer>
      </section>
    </div>
  </Transition>
</template>

<style scoped>
.update-mask {
  position: fixed;
  inset: 0;
  z-index: 1020;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 24px;
  background: rgba(15, 23, 42, 0.36);
  backdrop-filter: blur(4px);
}

.update-popup {
  width: min(420px, calc(100vw - 48px));
  padding: 22px;
  border: 1px solid var(--border);
  border-radius: 18px;
  background: var(--surface);
  color: var(--text);
  box-shadow: 0 24px 60px -24px rgba(15, 23, 42, 0.45);
}

.update-popup__head {
  display: flex;
  align-items: center;
  gap: 13px;
}

.update-popup__head h2 {
  margin: 0;
  font-size: 17px;
  font-weight: 760;
}

.update-popup__head p {
  margin: 4px 0 0;
  color: var(--text-2);
  font-size: 12.5px;
  line-height: 1.5;
}

.update-popup__versions {
  display: flex;
  align-items: center;
  flex-wrap: wrap;
  gap: 9px;
  margin-top: 18px;
  padding: 11px 13px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: color-mix(in srgb, var(--surface-2, var(--surface)) 65%, var(--bg));
  font-size: 12.5px;
}

.update-popup__channel {
  padding: 2px 8px;
  border-radius: 999px;
  background: color-mix(in srgb, var(--accent) 13%, transparent);
  color: var(--accent);
  font-weight: 700;
  font-size: 11px;
}

.update-popup__versions strong {
  font-weight: 700;
}

.update-popup__date {
  margin-left: auto;
  color: var(--text-3);
  font-size: 11.5px;
}

.update-popup__notes {
  max-height: 168px;
  margin: 14px 0 0;
  overflow-y: auto;
  color: var(--text-2);
  font-size: 12.5px;
  line-height: 1.65;
  white-space: pre-line;
}

.update-popup__progress {
  margin-top: 14px;
  color: var(--text-2);
  font-size: 12px;
}

.update-popup__progress-track {
  position: relative;
  display: block;
  height: 4px;
  overflow: hidden;
  border-radius: 999px;
  background: color-mix(in srgb, var(--accent) 16%, var(--surface-2, var(--surface)));
}

.update-popup__progress-track span {
  position: absolute;
  inset: 0 auto 0 0;
  width: 40%;
  border-radius: inherit;
  background: var(--accent);
  animation: update-slide 1.2s ease-in-out infinite;
}

.update-popup__progress p {
  margin: 8px 0 0;
}

.update-popup__error {
  margin: 12px 0 0;
  color: #dc2626;
  font-size: 12px;
  line-height: 1.55;
}

@keyframes update-slide {
  0% { transform: translateX(-110%); }
  100% { transform: translateX(260%); }
}

.update-popup__actions {
  display: flex;
  justify-content: flex-end;
  gap: 9px;
  margin-top: 20px;
}

.update-popup__later,
.update-popup__primary {
  height: 36px;
  padding: 0 18px;
  border-radius: 10px;
  font-size: 12.5px;
  font-weight: 700;
  cursor: pointer;
}

.update-popup__later {
  border: 1px solid var(--border);
  background: transparent;
  color: var(--text-2);
}

.update-popup__primary {
  border: 1px solid transparent;
  background: #111827;
  color: #fff;
}

.update-popup__primary:disabled,
.update-popup__later:disabled {
  cursor: not-allowed;
  opacity: 0.55;
}

.update-popup__primary:hover {
  background: #1f2937;
}

.update-dialog-enter-active,
.update-dialog-leave-active {
  transition: opacity 160ms ease;
}

.update-dialog-enter-active .update-popup,
.update-dialog-leave-active .update-popup {
  transition: transform 180ms cubic-bezier(0.22, 1, 0.36, 1);
}

.update-dialog-enter-from,
.update-dialog-leave-to {
  opacity: 0;
}

.update-dialog-enter-from .update-popup,
.update-dialog-leave-to .update-popup {
  transform: translateY(8px) scale(0.98);
}
</style>
