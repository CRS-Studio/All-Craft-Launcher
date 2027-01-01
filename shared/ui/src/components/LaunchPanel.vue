<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, reactive, ref, watch } from 'vue'
import { invoke } from '@tauri-apps/api/core'
import {
  useAclClient,
  type BedrockCompatibility,
  type Edition,
  type VersionHash,
} from '../composables/useAclClient'
import AclIcon from './AclIcon.vue'
import AclDialog from './AclDialog.vue'
import CompatibilityInstallDialog from './CompatibilityInstallDialog.vue'
import LaunchToast from './LaunchToast.vue'

const client = useAclClient()
const edition = client.currentEdition
const pickerOpen = ref(false)
let removeArmTimer: number | undefined
const noticeVisible = ref(false)
const noticeText = ref('')
const refreshing = ref(false)
type ManagedVersion = {
  edition: Edition
  id: string
  type: string
  runtimeManaged?: boolean
  directInstall?: boolean
  loader?: string
  loaderVersion?: string
  mcVersion?: string
  customName?: string
  description?: string
  favorite?: boolean
  icon?: string
  category?: string
}

const settingsOpen = ref(false)
const settingsLoading = ref(false)
const hashInfo = ref<VersionHash | null>(null)
const hashError = ref('')
const removeArmed = ref(false)
const removing = ref(false)
const managerSelectedKey = ref('')
const specialMenuOpen = ref(false)
const managerNotice = ref('')
const managerError = ref('')
const managerBusy = ref(false)
const managerMeta = reactive({ name: '', description: '', favorite: false, category: '', icon: '' })
const managerIconChoices = [
  { value: '', label: '默认' },
  { value: 'play_24_regular', label: '启动' },
  { value: 'cube_24_regular', label: '方块' },
  { value: 'puzzle_piece_24_regular', label: '模组' },
  { value: 'box_24_regular', label: '整合包' },
  { value: 'weather_sunny_24_regular', label: '生存' },
  { value: 'color_24_regular', label: '创造' },
  { value: 'people_24_regular', label: '多人' },
  { value: 'library_24_regular', label: '测试' },
]
const managerCategoryPresets = ['生存', '模组', '整合包', '测试', '多人']
const exporting = ref(false)
const exportDialogOpen = ref(false)
const exportForm = reactive({ name: '', description: '', author: '', version: '1.0.0' })

function syncManagerMeta(entry: ManagedVersion | null): void {
  managerMeta.name = entry?.customName || entry?.id || ''
  managerMeta.description = entry?.description ?? ''
  managerMeta.favorite = Boolean(entry?.favorite)
  managerMeta.category = entry?.category ?? ''
  managerMeta.icon = entry?.icon ?? ''
}

watch(managerSelectedKey, () => syncManagerMeta(managerSelected.value))
watch(settingsOpen, (open) => {
  if (!open) {
    exportDialogOpen.value = false
  }
})

async function saveManagerMeta(): Promise<void> {
  const entry = managerSelected.value
  if (!entry || managerBusy.value) {
    return
  }
  managerBusy.value = true
  managerNotice.value = ''
  managerError.value = ''
  const nextName = managerMeta.name.trim()
  if (!nextName) {
    managerBusy.value = false
    managerError.value = '请输入自定义游戏版本显示名'
    return
  }
  try {
    const saved = await client.updateVersionMeta(entry.edition, entry.id, {
      name: nextName,
      description: managerMeta.description,
      favorite: managerMeta.favorite,
      category: managerMeta.category,
      icon: managerMeta.icon,
    })
    const nextId = saved.versionId || nextName
    const nextEntry = managerVisibleEntries.value.find(
      (item) => managerKey(item) === managerKey({ edition: entry.edition, id: nextId }),
    )
    if (nextEntry) {
      managerSelectedKey.value = managerKey(nextEntry)
      syncManagerMeta(nextEntry)
    } else {
      syncManagerMeta(entry)
    }
    managerNotice.value = nextId !== entry.id ? `已保存，版本已重命名为“${nextId}”` : '版本信息已保存'
  } catch (cause) {
    managerError.value = cause instanceof Error ? cause.message : '保存版本信息失败'
  } finally {
    managerBusy.value = false
  }
}

function exportManagerModpack(): void {
  const entry = managerSelected.value
  if (!entry || exporting.value) {
    return
  }
  exportForm.name = (entry.customName || entry.id).trim()
  exportForm.description = (entry.description || '').trim()
  exportForm.author = ''
  exportForm.version = '1.0.0'
  managerError.value = ''
  managerNotice.value = ''
  exportDialogOpen.value = true
}

async function confirmExportModpack(): Promise<void> {
  const entry = managerSelected.value
  const packName = exportForm.name.trim()
  if (!entry || exporting.value) {
    return
  }
  if (!packName) {
    managerError.value = '请填写整合包名称'
    return
  }
  exporting.value = true
  managerNotice.value = ''
  managerError.value = ''
  try {
    const result = await client.exportVersionModpack(entry.edition, entry.id, {
      name: packName,
      description: exportForm.description.trim(),
      author: exportForm.author.trim(),
      version: exportForm.version.trim() || '1.0.0',
    })
    exportDialogOpen.value = false
    managerNotice.value = `已导出整合包 ${result.filename}，包含 ${result.files} 个文件`
  } catch (cause) {
    managerError.value = cause instanceof Error ? cause.message : '导出整合包失败'
  } finally {
    exporting.value = false
  }
}

async function exportManagerScript(): Promise<void> {
  const entry = managerSelected.value
  if (!entry || exporting.value || entry.edition !== 'java') {
    return
  }
  exporting.value = true
  managerNotice.value = ''
  managerError.value = ''
  try {
    const result = await client.exportVersionScript(entry.edition, entry.id)
    managerNotice.value = `已导出启动脚本 ${result.filename}`
  } catch (cause) {
    managerError.value = cause instanceof Error ? cause.message : '导出启动脚本失败'
  } finally {
    exporting.value = false
  }
}
const repairing = ref(false)
const reinstallArmed = ref(false)
const managerMode = ref<'versions' | 'modpacks'>('versions')
const modpackEdition = ref<Edition>('java')
const importDialogOpen = ref(false)
const importPath = ref('')
const importName = ref('')
const importBusy = ref(false)
const importError = ref('')
const importNotice = ref('')
let managerHashRequest = 0
const compatDialogOpen = ref(false)
const launching = ref(false)
const launchSucceeded = ref(false)
const launchFailed = ref(false)
const launchStep = ref<LaunchStep | null>(null)
const launchEdition = ref<Edition>('java')
const launchPercent = ref(0)
const launchToastVisible = ref(false)
const launchToastText = ref('游戏已启动')
const launchPid = ref<number | undefined>(undefined)
let launchToastTimer: number | undefined
let launchToastFrame = 0
let minimizeTimer: number | undefined
let launchRun = 0
type LaunchStep = { key: string; label: string; percent: number }
const LAUNCH_STAGE_MS = 280
const LAUNCH_PREPARE_MS = 200
const LAUNCH_VERIFY_MIN_MS = 2800
const LAUNCH_VERIFY_WAIT_MS = 12500
const LAUNCH_SUCCESS_HOLD_MS = 3260
const LAUNCH_FAILURE_HOLD_MS = 520

const editionLabel = computed(() => (edition.value === 'java' ? 'Java 版' : '基岩版'))
const loaderNames: Record<string, string> = {
  vanilla: '原版',
  fabric: 'Fabric',
  quilt: 'Quilt',
  forge: 'Forge',
  neoforge: 'NeoForge',
}
const managerEntries = computed<ManagedVersion[]>(() => [
  ...client.versions.value.java.map((item) => ({
    edition: 'java' as Edition,
    id: item.id,
    type: item.type,
    loader: item.loader,
    loaderVersion: item.loaderVersion,
    mcVersion: item.mcVersion,
    customName: item.customName,
    description: item.description,
    favorite: item.favorite,
    icon: item.icon,
    category: item.category,
  })),
  ...client.versions.value.bedrock.map((item) => ({
    edition: 'bedrock' as Edition,
    id: item.id,
    type: item.type,
    runtimeManaged: item.runtimeManaged,
    directInstall: item.directInstall,
    loader: item.loader,
    loaderVersion: item.loaderVersion,
    mcVersion: item.mcVersion,
    customName: item.customName,
    description: item.description,
    favorite: item.favorite,
    icon: item.icon,
    category: item.category,
  })),
])
function managerIsAprilFools(entry: ManagedVersion): boolean {
  const type = entry.type || ''
  return type === 'april_fools' || type.includes('april')
}

function managerIsLegacy(entry: ManagedVersion): boolean {
  const type = entry.type || ''
  return type === 'old_beta' || type === 'old_alpha' || type === 'legacy' || type.includes('legacy')
}

function managerIsSnapshot(entry: ManagedVersion): boolean {
  return entry.type === 'snapshot' || entry.type === 'snapshot_april_fools'
}

function managerLoader(entry: ManagedVersion): string {
  return entry.loader && entry.loader !== 'vanilla' ? entry.loader : 'vanilla'
}

const managerVisibleEntries = computed(() =>
  managerEntries.value.filter((entry) => {
    if (entry.edition !== 'java') return true
    if (managerIsAprilFools(entry)) return client.config.value.showAprilFools
    if (managerIsLegacy(entry)) return client.config.value.showLegacyVersions
    return true
  }),
)
function managerIsModpack(entry: ManagedVersion): boolean {
  if (entry.category === '整合包') return true
  if ((entry.description || '').includes('整合包')) return true
  return (entry.customName || '').includes('整合包') && !(entry.id || '').startsWith('26.')
}
const managerModpackEntries = computed(() =>
  managerVisibleEntries.value.filter((entry) => entry.edition === modpackEdition.value && managerIsModpack(entry)),
)
const managerModpackCount = computed(() =>
  managerVisibleEntries.value.filter((entry) => managerIsModpack(entry)).length,
)
const managerModpackCounts = computed(() => ({
  java: managerVisibleEntries.value.filter((entry) => entry.edition === 'java' && managerIsModpack(entry)).length,
  bedrock: managerVisibleEntries.value.filter((entry) => entry.edition === 'bedrock' && managerIsModpack(entry)).length,
}))
const managerSections = computed(() => {
  const groups: Array<{ id: string; label: string; hint: string; entries: ManagedVersion[] }> = [
    { id: 'vanilla', label: '原版', hint: '正式版', entries: [] },
    { id: 'moddable', label: '可安装 Mod', hint: '', entries: [] },
    { id: 'special', label: '特殊版本', hint: '不可安装模组或加载器', entries: [] },
    { id: 'bedrock', label: '基岩版', hint: '', entries: [] },
  ]
  for (const entry of managerVisibleEntries.value) {
    if (entry.edition === 'bedrock') {
      groups[3].entries.push(entry)
    } else if (managerIsAprilFools(entry) || managerIsLegacy(entry)) {
      groups[2].entries.push(entry)
    } else if (managerLoader(entry) !== 'vanilla' || managerIsSnapshot(entry)) {
      groups[1].entries.push(entry)
    } else {
      groups[0].entries.push(entry)
    }
  }
  return groups.filter((group) => group.entries.length > 0)
})
const editionLogo = computed(() =>
  edition.value === 'java' ? '/logos/java-edition-app.png' : '/logos/bedrock-edition-app.png',
)
const selected = client.selectedVersion
const selectedLabel = computed(() => client.selectedVersionLabel.value)
const managerSelected = computed(
  () => managerVisibleEntries.value.find((entry) => managerKey(entry) === managerSelectedKey.value) ?? null,
)
const managerEditionLabel = computed(() => editionNameOf(managerSelected.value?.edition ?? 'java'))
const managerCompatLayer = computed(
  () => managerSelected.value?.edition === 'bedrock' && compatibility.value !== null && !compatibility.value.native,
)
const managerLoaderLabel = computed(() => {
  const loader = managerSelected.value?.loader || 'vanilla'
  const name = loaderNames[loader] ?? loader
  const version = managerSelected.value?.loaderVersion
  return loader !== 'vanilla' && version ? `${name} ${version}` : name
})
const managerStatusLabel = computed(() => {
  const compat = compatibility.value
  if (managerCompatLayer.value && compat) {
    if (!compat.compatible) return '当前设备不兼容'
    if (compat.ready) return '已安装'
    if (compat.state === 'update_available' || compat.updateAvailable) return '需要更新'
    return '未安装'
  }
  return '已安装'
})
function joinFsPath(root: string, ...parts: string[]): string {
  const separator = root.includes('\\') ? '\\' : '/'
  const base = root.replace(/[\\/]+$/, '')
  return `${base}${separator}${parts.join(separator)}`
}
const managerHomeDir = computed(() => {
  const entry = managerSelected.value
  const compat = compatibility.value
  if (entry && isCompatEntry(entry) && compat?.installed && compat.installPath) {
    return compat.installPath
  }
  const id = entry?.edition === 'bedrock' ? 'bedrockHome' : 'javaHome'
  return client.bootstrapInfo.value?.dirs.find((dir) => dir.id === id)?.path ?? ''
})
const managerVersionDir = computed(() => {
  const entry = managerSelected.value
  const home = managerHomeDir.value
  if (!entry || !home || isCompatEntry(entry)) {
    return home
  }
  return joinFsPath(home, 'versions', entry.id)
})
const memorySettingLabel = computed(() => {
  const config = client.config.value
  if (config.memoryAuto) {
    const recommended = client.bootstrapInfo.value?.memoryRecommendedMb
    return typeof recommended === 'number' && recommended > 0 ? `自动分配 推荐 ${recommended} MB` : '自动分配'
  }
  return `${config.memoryMb} MB`
})
const versionList = computed(() => client.editionVersions.value)
const compatibility = computed(() => client.bedrockCompatibility.value)
const bedrockCompatLayer = computed(() =>
  edition.value === 'bedrock' && compatibility.value !== null && !compatibility.value.native,
)
const bedrockUnsupported = computed(
  () => edition.value === 'bedrock' && compatibility.value !== null && !compatibility.value.compatible,
)
const bedrockNeedsCompat = computed(
  () =>
    edition.value === 'bedrock' &&
    compatibility.value !== null &&
    compatibility.value.compatible &&
    !compatibility.value.native &&
    !compatibility.value.ready &&
    compatibility.value.state !== 'update_available',
)
const bedrockNeedsUpdate = computed(
  () =>
    edition.value === 'bedrock' &&
    compatibility.value !== null &&
    compatibility.value.compatible &&
    !compatibility.value.native &&
    (compatibility.value.updateAvailable || compatibility.value.state === 'update_available'),
)
const bedrockNeedsCompatSetup = computed(
  () =>
    edition.value === 'bedrock' &&
    compatibility.value !== null &&
    compatibility.value.compatible &&
    !compatibility.value.native &&
    compatibility.value.ready &&
    (compatibility.value.prepared === false || compatibility.value.setupRequired === true),
)
const bedrockUpdating = computed(
  () => edition.value === 'bedrock' && client.bedrockAutoUpdateStatus.value === 'updating',
)
const bedrockUpdateFailed = computed(
  () => edition.value === 'bedrock' && client.bedrockAutoUpdateStatus.value === 'failed',
)
const bedrockLoginRequired = computed(
  () =>
    edition.value === 'bedrock' &&
    Boolean(selected.value) &&
    !client.accounts.value.microsoft.linked,
)

