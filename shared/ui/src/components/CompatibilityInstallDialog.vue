<script setup lang="ts">
import { computed, ref, watch } from 'vue'
import {
  useAclClient,
  type BedrockCompatibility,
  type BedrockRuntimeInfo,
} from '../composables/useAclClient'
import AclDialog from './AclDialog.vue'
import AclIcon from './AclIcon.vue'

const props = defineProps<{
  open: boolean
  compatibility: BedrockCompatibility | null
}>()

const emit = defineEmits<{
  close: []
  installed: [result: BedrockCompatibility]
}>()

const client = useAclClient()
const busy = ref(false)
const error = ref('')

const runtime = computed<BedrockRuntimeInfo | null>(() => props.compatibility?.runtime ?? null)
const compatible = computed(() => props.compatibility?.compatible ?? false)
const ready = computed(() => props.compatibility?.ready ?? false)
const incomplete = computed(() => props.compatibility?.state === 'incomplete')
const updateAvailable = computed(
  () => props.compatibility?.updateAvailable === true || props.compatibility?.state === 'update_available',
)
const missing = computed(() => (props.compatibility?.requirements ?? []).filter((item) => !item.satisfied))
const setupRequired = computed(
  () => ready.value && props.compatibility?.prepared === false && props.compatibility?.native !== true,
)
const setupHint = computed(
  () =>
    props.compatibility?.setupHint ||
    '首次使用兼容层需先完成微软账号登录并下载游戏，完成后即可从启动器直接启动',
)
const actionLabel = computed(() => {
  if (busy.value) {
    return updateAvailable.value ? '正在更新' : '正在安装'
  }
  if (updateAvailable.value) {
    return '更新'
  }
  if (ready.value) {
    return '已安装'
  }
  if (incomplete.value) {
    return '修复'
  }
  return '安装'
})
const sizeLabel = computed(() => formatBytes(props.compatibility?.packageBytes ?? 0))
const installSizeLabel = computed(() => formatBytes(props.compatibility?.installedBytes ?? 0))

watch(
  () => props.open,
  (open) => {
    if (open) {
      busy.value = false
      error.value = ''
      void client.refreshBedrockCompatibility()
    }
  },
)

function formatBytes(bytes: number): string {
  if (!Number.isFinite(bytes) || bytes <= 0) {
    return '0 KB'
  }
  if (bytes >= 1024 * 1024 * 1024) {
    return `${(bytes / (1024 * 1024 * 1024)).toFixed(2)} GB`
  }
  if (bytes >= 1024 * 1024) {
    return `${(bytes / (1024 * 1024)).toFixed(1)} MB`
  }
  const kilobytes = bytes / 1024
  return `${kilobytes >= 100 ? Math.round(kilobytes) : kilobytes.toFixed(1)} KB`
}

async function confirmInstall(): Promise<void> {
  if (busy.value || !compatible.value || ready.value) {
    return
  }
  busy.value = true
  error.value = ''
  try {
    const result = await client.installBedrockRuntime(ready.value || incomplete.value || updateAvailable.value)
    emit('installed', result)
    emit('close')
  } catch (cause) {
    error.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    busy.value = false
  }
}

async function openSetup(): Promise<void> {
  if (busy.value || !ready.value) {
    return
  }
  busy.value = true
  error.value = ''
  try {
    await client.openBedrockRuntime()
    await client.refreshBedrockCompatibility()
  } catch (cause) {
    error.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    busy.value = false
  }
}

</script>

