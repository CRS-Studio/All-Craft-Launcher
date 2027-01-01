<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref, watch } from 'vue'
import AclIcon from './AclIcon.vue'
import AclSelect from './AclSelect.vue'
import { useAclClient, type TerracottaStatus } from '../composables/useAclClient'
import { terracottaIsActive, terracottaPhase as readTerracottaPhase, terracottaRoomCode, waitForTerracottaReady } from '../terracotta'

const props = defineProps<{ visible?: boolean }>()
const client = useAclClient()
const selectedId = ref('')
const busy = ref(false)
const stage = ref('')
const error = ref('')
const notice = ref('')
const roomCode = ref('')
const phase = ref<'idle' | 'preparing' | 'launching' | 'waiting' | 'ready'>('idle')
let abort: AbortController | null = null
let disposed = false

const javaVersions = computed(() => client.versions.value.java)
const versionOptions = computed(() => {
  if (javaVersions.value.length === 0) return [{ value: '', label: '暂无已安装的 Java 版本' }]
  return javaVersions.value.map((entry) => ({ value: entry.id, label: entry.id }))
})
const playerName = computed(
  () => client.lobbyOverview.value.account?.username || client.config.value.offlineUsername || 'Player',
)
const running = computed(
  () => busy.value || phase.value === 'preparing' || phase.value === 'launching' || phase.value === 'waiting' || phase.value === 'ready' || terracottaIsActive(client.terracotta.value),
)
const installed = computed(() => Boolean(client.terracotta.value?.installed))
const progress = computed(() => client.terracottaInstallProgress.value)
const activeCode = computed(() => roomCode.value || terracottaRoomCode(client.terracotta.value))
const phaseLabel = computed(() => {
  if (phase.value === 'preparing') return '正在准备联机组件'
  if (phase.value === 'launching') return '正在启动游戏'
  if (phase.value === 'waiting') return '等待开放局域网'
  if (phase.value === 'ready') return '房间已创建'
  if (terracottaIsActive(client.terracotta.value)) {
    const current = readTerracottaPhase(client.terracotta.value)
    if (current === 'host-ok') return '房间已创建'
    if (current === 'host-scanning' || current === 'waiting') return '等待开放局域网'
    return '联机组件运行中'
  }
  return '尚未开服'
})
const progressPercent = computed(() => Math.max(0, Math.min(100, Number(progress.value?.percent ?? 0))))
const progressDetail = computed(() => {
  const current = progress.value
  if (!current) return ''
  const parts: string[] = []
  if (current.totalBytes > 0) {
    parts.push(`${client.formatDownloadBytes(current.downloadedBytes)} / ${client.formatDownloadBytes(current.totalBytes)}`)
  } else if (current.downloadedBytes > 0) {
    parts.push(client.formatDownloadBytes(current.downloadedBytes))
  }
  const speed = client.formatDownloadSpeed(current.speedBytesPerSecond)
  if (speed) parts.push(speed)
  return parts.join(' · ')
})

function pickDefaultVersion(): void {
  const entries = javaVersions.value
  if (entries.length === 0) {
    selectedId.value = ''
    return
  }
  if (entries.some((entry) => entry.id === client.config.value.selectedJavaVersion)) {
    selectedId.value = client.config.value.selectedJavaVersion
    return
  }
  if (!entries.some((entry) => entry.id === selectedId.value)) {
    selectedId.value = entries[0].id
  }
}

async function loadStatus(): Promise<void> {
  try {
    await client.refreshVersions('java').catch(() => undefined)
    pickDefaultVersion()
    const status = await client.refreshTerracotta()
    if (terracottaIsActive(status)) {
      roomCode.value = terracottaRoomCode(status)
      const current = readTerracottaPhase(status)
      phase.value = current === 'host-ok' ? 'ready' : 'waiting'
      stage.value = current === 'host-ok' ? '房间已创建，发送房间码给好友即可加入' : '请在游戏内按 Esc，对局域网开放世界'
    }
  } catch {
    // status refreshes silently; starting a room surfaces any real error
  }
}