const launchDisabled = computed(() => {
  if (launching.value) {
    return true
  }
  if (bedrockUnsupported.value) {
    return true
  }
  if (bedrockUpdating.value) {
    return true
  }
  if (!selected.value) {
    return true
  }
  if (bedrockNeedsUpdate.value || bedrockNeedsCompat.value) {
    return false
  }
  return false
})
const launchRuntimeActive = computed(() => {
  if (!launching.value || launchSucceeded.value || launchFailed.value) {
    return false
  }
  if (launchEdition.value !== 'java' || launchStep.value?.key !== 'java') {
    return false
  }
  return client.javaRuntimeProgress.value !== null
})
const launchPercentShown = computed(() => {
  if (launchSucceeded.value) {
    return 100
  }
  const progress = client.javaRuntimeProgress.value
  if (launchRuntimeActive.value && progress) {
    return Math.min(70, 48 + progress.percent * 0.22)
  }
  return launchPercent.value
})
const launchLabel = computed(() => {
  if (launchSucceeded.value) {
    return '启动成功'
  }
  if (launchFailed.value) {
    return '启动失败'
  }
  if (launching.value) {
    const progress = client.javaRuntimeProgress.value
    if (launchRuntimeActive.value && progress && progress.percent < 100) {
      return `${progress.label} ${Math.round(progress.percent)}%`
    }
    return launchStep.value ? launchStep.value.label : '正在准备启动'
  }
  if (bedrockUnsupported.value) {
    return '设备不兼容'
  }
  if (!selected.value) {
    return versionList.value.length === 0 ? '尚未安装版本' : '选择版本'
  }
  if (bedrockUpdating.value) {
    return '正在更新兼容层'
  }
  if (bedrockNeedsUpdate.value) {
    return bedrockUpdateFailed.value ? '重试更新' : '更新兼容层'
  }
  if (bedrockNeedsCompat.value) {
    return compatibility.value?.state === 'incomplete' ? '修复兼容层' : '安装兼容层'
  }
  if (bedrockLoginRequired.value) {
    return '需登录微软账号'
  }
  return '启动游戏'
})

const hintText = computed(() => {
  if (launching.value) {
    const progress = client.javaRuntimeProgress.value
    if (launchRuntimeActive.value && progress) {
      if (progress.totalBytes > 0 && progress.downloadedBytes > 0) {
        return `正在准备 Java ${progress.major} 运行时 约 ${Math.round(progress.totalBytes / 1024 / 1024)} MB`
      }
      return progress.percent >= 100 ? progress.label : `正在准备 Java ${progress.major} 运行时`
    }
    return ''
  }
  if (edition.value === 'bedrock') {
    const compat = compatibility.value
    if (!compat) {
      return ''
    }
    if (!compat.compatible) {
      return '设备不兼容'
    }
    const updateStatus = client.bedrockAutoUpdateStatus.value
    if (!compat.native && updateStatus === 'updating') {
      return client.bedrockAutoUpdateNotice.value || `正在更新 ${compat.runtime.name}`
    }
    if (!compat.native && updateStatus === 'failed' && (compat.updateAvailable || compat.state === 'update_available')) {
      return `更新失败 保留 ${compat.installedVersion || '旧版本'}`
    }
    if (!compat.native && (compat.updateAvailable || compat.state === 'update_available')) {
      return `可更新到 ${compat.runtime.version}`
    }
    return ''
  }
  return ''
})

function showNotice(message: string): void {
  noticeText.value = message
  noticeVisible.value = true
}

async function switchEdition(next: Edition): Promise<void> {
  if (launching.value || edition.value === next) {
    return
  }
  pickerOpen.value = false
  noticeVisible.value = false
  try {
    await client.setEdition(next)
  } catch (cause) {
    showNotice(cause instanceof Error ? cause.message : String(cause))
  }
}

async function togglePicker(): Promise<void> {
  if (launching.value) {
    return
  }
  pickerOpen.value = !pickerOpen.value
  if (pickerOpen.value) {
    await refreshEdition()
  }
}

async function refreshEdition(): Promise<void> {
  if (refreshing.value) {
    return
  }
  refreshing.value = true
  try {
    await client.refreshVersions(edition.value)
  } catch (cause) {
    showNotice(cause instanceof Error ? cause.message : String(cause))
  } finally {
    refreshing.value = false
  }
}

async function chooseVersion(id: string): Promise<void> {
  if (launching.value) {
    return
  }
  pickerOpen.value = false
  noticeVisible.value = false
  try {
    await client.selectVersion(edition.value, id)
  } catch (cause) {
    showNotice(cause instanceof Error ? cause.message : String(cause))
  }
}

async function retryAutoUpdate(): Promise<void> {
  noticeVisible.value = false
  try {
    const result = await client.autoUpdateBedrockRuntime(true)
    if (client.bedrockAutoUpdateStatus.value === 'updated' && result) {
      showNotice(`${result.runtime.name} 已更新到 ${result.runtime.version}`)
    } else if (client.bedrockAutoUpdateStatus.value === 'failed') {
      showNotice(client.bedrockAutoUpdateNotice.value || '兼容层更新失败')
    }
  } catch (cause) {
    showNotice(cause instanceof Error ? cause.message : '兼容层更新失败')
  }
}

async function minimizeAfterLaunch(force = false): Promise<void> {
  if (!force && !client.config.value.minimizeOnLaunch) {
    return
  }
  if (typeof window === 'undefined' || !('__TAURI_INTERNALS__' in window)) {
    return
  }
  try {
    await invoke('window_minimize')
  } catch {
    return
  }
}

const launchingCancelable = computed(() => launching.value && !launchSucceeded.value && !launchFailed.value)

const launchButtonDisabled = computed(() => (launchingCancelable.value ? false : launchDisabled.value))

function showLaunchToast(text = '游戏已启动'): void {
  if (typeof window === 'undefined') {
    return
  }
  launchToastText.value = text
  launchToastVisible.value = false
  window.clearTimeout(launchToastTimer)
  window.cancelAnimationFrame(launchToastFrame)
  launchToastFrame = window.requestAnimationFrame(() => {
    launchToastFrame = 0
    launchToastVisible.value = true
    launchToastTimer = window.setTimeout(() => {
      launchToastVisible.value = false
    }, 3000)
  })
}

function wait(ms: number): Promise<void> {
  return new Promise((resolve) => {
    window.setTimeout(resolve, ms)
  })
}

function launchStepsFor(target: Edition, verifyFiles: boolean): LaunchStep[] {
  if (target === 'bedrock') {
    return [
      { key: 'account', label: '检查微软账号', percent: 24 },
      { key: 'spawn', label: '启动游戏', percent: 72 },
      { key: 'window', label: '等待游戏窗口', percent: 94 },
    ]
  }
  return [
    { key: 'version', label: '检查版本配置', percent: 12 },
    { key: 'metadata', label: '检查版本元数据', percent: 28 },
    { key: 'java', label: '检查 Java 运行环境', percent: 44 },
    { key: 'prepare', label: verifyFiles ? '检查游戏文件' : '准备启动参数', percent: 76 },
    { key: 'spawn', label: '启动游戏', percent: 90 },
    { key: 'window', label: '等待游戏窗口', percent: 97 },
  ]
}

function setLaunchStage(steps: LaunchStep[], key: string): number {
  const step = steps.find((item) => item.key === key)
  if (step) {
    launchStep.value = step
    launchPercent.value = step.percent
  }
  return performance.now()
}

async function holdLaunchStage(startedAt: number, ms = LAUNCH_STAGE_MS): Promise<void> {
  const remaining = ms - (performance.now() - startedAt)
  if (remaining > 0) {
    await wait(remaining)
  }
}

async function failLaunch(message: string): Promise<void> {
  launchFailed.value = true
  await wait(LAUNCH_FAILURE_HOLD_MS)
  showNotice(message)
}

async function succeedLaunch(): Promise<void> {
  launchSucceeded.value = true
  launchPid.value = undefined
  launchStep.value = null
  launchPercent.value = 100
  showLaunchToast('游戏已启动')
  await wait(LAUNCH_SUCCESS_HOLD_MS)
}

async function cancelLaunching(): Promise<void> {
  if (!launchingCancelable.value) {
    return
  }
  const pid = launchPid.value
  launchRun += 1
  launchPid.value = undefined
  launching.value = false
  launchSucceeded.value = false
  launchFailed.value = false
  launchStep.value = null
  launchPercent.value = 0
  showLaunchToast('已取消启动')
  if (pid && pid > 0) {
    try {
      await client.cancelLaunch(pid)
    } catch {
      void 0
    }
  }
}

function handleLaunchButtonClick(): void {
  if (launchingCancelable.value) {
    void cancelLaunching()
    return
  }
  void handleLaunch()
}

async function raceLaunch<T>(promise: Promise<T>, ms: number): Promise<{ early: true; result: T } | { early: false }> {
  return Promise.race([
    promise.then((result) => ({ early: true as const, result })),
    wait(ms).then(() => ({ early: false as const })),
  ])
}

async function waitForGameWindow(
  run: number,
  pid: number | undefined,
  edition: 'java' | 'bedrock',
  steps: LaunchStep[],
): Promise<boolean> {
  launchPid.value = pid && pid > 0 ? pid : undefined
  const stageAt = setLaunchStage(steps, 'window')
  if (!pid || pid <= 0) {
    await holdLaunchStage(stageAt)
    return run === launchRun
  }
  const compatBedrock = edition === 'bedrock' && bedrockCompatLayer.value
  const deadline = performance.now() + (compatBedrock ? 180_000 : 90_000)
  const steadyPollMs = edition === 'bedrock' ? 320 : 180
  let pollCount = 0
  while (performance.now() < deadline) {
    if (run !== launchRun) return false
    try {
      const status = await client.launchWindowStatus(pid, edition)
      if (run !== launchRun) return false
      if (status.visible) {
        return run === launchRun
      }
      if (status.exited) {
        await failLaunch('游戏启动后意外退出')
        return false
      }
    } catch {
      if (run !== launchRun) return false
    }
    pollCount += 1
    await wait(pollCount <= 6 ? 120 : steadyPollMs)
  }
  if (run !== launchRun) return false
  await failLaunch('等待游戏窗口超时')
  return false
}

