<script setup lang="ts">
import { computed, onMounted, reactive, ref, watch } from 'vue'
import AclIcon from './AclIcon.vue'
import AclSelect from './AclSelect.vue'
import {
  useAclClient,
  type DedicatedServerStatus,
  type ServerCoreInfo,
  type ServerInspectResult,
  type ServerVersionEntry,
} from '../composables/useAclClient'

const props = defineProps<{ visible?: boolean }>()
const client = useAclClient()

const cores = ref<ServerCoreInfo[]>([])
const activeCoreId = ref('vanilla')
const coreVersions = ref<ServerVersionEntry[]>([])
const mcVersions = ref<ServerVersionEntry[]>([])
const coreVersion = ref('')
const mcVersion = ref('')
const loaderVersion = ref('')
const versionsLoading = ref(false)
const loaderLoading = ref(false)
const inspecting = ref(false)
const inspectResult = ref<ServerInspectResult | null>(null)
const confirmInstall = ref(false)
const installing = ref(false)
const error = ref('')
const notice = ref('')

const servers = ref<DedicatedServerStatus[]>([])
const selectedServerId = ref('')
const current = ref<DedicatedServerStatus | null>(null)
const busyAction = ref('')
const form = reactive({
  port: 25565,
  motd: 'A Minecraft Server',
  maxPlayers: 20,
  viewDistance: 10,
  simulationDistance: 10,
  difficulty: 'easy' as DedicatedServerStatus['properties']['difficulty'],
  gamemode: 'survival' as DedicatedServerStatus['properties']['gamemode'],
  onlineMode: true,
  pvp: true,
  allowNether: true,
  whiteList: false,
  levelName: 'world',
  acceptEula: false,
})

let inspectToken = 0
let versionToken = 0
let loaderToken = 0
const versionCache = new Map<string, ServerVersionEntry[]>()
const loaderCache = new Map<string, ServerVersionEntry[]>()
const inspectCache = new Map<string, ServerInspectResult>()

const activeCore = computed(() => cores.value.find((item) => item.id === activeCoreId.value) || null)
const coreGroups = computed(() => {
  const groups: { name: string; items: ServerCoreInfo[] }[] = []
  for (const core of cores.value) {
    let group = groups.find((entry) => entry.name === core.group)
    if (!group) {
      group = { name: core.group, items: [] }
      groups.push(group)
    }
    group.items.push(core)
  }
  return groups
})
const isLoader = computed(() => Boolean(activeCore.value?.loader))
const isProxy = computed(() => activeCoreId.value === 'velocity' || activeCoreId.value === 'waterfall')
const versionList = computed(() => (isLoader.value ? mcVersions.value : coreVersions.value))
const versionOptions = computed(() => versionList.value.map((entry) => ({ value: entry.version, label: entry.label || entry.version })))
const loaderOptions = computed(() => coreVersions.value.map((entry) => ({ value: entry.version, label: entry.label || entry.version })))
const inspectInfo = computed(() => inspectResult.value?.info || null)
const selectedCoreVersion = computed(() => (isLoader.value ? mcVersion.value : coreVersion.value))
const selectedLoaderVersion = computed(() => (isLoader.value ? loaderVersion.value : ''))
const canInspect = computed(() => Boolean(activeCoreId.value && selectedCoreVersion.value && (!isLoader.value || selectedLoaderVersion.value)))
const serverOptions = computed(() =>
  servers.value.map((item) => ({
    value: item.id,
    label: `${item.coreName || item.kind} · ${item.mcVersion || item.id}`,
  })),
)
const difficultyOptions = [
  { value: 'peaceful', label: '和平' }, { value: 'easy', label: '简单' },
  { value: 'normal', label: '普通' }, { value: 'hard', label: '困难' },
]
const gamemodeOptions = [
  { value: 'survival', label: '生存' }, { value: 'creative', label: '创造' },
  { value: 'adventure', label: '冒险' }, { value: 'spectator', label: '旁观' },
]