async function startHost(): Promise<void> {
  if (busy.value || running.value) return
  if (!selectedId.value) {
    error.value = '请先安装并选择一个 Java 版本'
    return
  }
  busy.value = true
  error.value = ''
  notice.value = ''
  stage.value = '正在检查陶瓦联机组件'
  phase.value = 'preparing'
  abort = new AbortController()
  try {
    let status = await client.refreshTerracotta()
    if (!status.installed) {
      stage.value = '正在下载陶瓦联机组件'
      status = await client.installTerracotta()
    }
    if (abort.signal.aborted) return
    if (client.config.value.selectedJavaVersion !== selectedId.value || client.config.value.edition !== 'java') {
      await client.selectVersion('java', selectedId.value)
    }
    const activity = await client.refreshFriendsOverview(true).catch(() => client.friendsOverview.value)
    if (!activity.activity?.running) {
      stage.value = '正在启动游戏'
      phase.value = 'launching'
      const prepared = await client.prepareLaunch('java')
      if (!prepared.ok) throw new Error(prepared.message || '启动准备失败')
      const launched = await client.launchJava(playerName.value)
      if (!launched.ok) throw new Error(launched.message || '游戏启动失败')
      await new Promise((resolve) => window.setTimeout(resolve, 800))
    }
    if (abort.signal.aborted) return
    stage.value = '正在启动联机组件'
    const started: TerracottaStatus = await client.startTerracotta(playerName.value, '')
    phase.value = 'waiting'
    stage.value = '请在游戏内按 Esc，对局域网开放世界'
    const ready = await waitForTerracottaReady({
      guest: false,
      timeoutMs: 240000,
      timeoutMessage: '等待局域网开放超时，请确认已在存档中按 Esc 对局域网开放',
      initial: started,
      refresh: () => client.refreshTerracotta(),
      signal: abort.signal,
      onStatus: (_item, current) => {
        if (current === 'host-starting') stage.value = '已发现局域网世界，正在建立联机通道'
        else if (current === 'waiting' || current === 'host-scanning') stage.value = '请在游戏内按 Esc，对局域网开放世界'
      },
    })
    roomCode.value = ready.roomCode
    phase.value = 'ready'
    stage.value = '房间已创建，发送房间码给好友即可加入'
    notice.value = '房间已创建，无需安装服务端或设置端口映射'
  } catch (cause) {
    const causeText = cause instanceof Error ? cause.message : String(cause)
    const cancelled = Boolean(abort?.signal.aborted) || /CANCELLED|已取消/.test(causeText)
    if (cancelled) {
      await client.cancelTerracottaInstall().catch(() => undefined)
      notice.value = '已停止开服'
    } else {
      error.value = causeText
    }
    await client.stopTerracotta().catch(() => undefined)
    roomCode.value = ''
    phase.value = 'idle'
    stage.value = ''
  } finally {
    abort = null
    busy.value = false
  }
}

async function stopHost(): Promise<void> {
  const interruptingStart = busy.value && Boolean(abort)
  if (busy.value && !abort) return
  abort?.abort()
  if (!interruptingStart) busy.value = true
  stage.value = '正在取消并清理已下载文件'
  try {
    await client.cancelTerracottaInstall().catch(() => undefined)
    await client.stopTerracotta().catch(() => undefined)
  } catch {
    // stopping is best-effort; UI resets regardless
  } finally {
    roomCode.value = ''
    phase.value = 'idle'
    stage.value = ''
    notice.value = interruptingStart ? '已停止开服' : ''
    error.value = ''
    if (!interruptingStart) busy.value = false
  }
}

async function copyRoomCode(): Promise<void> {
  if (!activeCode.value) return
  const copied = await client.copyText(activeCode.value)
  notice.value = copied ? '房间码已复制' : '复制失败，请手动复制'
}

watch(
  () => props.visible,
  (visible) => {
    if (visible && !busy.value) void loadStatus()
  },
)

watch(javaVersions, () => pickDefaultVersion(), { deep: true })

onMounted(() => {
  if (props.visible !== false) void loadStatus()
})

onBeforeUnmount(() => {
  disposed = true
  abort?.abort()
  void client.cancelTerracottaInstall().catch(() => undefined)
  abort = null
})
</script>

