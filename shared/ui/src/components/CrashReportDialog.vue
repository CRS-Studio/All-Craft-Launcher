<script setup lang="ts">
import { computed, onBeforeUnmount, ref, watch } from 'vue'
import AclDialog from './AclDialog.vue'
import ManualRepairDialog from './ManualRepairDialog.vue'
import { useAclClient, type JavaDiagnosis, type JavaRepairResult } from '../composables/useAclClient'

type CrashPhase = 'idle' | 'analyzing' | 'diagnosed' | 'repairing' | 'repaired'

const client = useAclClient()
const phase = ref<CrashPhase>('idle')
const error = ref('')
const diagnosis = ref<JavaDiagnosis | null>(null)
const repair = ref<JavaRepairResult | null>(null)
const manualOpen = ref(false)
let runToken = 0

const isAnalyzing = computed(() => phase.value === 'analyzing')
const isRepairing = computed(() => phase.value === 'repairing')
const isBusy = computed(() => isAnalyzing.value || isRepairing.value)

const crash = computed(() => client.gameCrash.value)
const dialogTitle = computed(() => (diagnosis.value ? '崩溃分析' : '游戏崩溃了'))
const dialogSubtitle = computed(() => {
  const current = crash.value
  if (!current) return ''
  return `${current.version || 'Java 版'} 退出代码 ${current.exitCode}`
})

const summaryText = computed(() => {
  const current = diagnosis.value
  if (!current) return ''
  if (current.issues.length === 0) {
    return current.healthy ? '未发现问题' : '未定位到原因'
  }
  return `${current.issues.length} 个问题`
})

const summaryTag = computed(() => {
  const current = diagnosis.value
  if (!current || current.issues.length === 0) return ''
  return current.fixableCount > 0 ? `${current.fixableCount} 个可修复` : '需手动处理'
})

const repairText = computed(() => {
  const result = repair.value
  if (!result) return ''
  if (result.failedActions.length > 0) {
    return result.actions.length > 0 ? '部分修复' : '修复失败'
  }
  if (result.actions.length === 0) return '没有可自动修复的项目，请手动处理'
  return '修复完成'
})

const errorText = computed(() => {
  if (!error.value) return ''
  return `${diagnosis.value ? '修复失败' : '分析失败'} ${error.value}`
})

function reset(): void {
  runToken += 1
  phase.value = 'idle'
  error.value = ''
  diagnosis.value = null
  repair.value = null
}

watch(
  () => client.gameCrash.value,
  (next) => {
    reset()
    if (next) {
      void analyze()
    }
  },
  { immediate: true },
)

onBeforeUnmount(() => {
  runToken += 1
})

function close(): void {
  manualOpen.value = false
  client.gameCrash.value = null
}

function onManualSettings(): void {
  close()
}

async function analyze(): Promise<void> {
  const current = client.gameCrash.value
  if (!current || isBusy.value) return
  const token = ++runToken
  phase.value = 'analyzing'
  error.value = ''
  diagnosis.value = null
  repair.value = null
  try {
    const result = await client.diagnoseJava(current.version || undefined, current.exitCode, true)
    if (token !== runToken) return
    diagnosis.value = result
    phase.value = 'diagnosed'
  } catch (cause) {
    if (token !== runToken) return
    error.value = cause instanceof Error ? cause.message : String(cause)
    phase.value = 'idle'
  }
}

async function repairNow(): Promise<void> {
  const current = client.gameCrash.value
  if (!current || !diagnosis.value || isBusy.value || repair.value) return
  const token = runToken
  phase.value = 'repairing'
  error.value = ''
  try {
    const result = await client.repairJava(current.version || undefined, current.exitCode, true)
    if (token !== runToken) return
    repair.value = result
    diagnosis.value = result.after
    phase.value = 'repaired'
  } catch (cause) {
    if (token !== runToken) return
    error.value = cause instanceof Error ? cause.message : String(cause)
    phase.value = 'diagnosed'
  }
}
</script>