<template>
  <AclDialog
    :open="open"
    :title="runtime?.name || '兼容层'"
    :subtitle="runtime ? `版本 ${runtime.version}` : ''"
    width="440px"
    @close="!busy && emit('close')"
  >
    <div v-if="compatibility && runtime" class="compat-dialog">
      <dl class="compat-facts">
        <div>
          <dt>下载大小</dt>
          <dd>{{ sizeLabel }}</dd>
        </div>
        <div>
          <dt>安装占用</dt>
          <dd>{{ installSizeLabel }}</dd>
        </div>
        <div class="compat-facts__path">
          <dt>安装位置</dt>
          <dd :title="compatibility.installPath">{{ compatibility.installPath || '未检测到' }}</dd>
        </div>
      </dl>

      <ul v-if="missing.length > 0" class="compat-requirements">
        <li v-for="item in missing" :key="item.id" class="compat-requirement">
          <AclIcon name="dismiss_16_regular" :size="15" />
          <span><strong>{{ item.label }}</strong> {{ item.detail }}</span>
        </li>
      </ul>

      <div v-if="!compatible && compatibility.blockedReasons.length > 0 && missing.length === 0" class="compat-error" role="alert">
        <p v-for="reason in compatibility.blockedReasons" :key="reason">{{ reason }}</p>
      </div>
      <div v-if="setupRequired" class="compat-setup">
        <p class="compat-setup__hint">{{ setupHint }}</p>
        <p class="compat-setup__steps">在兼容层窗口中登录微软账号并下载游戏，完成后返回启动器再次点击启动。</p>
      </div>
      <p v-if="error" class="compat-error" role="alert">{{ error }}</p>
    </div>
    <p v-else class="compat-loading">正在读取</p>

    <template #footer>
      <button class="compat-cancel" type="button" :disabled="busy" @click="emit('close')">{{ setupRequired ? '关闭' : '取消' }}</button>
      <button
        v-if="setupRequired"
        class="compat-confirm"
        type="button"
        :disabled="busy"
        data-autofocus
        @click="openSetup"
      >
        <span v-if="busy" class="compat-spinner" aria-hidden="true"></span>
        <span>{{ busy ? '正在打开' : '打开兼容层设置' }}</span>
      </button>
      <button
        v-else
        class="compat-confirm"
        type="button"
        :disabled="busy || !compatible || ready"
        data-autofocus
        @click="confirmInstall"
      >
        <AclIcon v-if="!busy" name="arrow_download_24_regular" :size="15" />
        <span v-if="busy" class="compat-spinner" aria-hidden="true"></span>
        <span>{{ actionLabel }}</span>
      </button>
    </template>
  </AclDialog>
</template>

<style scoped>
.compat-dialog {
  display: grid;
  gap: 14px;
}

.compat-facts {
  display: grid;
  gap: 0;
  margin: 0;
  border-top: 1px solid var(--border);
  border-bottom: 1px solid var(--border);
}

.compat-facts > div {
  display: grid;
  grid-template-columns: 76px minmax(0, 1fr);
  gap: 12px;
  align-items: baseline;
  padding: 9px 0;
  border-bottom: 1px solid var(--border);
}

.compat-facts > div:last-child {
  border-bottom: 0;
}

.compat-facts dt {
  color: var(--text-3);
  font-size: 11.5px;
}

.compat-facts dd {
  margin: 0;
  color: var(--text);
  font-size: 12.5px;
  font-weight: 580;
}

.compat-facts__path dd {
  font-family: var(--font-mono);
  font-size: 11px;
  font-weight: 500;
  color: var(--text-2);
  overflow-wrap: anywhere;
}

.compat-requirements {
  display: grid;
  gap: 6px;
  margin: 0;
  padding: 0;
  list-style: none;
}

.compat-requirement {
  display: flex;
  align-items: flex-start;
  gap: 7px;
  color: #b34a3d;
  font-size: 12px;
  line-height: 1.55;
}

.compat-requirement strong {
  color: var(--text);
  font-weight: 600;
}

.compat-requirement span {
  color: var(--text-2);
}

.compat-error {
  margin: 0;
  color: #993b31;
  font-size: 12px;
  line-height: 1.55;
}

.compat-error p {
  margin: 0;
}

.compat-setup {
  display: grid;
  gap: 5px;
  padding: 10px 12px;
  border: 1px solid color-mix(in srgb, var(--accent) 26%, var(--border));
  border-radius: 10px;
  background: color-mix(in srgb, var(--accent) 7%, var(--surface));
}

.compat-setup__hint,
.compat-setup__steps {
  margin: 0;
  font-size: 12px;
  line-height: 1.55;
}

.compat-setup__hint {
  color: var(--text);
  font-weight: 580;
}

.compat-setup__steps {
  color: var(--text-2);
}

.compat-loading {
  padding: 22px 0;
  color: var(--text-3);
  font-size: 12px;
}

.compat-cancel,
.compat-confirm {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 7px;
  height: 36px;
  padding: 0 15px;
  border-radius: 10px;
  font-size: 12.5px;
  font-weight: 650;
  cursor: pointer;
}

.compat-cancel {
  border: 1px solid var(--border);
  color: var(--text-2);
  background: var(--surface);
}

.compat-confirm {
  min-width: 96px;
  border: 1px solid transparent;
  color: #fff;
  background: var(--accent);
  box-shadow: 0 8px 18px -12px var(--accent-strong);
}

.compat-confirm:hover:not(:disabled) {
  background: var(--accent-strong);
}

.compat-confirm:disabled,
.compat-cancel:disabled {
  opacity: 0.55;
  cursor: not-allowed;
}

.compat-spinner {
  width: 13px;
  height: 13px;
  border: 2px solid rgba(255, 255, 255, 0.4);
  border-top-color: #fff;
  border-radius: 50%;
  animation: compat-spin 0.75s linear infinite;
}

@keyframes compat-spin {
  to {
    transform: rotate(360deg);
  }
}
</style>