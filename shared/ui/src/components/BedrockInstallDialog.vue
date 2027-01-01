<script setup lang="ts">
import { computed } from 'vue'
import { useAclClient, type BedrockInstallProgress } from '../composables/useAclClient'
import AclDialog from './AclDialog.vue'
import AclIcon from './AclIcon.vue'

const client = useAclClient()

const progress = computed<BedrockInstallProgress | null>(() => {
  const activeId = client.activeBedrockInstallId.value
  if (activeId) {
    return client.bedrockInstallProgress.value[activeId] ?? client.bedrockInstallLastProgress.value
  }
  return client.bedrockInstallLastProgress.value
})
const open = computed(() => client.bedrockInstallDialogOpen.value)
const running = computed(() => Boolean(client.activeBedrockInstallId.value))
const versionId = computed(() => progress.value?.id ?? '')
const title = computed(() => (versionId.value ? `安装 Minecraft 基岩版 ${versionId.value}` : '安装 Minecraft 基岩版'))
const rawPercent = computed(() => Math.min(100, Math.max(0, progress.value?.percent ?? 0)))
const percent = computed(() => Math.round(rawPercent.value))
const barScale = computed(() => Math.max(0, Math.min(1, rawPercent.value / 100)))
const phase = computed(() => progress.value?.phase ?? 'downloading')
const displayPhase = computed(() => (phase.value === 'probing' ? 'downloading' : phase.value))
const failed = computed(() => phase.value === 'error')
const cancelled = computed(() => phase.value === 'cancelled')
const done = computed(() => phase.value === 'installed' || phase.value === 'completed')
const currentLabel = computed(() => {
  const rawLabel = progress.value?.label || ''
  if (rawLabel && !/测速/.test(rawLabel)) return rawLabel
  switch (displayPhase.value) {
    case 'probing':
    case 'downloading': return sourceText.value || '正在从微软内容分发网络获取安装包'
    case 'verifying': return '正在校验安装包'
    case 'authorizing': return '正在验证游戏授权'
    case 'extracting': return '正在安装游戏文件'
    case 'installing': return '正在写入游戏文件'
    case 'completed':
    case 'installed': return '安装完成'
    case 'cancelled': return '已取消安装'
    case 'error': return '安装失败'
    default: return '准备安装'
  }
})
const phaseBadge = computed(() => {
  if (done.value) return '已完成'
  if (failed.value) return '安装失败'
  if (cancelled.value) return '已取消'
  switch (phase.value) {
    case 'probing': return '连接中'
    case 'downloading': return '下载中'
    case 'verifying': return '校验中'
    case 'authorizing': return '验证授权'
    case 'extracting': return '安装中'
    case 'installing': return '写入中'
    default: return '准备中'
  }
})
const heroIcon = computed(() => {
  if (done.value) return 'checkmark_16_regular'
  if (failed.value || cancelled.value) return 'info_16_regular'
  return displayPhase.value === 'downloading' ? 'arrow_download_24_regular' : 'cube_24_regular'
})
const indeterminate = computed(() => {
  if (!running.value || done.value || failed.value || cancelled.value) return false
  if (['probing', 'verifying', 'authorizing', 'installing'].includes(phase.value)) return true
  return phase.value === 'extracting' && !(progress.value?.totalBytes ?? 0)
})

const steps = computed(() => {
  const order = ['downloading', 'verifying', 'authorizing', 'extracting', 'installing', 'completed']
  const labels: Record<string, string> = {
    downloading: '下载游戏文件',
    verifying: '校验安装包完整性',
    authorizing: '验证游戏授权',
    extracting: '安装游戏文件',
    installing: '写入游戏文件',
    completed: '完成安装',
  }
  const shortLabels: Record<string, string> = {
    downloading: '下载',
    verifying: '校验',
    authorizing: '验证',
    extracting: '安装',
    installing: '写入',
    completed: '完成',
  }
  const phaseKey = displayPhase.value === 'installed' ? 'completed' : displayPhase.value
  let currentIndex = order.indexOf(phaseKey)
  if (currentIndex < 0) {
    const value = progress.value?.percent ?? 0
    if (done.value) currentIndex = order.length - 1
    else if (failed.value || cancelled.value) {
      if (value >= 98) currentIndex = 4
      else if (value >= 92.5) currentIndex = 3
      else if (value >= 90.5) currentIndex = 1
      else currentIndex = 0
    } else {
      currentIndex = 0
    }
  }
  return order.map((key, index) => ({
    key,
    label: labels[key],
    short: shortLabels[key],
    state: done.value
      ? 'done'
      : index < currentIndex
        ? 'done'
        : index === currentIndex
          ? (failed.value || cancelled.value ? 'error' : 'active')
          : 'pending',
  }))
})