<template>
  <AclDialog
    :open="Boolean(crash)"
    :title="dialogTitle"
    :subtitle="dialogSubtitle"
    :width="diagnosis ? '580px' : '400px'"
    @close="close"
  >
    <Transition name="crash-view" mode="out-in">
      <div v-if="!diagnosis" key="alert" class="crash-view">
        <p v-if="isAnalyzing" class="crash-status">
          <span class="crash-spinner" aria-hidden="true" />
          <span>正在分析</span>
        </p>
        <p v-else-if="error" class="crash-error">{{ errorText }}</p>
        <p v-else class="crash-text">游戏进程未正常退出</p>
      </div>

      <div v-else key="diagnosis" class="crash-view">
        <div class="crash-summary">
          <strong>{{ summaryText }}</strong>
          <span v-if="summaryTag" class="crash-summary__tag" :class="{ 'is-manual': diagnosis.issues.length > 0 && diagnosis.fixableCount === 0 }">{{ summaryTag }}</span>
        </div>
        <p v-if="diagnosis.issues.length > 0 && diagnosis.fixableCount === 0" class="crash-manual-hint">
          这个问题无法自动修复，请点击“手动修复”处理。
        </p>

        <div v-if="diagnosis.issues.length > 0" class="crash-issues">
          <article
            v-for="issue in diagnosis.issues"
            :key="issue.code + issue.title"
            class="crash-issue"
          >
            <div class="crash-issue__head">
              <strong>{{ issue.title }}</strong>
              <span v-if="!issue.fixable" class="crash-issue__tag">需手动处理</span>
            </div>
            <p class="crash-issue__detail">{{ issue.detail }}</p>
            <p v-if="issue.suggestion" class="crash-issue__suggestion">
              {{ issue.suggestion }}
            </p>
          </article>
        </div>

        <div v-if="isRepairing || repair || error" class="crash-repair">
          <p v-if="isRepairing" class="crash-status">
            <span class="crash-spinner" aria-hidden="true" />
            <span>正在修复</span>
          </p>
          <template v-else-if="repair">
            <p class="crash-repair__status">{{ repairText }}</p>
            <ul v-if="repair.actions.length > 0" class="crash-actions">
              <li v-for="(action, index) in repair.actions.slice(0, 4)" :key="index">{{ action }}</li>
            </ul>
            <p v-if="repair.failedActions.length > 0" class="crash-error">
              {{ repair.failedActions.join(' ') }}
            </p>
          </template>
          <p v-else class="crash-error">{{ errorText }}</p>
        </div>
      </div>
    </Transition>

    <template #footer>
      <template v-if="!diagnosis">
        <button class="crash-button" type="button" @click="close">关闭</button>
        <button class="crash-button crash-button--primary" type="button" :disabled="isBusy" @click="analyze">
          {{ isAnalyzing ? '分析中' : '分析' }}
        </button>
      </template>
      <template v-else>
        <button class="crash-button" type="button" @click="close">关闭</button>
        <button class="crash-button" type="button" :disabled="isRepairing" @click="manualOpen = true">
          手动修复
        </button>
        <button
          v-if="phase !== 'repaired' && diagnosis.fixableCount > 0"
          class="crash-button crash-button--primary"
          type="button"
          :disabled="isRepairing"
          @click="repairNow"
        >
          {{ isRepairing ? '修复中' : '自动修复' }}
        </button>
      </template>
    </template>
  </AclDialog>
  <ManualRepairDialog
    :open="manualOpen"
    title="手动修复游戏问题"
    :subtitle="diagnosis ? `退出代码 ${crash?.exitCode ?? 0} · 按条目处理或跳转到对应位置` : ''"
    :issues="diagnosis?.issues ?? []"
    :version-dir="diagnosis?.versionDir || ''"
    :mods-dir="diagnosis?.modsDir || ''"
    :can-repair="Boolean(diagnosis && diagnosis.fixableCount > 0 && phase !== 'repaired')"
    :repairing="isRepairing"
    :version-id="diagnosis?.versionId || crash?.version || ''"
    @close="manualOpen = false"
    @repair="repairNow"
    @settings="onManualSettings"
  />
</template>

<style scoped>
.crash-view {
  min-height: 20px;
}

