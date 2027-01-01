<script setup lang="ts">
import { computed, ref, watch } from 'vue'
import AclIcon from './AclIcon.vue'
import ManualRepairDialog from './ManualRepairDialog.vue'
import { pendingSettingsIntent } from '../utils/settingsIntent'
import { useAclClient, type JavaDiagnosis, type JavaDiagnosisIssue, type JavaRepairResult, type ModScanResult, type WorldBackupsResult } from '../composables/useAclClient'

const client = useAclClient()
const message = ref('')
const isError = ref(false)
const busy = ref('')
const diagnosis = ref<JavaDiagnosis | null>(null)
const repairResult = ref<JavaRepairResult | null>(null)
const modsResult = ref<ModScanResult | null>(null)
const worldsResult = ref<WorldBackupsResult | null>(null)
const manualOpen = ref(false)
const manualMode = ref<'game' | 'mods'>('game')
let messageTimer: number | undefined

const selectedJava = computed(() => client.config.value.selectedJavaVersion || client.versions.value.java[0]?.id || '')
const fixableCount = computed(() => diagnosis.value?.fixableCount ?? 0)
const canRepairGame = computed(() => !diagnosis.value || fixableCount.value > 0)
const canRepairManual = computed(() => (manualMode.value === 'mods' ? manualIssues.value.length > 0 : Boolean(diagnosis.value && fixableCount.value > 0)))
let handledIntentNonce = 0
const javaLabel = computed(() => {
  const detection = client.javaDetection.value
  if (!detection) return '尚未检测'
  if (!detection.available) return '未检测到'
  const prefix = detection.source === 'managed' ? '自动配置 Java' : detection.source === 'system' ? '系统 Java' : 'Java'
  return `${prefix} ${detection.version}，主版本 ${detection.major}`
})
const totalBackups = computed(() =>
  (worldsResult.value?.worlds ?? []).reduce((total, world) => total + world.backups.length, 0),
)
const modIssues = computed<JavaDiagnosisIssue[]>(() =>
  (modsResult.value?.conflicts ?? []).map((conflict, index) => ({
    code: `MOD_${conflict.type.toUpperCase()}_${index}`,
    severity: conflict.severity === 'error' ? 'error' : 'warning',
    category: 'mods',
    title: conflict.type === 'duplicate' ? '重复模组' : conflict.type === 'renderer' ? '渲染模组冲突' : '模组功能重叠',
    detail: conflict.message,
    suggestion: '点击“自动修复”即可保留一个并停用其余模组（文件会改名为 .disabled，可随时恢复），也可以打开模组目录手动处理。',
    fixable: true,
    action: 'repair_mods',
    evidence: conflict.files,
    mods: conflict.files,
  })),
)
const manualIssues = computed<JavaDiagnosisIssue[]>(() =>
  manualMode.value === 'mods' ? modIssues.value : (diagnosis.value?.issues ?? []),
)
const manualTitle = computed(() => (manualMode.value === 'mods' ? '手动修复模组冲突' : '手动修复游戏问题'))
const manualSubtitle = computed(() => {
  const version = selectedJava.value
  if (!version) return ''
  return manualMode.value === 'mods' ? `当前版本 ${version} · 模组目录` : `当前版本 ${version} · 按条目处理或跳转到对应位置`
})
const manualVersionDir = computed(() => diagnosis.value?.versionDir || '')
const manualModsDir = computed(() => modsResult.value?.directory || diagnosis.value?.modsDir || '')

function errorText(cause: unknown): string {
  return cause instanceof Error ? cause.message : String(cause)
}

function feedback(text: string, failed = false): void {
  message.value = text
  isError.value = failed
  if (messageTimer) window.clearTimeout(messageTimer)
  messageTimer = window.setTimeout(() => {
    message.value = ''
  }, 3600)
}

async function detectJava(): Promise<void> {
  if (busy.value) return
  busy.value = 'detect'
  try {
    await client.detectJava()
    feedback(javaLabel.value, !client.javaDetection.value?.available)
  } catch (cause) {
    feedback(errorText(cause), true)
  } finally {
    busy.value = ''
  }
}