async function runJavaLaunch(run: number): Promise<boolean> {
  const verifyFiles = client.config.value.verifyBeforeLaunch
  const steps = launchStepsFor('java', verifyFiles)
  let stageAt = setLaunchStage(steps, 'version')
  const preparedPromise = client.prepareLaunch('java')
  await holdLaunchStage(stageAt)
  if (run !== launchRun) return false
  stageAt = setLaunchStage(steps, 'metadata')
  await holdLaunchStage(stageAt)
  if (run !== launchRun) return false
  stageAt = setLaunchStage(steps, 'java')
  const prepared = await preparedPromise
  if (run !== launchRun) return false
  if (!prepared.ok) {
    await holdLaunchStage(stageAt)
    await failLaunch(prepared.message)
    return false
  }
  await holdLaunchStage(stageAt)
  if (run !== launchRun) return false
  const offlineName = client.accountGroup.value === 'offline' ? client.config.value.offlineUsername : undefined
  stageAt = setLaunchStage(steps, 'prepare')
  const launchPromise = client.launchJava(offlineName)
  void launchPromise.then((result) => {
    if (run !== launchRun && result.ok && result.pid) {
      void client.cancelLaunch(result.pid).catch(() => undefined)
    }
  })
  if (verifyFiles) {
    const startedAt = performance.now()
    const settled = await raceLaunch(launchPromise, LAUNCH_VERIFY_WAIT_MS)
    if (run !== launchRun) return false
    if (settled.early) {
      await holdLaunchStage(stageAt, LAUNCH_VERIFY_MIN_MS)
      if (run !== launchRun) return false
      if (!settled.result.ok) {
        await failLaunch(settled.result.message)
        return false
      }
      stageAt = setLaunchStage(steps, 'spawn')
      await holdLaunchStage(stageAt)
      if (run !== launchRun) return false
      if (!(await waitForGameWindow(run, settled.result.pid, 'java', steps))) return false
      await succeedLaunch()
      return !client.offlineLaunchReminder.value
    }
    if (performance.now() - startedAt >= LAUNCH_VERIFY_WAIT_MS) {
      stageAt = setLaunchStage(steps, 'spawn')
    }
    const launched = await launchPromise
    if (run !== launchRun) return false
    if (!launched.ok) {
      await holdLaunchStage(stageAt)
      await failLaunch(launched.message)
      return false
    }
    await holdLaunchStage(stageAt)
    if (run !== launchRun) return false
    if (!(await waitForGameWindow(run, launched.pid, 'java', steps))) return false
    await succeedLaunch()
    return !client.offlineLaunchReminder.value
  }
  const early = await raceLaunch(launchPromise, LAUNCH_PREPARE_MS)
  if (run !== launchRun) return false
  if (early.early) {
    await holdLaunchStage(stageAt, LAUNCH_PREPARE_MS)
    if (run !== launchRun) return false
    if (!early.result.ok) {
      await failLaunch(early.result.message)
      return false
    }
    stageAt = setLaunchStage(steps, 'spawn')
    await holdLaunchStage(stageAt)
    if (run !== launchRun) return false
    if (!(await waitForGameWindow(run, early.result.pid, 'java', steps))) return false
    await succeedLaunch()
    return !client.offlineLaunchReminder.value
  }
  stageAt = setLaunchStage(steps, 'spawn')
  const launched = await launchPromise
  if (run !== launchRun) return false
  if (!launched.ok) {
    await holdLaunchStage(stageAt)
    await failLaunch(launched.message)
    return false
  }
  await holdLaunchStage(stageAt)
  if (run !== launchRun) return false
  if (!(await waitForGameWindow(run, launched.pid, 'java', steps))) return false
  await succeedLaunch()
  return !client.offlineLaunchReminder.value
}

async function failBedrockLaunch(
  run: number,
  result: { ok: boolean; message: string; code?: string },
  stageAt: number,
): Promise<boolean> {
  if (run !== launchRun) return false
  if (result.code === 'COMPATIBILITY_LAYER_REQUIRED' || result.code === 'COMPATIBILITY_SETUP_REQUIRED') {
    await client.refreshBedrockCompatibility()
    compatDialogOpen.value = true
  } else if (result.code === 'MICROSOFT_ACCOUNT_REQUIRED') {
    client.openMicrosoftAccountPanel()
  }
  await holdLaunchStage(stageAt)
  await failLaunch(result.message)
  return false
}

async function runBedrockLaunch(run: number): Promise<boolean> {
  const steps = launchStepsFor('bedrock', false)
  let stageAt = setLaunchStage(steps, 'account')
  await holdLaunchStage(stageAt, 120)
  if (run !== launchRun) return false
  if (!client.accounts.value.microsoft.linked) {
    client.openMicrosoftAccountPanel()
    await failLaunch('请先登录微软账号后再启动基岩版')
    return false
  }
  stageAt = setLaunchStage(steps, 'spawn')
  const launchPromise = client.launchBedrock()
  void launchPromise.then((result) => {
    if (run !== launchRun && result.ok && result.pid) {
      void client.cancelLaunch(result.pid).catch(() => undefined)
    }
  })
  const early = await raceLaunch(launchPromise, LAUNCH_PREPARE_MS)
  if (run !== launchRun) return false
  if (early.early) {
    if (!early.result.ok) {
      return failBedrockLaunch(run, early.result, stageAt)
    }
    await holdLaunchStage(stageAt, 120)
    if (run !== launchRun) return false
    // Bedrock is GPU/memory sensitive: get the WebView2 launcher out of the
    // foreground as soon as the game process starts.
    void minimizeAfterLaunch(true)
    stageAt = setLaunchStage(steps, 'spawn')
    if (!(await waitForGameWindow(run, early.result.pid, 'bedrock', steps))) return false
    await succeedLaunch()
    return true
  }
  const launched = await launchPromise
  if (run !== launchRun) return false
  if (!launched.ok) {
    return failBedrockLaunch(run, launched, stageAt)
  }
  await holdLaunchStage(stageAt, 120)
  if (run !== launchRun) return false
  void minimizeAfterLaunch(true)
  if (!(await waitForGameWindow(run, launched.pid, 'bedrock', steps))) return false
  await succeedLaunch()
  return true
}

function closeCompatDialog(): void {
  compatDialogOpen.value = false
  void client.refreshBedrockCompatibility()
}

async function handleLaunch(): Promise<void> {
  pickerOpen.value = false
  specialMenuOpen.value = false
  if (bedrockNeedsUpdate.value) {
    await retryAutoUpdate()
    return
  }
  if (bedrockNeedsCompat.value) {
    compatDialogOpen.value = true
    return
  }
  if (bedrockNeedsCompatSetup.value) {
    // The compatibility layer's setup window may have been completed since
    // the last refresh; check again before sending the user back to it.
    await client.refreshBedrockCompatibility()
    const fresh = compatibility.value
    if (fresh && !fresh.native && fresh.compatible && fresh.ready && fresh.prepared === false) {
      compatDialogOpen.value = true
      return
    }
  }
  if (bedrockLoginRequired.value) {
    client.openMicrosoftAccountPanel()
    return
  }
  if (launchDisabled.value || launching.value) {
    return
  }
  const target = edition.value
  const run = ++launchRun
  launchPid.value = undefined
  launchEdition.value = target
  launching.value = true
  launchSucceeded.value = false
  launchFailed.value = false
  launchStep.value = null
  launchPercent.value = 0
  noticeVisible.value = false
  noticeText.value = ''
  let minimizePending = false
  try {
    minimizePending = target === 'bedrock' ? await runBedrockLaunch(run) : await runJavaLaunch(run)
  } catch (cause) {
    if (run === launchRun) {
      await failLaunch(cause instanceof Error ? cause.message : String(cause))
    }
  } finally {
    if (run === launchRun) {
      launchPid.value = undefined
      launching.value = false
      launchSucceeded.value = false
      launchFailed.value = false
      launchStep.value = null
      launchPercent.value = 0
      if (minimizePending) {
        window.clearTimeout(minimizeTimer)
        minimizeTimer = window.setTimeout(() => {
          minimizeTimer = undefined
          if (run === launchRun) {
            void minimizeAfterLaunch()
          }
        }, 140)
      }
    }
  }
}

onMounted(() => {
  document.addEventListener('pointerdown', closeSpecialMenuOnOutside, true)
})

onBeforeUnmount(() => {
  document.removeEventListener('pointerdown', closeSpecialMenuOnOutside, true)
  launchRun += 1
  window.clearTimeout(launchToastTimer)
  window.cancelAnimationFrame(launchToastFrame)
  window.clearTimeout(minimizeTimer)
  window.clearTimeout(removeArmTimer)
})

watch(removeArmed, (armed) => {
  window.clearTimeout(removeArmTimer)
  if (!armed) {
    return
  }
  removeArmTimer = window.setTimeout(() => {
    removeArmed.value = false
  }, 3000)
})

async function handleCompatibilityInstalled(result: BedrockCompatibility): Promise<void> {
  compatDialogOpen.value = false
  noticeVisible.value = true
  noticeText.value = `${result.runtime.name} 已就绪`
  try {
    await client.refreshBedrockCompatibility()
    await client.refreshVersions('bedrock')
  } catch {
    showNotice(result.runtime.displayName + ' 已就绪')
  }
}

function goDownload(): void {
  pickerOpen.value = false
  client.downloadRequestedTab.value = edition.value
  client.navigate('download')
}

function managerKey(entry: { edition: Edition; id: string }): string {
  return `${entry.edition}:${entry.id}`
}

function editionNameOf(value: Edition): string {
  return value === 'java' ? 'Java 版' : '基岩版'
}

function isCompatEntry(entry: { edition: Edition; type: string; runtimeManaged?: boolean }): boolean {
  return entry.edition === 'bedrock' && (entry.type === 'compat' || entry.runtimeManaged === true)
}

function versionOptionLabel(entry: { id: string; type: string; runtimeManaged?: boolean }): string {
  if (entry.type === 'compat' || entry.runtimeManaged === true) {
    return compatibility.value?.installedVersion || entry.id
  }
  return entry.id
}

function versionOptionTypeLabel(entry: { type: string; runtimeManaged?: boolean }): string {
  const type = entry.type || ''
  if (type === 'compat' || entry.runtimeManaged === true) {
    return '基岩版'
  }
  if (type === 'snapshot_april_fools' || type === 'april_fools' || type.includes('april')) {
    return '愚人节版'
  }
  if (type === 'snapshot') {
    return '快照版'
  }
  if (type === 'old_beta' || type === 'old_alpha' || type === 'legacy' || type.includes('legacy')) {
    return '远古版'
  }
  if (type === 'release') {
    return '正式版'
  }
  if (type === 'preview' || type === 'beta') {
    return '预览版'
  }
  return '正式版'
}

function managerVersionLabel(entry: ManagedVersion): string {
  if (isCompatEntry(entry)) {
    return versionOptionLabel(entry)
  }
  return entry.customName?.trim() || entry.id
}

function managerEntrySubtitle(entry: ManagedVersion): string {
  const edition = editionNameOf(entry.edition)
  const loader = entry.loader && entry.loader !== 'vanilla' ? loaderNames[entry.loader] ?? entry.loader : ''
  return loader ? `${edition}，${loader}` : edition
}

function isCurrentManagerVersion(entry: ManagedVersion): boolean {
  if (entry.edition !== client.config.value.edition) return false
  const currentId =
    entry.edition === 'java' ? client.config.value.selectedJavaVersion : client.config.value.selectedBedrockVersion
  return currentId === entry.id
}

async function loadManagerHash(entry: ManagedVersion): Promise<void> {
  const requestId = ++managerHashRequest
  hashInfo.value = null
  hashError.value = ''
  if (isCompatEntry(entry)) {
    settingsLoading.value = false
    return
  }
  settingsLoading.value = true
  try {
    const result = await client.getVersionHash(entry.edition, entry.id)
    if (managerHashRequest !== requestId) return
    hashInfo.value = result
  } catch (cause) {
    if (managerHashRequest !== requestId) return
    hashError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    if (managerHashRequest === requestId) {
      settingsLoading.value = false
    }
  }
}

async function toggleVersionSettings(): Promise<void> {
  if (settingsOpen.value) {
    settingsOpen.value = false
    specialMenuOpen.value = false
    return
  }
  pickerOpen.value = false
  noticeVisible.value = false
  settingsOpen.value = true
  managerMode.value = 'versions'
  removeArmed.value = false
  reinstallArmed.value = false
  importDialogOpen.value = false
  managerNotice.value = ''
  managerError.value = ''
  managerBusy.value = false
  hashInfo.value = null
  hashError.value = ''
  const currentKey = selected.value ? managerKey({ edition: edition.value, id: selected.value }) : ''
  const initial =
    managerVisibleEntries.value.find((entry) => managerKey(entry) === currentKey) ?? managerVisibleEntries.value[0] ?? null
  managerSelectedKey.value = initial ? managerKey(initial) : ''
  if (initial) {
    void loadManagerHash(initial)
  }
  if (edition.value === 'bedrock') {
    void client.refreshBedrockCompatibility().catch(() => undefined)
  }
  await Promise.allSettled([client.refreshVersions('java'), client.refreshVersions('bedrock')])
  if (!settingsOpen.value) return
  if (!managerSelected.value) {
    const first = managerVisibleEntries.value[0] ?? null
    if (first) {
      managerSelectedKey.value = managerKey(first)
      void loadManagerHash(first)
    }
  }
}

function selectManagerVersion(entry: ManagedVersion): void {
  if (managerBusy.value || removing.value || managerKey(entry) === managerSelectedKey.value) {
    return
  }
  managerSelectedKey.value = managerKey(entry)
  removeArmed.value = false
  reinstallArmed.value = false
  managerNotice.value = ''
  managerError.value = ''
  void loadManagerHash(entry)
}

function firstManagerEntryForMode(): ManagedVersion | null {
  if (managerMode.value === 'modpacks') {
    return managerModpackEntries.value[0] ?? null
  }
  return managerVisibleEntries.value[0] ?? null
}

function selectFirstManagerEntry(): void {
  const first = firstManagerEntryForMode()
  if (first) {
    managerSelectedKey.value = managerKey(first)
    void loadManagerHash(first)
  } else {
    managerSelectedKey.value = ''
  }
}

function switchManagerMode(mode: 'versions' | 'modpacks'): void {
  if (managerBusy.value || removing.value) return
  managerMode.value = mode
  reinstallArmed.value = false
  managerNotice.value = ''
  managerError.value = ''
  const current = managerSelected.value
  if (mode === 'versions') {
    if (!current) selectFirstManagerEntry()
    return
  }
  if (current && managerIsModpack(current)) {
    modpackEdition.value = current.edition
    return
  }
  const first = managerModpackEntries.value[0] ?? null
  if (first) {
    managerSelectedKey.value = managerKey(first)
    void loadManagerHash(first)
  } else {
    managerSelectedKey.value = ''
  }
}