const metaLeft = computed(() => {
  const value = progress.value
  if (!value) return '正在准备安装'
  if (done.value) return '游戏文件已就绪，可从启动页直接启动'
  if (cancelled.value) return '已停止本次下载安装'
  if (failed.value) return '请关闭弹窗后重试，或检查网络后重新下载'
  switch (value.phase) {
    case 'probing': return '正在连接下载服务器'
    case 'downloading': return sourceText.value || '正在从微软内容分发网络获取安装包'
    case 'verifying': return '下载完成，正在检查安装包'
    case 'authorizing': return '首次安装需要验证微软账号'
    case 'extracting': return '正在安装游戏文件'
    case 'installing': return '正在完成安装'
    default: return ''
  }
})
const byteDetail = computed(() => {
  const value = progress.value
  if (!value) return ''
  if ((value.phase === 'downloading' || value.phase === 'extracting') && value.totalBytes > 0) {
    return `${client.formatDownloadBytes(value.downloadedBytes)} / ${client.formatDownloadBytes(value.totalBytes)}`
  }
  return ''
})
const speedText = computed(() => {
  const value = progress.value
  if (value?.phase === 'downloading' && value.speedBytesPerSecond > 0) {
    return client.formatDownloadSpeed(value.speedBytesPerSecond)
  }
  return ''
})
const etaText = computed(() => {
  const value = progress.value
  if (!value || value.phase !== 'downloading' || value.speedBytesPerSecond <= 0 || value.totalBytes <= value.downloadedBytes) {
    return ''
  }
  const remainSeconds = (value.totalBytes - value.downloadedBytes) / value.speedBytesPerSecond
  if (!Number.isFinite(remainSeconds) || remainSeconds <= 0) return ''
  if (remainSeconds < 3) return '即将完成'
  const totalSeconds = Math.ceil(remainSeconds)
  if (totalSeconds >= 3600) return `剩余约 ${(totalSeconds / 3600).toFixed(1)} 小时`
  const minutes = Math.floor(totalSeconds / 60)
  const seconds = totalSeconds % 60
  if (minutes > 0) return `剩余 ${minutes} 分 ${String(seconds).padStart(2, '0')} 秒`
  return `剩余 ${seconds} 秒`
})
const sourceText = computed(() => {
  const value = progress.value
  if (!value?.mirror) return ''
  const mirror = value.mirror.replace(/^https?:\/\//, '').split('/')[0]
  return `下载源 ${mirror}`
})
const metaRowVisible = computed(() => Boolean(byteDetail.value || speedText.value))
const errorText = computed(() => progress.value?.message || '')

function minimize(): void {
  client.bedrockInstallDialogOpen.value = false
}

function closeDialog(): void {
  if (running.value) {
    minimize()
    return
  }
  client.bedrockInstallDialogOpen.value = false
  client.bedrockInstallLastProgress.value = null
  client.bedrockInstallLastSummary.value = null
}

async function cancelInstall(): Promise<void> {
  const id = progress.value?.id
  if (!id || !running.value) return
  await client.cancelBedrockGameInstall(id).catch(() => undefined)
}
</script>

<template>
  <AclDialog :open="open" :title="title" :subtitle="versionId ? `Minecraft 基岩版 ${versionId}` : 'Minecraft 基岩版'" width="560px" @close="closeDialog">
    <div class="bedrock-install" :class="{ 'is-done': done, 'is-error': failed || cancelled }" aria-live="polite">
      <section class="bedrock-install__panel">
        <div class="bedrock-install__hero">
          <div class="bedrock-install__icon" :class="{ 'is-done': done, 'is-error': failed || cancelled }">
            <AclIcon :name="heroIcon" :size="23" />
          </div>
          <div class="bedrock-install__copy">
            <span class="bedrock-install__phase">{{ phaseBadge }}</span>
            <strong>{{ currentLabel }}</strong>
            <span>{{ metaLeft }}</span>
          </div>
          <div class="bedrock-install__percent-wrap">
            <strong class="bedrock-install__percent">{{ percent }}<small>%</small></strong>
            <span v-if="etaText" class="bedrock-install__eta">{{ etaText }}</span>
          </div>
        </div>

        <div
          class="bedrock-install__track"
          :class="{ 'is-error': failed || cancelled, 'is-indeterminate': indeterminate }"
          role="progressbar"
          :aria-valuenow="percent"
          aria-valuemin="0"
          aria-valuemax="100"
        >
          <span :style="{ transform: `scaleX(${barScale})` }" />
        </div>

        <div v-if="metaRowVisible" class="bedrock-install__meta">
          <span class="bedrock-install__bytes">{{ byteDetail }}</span>
          <span class="bedrock-install__meta-end">
            <span v-if="speedText" class="bedrock-install__chip">{{ speedText }}</span>
          </span>
        </div>
      </section>

      <ol class="bedrock-install__steps" aria-label="安装进度">
        <li v-for="step in steps" :key="step.key" :class="`is-${step.state}`" :title="step.label">
          <span class="bedrock-install__dot">
            <AclIcon v-if="step.state === 'done'" name="checkmark_16_regular" :size="11" />
            <span v-else-if="step.state === 'active'" class="bedrock-install__spinner" aria-hidden="true" />
            <span v-else-if="step.state === 'error'" class="bedrock-install__step-error" aria-hidden="true">!</span>
          </span>
          <span class="bedrock-install__step-label">{{ step.short }}</span>
        </li>
      </ol>

      <p v-if="errorText" class="bedrock-install__error" role="alert">
        <AclIcon name="info_16_regular" :size="14" />
        <span>{{ errorText }}</span>
      </p>
      <p v-else-if="done" class="bedrock-install__done">
        <AclIcon name="checkmark_16_regular" :size="14" />
        <span>安装完成，版本已添加到已安装列表</span>
      </p>
    </div>

    <template #footer>
      <button v-if="running" class="bedrock-install__btn" type="button" @click="cancelInstall">取消</button>
      <button v-else class="bedrock-install__btn bedrock-install__btn--primary" type="button" data-autofocus @click="closeDialog">
        {{ done ? '完成' : '关闭' }}
      </button>
    </template>
  </AclDialog>
</template>

<style scoped>
.bedrock-install {
  display: grid;
  gap: 14px;
}

.bedrock-install__panel {
  display: grid;
  gap: 10px;
  padding: 14px 15px 12px;
  border: 1px solid color-mix(in srgb, var(--accent) 24%, var(--border));
  border-radius: 14px;
  background:
    radial-gradient(120% 140% at 0% 0%, color-mix(in srgb, var(--accent) 12%, transparent), transparent 55%),
    var(--accent-soft);
  transition: border-color 260ms ease, background-color 260ms ease;
}

.bedrock-install.is-error .bedrock-install__panel {
  border-color: color-mix(in srgb, var(--danger) 26%, var(--border));
}

.bedrock-install__hero {
  display: flex;
  align-items: center;
  gap: 12px;
}

.bedrock-install__icon {
  position: relative;
  display: grid;
  flex: 0 0 auto;
  place-items: center;
  width: 46px;
  height: 46px;
  border-radius: 14px;
  background: color-mix(in srgb, var(--accent) 16%, var(--surface));
  color: var(--accent-strong);
  box-shadow: inset 0 1px 0 color-mix(in srgb, #fff 26%, transparent),
    0 8px 18px -12px color-mix(in srgb, var(--accent) 65%, transparent);
}

.bedrock-install__icon:not(.is-done):not(.is-error)::after {
  content: '';
  position: absolute;
  inset: -5px;
  border: 1px solid color-mix(in srgb, var(--accent) 28%, transparent);
  border-radius: 18px;
  display: none;
  pointer-events: none;
}

.bedrock-install__icon.is-done {
  background: color-mix(in srgb, #16a34a 14%, var(--surface));
  color: #15803d;
  box-shadow: none;
}

.bedrock-install__icon.is-error {
  background: color-mix(in srgb, var(--danger) 12%, var(--surface));
  color: var(--danger);
  box-shadow: none;
}

.bedrock-install__copy {
  display: grid;
  flex: 1;
  gap: 3px;
  min-width: 0;
}

.bedrock-install__phase {
  width: fit-content;
  padding: 2px 7px;
  border-radius: 999px;
  background: color-mix(in srgb, var(--accent) 13%, var(--surface));
  color: var(--accent-strong);
  font-size: 9.5px;
  font-weight: 700;
  letter-spacing: 0.02em;
  line-height: 1.4;
}

.bedrock-install.is-error .bedrock-install__phase {
  background: color-mix(in srgb, var(--danger) 11%, var(--surface));
  color: var(--danger);
}

.bedrock-install.is-done .bedrock-install__phase {
  background: color-mix(in srgb, #16a34a 12%, var(--surface));
  color: #15803d;
}

.bedrock-install__copy strong {
  overflow: hidden;
  color: var(--text);
  font-size: 13.5px;
  font-weight: 700;
  line-height: 1.35;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.bedrock-install__copy > span:last-child {
  color: var(--text-2);
  font-size: 11px;
  line-height: 1.5;
}

.bedrock-install__percent-wrap {
  display: flex;
  flex: 0 0 auto;
  flex-direction: column;
  align-items: flex-end;
  gap: 2px;
  min-width: 76px;
}

.bedrock-install__percent {
  display: flex;
  align-items: baseline;
  color: var(--text);
  font-size: 28px;
  font-weight: 760;
  font-variant-numeric: tabular-nums;
  letter-spacing: -0.03em;
  line-height: 1;
}

.bedrock-install__percent small {
  margin-left: 1px;
  color: var(--text-2);
  font-size: 13px;
  font-weight: 700;
  letter-spacing: 0;
}

.bedrock-install__eta {
  color: var(--text-3);
  font-size: 10px;
  font-weight: 600;
  white-space: nowrap;
}

.bedrock-install__track {
  position: relative;
  height: 8px;
  overflow: hidden;
  border-radius: 999px;
  background: color-mix(in srgb, var(--border) 68%, transparent);
  box-shadow: inset 0 1px 1px color-mix(in srgb, var(--shadow) 12%, transparent);
}

.bedrock-install__track > span {
  position: relative;
  display: block;
  width: 100%;
  height: 100%;
  overflow: hidden;
  border-radius: inherit;
  background: linear-gradient(90deg, var(--accent), color-mix(in srgb, var(--accent) 80%, #fff));
  transform-origin: left center;
  will-change: transform;
  transition: transform 520ms cubic-bezier(0.22, 0.8, 0.36, 1);
}

.bedrock-install__track > span::after {
  content: '';
  position: absolute;
  inset: 0;
  width: 52%;
  background: linear-gradient(100deg, transparent, rgba(255, 255, 255, 0.42), transparent);
  display: none;
  pointer-events: none;
}

.bedrock-install__track.is-indeterminate::after {
  content: '';
  position: absolute;
  inset: 0;
  width: 38%;
  display: none;
  pointer-events: none;
}

.bedrock-install__track.is-indeterminate > span {
  opacity: 0.72;
}

.bedrock-install__track.is-error > span {
  background: var(--danger);
}

.bedrock-install__track.is-error > span::after,
.bedrock-install__track.is-error::after {
  display: none;
  animation: none;
}

.bedrock-install__meta {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  min-height: 18px;
  color: var(--text-2);
  font-size: 10.5px;
  font-variant-numeric: tabular-nums;
}

.bedrock-install__bytes {
  min-width: 0;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.bedrock-install__meta-end {
  display: flex;
  flex: 0 0 auto;
  align-items: center;
  gap: 6px;
  min-width: 0;
}

.bedrock-install__chip {
  padding: 2px 7px;
  border: 1px solid color-mix(in srgb, var(--accent) 20%, transparent);
  border-radius: 999px;
  background: color-mix(in srgb, var(--surface) 72%, transparent);
  color: var(--accent-strong);
  font-size: 10px;
  font-weight: 650;
  white-space: nowrap;
}

.bedrock-install__source {
  overflow: hidden;
  max-width: 150px;
  color: var(--text-3);
  font-size: 10px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.bedrock-install__steps {
  display: grid;
  grid-template-columns: repeat(6, minmax(0, 1fr));
  margin: 0;
  padding: 0 2px;
  list-style: none;
}

.bedrock-install__steps li {
  position: relative;
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 6px;
  color: var(--text-3);
  font-size: 10.5px;
  font-weight: 600;
  transition: color 240ms ease;
}

.bedrock-install__steps li:not(:last-child)::after {
  content: '';
  position: absolute;
  top: 9px;
  right: calc(-50% + 13px);
  left: calc(50% + 13px);
  height: 1px;
  background: var(--border);
  transition: background 320ms ease;
}

.bedrock-install__steps li.is-done:not(:last-child)::after {
  background: color-mix(in srgb, var(--accent) 48%, var(--border));
}

.bedrock-install__steps li.is-active {
  color: var(--text);
  font-weight: 700;
}

.bedrock-install__steps li.is-done {
  color: var(--text-2);
}

.bedrock-install__steps li.is-error {
  color: var(--danger);
  font-weight: 700;
}

.bedrock-install__dot {
  position: relative;
  z-index: 1;
  display: grid;
  flex: 0 0 auto;
  place-items: center;
  width: 18px;
  height: 18px;
  border: 1px solid var(--border);
  border-radius: 999px;
  background: var(--surface);
  color: var(--text-3);
  transition: border-color 240ms ease, background-color 240ms ease, color 240ms ease;
}

.bedrock-install__steps li.is-done .bedrock-install__dot {
  border-color: color-mix(in srgb, var(--accent) 30%, var(--border));
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.bedrock-install__steps li.is-active .bedrock-install__dot {
  border-color: color-mix(in srgb, var(--accent) 48%, var(--border));
  background: var(--surface);
}

.bedrock-install__steps li.is-error .bedrock-install__dot {
  border-color: color-mix(in srgb, var(--danger) 45%, var(--border));
  background: color-mix(in srgb, var(--danger) 12%, var(--surface));
  color: var(--danger);
}

.bedrock-install__spinner {
  width: 9px;
  height: 9px;
  border: 1.5px solid color-mix(in srgb, var(--accent) 28%, transparent);
  border-top-color: var(--accent);
  border-radius: 50%;
  animation: bedrock-spin 0.8s linear infinite;
}

.bedrock-install__step-error {
  font-size: 10px;
  font-weight: 800;
  line-height: 1;
}

.bedrock-install__step-label {
  overflow: hidden;
  max-width: 100%;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.bedrock-install__error,
.bedrock-install__done {
  display: flex;
  align-items: flex-start;
  gap: 6px;
  margin: 0;
  padding: 9px 11px;
  border-radius: 10px;
  font-size: 11.5px;
  line-height: 1.5;
  white-space: pre-line;
  word-break: break-word;
}

.bedrock-install__error {
  background: color-mix(in srgb, var(--danger) 9%, var(--surface));
  color: var(--danger);
}

.bedrock-install__done {
  background: color-mix(in srgb, #16a34a 9%, var(--surface));
  color: #15803d;
  font-weight: 650;
}

.bedrock-install__btn {
  height: 32px;
  padding: 0 14px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text-2);
  font: inherit;
  font-size: 12px;
  font-weight: 650;
  cursor: pointer;
}

.bedrock-install__btn--primary {
  border-color: transparent;
  background: var(--accent);
  color: #fff;
}

@keyframes bedrock-spin {
  to { transform: rotate(360deg); }
}

</style>