const inspectMetrics = computed(() => {
  const info = inspectInfo.value
  if (!info) return []
  const items: { label: string; value: string; ok?: boolean }[] = [
    { label: '核心', value: info.coreName },
    { label: '游戏版本', value: info.mcVersion },
  ]
  if (isLoader.value) items.push({ label: activeCore.value?.name || '加载器', value: info.version })
  items.push({ label: 'Java', value: `Java ${info.javaMajor}` })
  if (info.installerOnly) {
    items.push({ label: '安装器', value: formatBytes(info.installerSize) })
    items.push({ label: '依赖', value: '安装时下载' })
  } else if (info.installerSize > 0) {
    if (info.downloadSize > 0) items.push({ label: '服务端', value: formatBytes(info.downloadSize) })
    items.push({ label: '安装器', value: formatBytes(info.installerSize) })
  } else {
    items.push({ label: '服务端大小', value: formatBytes(info.downloadSize) })
  }
  items.push({ label: '状态', value: inspectResult.value?.installed ? '已安装' : '未安装', ok: Boolean(inspectResult.value?.installed) })
  return items
})
const installSizeLabel = computed(() => {
  const info = inspectInfo.value
  if (!info) return ''
  if (info.installerOnly) return formatBytes(info.installerSize)
  return formatBytes((info.downloadSize || 0) + (info.installerSize || 0))
})
const installConfirmText = computed(() => {
  const info = inspectInfo.value
  if (!info) return ''
  const total = installSizeLabel.value
  if (info.installerOnly) {
    return `${info.coreName} ${info.mcVersion} 将下载安装器 ${total}，安装时自动下载依赖`
  }
  if (info.installerSize > 0 && info.downloadSize > 0) {
    return `${info.coreName} ${info.mcVersion} 将下载服务端与安装器，共 ${total}`
  }
  return `${info.coreName} ${info.mcVersion} 将下载 ${total}`
})

function formatBytes(bytes?: number): string {
  const value = Number(bytes || 0)
  if (!value) return '未知'
  if (value < 1024) return `${value} B`
  if (value < 1024 * 1024) return `${(value / 1024).toFixed(1)} KB`
  if (value < 1024 * 1024 * 1024) return `${(value / 1024 / 1024).toFixed(1)} MB`
  return `${(value / 1024 / 1024 / 1024).toFixed(2)} GB`
}

function setError(value: unknown): void {
  error.value = value instanceof Error ? value.message : String(value || '操作失败')
}

function clearMessages(): void {
  error.value = ''
  notice.value = ''
}

async function fetchVersions(coreId: string, mc = '', refresh = false): Promise<ServerVersionEntry[]> {
  const key = `${coreId}:${mc}`
  if (!refresh) {
    const cached = versionCache.get(key)
    if (cached) return cached
  }
  const result = await client.fetchServerVersions(coreId, mc, refresh)
  const list = result.versions || []
  versionCache.set(key, list)
  return list
}

async function fetchLoaders(coreId: string, mc: string, refresh = false): Promise<ServerVersionEntry[]> {
  const key = `${coreId}:${mc}`
  if (!refresh) {
    const cached = loaderCache.get(key)
    if (cached) return cached
  }
  const result = await client.fetchServerVersions(coreId, mc, refresh)
  const list = result.versions || []
  loaderCache.set(key, list)
  return list
}

async function loadCores(): Promise<void> {
  try {
    const result = await client.fetchServerCores()
    cores.value = result.cores || []
    if (!cores.value.some((item) => item.id === activeCoreId.value) && cores.value.length > 0) {
      activeCoreId.value = cores.value[0].id
    }
  } catch (err) {
    setError(err)
  }
}

async function loadLoaderVersions(reload = false): Promise<void> {
  const coreId = activeCoreId.value
  const currentMc = mcVersion.value
  if (!isLoader.value) {
    coreVersions.value = []
    loaderVersion.value = ''
    return
  }
  if (!currentMc) {
    coreVersions.value = []
    loaderVersion.value = ''
    return
  }
  const token = ++loaderToken
  loaderLoading.value = true
  try {
    const list = await fetchLoaders(coreId, currentMc, reload)
    if (token !== loaderToken || coreId !== activeCoreId.value || currentMc !== mcVersion.value) return
    coreVersions.value = list
    if (!list.some((entry) => entry.version === loaderVersion.value)) {
      loaderVersion.value = list[0]?.version || ''
    }
  } catch (err) {
    if (token !== loaderToken || coreId !== activeCoreId.value) return
    coreVersions.value = []
    loaderVersion.value = ''
    setError(err)
  } finally {
    if (token === loaderToken) loaderLoading.value = false
  }
}

async function runInspect(refresh = false): Promise<void> {
  if (!canInspect.value) {
    inspectResult.value = null
    return
  }
  const token = ++inspectToken
  const coreId = activeCoreId.value
  const mc = selectedCoreVersion.value
  const loader = selectedLoaderVersion.value
  const key = `${coreId}|${mc}|${loader}`
  confirmInstall.value = false
  if (!refresh) {
    const cached = inspectCache.get(key)
    if (cached) {
      inspectResult.value = cached
      inspecting.value = false
      return
    }
  }
  inspecting.value = true
  try {
    const result = await client.inspectDedicatedServer(coreId, mc, loader, refresh)
    inspectCache.set(key, result)
    if (token !== inspectToken) return
    inspectResult.value = result
  } catch (err) {
    if (token !== inspectToken) return
    inspectResult.value = null
    setError(err)
  } finally {
    if (token === inspectToken) inspecting.value = false
  }
}