function switchModpackEdition(next: Edition): void {
  if (managerBusy.value || removing.value) return
  modpackEdition.value = next
  reinstallArmed.value = false
  const first = managerModpackEntries.value[0] ?? null
  if (first) {
    managerSelectedKey.value = managerKey(first)
    void loadManagerHash(first)
  } else {
    managerSelectedKey.value = ''
  }
}

function openImportDialog(kind: 'game' | 'modpack' = 'game'): void {
  importDialogOpen.value = true
  importPath.value = ''
  importName.value = ''
  importError.value = ''
  importNotice.value = ''
  managerMode.value = kind === 'modpack' ? 'modpacks' : managerMode.value
  importNotice.value = kind === 'modpack' ? '选择 .zip / .mrpack 整合包，或已下载的游戏版本文件夹' : ''
}

function closeImportDialog(): void {
  if (importBusy.value) return
  importDialogOpen.value = false
  importError.value = ''
}

function stemOfPath(path: string): string {
  const leaf = path.replace(/[\\/]+$/, '').split(/[\\/]/).pop() || ''
  return leaf.replace(/\.(zip|mrpack|aclpack)$/i, '')
}

function useImportSelection(path: string): void {
  importPath.value = path
  importName.value = stemOfPath(path)
  importError.value = ''
}

async function chooseImportFolder(): Promise<void> {
  importError.value = ''
  try {
    const picked = await client.pickDirectory('选择要导入的游戏文件夹')
    if (picked) useImportSelection(picked)
  } catch (cause) {
    importError.value = cause instanceof Error ? cause.message : '无法打开文件夹选择器'
  }
}

async function chooseImportArchive(): Promise<void> {
  importError.value = ''
  try {
    const picked = await client.pickFiles({ title: '选择整合包文件', extensions: ['zip', 'mrpack', 'aclpack'], multiple: false })
    if (picked.length > 0) useImportSelection(picked[0])
  } catch (cause) {
    importError.value = cause instanceof Error ? cause.message : '无法打开文件选择器'
  }
}

async function submitImport(): Promise<void> {
  if (importBusy.value) return
  const path = importPath.value.trim()
  if (!path) {
    importError.value = '请先选择游戏文件夹或整合包文件'
    return
  }
  importBusy.value = true
  importError.value = ''
  importNotice.value = '正在识别并导入，整合包下载模组时请稍候…'
  try {
    const result = await client.importGame(path, importName.value.trim() || undefined)
    importDialogOpen.value = false
    managerNotice.value = result.warnings?.length ? `${result.message}（${result.warnings[0]}）` : result.message
    managerError.value = ''
    await Promise.allSettled([client.refreshVersions('java'), client.refreshVersions('bedrock')])
    if (result.kind === 'modpack') {
      managerMode.value = 'modpacks'
      modpackEdition.value = result.edition
    } else {
      managerMode.value = 'versions'
    }
    const importedKey = `${result.edition}:${result.id}`
    const imported = managerVisibleEntries.value.find((entry) => managerKey(entry) === importedKey)
    if (imported) {
      managerSelectedKey.value = managerKey(imported)
      syncManagerMeta(imported)
      void loadManagerHash(imported)
    } else {
      selectFirstManagerEntry()
    }
  } catch (cause) {
    importError.value = cause instanceof Error ? cause.message : '导入失败'
    importNotice.value = ''
  } finally {
    importBusy.value = false
  }
}

async function toggleManagerSpecial(key: 'showAprilFools' | 'showLegacyVersions'): Promise<void> {
  const next = !client.config.value[key]
  client.config.value = { ...client.config.value, [key]: next }
  try {
    await client.updateConfig({ [key]: next })
    if (!managerSelected.value) {
      const first = managerVisibleEntries.value[0] ?? null
      if (first) {
        managerSelectedKey.value = managerKey(first)
        void loadManagerHash(first)
      } else {
        managerSelectedKey.value = ''
      }
    }
  } catch (cause) {
    client.config.value = { ...client.config.value, [key]: !next }
    managerError.value = cause instanceof Error ? cause.message : String(cause)
  }
}

function closeSpecialMenuOnOutside(event: PointerEvent): void {
  const target = event.target instanceof Element ? event.target : null
  const path = typeof event.composedPath === 'function' ? event.composedPath() : []
  const insideSpecial =
    Boolean(target?.closest('.vm-special')) ||
    path.some((node) => node instanceof Element && node.classList.contains('vm-special'))
  if (pickerOpen.value && !target?.closest('.version-picker')) {
    pickerOpen.value = false
  }
  if (specialMenuOpen.value && !insideSpecial) {
    const menu = document.querySelector<HTMLElement>('.vm-special__menu')
    const rect = menu?.getBoundingClientRect()
    const insideRect =
      Boolean(rect) &&
      event.clientX >= rect!.left &&
      event.clientX <= rect!.right &&
      event.clientY >= rect!.top &&
      event.clientY <= rect!.bottom
    if (!insideRect) {
      specialMenuOpen.value = false
    }
  }
}

async function applyManagerVersion(): Promise<void> {
  const entry = managerSelected.value
  if (!entry || managerBusy.value || removing.value) {
    return
  }
  managerBusy.value = true
  managerNotice.value = ''
  managerError.value = ''
  try {
    await client.setEdition(entry.edition)
    await client.selectVersion(entry.edition, entry.id)
    managerNotice.value = '已设为当前版本'
  } catch (cause) {
    managerError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    managerBusy.value = false
  }
}

function managerSubdirectory(kind: 'version' | 'saves' | 'mods' | 'screenshots'): string {
  const entry = managerSelected.value
  const base = managerVersionDir.value || managerHomeDir.value
  if (!entry || !base || kind === 'version') {
    return base
  }
  if (entry.edition === 'java' && !client.config.value.versionIsolation) {
    return managerHomeDir.value
  }
  return joinFsPath(base, kind)
}

async function openManagerSubdirectory(kind: 'version' | 'saves' | 'mods' | 'screenshots'): Promise<void> {
  const target = managerSubdirectory(kind)
  if (!target || managerBusy.value) {
    return
  }
  managerBusy.value = true
  managerNotice.value = ''
  managerError.value = ''
  try {
    const result = await client.openManagedDirectory(target)
    if (!result.ok) {
      managerError.value = result.message || '无法打开目录'
    }
  } catch (cause) {
    managerError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    managerBusy.value = false
  }
}

async function repairManagerVersion(mode: 'missing' | 'full' = 'missing'): Promise<void> {
  const entry = managerSelected.value
  if (!entry || repairing.value || removing.value || isCompatEntry(entry)) {
    return
  }
  repairing.value = true
  managerNotice.value = ''
  managerError.value = ''
  if (mode === 'full') {
    managerNotice.value = `正在重新下载并覆盖安装 ${editionNameOf(entry.edition)} ${entry.id}，请勿关闭启动器…`
  }
  try {
    const result = await client.repairVersion(entry.edition, entry.id, mode)
    if (result.healthy) {
      if (mode === 'full') {
        managerNotice.value = '已覆盖重装完成，游戏文件已恢复完整'
      } else {
        managerNotice.value = result.repaired ? `已校验并补全 ${result.repairedFiles} 个文件` : '文件完整，无需补全'
      }
    } else {
      managerError.value = result.issues?.[0]
        ? `${result.issues[0].kind === 'missing' ? '缺少文件' : '文件损坏'}：${result.issues[0].path}`
        : '补全失败'
    }
    void loadManagerHash(entry)
  } catch (cause) {
    managerError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    repairing.value = false
  }
}

async function reinstallManagerVersion(): Promise<void> {
  const entry = managerSelected.value
  if (!entry || entry.edition !== 'bedrock' || repairing.value || removing.value || isCompatEntry(entry)) {
    return
  }
  if (!reinstallArmed.value) {
    reinstallArmed.value = true
    managerNotice.value = '再次点击“覆盖重装”将重新下载并覆盖当前基岩版文件（存档保留）'
    managerError.value = ''
    return
  }
  reinstallArmed.value = false
  await repairManagerVersion('full')
}

async function openManagerDirectory(): Promise<void> {
  if (!managerVersionDir.value || managerBusy.value) {
    return
  }
  managerBusy.value = true
  managerNotice.value = ''
  managerError.value = ''
  try {
    const result = await client.openManagedDirectory(managerVersionDir.value)
    if (!result.ok) {
      managerError.value = result.message || '无法打开版本目录'
    }
  } catch (cause) {
    managerError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    managerBusy.value = false
  }
}

function goDownloadFromManager(): void {
  settingsOpen.value = false
  pickerOpen.value = false
  client.downloadRequestedTab.value = edition.value
  client.navigate('download')
}

async function removeSelectedVersion(): Promise<void> {
  const entry = managerSelected.value
  if (!entry || removing.value) {
    return
  }
  if (!removeArmed.value) {
    removeArmed.value = true
    return
  }
  const label = `${editionNameOf(entry.edition)} ${entry.id}`
  removing.value = true
  managerNotice.value = ''
  managerError.value = ''
  try {
    await client.removeVersion(entry.edition, entry.id)
    removeArmed.value = false
    const next =
      managerVisibleEntries.value.find((item) => item.edition === entry.edition) ?? managerVisibleEntries.value[0] ?? null
    if (next) {
      managerSelectedKey.value = managerKey(next)
      managerNotice.value = `已卸载 ${label}`
      void loadManagerHash(next)
    } else {
      managerSelectedKey.value = ''
      settingsOpen.value = false
      showNotice(`已卸载 ${label}`)
    }
  } catch (cause) {
    removeArmed.value = false
    managerError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    removing.value = false
  }
}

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

watch(edition, () => {
  pickerOpen.value = false
  noticeVisible.value = false
})

watch(
  () => client.ready.value,
  async (isReady) => {
    if (!isReady) {
      return
    }
    try {
      await client.refreshVersions(edition.value)
    } catch {
      showNotice('版本列表读取失败')
    }
  },
  { immediate: true },
)
</script>

