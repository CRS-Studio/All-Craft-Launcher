<script setup lang="ts">
import { computed, ref } from 'vue'
import { useAclClient, type JavaDiagnosisIssue } from '../composables/useAclClient'
import AclDialog from './AclDialog.vue'
import AclIcon from './AclIcon.vue'
import { requestSettingsIntent } from '../utils/settingsIntent'

const props = withDefaults(defineProps<{
  open: boolean
  title?: string
  subtitle?: string
  issues: JavaDiagnosisIssue[]
  versionDir?: string
  modsDir?: string
  canRepair?: boolean
  repairing?: boolean
  versionId?: string
}>(), {
  title: '手动修复',
  subtitle: '',
  versionDir: '',
  modsDir: '',
  canRepair: false,
  repairing: false,
  versionId: '',
})

const emit = defineEmits<{
  close: []
  repair: []
  settings: [category: string]
}>()

const client = useAclClient()
const message = ref('')

const fixableCount = computed(() => props.issues.filter((issue) => issue.fixable).length)

function settingsTarget(issue: JavaDiagnosisIssue): { category: string; label: string } {
  if (issue.category === 'java') return { category: 'java', label: '前往 Java 设置' }
  if (issue.category === 'memory' || issue.category === 'config') return { category: 'launch', label: '前往启动设置' }
  return { category: 'tools', label: '前往工具检测' }
}

async function openDirectory(path: string, label: string): Promise<void> {
  message.value = ''
  if (!path) {
    message.value = `尚未生成${label}`
    return
  }
  const result = await client.openManagedDirectory(path)
  if (!result.ok) message.value = result.message
}

function openSettings(issue: JavaDiagnosisIssue): void {
  const target = settingsTarget(issue)
  const isTools = target.category === 'tools'
  requestSettingsIntent(target.category as 'launch' | 'java' | 'tools', {
    autoCheck: isTools,
    versionId: props.versionId || undefined,
    mods: props.title.includes('模组'),
  })
  window.dispatchEvent(new CustomEvent('acl:settings-open', { detail: { category: target.category } }))
  emit('settings', target.category)
  emit('close')
}

function close(): void {
  message.value = ''
  emit('close')
}
</script>

<template>
  <AclDialog :open="open" :title="title" :subtitle="subtitle" width="680px" @close="close">
    <div class="manual-repair">
      <p v-if="issues.length === 0" class="manual-repair__empty">当前没有需要处理的问题。</p>
      <div v-else class="manual-repair__list">
        <article v-for="issue in issues" :key="issue.code + issue.title" class="manual-repair__item">
          <div class="manual-repair__head">
            <div class="manual-repair__title">
              <span class="manual-repair__severity" :class="`is-${issue.severity}`">
                {{ issue.severity === 'error' ? '错误' : issue.severity === 'warning' ? '警告' : issue.severity }}
              </span>
              <strong>{{ issue.title }}</strong>
            </div>
            <span v-if="issue.fixable" class="manual-repair__tag">可自动修复</span>
            <span v-else class="manual-repair__tag is-manual">需手动处理</span>
          </div>
          <p v-if="issue.detail" class="manual-repair__detail">{{ issue.detail }}</p>
          <p v-if="issue.suggestion" class="manual-repair__suggestion">
            <AclIcon name="info_16_regular" :size="13" />
            <span>{{ issue.suggestion }}</span>
          </p>
          <ul v-if="issue.evidence.length > 0" class="manual-repair__evidence">
            <li v-for="(item, index) in issue.evidence.slice(0, 3)" :key="index">{{ item }}</li>
          </ul>
          <div class="manual-repair__actions">
            <button v-if="versionDir" type="button" class="manual-repair__btn" @click="openDirectory(versionDir, '版本目录')">
              <AclIcon name="folder_open_20_regular" :size="13" />
              <span>打开版本目录</span>
            </button>
            <button
              v-if="modsDir && (issue.category === 'mods' || issue.action === 'repair_mods')"
              type="button"
              class="manual-repair__btn"
              @click="openDirectory(modsDir, '模组目录')"
            >
              <AclIcon name="folder_open_20_regular" :size="13" />
              <span>打开模组目录</span>
            </button>
            <button type="button" class="manual-repair__btn" @click="openSettings(issue)">
              <AclIcon name="arrow_clockwise_20_regular" :size="13" />
              <span>{{ settingsTarget(issue).label }}</span>
            </button>
          </div>
        </article>
      </div>
      <p v-if="message" class="manual-repair__notice">{{ message }}</p>
    </div>

    <template #footer>
      <button class="manual-repair__footer-btn" type="button" @click="close">关闭</button>
      <button
        v-if="canRepair && fixableCount > 0"
        class="manual-repair__footer-btn manual-repair__footer-btn--primary"
        type="button"
        :disabled="repairing"
        @click="emit('repair')"
      >
        {{ repairing ? '修复中' : `自动修复 ${fixableCount} 项` }}
      </button>
    </template>
  </AclDialog>