async function loadVersions(reload = false): Promise<void> {
  const coreId = activeCoreId.value
  if (!coreId) return
  const token = ++versionToken
  versionsLoading.value = true
  inspectResult.value = null
  confirmInstall.value = false
  inspectToken += 1
  inspecting.value = false
  try {
    if (isLoader.value) {
      const vanilla = await fetchVersions('vanilla', '', reload)
      if (token !== versionToken || coreId !== activeCoreId.value) return
      mcVersions.value = vanilla
      if (!vanilla.some((entry) => entry.version === mcVersion.value)) {
        mcVersion.value = vanilla[0]?.version || ''
      }
      await loadLoaderVersions(reload)
      if (token !== versionToken || coreId !== activeCoreId.value) return
    } else {
      const result = await fetchVersions(coreId, '', reload)
      if (token !== versionToken || coreId !== activeCoreId.value) return
      coreVersions.value = result
      if (!result.some((entry) => entry.version === coreVersion.value)) {
        coreVersion.value = result[0]?.version || ''
      }
    }
    versionsLoading.value = false
    await runInspect(reload)
  } catch (err) {
    if (token !== versionToken || coreId !== activeCoreId.value) return
    setError(err)
  } finally {
    if (token === versionToken) versionsLoading.value = false
  }
}

async function selectCore(id: string): Promise<void> {
  if (installing.value || versionsLoading.value || id === activeCoreId.value) return
  activeCoreId.value = id
  clearMessages()
  await loadVersions()
}

async function onCoreVersionChange(value: string): Promise<void> {
  if (value === coreVersion.value) return
  coreVersion.value = value
  clearMessages()
  await runInspect()
}

async function onMcVersionChange(value: string): Promise<void> {
  if (value === mcVersion.value) return
  mcVersion.value = value
  clearMessages()
  await loadLoaderVersions()
  if (canInspect.value) await runInspect()
}

async function onLoaderVersionChange(value: string): Promise<void> {
  if (value === loaderVersion.value) return
  loaderVersion.value = value
  clearMessages()
  await runInspect()
}

async function refreshInspect(): Promise<void> {
  clearMessages()
  await runInspect(true)
}

function requestInstall(): void {
  if (!inspectResult.value || installing.value) return
  confirmInstall.value = true
  error.value = ''
  notice.value = ''
}

async function doInstall(): Promise<void> {
  if (!inspectResult.value || installing.value) return
  installing.value = true
  error.value = ''
  notice.value = ''
  try {
    const status = await client.installDedicatedServer(activeCoreId.value, selectedCoreVersion.value, selectedLoaderVersion.value)
    inspectCache.clear()
    confirmInstall.value = false
    notice.value = `${status.coreName || inspectInfo.value?.coreName || '服务端'} ${status.mcVersion || ''} 安装完成`
    await refreshServers()
    await selectServer(status.id)
    await runInspect(true)
  } catch (err) {
    setError(err)
  } finally {
    installing.value = false
  }
}

async function refreshServers(): Promise<void> {
  try {
    const result = await client.listDedicatedServers()
    servers.value = result.servers || []
    if (selectedServerId.value && !servers.value.some((item) => item.id === selectedServerId.value)) {
      selectedServerId.value = ''
      current.value = null
    }
    if (!selectedServerId.value && servers.value.length > 0) {
      await selectServer(servers.value[0].id)
    }
  } catch (err) {
    setError(err)
  }
}

function syncForm(status: DedicatedServerStatus): void {
  const properties = status.properties
  form.port = properties?.port ?? 25565
  form.motd = properties?.motd ?? 'A Minecraft Server'
  form.maxPlayers = properties?.maxPlayers ?? 20
  form.viewDistance = properties?.viewDistance ?? 10
  form.simulationDistance = properties?.simulationDistance ?? 10
  form.difficulty = properties?.difficulty ?? 'easy'
  form.gamemode = properties?.gamemode ?? 'survival'
  form.onlineMode = properties?.onlineMode ?? true
  form.pvp = properties?.pvp ?? true
  form.allowNether = properties?.allowNether ?? true
  form.whiteList = properties?.whiteList ?? false
  form.levelName = properties?.levelName ?? 'world'
  form.acceptEula = Boolean(status.eulaAccepted)
}