<template>
  <section class="launch-panel" aria-label="启动游戏">
    <div class="launch-panel__head">
      <h2 class="launch-panel__title">启动游戏</h2>
      <span class="launch-panel__state" :class="{ 'is-ready': selected }">
        {{ selectedLabel || (versionList.length === 0 ? '尚未安装版本' : '未选择版本') }}
      </span>
    </div>

    <div class="launch-logo-stage">
      <Transition name="logo-swap">
        <img
          :key="edition"
          class="edition-logo"
          :class="`edition-logo--${edition}`"
          :src="editionLogo"
          :alt="`${editionLabel}应用图标`"
          draggable="false"
        />
      </Transition>
    </div>

    <div class="edition-tabs" role="group" aria-label="选择启动版本">
      <span class="edition-tabs__thumb" :class="`is-${edition}`" aria-hidden="true" />
      <button
        class="edition-tab"
        :class="{ 'is-active': edition === 'java' }"
        type="button"
        :disabled="launching"
        :aria-pressed="edition === 'java'"
        @click="switchEdition('java')"
      >
        Java 启动
      </button>
      <button
        class="edition-tab"
        :class="{ 'is-active': edition === 'bedrock' }"
        type="button"
        :disabled="launching"
        :aria-pressed="edition === 'bedrock'"
        @click="switchEdition('bedrock')"
      >
        基岩启动
      </button>
    </div>

    <div class="version-picker" @keydown.esc="pickerOpen = false">
      <button
        class="version-trigger"
        type="button"
        :disabled="launching"
        aria-haspopup="listbox"
        :aria-expanded="pickerOpen"
        @click="togglePicker"
      >
        <AclIcon name="box_24_regular" :size="15" />
        <span class="version-trigger__label">{{ selectedLabel || (versionList.length === 0 ? '尚未安装版本' : `选择 ${editionLabel} 版本`) }}</span>
        <AclIcon class="version-trigger__chevron" name="chevron_down_20_regular" :size="13" />
      </button>

      <Transition name="picker">
        <div v-if="pickerOpen" class="version-menu">
          <div class="version-menu__head">
            <span>已安装的 {{ editionLabel }} 版本</span>
            <button type="button" class="version-menu__refresh" :disabled="refreshing" aria-label="刷新版本" @click="refreshEdition">
              <AclIcon name="arrow_clockwise_20_regular" :size="13" />
            </button>
          </div>
          <ul v-if="versionList.length > 0" class="version-list" role="listbox" :aria-label="`${editionLabel}版本列表`">
            <li v-for="item in versionList" :key="item.id">
              <button
                class="version-option"
                :class="{ 'is-selected': item.id === selected }"
                type="button"
                role="option"
                :aria-selected="item.id === selected"
                @click="chooseVersion(item.id)"
              >
                <span class="version-option__id">{{ versionOptionLabel(item) }}</span>
                <span class="version-option__type">{{ versionOptionTypeLabel(item) }}</span>
                <AclIcon v-if="item.id === selected" name="checkmark_16_regular" :size="13" />
              </button>
            </li>
          </ul>
          <div v-else class="version-empty">
            <p>暂无已安装的 {{ editionLabel }} 版本</p>
            <button type="button" @click="goDownload">去下载页选择版本</button>
          </div>
        </div>
      </Transition>
    </div>

    <button
      class="launch-button"
      :class="{
        'is-busy': launching && !launchSucceeded && !launchFailed,
        'is-success': launchSucceeded,
        'is-failed': launchFailed,
      }"
      type="button"
      :disabled="launchButtonDisabled"
      :aria-busy="launching"
      :aria-label="launchingCancelable ? '取消启动' : launching ? launchLabel : `启动${editionLabel}游戏`"
      @click="handleLaunchButtonClick"
    >
      <span v-if="launching && !launchSucceeded && !launchFailed" class="launch-spinner" aria-hidden="true" />
      <AclIcon v-else-if="launchSucceeded" name="checkmark_16_regular" :size="17" />
      <AclIcon v-else-if="launchFailed" name="dismiss_16_regular" :size="17" />
      <AclIcon v-else name="play_24_regular" :size="17" />
      <span>{{ launchLabel }}</span>
      <span v-if="launching" class="launch-button__bar" aria-hidden="true">
        <i :style="{ transform: `scaleX(${Math.max(0.04, Math.min(1, launchPercentShown / 100))})` }" />
      </span>
      <span v-if="launchingCancelable" class="launch-button__cancel" aria-hidden="true">
        <span class="launch-button__cancel-label">
          <AclIcon name="dismiss_16_regular" :size="13" />
          <span>取消启动</span>
        </span>
      </span>
    </button>
    <p v-if="hintText" class="launch-panel__hint">{{ hintText }}</p>
    <div
      v-if="edition === 'bedrock' && bedrockCompatLayer && client.bedrockAutoUpdateNotice.value && (client.bedrockAutoUpdateStatus.value === 'updated' || client.bedrockAutoUpdateStatus.value === 'failed')"
      class="compat-update-banner"
      :class="{ 'is-error': client.bedrockAutoUpdateStatus.value === 'failed' }"
      role="status"
    >
      <AclIcon name="info_16_regular" :size="14" />
      <span>{{ client.bedrockAutoUpdateNotice.value }}</span>
      <button v-if="client.bedrockAutoUpdateStatus.value === 'failed'" type="button" @click="retryAutoUpdate">
        重试
      </button>
    </div>

    <div class="launch-panel__actions">
      <button class="text-action" type="button" @click="goDownload">
        <AclIcon name="arrow_download_24_regular" :size="14" />
        <span>下载版本</span>
      </button>
      <button class="text-action" type="button" @click="toggleVersionSettings">
        <AclIcon name="box_24_regular" :size="14" />
        <span>版本管理</span>
      </button>
    </div>

    <AclDialog
      :open="settingsOpen"
      title="版本管理"
      :subtitle="managerSelected ? `${managerEditionLabel} ${managerVersionLabel(managerSelected)}` : ''"
      width="1000px"
      @close="settingsOpen = false"
    >
      <div class="vm-mode-tabs" role="tablist" aria-label="版本管理分类">
        <button
          class="vm-mode-tab"
          :class="{ 'is-active': managerMode === 'versions' }"
          type="button"
          role="tab"
          data-manager-mode="versions"
          :aria-selected="managerMode === 'versions'"
          @click="switchManagerMode('versions')"
        >
          <AclIcon name="apps_24_regular" :size="14" />
          <span>游戏版本</span>
          <small>{{ managerVisibleEntries.length }}</small>
        </button>
        <button
          class="vm-mode-tab"
          :class="{ 'is-active': managerMode === 'modpacks' }"
          type="button"
          role="tab"
          data-manager-mode="modpacks"
          :aria-selected="managerMode === 'modpacks'"
          @click="switchManagerMode('modpacks')"
        >
          <AclIcon name="box_24_regular" :size="14" />
          <span>整合包</span>
          <small>{{ managerModpackCount }}</small>
        </button>
      </div>
      <div class="version-manager">
        <aside class="vm-sidebar" aria-label="已安装版本列表">
          <template v-if="managerMode === 'versions'">
            <div class="vm-sidebar__head">
              <span>已安装版本</span>
              <span class="vm-sidebar__count">{{ managerVisibleEntries.length }}</span>
            </div>
          <div class="vm-special">
            <button
              class="vm-special__button"
              type="button"
              data-manager-special
              :aria-expanded="specialMenuOpen"
              @click="specialMenuOpen = !specialMenuOpen"
            >
              <AclIcon name="filter_20_regular" :size="12" />
              <span class="vm-special__label">显示特殊版本</span>
              <AclIcon name="chevron_down_20_regular"
              :class="['vm-special__chevron', { 'is-open': specialMenuOpen }]" :size="11" />
            </button>
            <Transition name="vm-special-menu">
              <div v-if="specialMenuOpen" class="vm-special__menu" role="group" aria-label="特殊版本显示设置" @pointerdown.stop @click.stop>
                <button
                  class="vm-special__toggle"
                  type="button"
                  role="switch"
                  data-manager-toggle="showAprilFools"
                  :aria-checked="client.config.value.showAprilFools"
                  :class="{ 'is-on': client.config.value.showAprilFools }"
                  @click="toggleManagerSpecial('showAprilFools')"
                >
                  <span class="vm-special__track"><span /></span>
                  <span>显示愚人节版</span>
                </button>
                <button
                  class="vm-special__toggle"
                  type="button"
                  role="switch"
                  data-manager-toggle="showLegacyVersions"
                  :aria-checked="client.config.value.showLegacyVersions"
                  :class="{ 'is-on': client.config.value.showLegacyVersions }"
                  @click="toggleManagerSpecial('showLegacyVersions')"
                >
                  <span class="vm-special__track"><span /></span>
                  <span>显示远古版</span>
                </button>
              </div>
            </Transition>
          </div>
            <button class="vm-import-button" type="button" data-manager-import="game" @click="openImportDialog('game')">
              <AclIcon name="folder_24_regular" :size="14" />
              <span>导入游戏</span>
            </button>
          <div v-if="managerSections.length > 0" class="vm-list">
            <section v-for="group in managerSections" :key="group.id" class="vm-group">
              <header class="vm-group__head">
                <strong>{{ group.label }}</strong>
                <span v-if="group.hint">{{ group.hint }}</span>
              </header>
              <ul class="vm-group__list">
                <li v-for="entry in group.entries" :key="managerKey(entry)">
                  <button
                    class="vm-item"
                    :class="{ 'is-selected': managerKey(entry) === managerSelectedKey }"
                    type="button"
                    @click="selectManagerVersion(entry)"
                  >
                    <span class="vm-item__icon-wrap">
                      <AclIcon v-if="entry.icon" :name="entry.icon" :size="19" />
                      <img
                        v-else
                        class="vm-item__icon"
                        :src="entry.edition === 'java' ? '/logos/java-edition-app.png' : '/logos/bedrock-edition-app.png'"
                        alt=""
                        draggable="false"
                      />
                    </span>
                    <span class="vm-item__copy">
                      <strong>{{ managerVersionLabel(entry) }}</strong>
                      <small>{{ managerEntrySubtitle(entry) }}</small>
                    </span>
                    <span v-if="isCurrentManagerVersion(entry)" class="vm-item__badge">当前</span>
                  </button>
                </li>
              </ul>
            </section>
          </div>
            <div v-else class="vm-empty">
              <p>暂无已安装版本</p>
              <div class="vm-empty__actions">
                <button type="button" @click="goDownloadFromManager">前往下载</button>
                <button type="button" class="vm-empty__import" data-manager-import="empty" @click="openImportDialog('game')">导入游戏</button>
              </div>
            </div>
          </template>
          <template v-else>
            <div class="vm-sidebar__head">
              <span>整合包版本</span>
              <span class="vm-sidebar__count">{{ managerModpackCount }}</span>
            </div>
            <div class="vm-subtabs" role="tablist" aria-label="整合包版本类型">
              <button
                type="button"
                role="tab"
                :aria-selected="modpackEdition === 'java'"
                :class="{ 'is-active': modpackEdition === 'java' }"
                @click="switchModpackEdition('java')"
              >
                Java 版 <small>{{ managerModpackCounts.java }}</small>
              </button>
              <button
                type="button"
                role="tab"
                :aria-selected="modpackEdition === 'bedrock'"
                :class="{ 'is-active': modpackEdition === 'bedrock' }"
                @click="switchModpackEdition('bedrock')"
              >
                基岩版 <small>{{ managerModpackCounts.bedrock }}</small>
              </button>
            </div>
            <div v-if="managerModpackEntries.length > 0" class="vm-list">
              <section class="vm-group">
                <ul class="vm-group__list">
                  <li v-for="entry in managerModpackEntries" :key="managerKey(entry)">
                    <button
                      class="vm-item"
                      :class="{ 'is-selected': managerKey(entry) === managerSelectedKey }"
                      type="button"
                      @click="selectManagerVersion(entry)"
                    >
                      <span class="vm-item__icon-wrap">
                        <AclIcon v-if="entry.icon" :name="entry.icon" :size="19" />
                        <img
                          v-else
                          class="vm-item__icon"
                          :src="entry.edition === 'java' ? '/logos/java-edition-app.png' : '/logos/bedrock-edition-app.png'"
                          alt=""
                          draggable="false"
                        />
                      </span>
                      <span class="vm-item__copy">
                        <strong>{{ managerVersionLabel(entry) }}</strong>
                        <small>{{ managerEntrySubtitle(entry) }}</small>
                      </span>
                      <span v-if="isCurrentManagerVersion(entry)" class="vm-item__badge">当前</span>
                    </button>
                  </li>
                </ul>
              </section>
            </div>
            <div v-else class="vm-empty">
              <p>还没有{{ modpackEdition === 'java' ? ' Java 版' : '基岩版' }}整合包</p>
              <div class="vm-empty__actions">
                <button type="button" @click="goDownloadFromManager">前往下载</button>
                <button type="button" class="vm-empty__import" data-manager-import="modpack" @click="openImportDialog('modpack')">导入整合包</button>
              </div>
            </div>
          </template>
        </aside>

        <div v-if="managerSelected" class="version-settings">
          <section class="vs-col">
            <h3 class="vs-col__title">版本</h3>
            <dl class="vs-list">
              <div class="vs-row">
                <dt>版本名称</dt>
                <dd>{{ managerVersionLabel(managerSelected) }}</dd>
              </div>
              <div class="vs-row">
                <dt>游戏类型</dt>
                <dd>{{ managerEditionLabel }}</dd>
              </div>
              <div v-if="managerSelected.edition === 'java'" class="vs-row">
                <dt>加载器</dt>
                <dd>{{ managerLoaderLabel }}</dd>
              </div>
              <div class="vs-row">
                <dt>本机状态</dt>
                <dd>{{ managerStatusLabel }}</dd>
              </div>
            </dl>
          </section>
          <section class="vs-col">
            <h3 class="vs-col__title">运行</h3>
            <dl class="vs-list">
              <div v-if="managerSelected.edition === 'java'" class="vs-row">
                <dt>内存上限</dt>
                <dd>{{ memorySettingLabel }}</dd>
              </div>
              <div v-if="managerSelected.edition === 'java'" class="vs-row vs-row--stack">
                <dt>Java 路径</dt>
                <dd class="vs-path" :title="client.config.value.javaPath || '跟随系统 PATH'">
                  {{ client.config.value.javaPath || '跟随系统 PATH' }}
                </dd>
              </div>
            </dl>
          </section>
          <section class="vs-col">
            <h3 class="vs-col__title">占用空间</h3>
            <template v-if="isCompatEntry(managerSelected)">
              <dl class="vs-list">
                <div class="vs-row">
                  <dt>游戏文件</dt>
                  <dd>无</dd>
                </div>
              </dl>
            </template>
            <template v-else-if="settingsLoading">
              <p class="vs-note">正在统计占用空间</p>
            </template>
            <template v-else-if="hashInfo">
              <dl class="vs-list">
                <template v-if="hashInfo.edition === 'java'">
                  <div class="vs-row">
                    <dt>客户端核心 含于版本文件</dt>
                    <dd>{{ formatBytes(hashInfo.coreBytes || hashInfo.bytes) }}</dd>
                  </div>
                  <div class="vs-row">
                    <dt>版本文件 含 Natives</dt>
                    <dd>{{ formatBytes(hashInfo.versionBytes) }}</dd>
                  </div>
                  <div class="vs-row">
                    <dt>运行依赖</dt>
                    <dd>{{ formatBytes(hashInfo.librariesBytes) }}</dd>
                  </div>
                  <div class="vs-row">
                    <dt>资源文件</dt>
                    <dd>{{ formatBytes(hashInfo.assetsBytes) }}</dd>
                  </div>
                  <div class="vs-row vs-row--total">
                    <dt>合计占用</dt>
                    <dd>{{ formatBytes(hashInfo.totalBytes) }}</dd>
                  </div>
                </template>
                <template v-else>
                  <div class="vs-row">
                    <dt>{{ hashInfo.directInstall ? '安装包与版本文件' : '游戏文件' }}</dt>
                    <dd>{{ formatBytes(hashInfo.totalBytes || hashInfo.versionBytes || hashInfo.bytes) }}</dd>
                  </div>
                </template>
              </dl>
            </template>
            <p v-else class="vs-note vs-note--error">{{ hashError || '暂时无法统计占用空间' }}</p>
          </section>
          <section class="vs-col vs-col--maintain">
            <h3 class="vs-col__title">维护</h3>
            <div class="vm-actions">
              <button
                class="vm-action"
                type="button"
                :disabled="managerBusy || removing || isCurrentManagerVersion(managerSelected)"
                @click="applyManagerVersion"
              >
                <AclIcon name="checkmark_16_regular" :size="13" />
                <span>{{ isCurrentManagerVersion(managerSelected) ? '当前版本' : '设为当前版本' }}</span>
              </button>
              <button class="vm-action" type="button" :disabled="managerBusy || !managerVersionDir" @click="openManagerSubdirectory('version')">
                <AclIcon name="folder_24_regular" :size="13" />
                <span>版本文件夹</span>
              </button>
              <button class="vm-action" type="button" :disabled="managerBusy || !managerVersionDir" @click="openManagerSubdirectory('saves')">
                <AclIcon name="folder_24_regular" :size="13" />
                <span>存档文件夹</span>
              </button>
              <button v-if="managerSelected.edition === 'java'" class="vm-action" type="button" :disabled="managerBusy || !managerVersionDir" @click="openManagerSubdirectory('mods')">
                <AclIcon name="folder_24_regular" :size="13" />
                <span>Mod 文件夹</span>
              </button>
              <button v-if="managerSelected.edition === 'java'" class="vm-action" type="button" :disabled="managerBusy || !managerVersionDir" @click="openManagerSubdirectory('screenshots')">
                <AclIcon name="folder_24_regular" :size="13" />
                <span>截图文件夹</span>
              </button>
              <button v-if="!isCompatEntry(managerSelected)" class="vm-action" type="button" :disabled="managerBusy || repairing || removing" @click="repairManagerVersion('missing')">
                <AclIcon name="arrow_clockwise_20_regular" :size="13" />
                <span>{{ repairing ? '处理中' : '补全文件' }}</span>
              </button>
              <button
                v-if="managerSelected.edition === 'bedrock' && !isCompatEntry(managerSelected)"
                class="vm-action"
                :class="{ 'is-armed': reinstallArmed }"
                type="button"
                :disabled="managerBusy || repairing || removing"
                @click="reinstallManagerVersion"
              >
                <AclIcon name="arrow_download_24_regular" :size="13" />
                <span>{{ repairing ? '重装中' : reinstallArmed ? '再次点击确认重装' : '覆盖重装' }}</span>
              </button>
              <button
                class="version-settings__remove"
                :class="{ 'is-armed': removeArmed }"
                type="button"
                :disabled="removing"
                @click="removeSelectedVersion"
              >
                <AclIcon name="delete_20_regular" :size="13" />
                <span>{{ removing ? '卸载中' : removeArmed ? '再次点击确认卸载' : '卸载此版本' }}</span>
              </button>
            </div>
            <p v-if="managerError || managerNotice" class="vm-message" :class="{ 'is-error': managerError }" role="status">
              {{ managerError || managerNotice }}
            </p>
          </section>
          <section class="vs-col vs-col--meta">
            <h3 class="vs-col__title">版本信息</h3>
            <div class="vs-meta-form">
              <label class="vs-meta-field">
                <span>自定义游戏版本显示名</span>
                <input v-model="managerMeta.name" type="text" maxlength="64" :placeholder="managerSelected.id" />
                <small class="vs-meta-hint">改名会同步修改版本文件夹</small>
              </label>
              <div class="vs-meta-field">
                <span>分类</span>
                <input v-model="managerMeta.category" type="text" maxlength="32" placeholder="生存、模组、测试" />
                <div class="vs-meta-chips">
                  <button
                    v-for="preset in managerCategoryPresets"
                    :key="preset"
                    type="button"
                    :class="{ 'is-active': managerMeta.category === preset }"
                    @click="managerMeta.category = preset"
                  >{{ preset }}</button>
                </div>
              </div>
              <label class="vs-meta-field">
                <span>描述</span>
                <input v-model="managerMeta.description" type="text" maxlength="200" placeholder="版本备注" />
              </label>
              <div class="vs-meta-field vs-meta-field--wide">
                <span>图标</span>
                <div class="vs-meta-icons">
                  <button
                    v-for="item in managerIconChoices"
                    :key="item.value || 'default'"
                    type="button"
                    :class="{ 'is-active': managerMeta.icon === item.value }"
                    :title="item.label"
                    @click="managerMeta.icon = item.value"
                  >
                    <AclIcon v-if="item.value" :name="item.value" :size="16" />
                    <span v-else>{{ item.label }}</span>
                  </button>
                </div>
              </div>
              <div class="vs-meta-actions">
                <button class="vm-action vs-meta-save" type="button" :disabled="managerBusy || removing" @click="saveManagerMeta">
                  <span>保存信息</span>
                </button>
              </div>
            </div>
            <div class="vs-export">
              <button class="vm-action" type="button" :disabled="exporting || removing" @click="exportManagerModpack">
                <AclIcon name="box_24_regular" :size="14" />
                <span>{{ exporting ? '导出中' : '导出整合包' }}</span>
              </button>
              <button
                v-if="managerSelected.edition === 'java'"
                class="vm-action"
                type="button"
                :disabled="exporting || removing || isCompatEntry(managerSelected)"
                @click="exportManagerScript"
              >
                <AclIcon name="arrow_download_24_regular" :size="14" />
                <span>导出启动脚本</span>
              </button>
            </div>
            <p class="vs-meta-hint">导出的文件保存在游戏目录的 exports 文件夹</p>
          </section>
        </div>
        <div v-else class="vm-blank">
          <p>{{ managerMode === 'modpacks' ? '还没有已安装的整合包' : '还没有已安装的游戏版本' }}</p>
          <div class="vm-empty__actions">
            <button type="button" @click="goDownloadFromManager">前往下载</button>
            <button type="button" class="vm-empty__import" @click="openImportDialog(managerMode === 'modpacks' ? 'modpack' : 'game')">
              {{ managerMode === 'modpacks' ? '导入整合包' : '导入游戏' }}
            </button>
          </div>
        </div>
      </div>
      <template #footer>
        <button class="version-settings__done" type="button" data-autofocus @click="settingsOpen = false">完成</button>
      </template>
    </AclDialog>

    <CompatibilityInstallDialog
      :open="compatDialogOpen"
      :compatibility="compatibility"
      @close="closeCompatDialog"
      @installed="handleCompatibilityInstalled"
    />

    <AclDialog
      :open="importDialogOpen"
      title="导入游戏"
      subtitle="自动识别 Java 版、基岩版和整合包"
      width="560px"
      @close="closeImportDialog"
    >
      <div class="import-dialog">
        <p class="import-dialog__hint">
          选择游戏文件夹或整合包文件，导入后可以改版本名。
        </p>
        <div class="import-dialog__picks">
          <button type="button" :disabled="importBusy" @click="chooseImportFolder">
            <AclIcon name="folder_24_regular" :size="16" />
            <span>选择游戏文件夹</span>
          </button>
          <button type="button" :disabled="importBusy" @click="chooseImportArchive">
            <AclIcon name="box_24_regular" :size="16" />
            <span>选择整合包压缩包</span>
          </button>
        </div>
        <div v-if="importPath" class="import-dialog__selected" :title="importPath">
          <AclIcon name="checkmark_16_regular" :size="14" />
          <span>{{ importPath }}</span>
        </div>
        <label class="vs-meta-field">
          <span>版本名称</span>
          <input v-model="importName" type="text" maxlength="80" :disabled="importBusy" placeholder="默认使用文件夹名" />
        </label>
        <p v-if="importError" class="import-dialog__error" role="alert">{{ importError }}</p>
        <p v-else-if="importNotice" class="import-dialog__notice" role="status">{{ importNotice }}</p>
      </div>
      <template #footer>
        <button class="export-dialog__cancel" type="button" :disabled="importBusy" @click="closeImportDialog">取消</button>
        <button
          class="export-dialog__confirm"
          type="button"
          :disabled="importBusy || !importPath.trim()"
          @click="submitImport"
        >
          <span v-if="importBusy" class="launch-spinner" aria-hidden="true" />
          <span>{{ importBusy ? '正在导入' : '开始导入' }}</span>
        </button>
      </template>
    </AclDialog>

    <AclDialog :open="exportDialogOpen" title="导出整合包" width="540px" @close="exportDialogOpen = false">
      <div class="export-form">
        <label class="vs-meta-field">
          <span>整合包名称</span>
          <input v-model="exportForm.name" type="text" maxlength="80" placeholder="整合包名称" data-autofocus />
        </label>
        <label class="vs-meta-field">
          <span>描述</span>
          <textarea v-model="exportForm.description" maxlength="600" rows="3" placeholder="整合包描述（可选）" />
        </label>
        <div class="export-form__row">
          <label class="vs-meta-field">
            <span>作者</span>
            <input v-model="exportForm.author" type="text" maxlength="60" placeholder="可选" />
          </label>
          <label class="vs-meta-field">
            <span>版本</span>
            <input v-model="exportForm.version" type="text" maxlength="40" placeholder="1.0.0" />
          </label>
        </div>
        <p class="export-form__hint">包含模组、配置、资源包和光影；文件保存到游戏目录的 exports 文件夹。</p>
        <p v-if="managerError" class="export-form__error" role="alert">{{ managerError }}</p>
      </div>
      <template #footer>
        <button class="export-dialog__cancel" type="button" @click="exportDialogOpen = false">取消</button>
        <button
          class="export-dialog__confirm"
          type="button"
          :disabled="exporting || !exportForm.name.trim()"
          @click="confirmExportModpack"
        >
          <span v-if="exporting" class="launch-spinner" aria-hidden="true" />
          <span>{{ exporting ? '正在导出' : '导出' }}</span>
        </button>
      </template>
    </AclDialog>

    <Transition name="notice">
      <div v-if="noticeVisible" class="launch-panel__notice" role="status">
        <AclIcon name="info_16_regular" :size="15" />
        <p>{{ noticeText }}</p>
        <button type="button" aria-label="关闭提示" @click="noticeVisible = false">
          <AclIcon name="dismiss_16_regular" :size="13" />
        </button>
      </div>
    </Transition>

    <LaunchToast :show="launchToastVisible" :text="launchToastText" />
  </section>