</template>

<style scoped>
.manual-repair {
  display: grid;
  gap: 10px;
}

.manual-repair__empty {
  margin: 0;
  padding: 14px;
  border-radius: 11px;
  background: var(--surface-2);
  color: var(--text-3);
  font-size: 12px;
}

.manual-repair__list {
  display: grid;
  gap: 9px;
  max-height: 420px;
  overflow: auto;
  padding-right: 2px;
}

.manual-repair__item {
  display: grid;
  gap: 6px;
  padding: 11px 12px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface-2);
}

.manual-repair__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
}

.manual-repair__title {
  display: flex;
  align-items: center;
  gap: 7px;
  min-width: 0;
}

.manual-repair__title strong {
  color: var(--text);
  font-size: 12.5px;
}

.manual-repair__severity,
.manual-repair__tag {
  flex: 0 0 auto;
  padding: 2px 6px;
  border-radius: 999px;
  font-size: 10px;
  font-weight: 650;
}

.manual-repair__severity.is-error {
  background: color-mix(in srgb, var(--danger) 12%, var(--surface));
  color: var(--danger);
}

.manual-repair__severity.is-warning {
  background: color-mix(in srgb, #d97706 12%, var(--surface));
  color: #b45309;
}

.manual-repair__tag {
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.manual-repair__tag.is-manual {
  background: color-mix(in srgb, var(--border) 60%, var(--surface));
  color: var(--text-3);
}

.manual-repair__detail,
.manual-repair__suggestion {
  margin: 0;
  color: var(--text-2);
  font-size: 11.5px;
  line-height: 1.55;
}

.manual-repair__suggestion {
  display: flex;
  align-items: flex-start;
  gap: 5px;
  color: var(--text);
}

.manual-repair__evidence {
  display: grid;
  gap: 3px;
  margin: 0;
  padding: 7px 9px;
  border-radius: 8px;
  background: var(--surface);
  color: var(--text-3);
  font-size: 10.5px;
  line-height: 1.45;
  list-style: none;
  overflow-wrap: anywhere;
}

.manual-repair__actions {
  display: flex;
  flex-wrap: wrap;
  gap: 6px;
  margin-top: 2px;
}

.manual-repair__btn {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  height: 28px;
  padding: 0 9px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text-2);
  font: inherit;
  font-size: 11.5px;
  font-weight: 650;
  cursor: pointer;
}

.manual-repair__notice {
  margin: 0;
  color: var(--danger);
  font-size: 11.5px;
}

.manual-repair__footer-btn {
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

.manual-repair__footer-btn--primary {
  border-color: transparent;
  background: var(--accent);
  color: #fff;
}

.manual-repair__footer-btn:disabled {
  opacity: 0.5;
  cursor: not-allowed;
}
</style>
