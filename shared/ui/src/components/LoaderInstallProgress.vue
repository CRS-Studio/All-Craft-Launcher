<script setup lang="ts">
import { computed } from 'vue'
import { useAclClient } from '../composables/useAclClient'

const props = defineProps<{ versionId: string }>()
const client = useAclClient()

const progress = computed(() => {
  const task = client.javaInstallTask.value
  if (task && task.id === props.versionId) {
    return {
      id: task.id,
      phase: task.phase,
      percent: task.percent,
      downloadedBytes: task.downloadedBytes,
      totalBytes: task.totalBytes,
      speedBytesPerSecond: task.speedBytesPerSecond,
      label: task.label,
    }
  }
  return client.javaInstallProgress.value[props.versionId]
})
const progressPercent = computed(() => Math.min(100, Math.max(0, Math.round(progress.value?.percent ?? 0))))
const showTransfer = computed(() => {
  const value = progress.value
  return Boolean(value && (value.phase === 'downloading' || value.phase === 'loader') && value.totalBytes > 0)
})
const showSpeed = computed(() => {
  const value = progress.value
  return Boolean(showTransfer.value && value && value.speedBytesPerSecond > 0)
})
</script>

<template>
  <div class="installer-progress" role="progressbar" :aria-valuenow="progressPercent" aria-valuemin="0" aria-valuemax="100">
    <div class="installer-progress__head">
      <span>{{ progress?.label || '准备安装' }}</span>
      <strong>{{ progressPercent }}%</strong>
    </div>
    <div class="installer-progress__track"><span :style="{ transform: `scaleX(${progressPercent / 100})` }" /></div>
    <div class="installer-progress__meta">
      <span v-if="showTransfer && progress">
        {{ `${client.formatDownloadBytes(progress.downloadedBytes)} / ${client.formatDownloadBytes(progress.totalBytes)}` }}
      </span>
      <span v-else-if="progress?.phase === 'checking'">正在检查本地文件</span>
      <span v-else />
      <span>{{ showSpeed && progress ? client.formatDownloadSpeed(progress.speedBytesPerSecond) : '' }}</span>
    </div>
  </div>
</template>

<style scoped>
.installer-progress {
  display: grid;
  gap: 5px;
  padding: 10px 11px;
  border: 1px solid color-mix(in srgb, var(--accent) 24%, var(--border));
  border-radius: 11px;
  background: var(--accent-soft);
}

.installer-progress__head,
.installer-progress__meta {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
}

.installer-progress__head {
  color: var(--text);
  font-size: 11.5px;
  font-weight: 650;
}

.installer-progress__track {
  height: 6px;
  overflow: hidden;
  border-radius: 999px;
  background: color-mix(in srgb, var(--border) 72%, transparent);
}

.installer-progress__track span {
  display: block;
  width: 100%;
  height: 100%;
  border-radius: inherit;
  background: var(--accent);
  transform-origin: left center;
  will-change: transform;
  transition: transform 480ms cubic-bezier(0.22, 0.8, 0.36, 1);
}

.installer-progress__meta {
  color: var(--text-2);
  font-size: 10.5px;
}
</style>
