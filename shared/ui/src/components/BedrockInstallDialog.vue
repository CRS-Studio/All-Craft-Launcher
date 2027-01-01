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
const percent = computed(() => Math.min(100, Math.max(0, Math.round(progress.value?.percent ?? 0))))
const phase = computed(() => progress.value?.phase ?? 'downloading')
const displayPhase = computed(() => (phase.value === 'probing' ? 'downloading' : phase.value))
const failed = computed(() => phase.value === 'error')
const cancelled = computed(() => phase.value === 'cancelled')
const done = computed(() => phase.value === 'installed' || phase.value === 'completed')
const currentLabel = computed(() => {
  const rawLabel = progress.value?.label || ''
  if (rawLabel && !/测速/.test(rawLabel)) return rawLabel
  switch (displayPhase.value) {
    case 'downloading': return '正在下载游戏文件'
    case 'verifying': return '正在校验安装包'
    case 'authorizing': return '正在验证微软商店账号'
    case 'extracting': return '正在解包游戏文件'
    case 'installing': return '正在注册并安装游戏文件'
    case 'completed':
    case 'installed': return '安装完成'
    case 'cancelled': return '已取消安装'
    case 'error': return '安装失败'
    default: return '准备安装'
  }
})

const steps = computed(() => {
  const order = ['downloading', 'verifying', 'authorizing', 'extracting', 'installing', 'completed']
  const labels: Record<string, string> = {
    downloading: '下载游戏文件',
    verifying: '校验安装包完整性',
    authorizing: '验证微软商店账号',
    extracting: '解包并写入游戏文件',
    installing: '注册为可启动应用',
    completed: '完成安装',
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
  if (!value) return ''
  if (value.phase === 'downloading') {
    if (value.totalBytes > 0) {
      return `${client.formatDownloadBytes(value.downloadedBytes)} / ${client.formatDownloadBytes(value.totalBytes)}`
    }
    return client.formatDownloadBytes(value.downloadedBytes)
  }
  if (value.phase === 'extracting') return '正在释放游戏文件到版本目录'
  if (value.phase === 'verifying') return '下载已完成，正在校验安装包'
  if (value.phase === 'authorizing') return '首次安装需要选择已购买 Minecraft 的微软账号'
  if (value.phase === 'installing') return '正在写入应用注册信息'
  if (value.phase === 'probing') return '正在准备下载游戏文件'
  if (value.phase === 'completed' || value.phase === 'installed') return '游戏文件已就绪，可从启动页直接启动'
  if (value.phase === 'cancelled') return '已停止本次下载安装'
  return ''
})
const speedText = computed(() => {
  const value = progress.value
  if (value?.phase === 'downloading' && value.speedBytesPerSecond > 0) {
    return client.formatDownloadSpeed(value.speedBytesPerSecond)
  }
  return ''
})
const sourceText = computed(() => {
  const value = progress.value
  if (!value?.mirror) return ''
  const mirror = value.mirror.replace(/^https?:[/][/]/, '').split('/')[0]
  return `下载源 ${mirror}`
})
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
    <div class="bedrock-install" aria-live="polite">
      <div class="bedrock-install__hero">
        <div class="bedrock-install__icon" :class="{ 'is-done': done, 'is-error': failed || cancelled }">
          <AclIcon :name="done ? 'checkmark_16_regular' : failed || cancelled ? 'info_16_regular' : 'cube_24_regular'" :size="22" />
        </div>
        <div class="bedrock-install__copy">
          <strong>{{ currentLabel }}</strong>
          <span>{{ metaLeft }}</span>
        </div>
        <strong class="bedrock-install__percent">{{ percent }}%</strong>
      </div>

      <div
        class="bedrock-install__track"
        :class="{ 'is-error': failed || cancelled }"
        role="progressbar"
        :aria-valuenow="percent"
        aria-valuemin="0"
        aria-valuemax="100"
      >
        <span :style="{ transform: `scaleX(${percent / 100})` }" />
      </div>

      <div class="bedrock-install__meta">
        <span>{{ speedText }}</span>
        <span>{{ sourceText }}</span>
      </div>

      <ol class="bedrock-install__steps">
        <li v-for="step in steps" :key="step.key" :class="`is-${step.state}`">
          <span class="bedrock-install__dot">
            <AclIcon v-if="step.state === 'done'" name="checkmark_16_regular" :size="10" />
            <span v-else-if="step.state === 'active'" class="bedrock-install__spinner" aria-hidden="true" />
          </span>
          <span>{{ step.label }}</span>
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
  gap: 12px;
}