async function selectServer(id: string): Promise<void> {
  if (!id) {
    selectedServerId.value = ''
    current.value = null
    return
  }
  selectedServerId.value = id
  busyAction.value = 'refresh'
  try {
    const status = await client.fetchServerStatus(id) as DedicatedServerStatus
    current.value = status
    syncForm(status)
  } catch (err) {
    setError(err)
  } finally {
    busyAction.value = ''
  }
}

async function saveConfig(): Promise<void> {
  if (!selectedServerId.value) return
  busyAction.value = 'save'
  error.value = ''
  notice.value = ''
  try {
    const status = await client.configureServer({
      id: selectedServerId.value,
      acceptEula: form.acceptEula || undefined,
      port: Number(form.port) || 25565,
      motd: form.motd,
      maxPlayers: Number(form.maxPlayers) || 20,
      viewDistance: Number(form.viewDistance) || 10,
      simulationDistance: Number(form.simulationDistance) || 10,
      difficulty: form.difficulty,
      gamemode: form.gamemode,
      onlineMode: form.onlineMode,
      pvp: form.pvp,
      allowNether: form.allowNether,
      whiteList: form.whiteList,
      levelName: form.levelName || 'world',
    }) as DedicatedServerStatus
    current.value = status
    syncForm(status)
    notice.value = '配置已保存'
    await refreshServers()
  } catch (err) {
    setError(err)
  } finally {
    busyAction.value = ''
  }
}

async function startCurrent(): Promise<void> {
  if (!current.value || busyAction.value) return
  busyAction.value = 'start'
  error.value = ''
  notice.value = ''
  try {
    if (!form.acceptEula) {
      throw new Error('请先勾选同意 Minecraft EULA 并保存配置')
    }
    const status = await client.startServer(current.value.id, true) as DedicatedServerStatus
    current.value = status
    syncForm(status)
    notice.value = `服务端已启动 ${status.address || status.localAddress || ''}`.trim()
    await refreshServers()
  } catch (err) {
    setError(err)
  } finally {
    busyAction.value = ''
  }
}

async function stopCurrent(): Promise<void> {
  if (!current.value || busyAction.value) return
  busyAction.value = 'stop'
  error.value = ''
  try {
    await client.stopServer(current.value.id)
    notice.value = '服务端已停止'
    await selectServer(current.value.id)
    await refreshServers()
  } catch (err) {
    setError(err)
  } finally {
    busyAction.value = ''
  }
}

async function refreshStatus(): Promise<void> {
  if (!selectedServerId.value) return
  busyAction.value = 'refresh'
  try {
    const status = await client.fetchServerStatus(selectedServerId.value) as DedicatedServerStatus
    current.value = status
    syncForm(status)
  } catch (err) {
    setError(err)
  } finally {
    busyAction.value = ''
  }
}

async function backupCurrent(): Promise<void> {
  if (!current.value || busyAction.value) return
  busyAction.value = 'backup'
  error.value = ''
  notice.value = ''
  try {
    const result = await client.backupServer(current.value.id)
    notice.value = result.created ? `已创建备份 ${result.backup?.name || ''}` : (result.reason || '无需创建备份')
    await refreshStatus()
  } catch (err) {
    setError(err)
  } finally {
    busyAction.value = ''
  }
}

watch(
  () => props.visible,
  (visible) => {
    if (visible) {
      clearMessages()
      void refreshServers()
    }
  },
)

onMounted(async () => {
  await loadCores()
  await loadVersions()
  await refreshServers()
})
</script>