</template>

<style scoped>
.launch-panel {
  position: relative;
  width: 100%;
  padding: 15px 16px 13px;
  border: 1px solid var(--border);
  border-radius: 18px;
  background: var(--surface);
  box-shadow:
    0 24px 52px -30px var(--shadow),
    0 6px 16px -12px var(--shadow-soft);
}

.launch-panel__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
}

.launch-panel__title {
  color: var(--text);
  font-family: var(--font-display);
  font-size: 16px;
  font-weight: 760;
  line-height: 1.2;
  letter-spacing: -0.02em;
}

.launch-panel__state {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  max-width: 150px;
  overflow: hidden;
  color: var(--text-3);
  font-size: 10.5px;
  font-weight: 550;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.launch-panel__state.is-ready {
  color: var(--accent-strong);
}

.launch-panel__state-dot {
  width: 5px;
  height: 5px;
  flex: 0 0 5px;
  border-radius: 50%;
  background: currentColor;
  opacity: 0.65;
}

.launch-panel__state.is-ready .launch-panel__state-dot {
  background: #48a35b;
  opacity: 1;
  box-shadow: 0 0 0 3px rgba(72, 163, 91, 0.13);
}

.launch-logo-stage {
  position: relative;
  height: 72px;
  margin-top: 4px;
}

.edition-logo {
  position: absolute;
  inset: 0;
  display: block;
  margin: auto;
  object-fit: contain;
  pointer-events: none;
  will-change: transform, opacity;
}

.edition-logo--java {
  width: 68px;
  height: 68px;
  filter: drop-shadow(0 8px 10px rgba(25, 45, 27, 0.16));
}

.edition-logo--bedrock {
  width: 64px;
  height: 64px;
  border-radius: 14px;
  box-shadow:
    0 9px 16px -8px rgba(25, 45, 27, 0.35),
    0 0 0 1px rgba(25, 45, 27, 0.08);
}

.logo-swap-enter-active {
  transition:
    opacity 170ms ease,
    transform 210ms var(--ease-out);
}

.logo-swap-leave-active {
  transition:
    opacity 110ms ease,
    transform 110ms ease;
}

.logo-swap-enter-from {
  opacity: 0;
  transform: translate3d(0, 6px, 0) scale(0.94);
}

.logo-swap-leave-to {
  opacity: 0;
  transform: translate3d(0, -5px, 0) scale(0.96);
}

.edition-tabs {
  position: relative;
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 3px;
  height: 34px;
  padding: 3px;
  border-radius: 10px;
  background: var(--segmented-bg);
  box-shadow: inset 0 0 0 1px var(--border);
}

.edition-tabs__thumb {
  position: absolute;
  top: 3px;
  bottom: 3px;
  left: 3px;
  width: calc(50% - 4.5px);
  border-radius: 8px;
  background: var(--segmented-thumb);
  box-shadow: 0 3px 8px -4px var(--shadow);
  pointer-events: none;
  transition: transform 240ms var(--ease-out);
  will-change: transform;
}

.edition-tabs__thumb.is-bedrock {
  transform: translate3d(calc(100% + 3px), 0, 0);
}

.edition-tab {
  position: relative;
  z-index: 1;
  border-radius: 8px;
  color: var(--text-2);
  font-size: 12px;
  font-weight: 650;
  transition:
    color 140ms ease,
    transform 120ms ease;
}

.edition-tab:hover:not(.is-active) {
  color: var(--text);
  transform: translateY(-1px);
}

.edition-tab:active {
  transform: scale(0.98);
}

.edition-tab.is-active {
  color: var(--accent-strong);
  font-weight: 720;
}

.version-picker {
  position: relative;
  margin-top: 9px;
}

.version-trigger {
  display: flex;
  align-items: center;
  gap: 7px;
  width: 100%;
  height: 34px;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-2);
  color: var(--text);
  font-size: 12px;
  font-weight: 600;
  text-align: left;
  transition:
    border-color 140ms ease,
    background 140ms ease;
}

.version-trigger:hover {
  border-color: var(--border-strong);
  background: var(--surface-3);
}

.version-trigger .acl-icon {
  color: var(--text-2);
}