async function diagnose(versionOverride?: string): Promise<void> {
  const id = versionOverride || selectedJava.value
  if (!id || busy.value) {
    if (!id) feedback('还没有已安装的 Java 版本', true)
    return
  }
  busy.value = 'diagnose'
  try {
    if (versionOverride && client.config.value.selectedJavaVersion !== versionOverride
      && client.versions.value.java.some((item) => item.id === versionOverride)) {
      try {
        await client.selectVersion('java', versionOverride)
      } catch {
        // The diagnosis still works against the explicit version id.
      }
    }
    diagnosis.value = await client.diagnoseJava(id, undefined, true)
    repairResult.value = null
    feedback(diagnosis.value.summary, !diagnosis.value.healthy)
  } catch (cause) {
    diagnosis.value = null
    feedback(errorText(cause), true)
  } finally {
    busy.value = ''
  }
}

async function repair(versionOverride?: string): Promise<void> {
  const id = versionOverride || selectedJava.value
  if (!id || busy.value) {
    if (!id) feedback('还没有已安装的 Java 版本', true)
    return
  }
  if (!diagnosis.value) {
    await diagnose(id)
    if (!diagnosis.value) return
  }
  if (diagnosis.value.fixableCount === 0) {
    manualMode.value = 'game'
    manualOpen.value = true
    feedback('当前问题需要手动修复', true)
    return
  }
  busy.value = 'repair'
  try {
    const result = await client.repairJava(id, undefined, true)
    repairResult.value = result
    diagnosis.value = result.after
    const failed = result.failedActions.length > 0 || !result.healthy
    if (result.actions.length === 0 && !result.healthy) {
      manualMode.value = 'game'
      manualOpen.value = true
    }
    feedback(result.summary || (result.healthy ? '检查完成 未发现问题' : '仍需要手动处理'), failed)
  } catch (cause) {
    feedback(errorText(cause), true)
  } finally {
    busy.value = ''
  }
}

watch(
  pendingSettingsIntent,
  (intent) => {
    if (!intent || intent.category !== 'tools' || !intent.autoCheck || intent.nonce === handledIntentNonce) {
      return
    }
    handledIntentNonce = intent.nonce
    const target = intent.versionId || selectedJava.value
    if (target) {
      void diagnose(target)
    }
  },
  { immediate: true, flush: 'post' },
)

async function openManualGame(): Promise<void> {
  if (busy.value) return
  if (!diagnosis.value) {
    await diagnose()
  }
  if (diagnosis.value) {
    manualMode.value = 'game'
    manualOpen.value = true
  }
}

function openManualMods(): void {
  manualMode.value = 'mods'
  manualOpen.value = true
  if (!modsResult.value) {
    void scanMods().then(() => {
      if (modsResult.value) manualOpen.value = true
    })
  }
}

async function repairMods(): Promise<void> {
  const id = selectedJava.value
  if (!id || busy.value) {
    if (!id) feedback('还没有已安装的 Java 版本', true)
    return
  }
  busy.value = 'mods-repair'
  try {
    const result = await client.repairJava(id)
    const disabled = result.actions.filter((action) => action.includes('停用'))
    modsResult.value = await client.scanMods()
    if (disabled.length > 0) {
      feedback(disabled.join('；'), false)
    } else if (result.failedActions.length > 0) {
      feedback(result.failedActions.join('；'), true)
    } else {
      feedback(modsResult.value.conflicts.length === 0 ? '没有需要修复的模组冲突' : '仍存在需要手动处理的模组冲突', modsResult.value.conflicts.length > 0)
    }
  } catch (cause) {
    feedback(errorText(cause), true)
  } finally {
    busy.value = ''
  }
}

async function repairFromManual(): Promise<void> {
  if (manualMode.value === 'mods') {
    await repairMods()
    return
  }
  await repair()
}

async function scanMods(): Promise<void> {
  if (busy.value) return
  busy.value = 'mods'
  try {
    modsResult.value = await client.scanMods()
    feedback(modsResult.value.healthy ? `已检查 ${modsResult.value.mods.length} 个模组` : `发现 ${modsResult.value.conflicts.length} 个模组问题`, !modsResult.value.healthy)
  } catch (cause) {
    modsResult.value = null
    feedback(errorText(cause), true)
  } finally {
    busy.value = ''
  }
}