<template>
  <section class="dedicated-panel" aria-label="开服">
    <div class="dedicated-inner">
      <div v-if="notice || error" class="dedicated-banner" :class="{ 'is-error': error }" role="status">
        <AclIcon :name="error ? 'info_16_regular' : 'checkmark_16_regular'" :size="13" />
        <span>{{ error || notice }}</span>
        <button type="button" class="dedicated-banner__close" aria-label="关闭" @click="clearMessages"><AclIcon name="dismiss_16_regular" :size="12" /></button>
      </div>

      <section class="dedicated-card">
        <header class="dedicated-card__head">
          <div>
            <h2>服务端</h2>
            <p class="dedicated-card__meta">.minecraft-Java/servers</p>
          </div>
          <button class="dedicated-icon-button" type="button" :disabled="installing || versionsLoading" aria-label="刷新" @click="loadVersions(true)">
            <AclIcon name="arrow_clockwise_20_regular" :size="15" :class="{ 'is-spinning': versionsLoading }" />
          </button>
        </header>

        <div v-if="cores.length > 0" class="dedicated-groups">
          <div v-for="group in coreGroups" :key="group.name" class="dedicated-group">
            <span class="dedicated-group__title">{{ group.name }}</span>
            <div class="dedicated-core-list">
              <button
                v-for="core in group.items"
                :key="core.id"
                type="button"
                class="dedicated-core"
                :class="{ 'is-selected': core.id === activeCoreId }"
                :disabled="installing || versionsLoading"
                @click="selectCore(core.id)"
              >
                <span class="dedicated-core__mark">{{ core.id.slice(0, 1).toUpperCase() }}</span>
                <span class="dedicated-core__text">
                  <strong>{{ core.name }}</strong>
                  <small>{{ core.description }}</small>
                </span>
              </button>
            </div>
          </div>
        </div>

        <div class="dedicated-fields">
          <label v-if="isLoader" class="dedicated-field">
            <span>Minecraft 游戏版本</span>
            <AclSelect :model-value="mcVersion" :options="versionOptions" label="Minecraft 游戏版本" :disabled="versionsLoading || installing" @update:model-value="onMcVersionChange" />
          </label>
          <label v-if="!isLoader && !isProxy" class="dedicated-field">
            <span>游戏版本</span>
            <AclSelect :model-value="coreVersion" :options="versionOptions" label="游戏版本" :disabled="versionsLoading || installing" @update:model-value="onCoreVersionChange" />
          </label>
          <label v-if="isProxy" class="dedicated-field">
            <span>代理核心版本</span>
            <AclSelect :model-value="coreVersion" :options="versionOptions" label="代理核心版本" :disabled="versionsLoading || installing" @update:model-value="onCoreVersionChange" />
          </label>
          <label v-if="isLoader" class="dedicated-field">
            <span>{{ activeCore?.name || '加载器' }} 版本</span>
            <AclSelect :model-value="loaderVersion" :options="loaderOptions" label="加载器版本" :disabled="versionsLoading || loaderLoading || installing || loaderOptions.length === 0" @update:model-value="onLoaderVersionChange" />
          </label>
        </div>

        <div class="dedicated-summary" :class="{ 'is-loading': inspecting || versionsLoading }">
          <template v-if="inspectMetrics.length > 0">
            <div v-for="item in inspectMetrics" :key="item.label" class="dedicated-metric">
              <span>{{ item.label }}</span>
              <strong :class="{ 'is-ok': item.ok }">{{ item.value }}</strong>
            </div>
          </template>
          <div v-else class="dedicated-summary__placeholder">
            <AclIcon name="arrow_sync_16_regular" :size="14" :class="{ 'is-spinning': inspecting || versionsLoading }" />
            <span>{{ inspecting || versionsLoading ? '正在获取服务端信息' : '选择版本后显示服务端信息' }}</span>
          </div>
        </div>

        <div v-if="confirmInstall && inspectInfo" class="dedicated-confirm">
          <span>{{ installConfirmText }}</span>
          <div class="dedicated-confirm__actions">
            <button class="dedicated-secondary" type="button" :disabled="installing" @click="confirmInstall = false">取消</button>
            <button class="dedicated-primary" type="button" :disabled="installing" @click="doInstall">
              {{ installing ? '正在下载安装' : `确认安装 ${installSizeLabel}` }}
            </button>
          </div>
        </div>

        <div v-else class="dedicated-actions">
          <button class="dedicated-primary" type="button" :disabled="!inspectResult || inspecting || installing || versionsLoading || inspectResult.installed" @click="requestInstall">
            <AclIcon name="arrow_download_24_regular" :size="14" />
            <span>{{ inspectResult?.installed ? '已安装' : installing ? '正在下载安装' : '下载并安装' }}</span>
            <em v-if="inspectResult && !inspectResult.installed && installSizeLabel">{{ installSizeLabel }}</em>
          </button>
          <button class="dedicated-secondary" type="button" :disabled="installing || inspecting || versionsLoading" @click="refreshInspect">
            <AclIcon name="arrow_clockwise_20_regular" :size="14" :class="{ 'is-spinning': inspecting }" />
            <span>刷新信息</span>
          </button>
        </div>
      </section>

      <section class="dedicated-card">
        <header class="dedicated-card__head">
          <div>
            <h2>已安装的服务端</h2>
          </div>
          <span v-if="servers.length > 0" class="dedicated-count">{{ servers.length }}</span>
        </header>
        <div v-if="servers.length > 0" class="dedicated-field">
          <AclSelect :model-value="selectedServerId" :options="serverOptions" label="服务端" :disabled="Boolean(busyAction)" @update:model-value="selectServer" />
        </div>

        <template v-if="current">
          <div class="dedicated-summary">
            <div class="dedicated-metric"><span>核心</span><strong>{{ current.coreName || current.kind }}</strong></div>
            <div class="dedicated-metric"><span>游戏版本</span><strong>{{ current.mcVersion || current.id }}</strong></div>
            <div class="dedicated-metric"><span>状态</span><strong :class="{ 'is-ok': current.running }">{{ current.running ? '运行中' : '已停止' }}</strong></div>
            <div class="dedicated-metric"><span>地址</span><strong>{{ current.address || current.localAddress }}</strong></div>
            <div class="dedicated-metric"><span>占用空间</span><strong>{{ formatBytes(current.directoryBytes || current.jarBytes) }}</strong></div>
          </div>

          <div class="dedicated-form-grid">
            <label class="dedicated-field"><span>端口</span><input v-model.number="form.port" type="number" min="1024" max="65535" :disabled="Boolean(busyAction)" /></label>
            <label class="dedicated-field"><span>最大玩家数</span><input v-model.number="form.maxPlayers" type="number" min="1" max="1000" :disabled="Boolean(busyAction)" /></label>
            <label class="dedicated-field dedicated-field--wide"><span>MOTD</span><input v-model="form.motd" type="text" maxlength="120" :disabled="Boolean(busyAction)" /></label>
            <label class="dedicated-field"><span>难度</span><AclSelect :model-value="form.difficulty" :options="difficultyOptions" label="难度" :disabled="Boolean(busyAction)" @update:model-value="form.difficulty = $event as typeof form.difficulty" /></label>
            <label class="dedicated-field"><span>默认模式</span><AclSelect :model-value="form.gamemode" :options="gamemodeOptions" label="默认模式" :disabled="Boolean(busyAction)" @update:model-value="form.gamemode = $event as typeof form.gamemode" /></label>
            <label class="dedicated-field"><span>视距</span><input v-model.number="form.viewDistance" type="number" min="3" max="32" :disabled="Boolean(busyAction)" /></label>
            <label class="dedicated-field"><span>模拟距离</span><input v-model.number="form.simulationDistance" type="number" min="3" max="32" :disabled="Boolean(busyAction)" /></label>
            <label class="dedicated-field dedicated-field--wide"><span>世界名称</span><input v-model="form.levelName" type="text" maxlength="64" :disabled="Boolean(busyAction)" /></label>
          </div>

          <div class="dedicated-toggles">
            <label><input v-model="form.onlineMode" type="checkbox" :disabled="Boolean(busyAction)" /> 正版验证</label>
            <label><input v-model="form.pvp" type="checkbox" :disabled="Boolean(busyAction)" /> 允许 PvP</label>
            <label><input v-model="form.allowNether" type="checkbox" :disabled="Boolean(busyAction)" /> 允许下界</label>
            <label><input v-model="form.whiteList" type="checkbox" :disabled="Boolean(busyAction)" /> 开启白名单</label>
            <label class="is-eula"><input v-model="form.acceptEula" type="checkbox" :disabled="Boolean(busyAction)" /> 同意 Minecraft EULA</label>
          </div>

          <div class="dedicated-actions">
            <button class="dedicated-primary" type="button" :disabled="Boolean(busyAction) || current.running" @click="saveConfig">{{ busyAction === 'save' ? '保存中' : '保存配置' }}</button>
            <button v-if="!current.running" class="dedicated-primary" type="button" :disabled="Boolean(busyAction)" @click="startCurrent">{{ busyAction === 'start' ? '启动中' : '启动服务端' }}</button>
            <button v-else class="dedicated-stop" type="button" :disabled="Boolean(busyAction)" @click="stopCurrent">{{ busyAction === 'stop' ? '停止中' : '停止服务端' }}</button>
            <button class="dedicated-secondary" type="button" :disabled="Boolean(busyAction)" @click="refreshStatus">刷新状态</button>
            <button class="dedicated-secondary" type="button" :disabled="Boolean(busyAction)" @click="backupCurrent">{{ busyAction === 'backup' ? '备份中' : '备份' }}</button>
          </div>

          <div class="dedicated-logs">
            <div class="dedicated-logs__head"><strong>日志</strong><span>{{ (current.logTail || '').split('\n').filter(Boolean).length }} 行</span></div>
            <pre>{{ current.logTail || '暂无日志' }}</pre>
          </div>
          <div v-if="current.backups?.length" class="dedicated-backups">
            <strong>备份</strong>
            <span v-for="backup in current.backups" :key="backup.name">{{ backup.name }} · {{ formatBytes(backup.bytes) }}</span>
          </div>
        </template>
        <div v-else class="dedicated-empty">
          <AclIcon name="server_20_regular" :size="20" />
          <span>暂无已安装的服务端</span>
        </div>
      </section>
    </div>
  </section>