.version-trigger__label {
  flex: 1;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.version-trigger__chevron {
  transition: transform 160ms cubic-bezier(0.22, 0.8, 0.24, 1);
}

.version-trigger[aria-expanded="true"] .version-trigger__chevron {
  transform: rotate(180deg);
}

.version-menu {
  position: absolute;
  bottom: calc(100% + 7px);
  left: 0;
  z-index: 30;
  width: 100%;
  padding: 7px;
  border: 1px solid var(--border);
  border-radius: 13px;
  background: var(--surface);
  box-shadow:
    0 20px 44px -20px var(--shadow),
    0 6px 14px -10px var(--shadow-soft);
  transform-origin: bottom center;
}

.version-menu__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 2px 4px 6px;
  color: var(--text-3);
  font-size: 10.5px;
  font-weight: 600;
}

.version-menu__refresh {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 24px;
  height: 24px;
  border-radius: 7px;
  color: var(--text-2);
}

.version-menu__refresh:hover:not(:disabled) {
  background: var(--surface-2);
  color: var(--text);
}

.version-menu__refresh:disabled {
  opacity: 0.5;
}

.version-list {
  display: flex;
  flex-direction: column;
  gap: 2px;
  max-height: 172px;
  margin: 0;
  padding: 0;
  overflow: auto;
  list-style: none;
}

.version-option {
  display: flex;
  align-items: center;
  gap: 7px;
  width: 100%;
  min-height: 32px;
  padding: 5px 7px;
  border-radius: 8px;
  color: var(--text);
  font-size: 11.5px;
  text-align: left;
  transition: background 120ms ease;
}

.version-option:hover {
  background: var(--surface-2);
}

.version-option.is-selected {
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-weight: 700;
}

.version-option__id {
  flex: 1;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.version-option__type {
  color: var(--text-3);
  font-size: 9.5px;
  text-transform: uppercase;
  letter-spacing: 0.04em;
}

.version-empty {
  padding: 9px 6px 6px;
  color: var(--text-3);
  font-size: 11px;
  line-height: 1.55;
  text-align: center;
}

.version-empty button {
  margin-top: 6px;
  padding: 4px 8px;
  border-radius: 7px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 11px;
  font-weight: 650;
}

.picker-enter-active,
.picker-leave-active {
  transition:
    opacity 150ms ease,
    transform 150ms cubic-bezier(0.22, 0.8, 0.24, 1);
}

.picker-enter-from,
.picker-leave-to {
  opacity: 0;
  transform: translateY(5px) scale(0.98);
}

.launch-spinner {
  width: 14px;
  height: 14px;
  border: 2px solid color-mix(in srgb, currentColor 28%, transparent);
  border-top-color: currentColor;
  border-radius: 50%;
  animation: launch-spin 800ms linear infinite;
}

@keyframes launch-spin {
  to {
    transform: rotate(360deg);
  }
}

.launch-button {
  position: relative;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  width: 100%;
  height: 40px;
  margin-top: 10px;
  overflow: hidden;
  border-radius: 11px;
  background: var(--accent);
  color: var(--accent-contrast);
  font-size: 13px;
  font-weight: 750;
  letter-spacing: 0.02em;
  box-shadow: 0 10px 20px -12px color-mix(in srgb, var(--accent) 62%, transparent);
  transition:
    transform 130ms ease,
    filter 140ms ease,
    background 140ms ease,
    color 140ms ease;
}

.launch-button__bar {
  position: absolute;
  right: 0;
  bottom: 0;
  left: 0;
  height: 3px;
  background: color-mix(in srgb, currentColor 18%, transparent);
}

.launch-button__bar i {
  display: block;
  width: 100%;
  height: 100%;
  background: currentColor;
  opacity: 0.86;
  transform-origin: left center;
  will-change: transform;
  transition: transform 280ms cubic-bezier(0.22, 0.8, 0.24, 1);
}

.launch-button:hover:not(:disabled) {
  filter: brightness(1.04);
  transform: translateY(-1px);
}

.launch-button:active:not(:disabled) {
  transform: scale(0.985);
}

.launch-button:disabled {
  background: var(--accent-soft);
  color: var(--accent-strong);
  box-shadow: inset 0 0 0 1px color-mix(in srgb, var(--accent) 14%, transparent);
  opacity: 0.82;
}

.launch-button.is-busy,
.launch-button.is-busy:disabled,
.launch-button.is-success:disabled {
  background: var(--accent-strong);
  color: var(--accent-contrast);
  box-shadow: none;
  opacity: 1;
}

.launch-button.is-busy {
  cursor: pointer;
}

.launch-button.is-busy:hover:not(:disabled) {
  background: var(--accent-strong);
  filter: none;
  transform: none;
}

.launch-button__cancel {
  position: absolute;
  inset: 0;
  z-index: 3;
  display: flex;
  align-items: center;
  justify-content: center;
  background: rgba(10, 15, 12, 0.86);
  opacity: 0;
  pointer-events: none;
  transition: opacity 140ms ease;
}

.launch-button.is-busy:hover .launch-button__cancel,
.launch-button.is-busy:focus-visible .launch-button__cancel {
  opacity: 1;
}

.launch-button__cancel-label {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  height: 28px;
  padding: 0 12px;
  border-radius: 8px;
  background: #ffffff;
  color: #172019;
  font-size: 12px;
  font-weight: 720;
  letter-spacing: 0.01em;
  box-shadow: 0 4px 12px rgba(0, 0, 0, 0.24);
}

.launch-button.is-failed:disabled {
  background: var(--danger-soft);
  color: var(--danger);
  box-shadow: inset 0 0 0 1px color-mix(in srgb, var(--danger) 22%, transparent);
  opacity: 1;
}

.edition-tab:disabled,
.version-trigger:disabled {
  cursor: default;
}

.edition-tab:disabled:not(.is-active),
.version-trigger:disabled {
  opacity: 0.62;
}

.version-trigger:disabled:hover {
  background: var(--surface);
}

@media (prefers-reduced-motion: reduce) {
  .launch-spinner {
    animation-duration: 1400ms;
  }

  .launch-button__bar i {
    transition-duration: 1ms;
  }
}

.launch-panel__hint {
  margin-top: 6px;
  color: var(--text-3);
  font-size: 10.5px;
  line-height: 1.45;
  text-align: center;
}

.compat-update-banner {
  display: flex;
  align-items: flex-start;
  gap: 6px;
  margin-top: 6px;
  padding: 6px 8px;
  border: 1px solid color-mix(in srgb, var(--accent) 18%, transparent);
  border-radius: 9px;
  color: var(--accent-strong);
  background: var(--accent-soft);
  font-size: 10.5px;
  line-height: 1.45;
}

.compat-update-banner.is-error {
  border-color: color-mix(in srgb, var(--danger) 24%, transparent);
  color: var(--danger);
  background: color-mix(in srgb, var(--danger) 8%, var(--surface));
}

.compat-update-banner .acl-icon {
  margin-top: 1px;
  flex: 0 0 auto;
}

.compat-update-banner span {
  flex: 1;
  min-width: 0;
  overflow-wrap: anywhere;
}

.compat-update-banner button {
  flex: 0 0 auto;
  padding: 1px 6px;
  border-radius: 6px;
  color: inherit;
  font-size: 10px;
  font-weight: 650;
  text-decoration: underline;
  text-underline-offset: 2px;
}

.launch-panel__actions {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  margin-top: 8px;
  padding-top: 8px;
  border-top: 1px solid var(--border);
}

.text-action {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  height: 26px;
  padding: 0 5px;
  border-radius: 7px;
  color: var(--text-2);
  font-size: 11px;
  font-weight: 600;
  transition:
    background 130ms ease,
    color 130ms ease;
}

.text-action:hover {
  background: var(--surface-2);
  color: var(--accent-strong);
}

.launch-panel__notice {
  margin-top: 8px;
  padding: 8px 9px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface-2);
}

.version-manager {
  display: grid;
  grid-template-columns: 218px minmax(0, 1fr);
  gap: 14px;
  align-items: stretch;
  min-height: 356px;
}

.vm-sidebar {
  display: flex;
  flex-direction: column;
  min-width: 0;
  border: 1px solid var(--border);
  border-radius: var(--radius-md);
  background: var(--surface-inset);
  overflow: hidden;
}

.vm-sidebar__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  padding: 12px 12px 10px;
  color: var(--text);
  font-size: 12px;
  font-weight: 680;
}

.vm-sidebar__count {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  min-width: 22px;
  height: 19px;
  padding: 0 6px;
  border: 1px solid var(--border);
  border-radius: 999px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 650;
  font-variant-numeric: tabular-nums;
}

.vm-special {
  position: relative;
  margin: 0 8px 8px;
}

.vm-special__button {
  display: flex;
  align-items: center;
  gap: 6px;
  width: 100%;
  height: 29px;
  padding: 0 9px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 620;
  cursor: pointer;
  transition: background 120ms ease, border-color 120ms ease, color 120ms ease;
}

.vm-special__chevron {
  transition: transform 140ms ease;
}

.vm-special__chevron.is-open {
  transform: rotate(180deg);
}