async function loadWorlds(): Promise<void> {
  if (busy.value) return
  busy.value = 'worlds'
  try {
    worldsResult.value = await client.loadWorldBackups()
    feedback(`读取到 ${worldsResult.value.worlds.length} 个存档`)
  } catch (cause) {
    worldsResult.value = null
    feedback(errorText(cause), true)
  } finally {
    busy.value = ''
  }
}

async function backupWorld(world: string): Promise<void> {
  if (busy.value) return
  busy.value = `backup:${world}`
  try {
    const created = await client.createWorldBackup(world)
    worldsResult.value = await client.loadWorldBackups()
    feedback(created.created ? `已备份存档 ${world}` : '已按“不保留”设置清理备份，未生成新备份')
  } catch (cause) {
    feedback(errorText(cause), true)
  } finally {
    busy.value = ''
  }
}

async function restoreWorld(world: string, backup: string): Promise<void> {
  if (busy.value) return
  busy.value = `restore:${world}:${backup}`
  try {
    await client.restoreWorldBackup(world, backup)
    worldsResult.value = await client.loadWorldBackups()
    feedback(`已恢复存档 ${world}`)
  } catch (cause) {
    feedback(errorText(cause), true)
  } finally {
    busy.value = ''
  }
}
</script>

<template>
  <div class="tools">
    <div v-if="message" class="tools-banner" :class="{ 'is-error': isError }" role="status">
      <AclIcon :name="isError ? 'info_16_regular' : 'checkmark_16_regular'" :size="13" />
      <span>{{ message }}</span>
    </div>

    <section class="settings-group">
      <h2 class="settings-group__title">运行检测</h2>
      <div class="tool-row">
        <div class="tool-row__copy">
          <strong>Java 运行环境</strong>
          <span>{{ javaLabel }}</span>
        </div>
        <button class="tool-button" type="button" :disabled="Boolean(busy)" @click="detectJava">
          {{ busy === 'detect' ? '检测中' : '检测 Java' }}
        </button>
      </div>
      <div class="tool-row">
        <div class="tool-row__copy">
          <strong>游戏检查与修复</strong>
          <span>{{ selectedJava ? `当前版本 ${selectedJava}` : '尚未安装 Java 版本' }}</span>
        </div>
        <div class="tool-actions">
          <button class="tool-button" type="button" :disabled="Boolean(busy) || !selectedJava" @click="diagnose()">
            {{ busy === 'diagnose' ? '检查中' : '检查' }}
          </button>
          <button class="tool-button tool-button--primary" type="button" :disabled="Boolean(busy) || !selectedJava || !canRepairGame" @click="repair()">
            {{ busy === 'repair' ? '修复中' : (!canRepairGame ? '需手动处理' : '自动修复') }}
          </button>
          <button class="tool-button" type="button" :disabled="Boolean(busy) || !selectedJava" @click="openManualGame">
            手动修复
          </button>
        </div>
      </div>
      <div v-if="diagnosis" class="tool-result">
        <p><strong>{{ diagnosis.summary }}</strong></p>
        <ul v-if="diagnosis.issues.length > 0">
          <li v-for="issue in diagnosis.issues.slice(0, 4)" :key="issue.code + issue.title">
            <span>{{ issue.title }}<em v-if="!issue.fixable" class="tool-manual-tag">需手动处理</em></span>
            <small v-if="issue.suggestion">{{ issue.suggestion }}</small>
          </li>
        </ul>
        <p v-if="repairResult" class="tool-result__ok">
          {{ repairResult.summary }}
          <template v-if="repairResult.actions.length > 0">，已执行 {{ repairResult.actions.length }} 项</template>
        </p>
        <ul v-if="repairResult && repairResult.actions.length > 0" class="tool-actions-list">
          <li v-for="(action, index) in repairResult.actions" :key="index">{{ action }}</li>
        </ul>
        <ul v-if="repairResult && repairResult.failedActions.length > 0" class="tool-actions-list is-error">
          <li v-for="(action, index) in repairResult.failedActions" :key="index">{{ action }}</li>
        </ul>
        <button v-if="diagnosis.issues.length > 0" class="tool-link" type="button" @click="openManualGame">
          查看全部问题与处理方式
        </button>
      </div>
    </section>

    <section class="settings-group">
      <h2 class="settings-group__title">模组检查</h2>
      <div class="tool-row">
        <div class="tool-row__copy">
          <strong>模组冲突</strong>
          <span v-if="modsResult">
            {{ modsResult.mods.length }} 个模组 {{ modsResult.conflicts.length }} 个问题
          </span>
        </div>
        <div class="tool-actions">
          <button class="tool-button" type="button" :disabled="Boolean(busy)" @click="scanMods">
            {{ busy === 'mods' ? '检查中' : '检查模组' }}
          </button>
          <button class="tool-button tool-button--primary" type="button" :disabled="Boolean(busy) || !selectedJava" @click="repairMods">
            {{ busy === 'mods-repair' ? '修复中' : '自动修复' }}
          </button>
          <button class="tool-button" type="button" :disabled="Boolean(busy)" @click="openManualMods">
            手动修复
          </button>
        </div>
      </div>
      <ul v-if="modsResult && modsResult.conflicts.length > 0" class="tool-list">
        <li v-for="(conflict, index) in modsResult.conflicts.slice(0, 6)" :key="index">
          <span>{{ conflict.message }}</span>
          <small>{{ conflict.files.join('、') }}</small>
        </li>
      </ul>
    </section>

    <section class="settings-group">
      <h2 class="settings-group__title">存档备份</h2>
      <div class="tool-row">
        <div class="tool-row__copy">
          <strong>世界存档</strong>
          <span v-if="worldsResult">{{ worldsResult.worlds.length }} 个存档 {{ totalBackups }} 份备份</span>
        </div>
        <button class="tool-button" type="button" :disabled="Boolean(busy)" @click="loadWorlds">
          {{ busy === 'worlds' ? '读取中' : '读取存档' }}
        </button>
      </div>
      <div v-if="worldsResult && worldsResult.worlds.length > 0" class="world-list">
        <div v-for="world in worldsResult.worlds.slice(0, 5)" :key="world.name" class="world-row">
          <div class="world-row__name">
            <strong>{{ world.name }}</strong>
            <small>{{ world.backups.length }} 份备份</small>
          </div>
          <div class="world-row__actions">
            <button
              v-for="backup in world.backups.slice(0, 2)"
              :key="backup.name"
              class="tool-button tool-button--small"
              type="button"
              :disabled="Boolean(busy)"
              @click="restoreWorld(world.name, backup.name)"
            >恢复 {{ backup.name.slice(0, 14) }}</button>
            <button class="tool-button tool-button--small" type="button" :disabled="Boolean(busy)" @click="backupWorld(world.name)">备份</button>
          </div>
        </div>
      </div>
    </section>

    <ManualRepairDialog
      :open="manualOpen"
      :title="manualTitle"
      :subtitle="manualSubtitle"
      :issues="manualIssues"
      :version-dir="manualVersionDir"
      :mods-dir="manualModsDir"
      :version-id="selectedJava"
      :can-repair="canRepairManual"
      :repairing="busy === 'repair' || busy === 'mods-repair'"
      @close="manualOpen = false"
      @repair="repairFromManual"
    />
  </div>