.crash-text,
.crash-summary,
.crash-status,
.crash-manual-hint {
  margin: 8px 0 0;
  padding: 8px 10px;
  border-radius: 9px;
  background: color-mix(in srgb, var(--warning, #d68b1b) 12%, transparent);
  color: var(--text-2);
  font-size: 12px;
  line-height: 1.6;
}

.crash-error {
  margin: 0;
  color: var(--text-2);
  font-size: 12.5px;
  line-height: 1.65;
}

.crash-summary {
  display: flex;
  flex-wrap: wrap;
  align-items: baseline;
  column-gap: 10px;
  color: var(--text);
  font-weight: 600;
}

.crash-summary__tag {
  color: var(--text-3);
  font-size: 12px;
  font-weight: 500;
}

.crash-error {
  color: var(--danger);
}

.crash-status {
  display: flex;
  align-items: center;
  gap: 8px;
}

.crash-spinner {
  flex: 0 0 auto;
  width: 14px;
  height: 14px;
  border: 1.5px solid color-mix(in srgb, var(--text-3) 28%, transparent);
  border-top-color: var(--accent);
  border-radius: 50%;
  animation: crash-spin 850ms linear infinite;
}

.crash-issues {
  margin-top: 10px;
  border-top: 1px solid var(--border);
}

.crash-issue {
  padding: 11px 0;
  border-bottom: 1px solid var(--border);
}

.crash-issue__head {
  display: flex;
  align-items: baseline;
  gap: 8px;
  color: var(--text);
  font-size: 12.5px;
  line-height: 1.45;
}

.crash-issue__head strong {
  font-weight: 700;
}

.crash-issue__tag {
  color: var(--text-3);
  font-size: 11px;
  font-weight: 500;
}

.crash-issue__detail {
  margin: 4px 0 0;
  color: var(--text-2);
  font-size: 12px;
  line-height: 1.65;
  word-break: break-word;
}

.crash-issue__evidence {
  margin: 4px 0 0;
  padding: 0;
  list-style: none;
  color: var(--text-3);
  font-family: var(--font-mono);
  font-size: 10.5px;
  line-height: 1.55;
}

.crash-issue__evidence li {
  overflow-wrap: anywhere;
}

.crash-issue__suggestion {
  margin: 5px 0 0;
  color: var(--text-2);
  font-size: 12px;
  line-height: 1.6;
}



.crash-repair {
  margin-top: 14px;
  padding-top: 12px;
  border-top: 1px solid var(--border);
}

.crash-repair__status {
  margin: 0;
  color: var(--text);
  font-size: 12.5px;
  font-weight: 650;
  line-height: 1.5;
}

.crash-actions {
  margin: 6px 0 0;
  padding-left: 17px;
  color: var(--text-2);
  font-size: 12px;
  line-height: 1.7;
}

.crash-repair .crash-error {
  margin-top: 6px;
}

.crash-button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  height: 36px;
  padding: 0 18px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  color: var(--text-2);
  font: inherit;
  font-size: 12.5px;
  font-weight: 650;
  cursor: pointer;
}

.crash-button:hover:not(:disabled) {
  border-color: var(--border-strong);
  color: var(--text);
}

.crash-button--primary {
  min-width: 92px;
  border-color: transparent;
  background: var(--accent);
  color: #fff;
}

.crash-button--primary:hover:not(:disabled) {
  border-color: transparent;
  background: var(--accent-strong);
  color: #fff;
}

.crash-button:disabled {
  cursor: not-allowed;
  opacity: 0.55;
}

.crash-view-enter-active,
.crash-view-leave-active {
  transition: opacity 140ms ease;
}

.crash-view-enter-from,
.crash-view-leave-to {
  opacity: 0;
}

:global(.app-shell[data-motion='off']) .crash-spinner {
  animation: none;
}

:global(.app-shell[data-motion='off']) .crash-view-enter-active,
:global(.app-shell[data-motion='off']) .crash-view-leave-active {
  transition: none;
}

@keyframes crash-spin {
  to {
    transform: rotate(360deg);
  }
}
</style>