</template>

<style scoped>
.dedicated-panel { box-sizing: border-box; height: 100%; padding: 4px clamp(22px, 3vw, 40px) 0; overflow-y: auto; overscroll-behavior: contain; }
.dedicated-inner { display: flex; flex-direction: column; gap: 12px; width: min(100%, 980px); margin: 0 auto; padding-bottom: 104px; }
.dedicated-banner { display: flex; align-items: center; gap: 7px; padding: 9px 12px; border: 1px solid color-mix(in srgb, var(--accent) 24%, var(--border)); border-radius: 11px; background: color-mix(in srgb, var(--accent-soft) 55%, var(--surface)); color: var(--accent-strong); font-size: 12px; font-weight: 650; }
.dedicated-banner.is-error { border-color: color-mix(in srgb, var(--danger) 28%, var(--border)); background: var(--danger-soft); color: var(--danger); }
.dedicated-banner span { flex: 1; min-width: 0; }
.dedicated-banner__close { display: inline-flex; align-items: center; justify-content: center; width: 22px; height: 22px; padding: 0; border: 0; border-radius: 6px; background: none; color: inherit; cursor: pointer; opacity: 0.7; }
.dedicated-card { display: flex; flex-direction: column; gap: 14px; padding: 18px 20px; border: 1px solid var(--border); border-radius: 15px; background: var(--surface); box-shadow: 0 12px 30px -26px var(--shadow); }
.dedicated-card__head { display: flex; align-items: center; justify-content: space-between; gap: 10px; }
.dedicated-card__head h2 { margin: 0; font-size: 16px; font-weight: 760; letter-spacing: -0.01em; }
.dedicated-card__meta { margin: 3px 0 0; color: var(--text-3); font-family: ui-monospace, SFMono-Regular, Menlo, monospace; font-size: 10.5px; }
.dedicated-count { padding: 2px 8px; border-radius: 999px; background: var(--surface-2); color: var(--text-2); font-size: 11px; font-weight: 700; }
.dedicated-icon-button { display: inline-flex; align-items: center; justify-content: center; width: 30px; height: 30px; padding: 0; border: 1px solid var(--border); border-radius: 9px; background: var(--surface); color: var(--text-2); cursor: pointer; transition: background 150ms ease, color 150ms ease, transform 150ms ease; }
.dedicated-icon-button:hover:not(:disabled) { background: var(--surface-2); color: var(--text); transform: translateY(-1px); }
.dedicated-icon-button:disabled { opacity: 0.5; cursor: default; }
.is-spinning { animation: dedicated-spin 800ms linear infinite; }
@keyframes dedicated-spin { to { transform: rotate(360deg); } }
.dedicated-groups { display: flex; flex-direction: column; gap: 10px; }
.dedicated-group__title { display: block; margin-bottom: 6px; color: var(--text-3); font-size: 10.5px; font-weight: 700; letter-spacing: 0.05em; }
.dedicated-core-list { display: grid; grid-template-columns: repeat(auto-fill, minmax(176px, 1fr)); gap: 7px; }
.dedicated-core { display: flex; align-items: center; gap: 9px; min-width: 0; padding: 8px 10px; border: 1px solid var(--border); border-radius: 11px; background: var(--surface-2); color: var(--text); text-align: left; cursor: pointer; transition: border-color 150ms ease, background 150ms ease, transform 150ms ease, box-shadow 150ms ease; }
.dedicated-core:hover:not(:disabled) { border-color: color-mix(in srgb, var(--accent) 36%, var(--border)); transform: translateY(-1px); }
.dedicated-core.is-selected { border-color: color-mix(in srgb, var(--accent) 70%, var(--border)); background: var(--accent-soft); box-shadow: 0 0 0 1px color-mix(in srgb, var(--accent) 26%, transparent); }
.dedicated-core:disabled { cursor: default; opacity: 0.7; }
.dedicated-core__mark { display: inline-flex; align-items: center; justify-content: center; width: 26px; height: 26px; flex: 0 0 auto; border-radius: 8px; background: var(--surface); color: var(--accent-strong); font-size: 11px; font-weight: 800; box-shadow: 0 1px 3px -1px var(--shadow); }
.dedicated-core__text { display: flex; flex-direction: column; gap: 1px; min-width: 0; }
.dedicated-core__text strong { font-size: 12.5px; font-weight: 700; }
.dedicated-core__text small { overflow: hidden; color: var(--text-3); font-size: 10px; line-height: 1.35; text-overflow: ellipsis; white-space: nowrap; }
.dedicated-fields { display: grid; grid-template-columns: repeat(auto-fit, minmax(190px, 1fr)); gap: 10px; }
.dedicated-field { display: flex; flex-direction: column; gap: 5px; color: var(--text-2); font-size: 11px; font-weight: 600; }
.dedicated-field input { box-sizing: border-box; width: 100%; height: 34px; padding: 0 10px; border: 1px solid var(--border); border-radius: 9px; background: var(--surface-2); color: var(--text); font-size: 12px; outline: none; }
.dedicated-field input:focus { border-color: var(--accent); }
.dedicated-form-grid { display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 9px 10px; }
.dedicated-field--wide { grid-column: 1 / -1; }
.dedicated-summary { display: flex; flex-wrap: wrap; gap: 8px 22px; min-height: 56px; align-items: center; padding: 11px 14px; border: 1px solid var(--border); border-radius: 11px; background: var(--surface-2); }
.dedicated-summary.is-loading { opacity: 0.75; }
.dedicated-summary__placeholder { display: inline-flex; align-items: center; gap: 7px; color: var(--text-3); font-size: 11.5px; }
.dedicated-metric { display: flex; flex-direction: column; gap: 2px; min-width: 0; }
.dedicated-metric span { color: var(--text-3); font-size: 10px; font-weight: 600; }
.dedicated-metric strong { color: var(--text); font-size: 12px; font-weight: 680; overflow-wrap: anywhere; }
.dedicated-metric strong.is-ok { color: var(--accent-strong); }
.dedicated-confirm { display: flex; flex-direction: column; gap: 10px; padding: 11px 13px; border: 1px solid color-mix(in srgb, var(--accent) 28%, var(--border)); border-radius: 11px; background: color-mix(in srgb, var(--accent-soft) 48%, var(--surface)); color: var(--text-2); font-size: 12px; line-height: 1.5; }
.dedicated-confirm__actions { display: flex; justify-content: flex-end; gap: 8px; }
.dedicated-actions { display: flex; flex-wrap: wrap; gap: 8px; align-items: center; }
.dedicated-primary, .dedicated-secondary, .dedicated-stop { display: inline-flex; align-items: center; justify-content: center; gap: 6px; height: 34px; padding: 0 14px; border: 1px solid var(--border); border-radius: 9px; font: inherit; font-size: 12px; font-weight: 680; cursor: pointer; transition: opacity 140ms ease, transform 140ms ease, background 140ms ease; }
.dedicated-primary { border-color: transparent; background: var(--accent); color: var(--accent-contrast); }
.dedicated-primary em { font-style: normal; font-weight: 600; opacity: 0.82; }
.dedicated-stop { border-color: color-mix(in srgb, var(--danger) 26%, var(--border)); background: var(--danger-soft); color: var(--danger); }
.dedicated-secondary { background: var(--surface); color: var(--text); }
.dedicated-primary:hover:not(:disabled), .dedicated-secondary:hover:not(:disabled), .dedicated-stop:hover:not(:disabled) { transform: translateY(-1px); }
.dedicated-primary:disabled, .dedicated-secondary:disabled, .dedicated-stop:disabled { opacity: 0.48; cursor: not-allowed; }
.dedicated-toggles { display: flex; flex-wrap: wrap; gap: 8px 16px; color: var(--text-2); font-size: 11.5px; }
.dedicated-toggles label { display: inline-flex; align-items: center; gap: 5px; }
.dedicated-toggles .is-eula { color: var(--accent-strong); font-weight: 650; }
.dedicated-logs { border: 1px solid var(--border); border-radius: 11px; background: var(--surface-2); overflow: hidden; }
.dedicated-logs__head { display: flex; justify-content: space-between; align-items: center; padding: 8px 11px; border-bottom: 1px solid var(--border); color: var(--text-2); font-size: 11px; }
.dedicated-logs__head span { color: var(--text-3); font-size: 10.5px; }
.dedicated-logs pre { margin: 0; max-height: 190px; padding: 10px 11px; overflow: auto; color: var(--text-2); font-family: ui-monospace, SFMono-Regular, Menlo, monospace; font-size: 10.5px; line-height: 1.55; white-space: pre-wrap; word-break: break-word; }
.dedicated-backups { display: flex; flex-direction: column; gap: 4px; color: var(--text-3); font-size: 11px; }
.dedicated-backups strong { color: var(--text-2); }
.dedicated-empty { display: flex; flex-direction: column; align-items: center; gap: 7px; padding: 30px 15px; border: 1px dashed var(--border); border-radius: 12px; color: var(--text-3); font-size: 12px; }
@media (max-width: 720px) { .dedicated-form-grid { grid-template-columns: 1fr; } }
</style>