<template>
  <section class="server-panel" aria-label="联机开服">
    <div v-if="notice || error" class="server-banner" :class="{ 'is-error': error }" role="status">
      <AclIcon :name="error ? 'info_16_regular' : 'checkmark_16_regular'" :size="13" />
      <span>{{ error || notice }}</span>
    </div>

    <div class="server-layout">
      <div class="server-form">
        <section class="server-card">
          <div class="server-card__head">
            <span class="server-card__icon"><AclIcon name="globe_20_regular" :size="18" /></span>
            <div>
              <h2>一键联机开服</h2>
              <p>自动启动游戏并发现局域网世界，通过陶瓦 P2P 建立连接；直连失败时经公共节点中转，无需安装服务端或手动映射端口。</p>
            </div>
          </div>
          <div class="server-field">
            <span>要分享的 Java 存档版本</span>
            <AclSelect
              :model-value="selectedId"
              :options="versionOptions"
              label="游戏版本"
              :disabled="running"
              @update:model-value="selectedId = $event"
            />
          </div>
          <p class="server-note">开服后 ACL 会自动启动游戏并扫描局域网世界；进入存档后按 Esc → 对局域网开放，房间码会自动出现。</p>
          <div class="server-steps">
            <div class="server-step" :class="{ 'is-done': installed }">
              <span>1</span>
              <div><strong>准备陶瓦联机组件</strong><small>首次自动下载并校验，之后直接复用</small></div>
            </div>
            <div class="server-step" :class="{ 'is-done': phase === 'waiting' || phase === 'ready' }">
              <span>2</span>
              <div><strong>启动游戏并开放局域网</strong><small>在存档里按 Esc，点击“对局域网开放”</small></div>
            </div>
            <div class="server-step" :class="{ 'is-done': phase === 'ready' }">
              <span>3</span>
              <div><strong>分享房间码</strong><small>好友在联机大厅粘贴房间码即可加入</small></div>
            </div>
          </div>
          <div v-if="progress" class="terracotta-progress" role="status" data-terracotta-progress>
            <div class="terracotta-progress__head">
              <span>{{ progress.label || '正在准备陶瓦联机组件' }}</span>
              <strong>{{ progressPercent.toFixed(0) }}%</strong>
            </div>
            <div class="terracotta-progress__track"><span :style="{ width: `${progressPercent}%` }" /></div>
            <div class="terracotta-progress__meta">{{ progressDetail }}</div>
          </div>
        </section>

        <footer class="server-actions">
          <button v-if="!running" class="server-primary" type="button" :disabled="busy || !selectedId" @click="startHost">
            <AclIcon name="play_24_regular" :size="14" />
            <span>{{ busy ? (stage || '准备中') : '创建联机房间' }}</span>
          </button>
          <button v-else class="server-stop" type="button" :disabled="busy && !abort" @click="stopHost">
            <span>{{ busy ? '取消并停止' : '停止房间' }}</span>
          </button>
          <button v-if="activeCode" class="server-secondary" type="button" @click="copyRoomCode">
            <AclIcon name="folder_24_regular" :size="14" />
            <span>复制房间码</span>
          </button>
        </footer>
      </div>

      <aside class="server-state" :class="{ 'is-running': running }">
        <div class="server-state__badge">
          <span class="server-state__dot" :class="{ 'is-loading': busy }" aria-hidden="true" />
          <strong>{{ phaseLabel }}</strong>
        </div>
        <div v-if="activeCode" class="server-address">
          <code>{{ activeCode }}</code>
          <button type="button" @click="copyRoomCode">复制</button>
        </div>
        <p v-if="stage" class="server-state__stage" role="status">{{ stage }}</p>
        <dl class="server-info">
          <div><dt>联机方式</dt><dd>陶瓦 P2P（公共节点中转）</dd></div>
          <div><dt>共享版本</dt><dd>{{ selectedId || '未选择' }}</dd></div>
          <div><dt>房主</dt><dd>{{ playerName }}</dd></div>
          <div><dt>组件状态</dt><dd>{{ installed ? '已就绪' : '未下载' }}</dd></div>
          <div><dt>需要服务端</dt><dd>不需要</dd></div>
        </dl>
        <p class="server-state__hint">房间依赖房主的游戏进程，请保持游戏和启动器运行。若双方处于严格 NAT，会自动使用公共节点中转。</p>
      </aside>
    </div>
  </section>
</template>

<style scoped>
.server-panel {
  position: relative;
  box-sizing: border-box;
  height: 100%;
  padding: 4px clamp(22px, 3vw, 40px) 0;
  overflow: hidden;
}

.server-banner {
  position: absolute;
  top: 0;
  left: 50%;
  z-index: 20;
  display: inline-flex;
  align-items: center;
  gap: 6px;
  max-width: 620px;
  padding: 7px 13px;
  border: 1px solid color-mix(in srgb, var(--accent) 22%, var(--border));
  border-radius: 999px;
  background: var(--surface-overlay);
  color: var(--accent-strong);
  font-size: 11.5px;
  font-weight: 650;
  box-shadow: 0 12px 28px -18px var(--shadow);
  transform: translateX(-50%);
}

.server-banner.is-error {
  border-color: color-mix(in srgb, var(--danger) 28%, var(--border));
  color: var(--danger);
}

.server-layout {
  display: grid;
  grid-template-columns: minmax(0, 1fr) 300px;
  gap: 14px;
  min-height: 0;
  height: 100%;
  padding-bottom: 96px;
  overflow-y: auto;
  overscroll-behavior: contain;
}

.server-form {
  display: flex;
  flex-direction: column;
  gap: 10px;
}

.server-card {
  display: flex;
  flex-direction: column;
  gap: 12px;
  padding: 16px 18px;
  border: 1px solid var(--border);
  border-radius: 13px;
  background: var(--surface);
}

.server-card__head {
  display: flex;
  gap: 11px;
  align-items: flex-start;
}