</template>

<style scoped>
.tool-manual-tag {
  margin-left: 6px;
  padding: 1px 6px;
  border-radius: 999px;
  background: color-mix(in srgb, var(--warning, #d68b1b) 16%, transparent);
  color: var(--warning, #b46a08);
  font-size: 10.5px;
  font-style: normal;
  font-weight: 600;
}

.tools {
  display: flex;
  flex-direction: column;
  gap: 14px;
}

.tools-banner {
  position: sticky;
  top: 0;
  z-index: 5;
  display: inline-flex;
  align-items: center;
  gap: 6px;
  align-self: flex-start;
  padding: 6px 11px;
  border: 1px solid color-mix(in srgb, var(--accent) 22%, var(--border));
  border-radius: 999px;
  background: var(--surface-overlay);
  color: var(--accent-strong);
  font-size: 11.5px;
  font-weight: 650;
}

.tools-banner.is-error {
  border-color: color-mix(in srgb, var(--danger) 28%, var(--border));
  color: var(--danger);
}

.settings-group {
  flex: 0 0 auto;
  border: 1px solid var(--border);
  border-radius: var(--radius-lg);
  background: var(--surface);
  overflow: hidden;
}

.settings-group__title {
  margin: 0;
  padding: 12px 18px 9px;
  border-bottom: 1px solid var(--border);
  color: var(--text-3);
  font-size: 11px;
  font-weight: 700;
  letter-spacing: 0.04em;
}

.tool-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 18px;
  padding: 14px 18px;
  border-top: 1px solid var(--border);
}

.settings-group__title + .tool-row {
  border-top: 0;
}

.tool-row__copy {
  display: flex;
  flex: 1 1 200px;
  flex-direction: column;
  gap: 4px;
  min-width: 0;
}

.tool-row__copy strong {
  color: var(--text);
  font-size: 13px;
  line-height: 1.35;
}

.tool-row__copy span {
  color: var(--text-3);
  font-size: 11.5px;
  line-height: 1.5;
}

.tool-actions {
  display: flex;
  flex: 0 1 auto;
  flex-wrap: wrap;
  justify-content: flex-end;
  gap: 8px;
}

.tool-button {
  flex: 0 0 auto;
  height: 32px;
  padding: 0 13px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text-2);
  font: inherit;
  font-size: 12px;
  font-weight: 650;
  cursor: pointer;
}

.tool-button--primary {
  border-color: transparent;
  background: var(--accent);
  color: #fff;
}

.tool-button--small {
  height: 26px;
  padding: 0 8px;
  font-size: 11px;
}

.tool-button:disabled {
  cursor: not-allowed;
  opacity: 0.5;
}

.tool-result {
  margin: 0 16px 14px;
  padding: 10px 12px;
  border-radius: 10px;
  background: var(--surface-2);
  color: var(--text-2);
  font-size: 12px;
  line-height: 1.5;
}

.tool-result p {
  margin: 0;
}

.tool-result__ok {
  margin-top: 6px !important;
  color: #15803d;
  font-weight: 650;
}

.tool-result ul,
.tool-list {
  display: flex;
  flex-direction: column;
  gap: 6px;
  margin: 8px 0 0;
  padding: 0;
  list-style: none;
}

.tool-result li,
.tool-list li {
  display: flex;
  flex-direction: column;
  gap: 1px;
  padding: 6px 8px;
  border-radius: 7px;
  background: var(--surface);
  font-size: 11.5px;
}

.tool-result small,
.tool-list small {
  color: var(--text-3);
  font-size: 11px;
}

.tool-list,
.world-list {
  margin: 0 16px 14px;
}

.world-list {
  display: flex;
  flex-direction: column;
  gap: 6px;
}

.world-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  padding: 8px 10px;
  border-radius: 9px;
  background: var(--surface-2);
}

.world-row__name {
  display: flex;
  flex-direction: column;
  gap: 2px;
  min-width: 0;
}

.world-row__name strong {
  overflow: hidden;
  font-size: 12px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.world-row__name small {
  color: var(--text-3);
  font-size: 11px;
}

.world-row__actions {
  display: flex;
  flex: 0 0 auto;
  gap: 5px;
}

.tool-actions-list {
  display: grid;
  gap: 4px;
  margin: 6px 0 0 !important;
  padding: 0;
  list-style: none;
  font-size: 11.5px;
}

.tool-actions-list.is-error {
  color: var(--danger);
}

.tool-link {
  margin-top: 8px;
  padding: 0;
  border: 0;
  background: none;
  color: var(--accent-strong);
  font: inherit;
  font-size: 11.5px;
  font-weight: 650;
  cursor: pointer;
}
</style>