.vm-special__label {
  flex: 1;
  min-width: 0;
  overflow: hidden;
  text-align: left;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.vm-special__button:hover,
.vm-special__button[aria-expanded="true"] {
  border-color: color-mix(in srgb, var(--accent) 32%, var(--border));
  background: var(--accent-soft);
  color: var(--text);
}

.vm-special__menu {
  position: absolute;
  top: 33px;
  left: 0;
  right: 0;
  z-index: 30;
  display: flex;
  flex-direction: column;
  gap: 2px;
  padding: 5px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  box-shadow: 0 14px 30px -16px var(--shadow);
}

.vm-special__toggle {
  display: flex;
  align-items: center;
  gap: 8px;
  width: 100%;
  padding: 6px 7px;
  border: 0;
  border-radius: 7px;
  background: transparent;
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 600;
  text-align: left;
  cursor: pointer;
}

.vm-special__toggle:hover {
  background: var(--surface-2);
  color: var(--text);
}

.vm-special__track {
  position: relative;
  flex: 0 0 auto;
  width: 26px;
  height: 15px;
  border-radius: 999px;
  background: color-mix(in srgb, var(--text-3) 34%, var(--surface));
  transition: background 140ms ease;
}

.vm-special__track span {
  position: absolute;
  top: 2px;
  left: 2px;
  width: 11px;
  height: 11px;
  border-radius: 50%;
  background: #fff;
  box-shadow: 0 1px 2px rgb(0 0 0 / 18%);
  transition: transform 140ms ease;
}

.vm-special__toggle.is-on .vm-special__track {
  background: var(--accent);
}

.vm-special__toggle.is-on .vm-special__track span {
  transform: translateX(11px);
}

.vm-special-menu-enter-active,
.vm-special-menu-leave-active {
  transition: opacity 120ms ease, transform 120ms ease;
}

.vm-special-menu-enter-from,
.vm-special-menu-leave-to {
  opacity: 0;
  transform: translateY(-4px);
}

.vm-list {
  display: flex;
  flex-direction: column;
  gap: 10px;
  margin: 0;
  padding: 0 6px 8px;
  overflow-y: auto;
  max-height: 330px;
}

.vm-group {
  display: flex;
  flex-direction: column;
  gap: 4px;
}

.vm-group__head {
  display: flex;
  align-items: baseline;
  justify-content: space-between;
  gap: 6px;
  padding: 2px 6px 0;
}

.vm-group__head strong {
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 680;
  letter-spacing: 0.02em;
}

.vm-group__head span {
  color: var(--text-3);
  font-size: 9.5px;
  white-space: nowrap;
}

.vm-group__list {
  display: flex;
  flex-direction: column;
  gap: 3px;
  margin: 0;
  padding: 0;
  list-style: none;
}

.vm-list li {
  list-style: none;
}

.vm-item {
  display: flex;
  align-items: center;
  gap: 8px;
  width: 100%;
  min-width: 0;
  padding: 8px;
  border: 1px solid transparent;
  border-radius: 9px;
  background: transparent;
  color: var(--text);
  text-align: left;
  cursor: pointer;
  transition:
    background 120ms ease,
    border-color 120ms ease;
}

.vm-item:hover {
  background: var(--surface-2);
}

.vm-item.is-selected {
  border-color: color-mix(in srgb, var(--accent) 32%, var(--border));
  background: var(--accent-soft);
}

.vm-item__icon {
  flex: 0 0 auto;
  width: 26px;
  height: 26px;
  object-fit: contain;
  image-rendering: pixelated;
}

.vm-item__copy {
  display: flex;
  flex: 1;
  flex-direction: column;
  gap: 1px;
  min-width: 0;
}

.vm-item__copy strong {
  overflow: hidden;
  font-size: 12.5px;
  font-weight: 650;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.vm-item__copy small {
  color: var(--text-3);
  font-size: 10.5px;
}

.vm-item__badge {
  flex: 0 0 auto;
  padding: 1px 6px;
  border: 1px solid var(--border);
  border-radius: 999px;
  background: var(--surface);
  color: var(--accent-strong);
  font-size: 10px;
  font-weight: 650;
}

.vm-empty,
.vm-blank {
  display: flex;
  flex: 1;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 10px;
  padding: 28px 16px;
  color: var(--text-3);
  font-size: 12px;
  line-height: 1.5;
  text-align: center;
}

.vm-blank {
  border: 1px dashed var(--border);
  border-radius: var(--radius-md);
}

.vm-empty p,
.vm-blank p {
  margin: 0;
}

.vm-empty button,
.vm-blank button {
  height: 30px;
  padding: 0 12px;
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  background: var(--surface);
  color: var(--text);
  font-size: 11.5px;
  font-weight: 650;
}

.vm-empty button:hover,
.vm-blank button:hover {
  border-color: var(--border-strong);
}

.version-settings {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  margin: 0;
  padding: 0;
  border: 1px solid var(--border);
  border-radius: var(--radius-md);
  background: var(--surface);
  overflow: hidden;
}

.vs-col {
  min-width: 0;
  padding: 14px 15px 15px;
}

.vs-col:nth-child(2n) {
  border-left: 1px solid var(--border);
}

.vs-col:nth-child(n + 3) {
  border-top: 1px solid var(--border);
}

.vs-col__title {
  margin-bottom: 11px;
  color: var(--text-3);
  font-size: 10.5px;
  font-weight: 650;
  letter-spacing: 0.04em;
}

.vs-list {
  display: flex;
  flex-direction: column;
  gap: 9px;
  margin: 0;
}

.vs-row {
  display: flex;
  flex-direction: column;
  gap: 2px;
  min-width: 0;
}

.vs-row dt {
  color: var(--text-3);
  font-size: 10px;
  font-weight: 500;
}

.vs-row dd {
  margin: 0;
  overflow: hidden;
  color: var(--text);
  font-size: 12.5px;
  font-weight: 650;
  font-variant-numeric: tabular-nums;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.vs-row--stack dd {
  white-space: normal;
  overflow-wrap: anywhere;
  line-height: 1.55;
}

.vs-path {
  font-family: var(--font-mono);
  font-size: 11px !important;
  font-weight: 500 !important;
}

.vs-note {
  margin: 0;
  color: var(--text-2);
  font-size: 11.5px;
  line-height: 1.6;
}

.vs-note--error {
  color: var(--danger);
}

.vs-row--total {
  margin-top: 2px;
  padding-top: 9px;
  border-top: 1px solid var(--border);
}

.vs-row--total dt {
  color: var(--text-2);
  font-weight: 600;
}

.vs-row--total dd {
  font-size: 14px;
  font-weight: 750;
}

.vs-col--maintain {
  display: flex;
  flex-direction: column;
  align-items: stretch;
}

.vm-actions {
  display: flex;
  flex-direction: column;
  gap: 7px;
}

.vm-action {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  height: 32px;
  padding: 0 11px;
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  background: var(--surface);
  color: var(--text);
  font-size: 11.5px;
  font-weight: 650;
  transition:
    background 130ms ease,
    border-color 130ms ease,
    color 130ms ease;
}

.vm-action:hover:not(:disabled) {
  border-color: var(--border-strong);
  background: var(--surface-2);
}

.vm-action:disabled {
  cursor: not-allowed;
  opacity: 0.55;
}

.vm-message {
  margin: 9px 0 0;
  color: var(--accent-strong);
  font-size: 11px;
  font-weight: 600;
  line-height: 1.5;
}

.vm-message.is-error {
  color: var(--danger);
}

.version-settings__remove {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  width: 100%;
  height: 32px;
  padding: 0 11px;
  margin-top: 0;
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  background: var(--surface);
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 650;
  transition:
    background 130ms ease,
    border-color 130ms ease,
    color 130ms ease;
}

.version-settings__remove:hover:not(:disabled) {
  border-color: color-mix(in srgb, var(--danger) 34%, var(--border));
  background: var(--danger-soft);
  color: var(--danger);
}

.version-settings__remove.is-armed {
  border-color: var(--danger);
  background: var(--danger);
  color: #ffffff;
}

.version-settings__remove:disabled {
  cursor: not-allowed;
  opacity: 0.55;
}

.version-settings__done {
  height: 32px;
  padding: 0 15px;
  border-radius: var(--radius-sm);
  background: var(--accent);
  color: var(--accent-contrast);
  font-size: 12px;
  font-weight: 680;
  transition:
    background 130ms ease,
    transform 130ms var(--ease-out);
}

.version-settings__done:hover {
  background: var(--accent-strong);
}

.settings-expand-enter-active,
.settings-expand-leave-active {
  transition:
    opacity 150ms ease,
    transform 160ms cubic-bezier(0.22, 0.8, 0.24, 1);
}

.settings-expand-enter-from,
.settings-expand-leave-to {
  opacity: 0;
  transform: translateY(-4px);
}

.launch-panel {
  padding: 14px 15px 12px;
  border-radius: var(--radius-lg);
  box-shadow:
    0 18px 36px -30px var(--shadow),
    0 2px 6px -5px var(--shadow-soft);
}

.launch-panel__title {
  font-size: 15px;
  font-weight: 720;
}

.launch-panel__state {
  max-width: 146px;
  font-size: 10.5px;
  font-weight: 600;
  font-variant-numeric: tabular-nums;
}

.launch-logo-stage {
  height: 68px;
  margin-top: 2px;
}

.edition-logo--java {
  width: 62px;
  height: 62px;
}

.edition-logo--bedrock {
  width: 58px;
  height: 58px;
  border-radius: 13px;
}

.edition-tabs {
  height: 35px;
  border-radius: 9px;
  box-shadow: none;
}

.edition-tab {
  border-radius: 7px;
  font-size: 12px;
}

.edition-tab.is-active {
  box-shadow: 0 1px 2px rgba(14, 30, 18, 0.12);
}

.version-picker {
  margin-top: 8px;
}

.version-trigger {
  height: 36px;
  border-radius: 8px;
  background: var(--surface);
  font-weight: 620;
}

.version-trigger:hover {
  background: var(--surface-2);
}

.version-menu {
  border-radius: 10px;
  box-shadow: 0 20px 38px -24px var(--shadow);
}

.version-option {
  border-radius: 6px;
}

.version-option__type {
  font-size: 9.5px;
  letter-spacing: 0.02em;
}

.launch-button {
  height: 42px;
  margin-top: 12px;
  border-radius: 9px;
  font-size: 13px;
  font-weight: 720;
  letter-spacing: 0.015em;
  box-shadow: none;
}

.launch-button:hover:not(:disabled) {
  background: var(--accent-strong);
  filter: none;
}

.launch-panel__hint {
  margin-top: 7px;
  font-size: 10.5px;
}

.launch-panel__actions {
  margin-top: 9px;
  padding-top: 7px;
}

.text-action {
  border-radius: 6px;
}


.vs-col--meta {
  grid-column: 1 / -1;
}

.vs-meta-form {
  display: grid;
  grid-template-columns: minmax(0, 1fr) minmax(0, 1fr);
  gap: 10px;
}

.vs-meta-field {
  display: flex;
  flex-direction: column;
  gap: 5px;
  min-width: 0;
  color: var(--text-3);
  font-size: 10.5px;
  font-weight: 650;
}

.vs-meta-field--wide {
  grid-column: 1 / -1;
}

.vs-meta-field input,
.vs-meta-field textarea {
  width: 100%;
  height: 32px;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  background: var(--surface);
  color: var(--text);
  font: inherit;
  font-size: 11.5px;
  font-weight: 500;
  outline: none;
  transition: border-color 130ms ease;
}

.vs-meta-hint {
  color: var(--text-3);
  font-size: 11px;
  line-height: 1.5;
}

.vs-meta-field textarea {
  height: auto;
  min-height: 82px;
  padding: 8px 10px;
  line-height: 1.55;
  resize: vertical;
}

.vs-meta-field input:focus,
.vs-meta-field textarea:focus {
  border-color: var(--border-strong);
}

.export-form {
  display: flex;
  flex-direction: column;
  gap: 12px;
}

.export-form__row {
  display: grid;
  grid-template-columns: minmax(0, 1fr) minmax(0, 1fr);
  gap: 10px;
}

.export-form__hint {
  margin: 0;
  color: var(--text-3);
  font-size: 11px;
  line-height: 1.5;
}

.export-form__error {
  margin: 0;
  color: #c94a38;
  font-size: 11.5px;
  font-weight: 600;
}

.export-dialog__cancel,
.export-dialog__confirm {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  height: 34px;
  padding: 0 16px;
  border-radius: 10px;
  font-size: 12px;
  font-weight: 650;
}

.export-dialog__cancel {
  color: var(--text-2);
}

.export-dialog__cancel:hover {
  background: var(--surface-2);
  color: var(--text);
}

.export-dialog__confirm {
  background: var(--accent);
  color: var(--accent-contrast);
}

.export-dialog__confirm:disabled {
  opacity: 0.55;
}

.vs-meta-actions,
.vs-export {
  display: flex;
  flex-wrap: wrap;
  gap: 8px;
}

.vs-meta-actions {
  grid-column: 1 / -1;
}

.vs-meta-favorite.is-active {
  border-color: var(--accent);
  color: var(--accent-strong);
}

.vs-export {
  margin-top: 11px;
  padding-top: 11px;
  border-top: 1px solid var(--border);
}

.vs-meta-hint {
  margin: 8px 0 0;
  color: var(--text-3);
  font-size: 10.5px;
}

.vm-item__icon-wrap {
  display: inline-flex;
  flex: 0 0 32px;
  align-items: center;
  justify-content: center;
  width: 32px;
  height: 32px;
  border-radius: 9px;
  background: var(--surface-2);
  color: var(--accent-strong);
  overflow: hidden;
}

.vm-item__icon-wrap .vm-item__icon {
  width: 100%;
  height: 100%;
  object-fit: cover;
}

.vs-meta-chips,
.vs-meta-icons {
  display: flex;
  flex-wrap: wrap;
  gap: 6px;
  margin-top: 8px;
}

.vs-meta-chips button,
.vs-meta-icons button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  min-width: 30px;
  height: 28px;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface-2);
  color: var(--text-2);
  font-size: 11px;
  font-weight: 600;
}

.vs-meta-chips button.is-active,
.vs-meta-icons button.is-active {
  border-color: transparent;
  background: var(--accent);
  color: #fff;
}


.vm-mode-tabs {
  display: inline-flex;
  gap: 4px;
  margin-bottom: 10px;
  padding: 3px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-inset);
}

.vm-mode-tab {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  height: 30px;
  padding: 0 12px;
  border: 0;
  border-radius: 7px;
  background: transparent;
  color: var(--text-2);
  font-size: 12px;
  font-weight: 640;
  cursor: pointer;
  transition: background 140ms ease, color 140ms ease, box-shadow 140ms ease;
}

.vm-mode-tab small {
  min-width: 17px;
  padding: 1px 5px;
  border-radius: 999px;
  background: var(--surface-2);
  color: var(--text-3);
  font-size: 10px;
  font-variant-numeric: tabular-nums;
}

.vm-mode-tab:hover {
  color: var(--text);
}

.vm-mode-tab.is-active {
  background: var(--surface);
  color: var(--text);
  box-shadow: 0 1px 2px rgba(15, 23, 42, 0.08);
}

.vm-mode-tab.is-active small {
  background: var(--accent-soft, var(--surface-2));
  color: var(--accent-strong);
}

.vm-import-button {
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  height: 30px;
  margin: 0 8px 8px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text);
  font-size: 11.5px;
  font-weight: 640;
  cursor: pointer;
  transition: border-color 140ms ease, background 140ms ease, color 140ms ease;
}

.vm-import-button:hover {
  border-color: var(--border-strong);
  color: var(--accent-strong);
}

.vm-subtabs {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 4px;
  margin: 0 8px 8px;
  padding: 3px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
}

.vm-subtabs button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 4px;
  height: 26px;
  border: 0;
  border-radius: 6px;
  background: transparent;
  color: var(--text-2);
  font-size: 11px;
  font-weight: 620;
  cursor: pointer;
  transition: background 140ms ease, color 140ms ease;
}

.vm-subtabs button small {
  color: var(--text-3);
  font-size: 10px;
}

.vm-subtabs button.is-active {
  background: var(--surface-2);
  color: var(--text);
}

.vm-subtabs button.is-active small {
  color: var(--accent-strong);
}

.vm-empty__actions,
.vm-blank .vm-empty__actions {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  justify-content: center;
  gap: 8px;
}

.vm-empty__import {
  border-color: var(--border-strong) !important;
  color: var(--accent-strong) !important;
}

.vm-action.is-armed {
  border-color: var(--danger, #d14343) !important;
  color: var(--danger, #d14343) !important;
}

.import-dialog {
  display: flex;
  flex-direction: column;
  gap: 12px;
}

.import-dialog__hint {
  margin: 0;
  color: var(--text-2);
  font-size: 12px;
  line-height: 1.6;
}

.import-dialog__picks {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 8px;
}

.import-dialog__picks button {
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 7px;
  height: 40px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface-2);
  color: var(--text);
  font-size: 12px;
  font-weight: 650;
  cursor: pointer;
  transition: border-color 140ms ease, background 140ms ease;
}

.import-dialog__picks button:hover:not(:disabled) {
  border-color: var(--border-strong);
  background: var(--surface);
}

.import-dialog__picks button:disabled {
  opacity: 0.55;
  cursor: default;
}

.import-dialog__selected {
  display: flex;
  align-items: center;
  gap: 7px;
  min-width: 0;
  padding: 9px 11px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface-inset);
  color: var(--text-2);
  font-size: 11.5px;
}

.import-dialog__selected span {
  min-width: 0;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.import-dialog__error,
.import-dialog__notice {
  margin: 0;
  font-size: 11.5px;
  line-height: 1.5;
}

.import-dialog__error {
  color: var(--danger, #d14343);
}

.import-dialog__notice {
  color: var(--text-2);
}

</style>