.server-card__icon {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 34px;
  height: 34px;
  flex: 0 0 auto;
  border-radius: 10px;
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.server-card__head h2 {
  margin: 0;
  font-size: 15px;
  font-weight: 760;
}

.server-card__head p {
  margin: 4px 0 0;
  color: var(--text-2);
  font-size: 11.5px;
  line-height: 1.6;
}

.server-field {
  display: flex;
  flex-direction: column;
  gap: 5px;
  color: var(--text-2);
  font-size: 11px;
  font-weight: 600;
}

.server-note {
  margin: 0;
  color: var(--text-3);
  font-size: 11px;
  line-height: 1.6;
}

.server-steps {
  display: flex;
  flex-direction: column;
  gap: 8px;
  margin-top: 2px;
}

.server-step {
  display: flex;
  align-items: flex-start;
  gap: 9px;
  padding: 9px 10px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-2);
}

.server-step > span {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 20px;
  height: 20px;
  flex: 0 0 auto;
  border-radius: 50%;
  background: var(--surface-3);
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 700;
}

.server-step.is-done > span {
  background: var(--accent);
  color: var(--accent-contrast);
}

.server-step strong {
  display: block;
  font-size: 11.8px;
  font-weight: 680;
}

.server-step small {
  display: block;
  margin-top: 2px;
  color: var(--text-3);
  font-size: 10.5px;
  line-height: 1.45;
}

.server-actions {
  display: flex;
  gap: 8px;
  align-items: center;
}

.server-primary,
.server-stop,
.server-secondary {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  height: 36px;
  padding: 0 14px;
  border: 1px solid var(--border);
  border-radius: 10px;
  font-size: 12px;
  font-weight: 650;
  cursor: pointer;
}

.server-primary {
  background: var(--accent);
  border-color: transparent;
  color: var(--accent-contrast);
}

.server-stop {
  background: var(--danger-soft);
  border-color: color-mix(in srgb, var(--danger) 26%, var(--border));
  color: var(--danger);
}

.server-secondary {
  background: var(--surface);
  color: var(--text);
}

.server-primary:disabled,
.server-stop:disabled,
.server-secondary:disabled {
  opacity: 0.55;
  cursor: default;
}

.server-state {
  display: flex;
  flex-direction: column;
  gap: 11px;
  padding: 15px 16px;
  border: 1px solid var(--border);
  border-radius: 13px;
  background: var(--surface);
  align-self: start;
}

.server-state.is-running {
  border-color: color-mix(in srgb, var(--accent) 32%, var(--border));
}

.server-state__badge {
  display: flex;
  align-items: center;
  gap: 8px;
  font-size: 12.5px;
}

.server-state__dot {
  width: 8px;
  height: 8px;
  border-radius: 50%;
  background: var(--text-3);
}

.server-state__dot.is-loading {
  background: var(--accent);
  animation: server-pulse 1.1s ease-in-out infinite;
}

.server-state.is-running .server-state__dot {
  background: var(--accent);
}

@keyframes server-pulse {
  0%, 100% { opacity: 0.35; }
  50% { opacity: 1; }
}

.server-address {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  padding: 8px 10px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface-2);
}

.server-address code {
  overflow: hidden;
  font-size: 11.5px;
  font-weight: 700;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.server-address button {
  flex: 0 0 auto;
  height: 24px;
  padding: 0 8px;
  border-radius: 6px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 10.5px;
  font-weight: 650;
}

.server-state__stage {
  margin: 0;
  color: var(--text-2);
  font-size: 11.5px;
  line-height: 1.6;
}

.server-info {
  display: flex;
  flex-direction: column;
  gap: 8px;
  margin: 0;
}

.server-info > div {
  display: flex;
  flex-direction: column;
  gap: 2px;
}

.server-info dt {
  color: var(--text-3);
  font-size: 10.5px;
}

.server-info dd {
  margin: 0;
  font-size: 11.8px;
  font-weight: 650;
}

.server-state__hint {
  margin: 0;
  padding-top: 10px;
  border-top: 1px solid var(--border);
  color: var(--text-3);
  font-size: 10.5px;
  line-height: 1.6;
}

.terracotta-progress {
  padding: 10px 11px;
  border: 1px solid var(--border);
  border-radius: 11px;
  background: var(--surface-2);
}

.terracotta-progress__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  margin-bottom: 7px;
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 600;
}

.terracotta-progress__head strong {
  color: var(--accent-strong);
  font-variant-numeric: tabular-nums;
}

.terracotta-progress__track {
  display: block;
  height: 5px;
  overflow: hidden;
  border-radius: 999px;
  background: var(--surface-3);
}

.terracotta-progress__track span {
  display: block;
  height: 100%;
  border-radius: inherit;
  background: var(--accent);
  transition: width 240ms ease;
}

.terracotta-progress__meta {
  min-height: 15px;
  margin-top: 5px;
  color: var(--text-3);
  font-size: 10.5px;
  font-variant-numeric: tabular-nums;
}
</style>