.bedrock-install__hero {
  display: flex;
  align-items: center;
  gap: 12px;
}

.bedrock-install__icon {
  display: grid;
  flex: 0 0 auto;
  place-items: center;
  width: 44px;
  height: 44px;
  border-radius: 13px;
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.bedrock-install__icon.is-done {
  background: color-mix(in srgb, #16a34a 14%, var(--surface));
  color: #15803d;
}

.bedrock-install__icon.is-error {
  background: color-mix(in srgb, var(--danger) 12%, var(--surface));
  color: var(--danger);
}

.bedrock-install__copy {
  display: grid;
  flex: 1;
  gap: 2px;
  min-width: 0;
}

.bedrock-install__copy strong {
  color: var(--text);
  font-size: 13px;
}

.bedrock-install__copy span {
  color: var(--text-3);
  font-size: 11.5px;
  line-height: 1.45;
}

.bedrock-install__percent {
  flex: 0 0 auto;
  color: var(--text);
  font-size: 22px;
  font-variant-numeric: tabular-nums;
}

.bedrock-install__track {
  height: 7px;
  overflow: hidden;
  border-radius: 999px;
  background: color-mix(in srgb, var(--border) 72%, transparent);
}

.bedrock-install__track span {
  display: block;
  width: 100%;
  height: 100%;
  border-radius: inherit;
  background: var(--accent);
  transform-origin: left center;
  transition: transform 420ms cubic-bezier(0.22, 0.8, 0.36, 1);
}

.bedrock-install__track.is-error span {
  background: var(--danger);
}

.bedrock-install__meta {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  min-height: 16px;
  color: var(--text-3);
  font-size: 11px;
}

.bedrock-install__steps {
  display: grid;
  gap: 7px;
  margin: 0;
  padding: 10px 12px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface-2);
  list-style: none;
}

.bedrock-install__steps li {
  display: flex;
  align-items: center;
  gap: 8px;
  color: var(--text-3);
  font-size: 11.5px;
}

.bedrock-install__steps li.is-active {
  color: var(--text);
  font-weight: 650;
}

.bedrock-install__steps li.is-done {
  color: var(--text-2);
}

.bedrock-install__steps li.is-error {
  color: var(--danger);
  font-weight: 650;
}

.bedrock-install__steps li.is-error .bedrock-install__dot {
  border-color: color-mix(in srgb, var(--danger) 45%, var(--border));
  background: color-mix(in srgb, var(--danger) 12%, var(--surface));
}

.bedrock-install__dot {
  display: grid;
  flex: 0 0 auto;
  place-items: center;
  width: 16px;
  height: 16px;
  border: 1px solid var(--border);
  border-radius: 999px;
  background: var(--surface);
}

.bedrock-install__steps li.is-done .bedrock-install__dot {
  border-color: transparent;
  background: color-mix(in srgb, #16a34a 16%, var(--surface));
  color: #15803d;
}

.bedrock-install__steps li.is-active .bedrock-install__dot {
  border-color: color-mix(in srgb, var(--accent) 40%, var(--border));
}

.bedrock-install__spinner {
  width: 8px;
  height: 8px;
  border: 1.5px solid color-mix(in srgb, var(--accent) 30%, transparent);
  border-top-color: var(--accent);
  border-radius: 50%;
  animation: bedrock-spin 0.8s linear infinite;
}

.bedrock-install__error,
.bedrock-install__done {
  display: flex;
  align-items: flex-start;
  gap: 6px;
  margin: 0;
  padding: 8px 10px;
  border-radius: 9px;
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

.bedrock-install__btn--danger {
  color: var(--danger);
}

@keyframes bedrock-spin {
  to { transform: rotate(360deg); }
}
</style>
