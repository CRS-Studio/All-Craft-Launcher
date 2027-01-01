<script setup lang="ts">
import { computed, nextTick, onBeforeUnmount, onMounted, reactive, ref, watch } from 'vue'
import AclIcon from '../components/AclIcon.vue'
import AclSelect from '../components/AclSelect.vue'
import HoverTip from '../components/HoverTip.vue'
import SettingsTools from '../components/SettingsTools.vue'
import { feedbackUrl, officialSiteUrl } from '../branding'
import { useAclClient } from '../composables/useAclClient'
import { updateChannelLabel } from '../updates'
import { launcherLanguage, setLauncherLanguage, type LauncherLanguage } from '../i18n'
import { pendingSettingsIntent } from '../utils/settingsIntent'

type SettingsCategory = 'launch' | 'download' | 'java' | 'bedrock' | 'language' | 'update' | 'data' | 'tools' | 'about'
type WindowMode = 'default' | 'custom' | 'fullscreen'
type GameLanguage = 'zh_cn' | 'zh_tw' | 'en_us'
type ProcessPriority = 'low' | 'below_normal' | 'normal' | 'above_normal' | 'high'
type StorageField = 'javaDir' | 'bedrockDir' | 'bedrockDataDir' | 'runtimeDir'

const client = useAclClient()
const activeCategory = ref<SettingsCategory>('launch')
const settingsPanel = ref<HTMLElement | null>(null)
const javaPathInput = ref('')
const storageDraft = reactive<Record<StorageField, string>>({ javaDir: '', bedrockDir: '', bedrockDataDir: '', runtimeDir: '' })
const autoDownloadJavaInput = ref(true)
const memoryInput = ref(2048)
const memoryAutoInput = ref(true)
const jvmArgsInput = ref('')
const gameArgsInput = ref('')
const autoChineseInput = ref(true)
const disableJavaLaunchWrapperInput = ref(false)
const disableLwjglUnsafeAgentInput = ref(false)
const useHighPerformanceGpuInput = ref(true)
const versionIsolationInput = ref(true)
const versionIsolationModeInput = ref<'off' | 'moddable' | 'non_release' | 'moddable_non_release' | 'all'>('all')
const languageInput = ref<LauncherLanguage>(launcherLanguage.value)
const processPriorityInput = ref<ProcessPriority>('normal')
const minimizeOnLaunchInput = ref(false)
const minimizeOnCloseInput = ref(true)
const confirmCloseMinimize = ref(false)
const windowModeInput = ref<WindowMode>('default')
const windowWidthInput = ref(854)
const windowHeightInput = ref(480)
const bedrockWindowModeInput = ref<WindowMode>('default')
const bedrockWindowWidthInput = ref(1280)
const bedrockWindowHeightInput = ref(720)
const verifyBeforeLaunchInput = ref(false)
const autoSelectAfterInstallInput = ref(true)
const downloadConcurrencyInput = ref(64)
const downloadSpeedLimitInput = ref(0)
const updateChannelInput = ref<'stable' | 'beta'>('stable')
const autoCheckUpdatesInput = ref(true)
const backupRetentionInput = ref(5)
const saving = ref(false)
const detecting = ref(false)
const resetArmed = ref(false)
const notice = ref('')
const error = ref('')
let noticeTimer: number | undefined
let memoryTimer: number | undefined
let resetTimer: number | undefined

const categories = computed<{ id: SettingsCategory; label: string; icon: string }[]>(() => {
  const english = launcherLanguage.value === 'en_us'
  const tradition = launcherLanguage.value === 'zh_tw'
  return [
    { id: 'launch', label: english ? 'Launch' : tradition ? '啟動' : '启动', icon: 'play_24_regular' },
    { id: 'download', label: english ? 'Download' : tradition ? '下載' : '下载', icon: 'arrow_download_24_regular' },
    { id: 'java', label: english ? 'Java Edition' : 'Java 版', icon: 'code_24_regular' },
    { id: 'bedrock', label: english ? 'Bedrock Edition' : tradition ? '基岩版' : '基岩版', icon: 'cube_24_regular' },
    { id: 'language', label: english ? 'Language' : tradition ? '語言' : '语言', icon: 'globe_20_regular' },
    { id: 'update', label: english ? 'Updates' : tradition ? '更新' : '更新', icon: 'arrow_clockwise_24_regular' },
    { id: 'data', label: english ? 'Data' : tradition ? '資料' : '数据', icon: 'server_20_regular' },
    { id: 'tools', label: english ? 'Diagnostics' : tradition ? '工具檢測' : '工具检测', icon: 'plug_connected_20_regular' },
    { id: 'about', label: english ? 'About' : tradition ? '關於' : '关于', icon: 'info_16_regular' },
  ]
})

const memoryPresets = [1024, 2048, 4096, 8192]
const concurrencyPresets = [16, 32, 64, 96, 128]
const speedLimitPresets = [0, 1024, 2048, 5120, 10240]
const retentionPresets = [0, 3, 5, 10, 20]
const versionIsolationOptions: Array<{ value: 'off' | 'moddable' | 'non_release' | 'moddable_non_release' | 'all'; label: string }> = [
  { value: 'off', label: '关闭' },
  { value: 'moddable', label: '隔离可安装 Mod 的版本' },
  { value: 'non_release', label: '隔离非正式版' },
  { value: 'moddable_non_release', label: '隔离可安装 Mod 的版本与非正式版' },
  { value: 'all', label: '隔离所有版本' },
]
const priorityOptions = [
  { value: 'low', label: '低' },
  { value: 'below_normal', label: '低于正常' },
  { value: 'normal', label: '正常' },
  { value: 'above_normal', label: '高于正常' },
  { value: 'high', label: '高' },
]
const directoryLabels: Record<string, string> = {
  acl: '启动器目录',
  aclCache: '下载缓存',
  javaMods: 'Java 模组目录',
  javaResourcePacks: 'Java 资源包目录',
  javaShaderPacks: 'Java 光影包目录',
  javaSaves: 'Java 存档目录',
  javaLogs: 'Java 游戏日志',
  bedrockWorlds: '基岩版存档目录',
  bedrockBehaviorPacks: '基岩版行为包目录',
  bedrockResourcePacks: '基岩版资源包目录',
  bedrockSkinPacks: '基岩版皮肤包目录',
  runtimeHome: '兼容层目录',
}
const visibleDirectories = [
  'acl',
  'javaSaves',
  'javaMods',
  'javaResourcePacks',
  'javaShaderPacks',
  'javaLogs',
  'bedrockWorlds',
  'bedrockBehaviorPacks',
  'bedrockResourcePacks',
  'bedrockSkinPacks',
  'aclCache',
]
const storageRows: Array<{ key: StorageField; label: string; dirId: string; pickerTitle: string; hint?: string }> = [
  { key: 'javaDir', label: 'Java 版目录', dirId: 'javaHome', pickerTitle: '选择 Java 版目录' },
  { key: 'bedrockDir', label: '基岩版目录', dirId: 'bedrockHome', pickerTitle: '选择基岩版目录' },
  {
    key: 'bedrockDataDir',
    label: '基岩版数据目录',
    dirId: 'bedrockData',
    pickerTitle: '选择基岩版数据目录',
    hint: '基岩版的存档、模组、资源包与皮肤包都会使用这个目录',
  },
  { key: 'runtimeDir', label: '兼容层目录', dirId: 'runtimeHome', pickerTitle: '选择兼容层目录' },
]
const runtimeLayerSupported = computed(() => client.bootstrapInfo.value?.platform !== 'windows')
const visibleStorageRows = computed(() =>
  storageRows.filter((row) => row.key !== 'runtimeDir' || runtimeLayerSupported.value),
)

const defaultSettings = {
  memoryMb: 2048,
  memoryAuto: true,
  javaPath: '',
  javaDir: '',
  bedrockDir: '',
  bedrockDataDir: '',
  runtimeDir: '',
  jvmArgs: '',
  gameArgs: '',
  autoDownloadJava: true,
  disableJavaLaunchWrapper: false,
  disableLwjglUnsafeAgent: false,
  useHighPerformanceGpu: true,
  gameLanguage: 'zh_cn' as GameLanguage,
  versionIsolation: true,
  versionIsolationMode: 'all' as const,
  processPriority: 'normal' as ProcessPriority,
  showSnapshots: false,
  minimizeOnLaunch: false,
  minimizeOnClose: true,
  windowMode: 'default' as WindowMode,
  windowWidth: 854,
  windowHeight: 480,
  bedrockWindowMode: 'default' as WindowMode,
  bedrockWindowWidth: 1280,
  bedrockWindowHeight: 720,
  verifyBeforeLaunch: false,
  showAprilFools: true,
  showLegacyVersions: true,
  autoSelectAfterInstall: true,
  downloadConcurrency: 64,
  downloadSpeedLimitKbps: 0,
  updateChannel: 'stable' as const,
  autoCheckUpdates: true,
  backupRetention: 5,
}

const appVersion = computed(() => client.bootstrapInfo.value?.version || '0.1.0')
const feedbackBusy = ref(false)
async function openFeedback(): Promise<void> {
  if (feedbackBusy.value) {
    return
  }
  feedbackBusy.value = true
  try {
    const opened = await client.openExternalUrl(feedbackUrl)
    if (!opened) {
      client.showAppToast('无法打开反馈页面，请检查默认浏览器设置')
    }
  } catch (cause) {
    client.showAppToast(cause instanceof Error ? cause.message : '无法打开反馈页面，请检查默认浏览器设置')
  } finally {
    feedbackBusy.value = false
  }
}

function licenseSiteLabel(item: { name: string }): string {
  return item.name === 'All Craft Launcher' ? aboutCopy.value.officialSiteButton : aboutCopy.value.sourceSite
}
async function openAboutLink(url: string): Promise<void> {
  try {
    const opened = await client.openExternalUrl(url)
    if (!opened) {
      client.showAppToast('无法打开链接，请检查默认浏览器设置')
    }
  } catch {
    client.showAppToast('无法打开链接，请检查默认浏览器设置')
  }
}

const platformLabel = computed(() => {
  const value = (client.bootstrapInfo.value?.platform || '').toLowerCase()
  if (value === 'windows') return 'Windows'
  if (value === 'macos' || value === 'darwin') return 'macOS'
  if (value === 'linux') return 'Linux'
  return aboutCopy.value.unknownPlatform
})
const aboutCopy = computed(() => {
  if (launcherLanguage.value === 'en_us') {
    return {
      pageTitle: 'Settings', tagline: 'Minecraft Java & Bedrock Launcher', officialSite: 'Official Website', officialSiteButton: 'ACL Website', feedback: 'Feedback',
      version: 'Version', platform: 'Platform', unknownPlatform: 'Unknown platform', licensesTitle: 'Copyright & Licenses',
      licensesSubtitle: 'The following components, services and resources are protected by their respective licenses.',
      sourceSite: 'Source', licenseDoc: 'License',
      note: 'ACL is a third-party launcher and is not affiliated with Mojang Studios or Microsoft. Minecraft is a trademark of Mojang Studios. Game files and third-party resources remain the property of their respective owners.',
    }
  }
  if (launcherLanguage.value === 'zh_tw') {
    return {
      pageTitle: '設定', tagline: 'Minecraft Java 版與基岩版啟動器', officialSite: '官方網站', officialSiteButton: 'ACL 官網', feedback: '問題回報',
      version: '版本', platform: '執行平台', unknownPlatform: '未知平台', licensesTitle: '版權與授權聲明',
      licensesSubtitle: '以下元件、服務與資源受各自版權及授權條款保護。',
      sourceSite: '來源網站', licenseDoc: '授權文件',
      note: 'ACL 是第三方啟動器，與 Mojang Studios、Microsoft 無關。Minecraft 是 Mojang Studios 的商標。遊戲檔案與第三方資源版權歸其各自權利人所有。',
    }
  }
  return {
    pageTitle: '设置', tagline: 'Minecraft Java 版与基岩版启动器', officialSite: '官方网站', officialSiteButton: 'ACL 官网', feedback: '问题反馈',
    version: '版本', platform: '运行平台', unknownPlatform: '未知平台', licensesTitle: '版权与许可声明',
    licensesSubtitle: '以下组件、服务与资源受各自版权及许可条款保护。',
    sourceSite: '来源网站', licenseDoc: '许可文档',
    note: 'ACL 是第三方启动器，与 Mojang Studios、Microsoft 无关。Minecraft 是 Mojang Studios 的商标。游戏文件与第三方资源版权归其各自权利人所有。',
  }
})
const aboutLicenses = [
  { name: 'All Craft Launcher', owner: 'Copyright © 2027 CRS Studio', license: 'Licensed under the MIT License.', site: officialSiteUrl, doc: 'https://github.com/CRS-Studio/All-Craft-Launcher/blob/main/LICENSE' },
  { name: 'nlohmann/json', owner: 'Copyright © 2013-2027 Niels Lohmann', license: 'Licensed under the MIT License.', site: 'https://github.com/nlohmann/json', doc: 'https://opensource.org/license/mit' },
  { name: 'libcurl', owner: 'Copyright © 1996-2027 Daniel Stenberg and contributors', license: 'Licensed under the curl License.', site: 'https://curl.se', doc: 'https://curl.se/docs/copyright.html' },
  { name: 'Tauri', owner: 'Copyright © Tauri Contributors', license: 'Licensed under MIT or Apache-2.0.', site: 'https://github.com/tauri-apps/tauri', doc: 'https://github.com/tauri-apps/tauri/blob/dev/LICENSE-MIT' },
  { name: 'Vue.js', owner: 'Copyright © 2013-2027 Evan You', license: 'Licensed under the MIT License.', site: 'https://github.com/vuejs/core', doc: 'https://github.com/vuejs/core/blob/main/LICENSE' },
  { name: 'Vite', owner: 'Copyright © VoidZero Inc. and contributors', license: 'Licensed under the MIT License.', site: 'https://github.com/vitejs/vite', doc: 'https://github.com/vitejs/vite/blob/main/LICENSE' },
  { name: 'Java Launch Wrapper', owner: 'Copyright © 2022 00ll00', license: 'Licensed under the MIT License.', site: '', doc: 'https://opensource.org/license/mit' },
  { name: 'LWJGL Unsafe Agent', owner: 'Copyright © 2027 Glavo', license: 'Licensed under the Apache License, Version 2.0.', site: 'https://github.com/HMCL-dev/lwjgl-unsafe-agent', doc: 'https://www.apache.org/licenses/LICENSE-2.0' },
  { name: 'Terracotta', owner: 'Copyright © burningtnt and contributors', license: 'Licensed under AGPL-3.0-or-later.', site: 'https://github.com/burningtnt/Terracotta', doc: 'https://opensource.org/license/agpl-3.0' },
  { name: 'EasyTier', owner: 'Copyright © EasyTier contributors', license: 'Licensed under LGPL-3.0.', site: 'https://github.com/EasyTier/EasyTier', doc: 'https://github.com/EasyTier/EasyTier/blob/main/LICENSE' },
  { name: 'WebView2', owner: 'Copyright © Microsoft Corporation', license: 'Microsoft WebView2 License Terms', site: 'https://developer.microsoft.com/microsoft-edge/webview2/', doc: 'https://learn.microsoft.com/en-us/microsoft-edge/webview2/' },
  { name: 'Cape Provider', owner: 'Copyright © CaelTheColher and contributors', license: 'Licensed under LGPL-2.1-or-later.', site: 'https://modrinth.com/mod/cape-provider', doc: 'https://opensource.org/license/lgpl-2-1' },
  { name: 'Modrinth', owner: 'Copyright © Modrinth contributors', license: 'Licensed under AGPL-3.0.', site: 'https://modrinth.com', doc: 'https://opensource.org/license/agpl-3.0' },
  { name: 'LittleSkin', owner: 'Copyright © LittleSkin contributors', license: 'Minecraft 皮肤站服务条款', site: 'https://littleskin.cn', doc: '' },
]
const aboutCopyrights = computed(() => aboutLicenses)
const resolvedDirectories = computed<Record<string, string>>(() => {
  const map: Record<string, string> = {}
  for (const item of client.bootstrapInfo.value?.dirs ?? []) {
    map[item.id] = item.path
  }
  return map
})
function joinRoot(segment: string): string {
  const root = (client.bootstrapInfo.value?.root || 'ACL').replace(/[\\/]+$/, '')
  const separator = root.includes('\\') ? '\\' : '/'
  return `${root}${separator}${segment}`
}
const storageDefaults = computed<Record<StorageField, string>>(() => ({
  javaDir: joinRoot('.minecraft-Java'),
  bedrockDir: joinRoot('.minecraft-Bedrock'),
  bedrockDataDir: client.bootstrapInfo.value?.bedrockDataDefault || joinRoot('.minecraft-Bedrock/com.mojang'),
  runtimeDir: joinRoot('ACL/runtimes'),
}))
const memoryRecommendedMb = computed(() => {
  const recommended = client.bootstrapInfo.value?.memoryRecommendedMb
  return typeof recommended === 'number' && recommended > 0 ? Math.round(recommended) : 4096
})
const memorySliderMax = computed(() => {
  const total = client.bootstrapInfo.value?.memoryTotalMb
  const base = typeof total === 'number' && total > 0 ? total : 16384
  return Math.min(65536, Math.max(4096, Math.round(base / 256) * 256))
})
const memoryAvailableCapMb = computed(() => {
  const total = client.bootstrapInfo.value?.memoryTotalMb ?? 0
  const available = client.bootstrapInfo.value?.memoryAvailableMb ?? 0
  if (total <= 0 || available <= 0) return 65536
  const reserve = Math.max(512, Math.round(total * 0.08))
  const usable = Math.max(512, available - reserve)
  return Math.min(65536, Math.max(512, Math.floor(usable / 64) * 64))
})
const memoryPresetLimitMb = computed(() => Math.min(memorySliderMax.value, memoryAvailableCapMb.value))
const managedDirectories = computed(() => {
  const dirs = client.bootstrapInfo.value?.dirs ?? []
  const allowed = runtimeLayerSupported.value
    ? visibleDirectories
    : visibleDirectories.filter((id) => id !== 'runtimeHome')
  const rows = dirs
    .filter((item) => allowed.includes(item.id))
    .map((item) => ({ id: item.id, path: item.path, label: directoryLabels[item.id] ?? item.id }))
  return rows.sort((left, right) => allowed.indexOf(left.id) - allowed.indexOf(right.id))
})
const bedrockDirectoryOrder = ['bedrockHome', 'bedrockVersions', 'bedrockData', 'bedrockWorlds', 'bedrockBehaviorPacks', 'bedrockResourcePacks', 'bedrockSkinPacks', 'bedrockLogs']
const bedrockDirectoryLabels: Record<string, string> = {
  bedrockHome: '根目录',
  bedrockVersions: '版本目录',
  bedrockData: '游戏数据目录',
  bedrockWorlds: '世界存档目录',
  bedrockBehaviorPacks: '行为包目录',
  bedrockResourcePacks: '资源包目录',
  bedrockSkinPacks: '皮肤包目录',
  bedrockLogs: '日志目录',
}
const bedrockDirectories = computed(() => {
  const dirs = client.bootstrapInfo.value?.dirs ?? []
  return dirs
    .filter((item) => bedrockDirectoryOrder.includes(item.id))
    .map((item) => ({ id: item.id, path: item.path, label: bedrockDirectoryLabels[item.id] ?? item.id }))
    .sort((left, right) => bedrockDirectoryOrder.indexOf(left.id) - bedrockDirectoryOrder.indexOf(right.id))
})
const bedrockPackQuickLinks = computed(() =>
  bedrockDirectories.value.filter((entry) => ['bedrockResourcePacks', 'bedrockBehaviorPacks', 'bedrockSkinPacks'].includes(entry.id)),
)
const bedrockCompatibility = computed(() => client.bedrockCompatibility.value)
const bedrockCompatBusy = ref(false)
const bedrockCompatNotice = ref('')
const bedrockCompatError = ref('')
const bedrockCompatStatus = computed(() => {
  const compat = bedrockCompatibility.value
  if (!compat) return '未检测'
  if (compat.ready) return '已就绪'
  if (compat.state === 'incomplete') return '需要修复'
  return '未安装'
})
async function refreshBedrockStatus(): Promise<void> {
  if (bedrockCompatBusy.value) return
  bedrockCompatBusy.value = true
  bedrockCompatNotice.value = ''
  bedrockCompatError.value = ''
  try {
    await client.refreshBedrockCompatibility()
    bedrockCompatNotice.value = '兼容层状态已刷新'
  } catch (cause) {
    bedrockCompatError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    bedrockCompatBusy.value = false
  }
}
async function installBedrockStatus(): Promise<void> {
  if (bedrockCompatBusy.value) return
  bedrockCompatBusy.value = true
  bedrockCompatNotice.value = ''
  bedrockCompatError.value = ''
  try {
    await client.installBedrockRuntime(false)
    bedrockCompatNotice.value = '兼容层已安装'
  } catch (cause) {
    bedrockCompatError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    bedrockCompatBusy.value = false
  }
}
const dirty = computed(() => {
  const current = client.config.value
  const memoryChanged =
    memoryAutoInput.value !== current.memoryAuto || (!memoryAutoInput.value && Number(memoryInput.value) !== current.memoryMb)
  const windowChanged =
    windowModeInput.value !== current.windowMode ||
    Number(windowWidthInput.value) !== current.windowWidth ||
    Number(windowHeightInput.value) !== current.windowHeight
  const bedrockWindowChanged =
    bedrockWindowModeInput.value !== current.bedrockWindowMode ||
    Number(bedrockWindowWidthInput.value) !== current.bedrockWindowWidth ||
    Number(bedrockWindowHeightInput.value) !== current.bedrockWindowHeight
  return (
    memoryChanged ||
    languageInput.value !== launcherLanguage.value ||
    javaPathInput.value.trim() !== current.javaPath ||
    storageDraft.javaDir.trim() !== (current.javaDir || storageDefaults.value.javaDir) ||
    storageDraft.bedrockDir.trim() !== (current.bedrockDir || storageDefaults.value.bedrockDir) ||
    storageDraft.bedrockDataDir.trim() !== (current.bedrockDataDir || storageDefaults.value.bedrockDataDir) ||
    storageDraft.runtimeDir.trim() !== (current.runtimeDir || storageDefaults.value.runtimeDir) ||
    autoDownloadJavaInput.value !== current.autoDownloadJava ||
    jvmArgsInput.value.trim() !== current.jvmArgs ||
    gameArgsInput.value.trim() !== current.gameArgs ||
    autoChineseInput.value !== (current.gameLanguage !== 'en_us') ||
    disableJavaLaunchWrapperInput.value !== current.disableJavaLaunchWrapper ||
    disableLwjglUnsafeAgentInput.value !== current.disableLwjglUnsafeAgent ||
    useHighPerformanceGpuInput.value !== current.useHighPerformanceGpu ||
    versionIsolationInput.value !== current.versionIsolation ||
    versionIsolationModeInput.value !== current.versionIsolationMode ||
    processPriorityInput.value !== current.processPriority ||
    minimizeOnLaunchInput.value !== current.minimizeOnLaunch ||
    minimizeOnCloseInput.value !== current.minimizeOnClose ||
    windowChanged ||
    bedrockWindowChanged ||
    verifyBeforeLaunchInput.value !== current.verifyBeforeLaunch ||
    autoSelectAfterInstallInput.value !== current.autoSelectAfterInstall ||
    downloadConcurrencyInput.value !== current.downloadConcurrency ||
    downloadSpeedLimitInput.value !== current.downloadSpeedLimitKbps ||
    updateChannelInput.value !== current.updateChannel ||
    autoCheckUpdatesInput.value !== current.autoCheckUpdates ||
    backupRetentionInput.value !== current.backupRetention
  )
})

const javaDetectionLabel = computed(() => {
  const detection = client.javaDetection.value
  if (!detection) {
    return ''
  }
  if (!detection.available) {
    return `未找到可用的 Java：${detection.path}`
  }
  const prefix = detection.source === 'managed' ? '自动配置 Java' : detection.source === 'system' ? '系统 Java' : 'Java'
  return `${prefix} ${detection.version}，主版本 ${detection.major}`
})

const javaCandidates = computed(() => client.javaDetection.value?.candidates ?? [])
const javaPickerOpen = ref(false)
const javaPickerBox = ref<HTMLElement | null>(null)
const activeJavaCandidate = computed(() =>
  javaCandidates.value.find((item) => item.path.toLowerCase() === javaPathInput.value.trim().toLowerCase()) ?? null,
)
const javaSelectionLabel = computed(() => {
  const item = activeJavaCandidate.value
  return item ? `Java ${item.major} (${item.version})` : '自动选择'
})

function toggleJavaPicker(): void {
  if (detecting.value || saving.value) {
    return
  }
  javaPickerOpen.value = !javaPickerOpen.value
}

function closeJavaPickerOnOutside(event: PointerEvent): void {
  if (!javaPickerOpen.value) {
    return
  }
  const target = event.target instanceof Node ? event.target : null
  if (javaPickerBox.value && target && javaPickerBox.value.contains(target)) {
    return
  }
  javaPickerOpen.value = false
}

async function chooseJavaRuntime(path: string): Promise<void> {
  javaPathInput.value = path
  javaPickerOpen.value = false
  await detectJavaRuntime()
}

const currentUpdate = computed(() => client.appUpdate.value)
const updateStatusText = computed(() => {
  const result = currentUpdate.value
  if (!result || result.status === 'idle') {
    return '尚未检查'
  }
  if (result.status === 'checking') {
    return '正在检查更新'
  }
  if (result.status === 'update-available') {
    return result.message || `发现新版本 ${result.latestVersion}`
  }
  if (result.message) {
    return result.message
  }
  return result.status === 'up-to-date' ? '当前已是最新版本' : '检查更新未完成'
})
const updateCheckedLabel = computed(() => {
  const result = currentUpdate.value
  if (!result?.checkedAt || result.status === 'idle' || result.status === 'checking') {
    return '尚未检查'
  }
  const date = new Date(result.checkedAt)
  const hours = String(date.getHours()).padStart(2, '0')
  const minutes = String(date.getMinutes()).padStart(2, '0')
  return `上次检查 ${hours}:${minutes}`
})
const canOpenUpdateDownload = computed(() => {
  const result = currentUpdate.value
  return result?.status === 'update-available' && result.downloadUrl.length > 0
})

function syncFromConfig(): void {
  const value = client.config.value
  javaPathInput.value = value.javaPath
  storageDraft.javaDir = value.javaDir || storageDefaults.value.javaDir
  storageDraft.bedrockDir = value.bedrockDir || storageDefaults.value.bedrockDir
  storageDraft.bedrockDataDir = value.bedrockDataDir || storageDefaults.value.bedrockDataDir
  storageDraft.runtimeDir = value.runtimeDir || storageDefaults.value.runtimeDir
  autoDownloadJavaInput.value = value.autoDownloadJava
  memoryInput.value = value.memoryMb
  memoryAutoInput.value = value.memoryAuto
  jvmArgsInput.value = value.jvmArgs
  gameArgsInput.value = value.gameArgs
  autoChineseInput.value = value.gameLanguage !== 'en_us'
  disableJavaLaunchWrapperInput.value = value.disableJavaLaunchWrapper
  disableLwjglUnsafeAgentInput.value = value.disableLwjglUnsafeAgent
  useHighPerformanceGpuInput.value = value.useHighPerformanceGpu
  versionIsolationInput.value = value.versionIsolation
  versionIsolationModeInput.value = value.versionIsolationMode
  processPriorityInput.value = value.processPriority
  minimizeOnLaunchInput.value = value.minimizeOnLaunch
  minimizeOnCloseInput.value = value.minimizeOnClose
  windowModeInput.value = value.windowMode
  windowWidthInput.value = value.windowWidth
  windowHeightInput.value = value.windowHeight
  bedrockWindowModeInput.value = value.bedrockWindowMode
  bedrockWindowWidthInput.value = value.bedrockWindowWidth
  bedrockWindowHeightInput.value = value.bedrockWindowHeight
  verifyBeforeLaunchInput.value = value.verifyBeforeLaunch
  autoSelectAfterInstallInput.value = value.autoSelectAfterInstall
  downloadConcurrencyInput.value = value.downloadConcurrency
  downloadSpeedLimitInput.value = value.downloadSpeedLimitKbps
  updateChannelInput.value = value.updateChannel
  autoCheckUpdatesInput.value = value.autoCheckUpdates
  backupRetentionInput.value = value.backupRetention
  languageInput.value = launcherLanguage.value
}

function changeLauncherLanguage(language: LauncherLanguage): void {
  languageInput.value = language
}

function disarmReset(): void {
  resetArmed.value = false
  if (resetTimer !== undefined) {
    window.clearTimeout(resetTimer)
    resetTimer = undefined
  }
}

function handleMinimizeOnCloseChange(event: Event): void {
  const target = event.target as HTMLInputElement
  if (target.checked) {
    minimizeOnCloseInput.value = true
    return
  }
  target.checked = true
  confirmCloseMinimize.value = true
}

function confirmDisableMinimizeOnClose(): void {
  minimizeOnCloseInput.value = false
  confirmCloseMinimize.value = false
}

function revealSettingsPanel(): void {
  void nextTick(() => {
    const panel = settingsPanel.value
    if (!panel) {
      return
    }
    for (const animation of panel.getAnimations()) {
      if (animation.id === 'acl-list-reveal') {
        animation.cancel()
      }
    }
    panel.style.opacity = ''
    panel.style.transform = ''
  })
}

async function setDefaultEdition(edition: 'last' | 'java' | 'bedrock'): Promise<void> {
  try {
    const target: 'java' | 'bedrock' =
      edition === 'last' ? (client.config.value.lastEdition === 'bedrock' ? 'bedrock' : 'java') : edition
    await client.updateConfig({ startupEdition: edition, edition: target })
  } catch (cause) {
    error.value = cause instanceof Error ? cause.message : String(cause)
  }
}

function selectCategory(id: SettingsCategory): void {
  if (activeCategory.value === id) {
    return
  }
  activeCategory.value = id
  revealSettingsPanel()
}

watch(
  () => client.activeNav.value,
  (next, previous) => {
    if (next === 'settings' && previous !== 'settings') {
      revealSettingsPanel()
      void client.refreshSystemMemory()
    }
  },
  { flush: 'post' },
)

function handleSettingsOpen(event: Event): void {
  const category = (event as CustomEvent<{ category?: string }>).detail?.category
  const intentCategory = pendingSettingsIntent.value?.category
  const target = category || intentCategory
  const allowed: SettingsCategory[] = ['launch', 'download', 'java', 'bedrock', 'language', 'update', 'data', 'tools', 'about']
  if (target && allowed.includes(target as SettingsCategory)) {
    activeCategory.value = target as SettingsCategory
    revealSettingsPanel()
  }
}

watch(
  pendingSettingsIntent,
  (intent) => {
    const allowed: SettingsCategory[] = ['launch', 'download', 'java', 'bedrock', 'language', 'update', 'data', 'tools', 'about']
    if (intent && allowed.includes(intent.category)) {
      activeCategory.value = intent.category
      revealSettingsPanel()
    }
  },
  { immediate: true },
)

onMounted(() => {
  syncFromConfig()
  window.addEventListener('acl:settings-open', handleSettingsOpen)
  document.addEventListener('pointerdown', closeJavaPickerOnOutside, true)
  if (client.activeNav.value === 'settings') {
    revealSettingsPanel()
  }
  if (!client.javaDetection.value) {
    void client.detectJava().catch(() => undefined)
  }
  if (client.accounts.value.microsoft.oauthConfigured) {
    void client.refreshAccounts().catch(() => undefined)
  }
  void client.refreshSystemMemory()
  window.clearInterval(memoryTimer)
  memoryTimer = window.setInterval(() => {
    if (client.activeNav.value !== 'settings' || document.visibilityState === 'hidden') {
      return
    }
    void client.refreshSystemMemory()
  }, 30000)
})

onBeforeUnmount(() => {
  window.removeEventListener('acl:settings-open', handleSettingsOpen)
  document.removeEventListener('pointerdown', closeJavaPickerOnOutside, true)
  if (memoryTimer !== undefined) {
    window.clearInterval(memoryTimer)
    memoryTimer = undefined
  }
  if (noticeTimer !== undefined) {
    window.clearTimeout(noticeTimer)
  }
  if (resetTimer !== undefined) {
    window.clearTimeout(resetTimer)
  }
})

function showSaved(message: string): void {
  notice.value = message
  error.value = ''
  if (noticeTimer !== undefined) {
    window.clearTimeout(noticeTimer)
  }
  noticeTimer = window.setTimeout(() => {
    notice.value = ''
  }, 3200)
}

function validateArgs(raw: string, label: string): string {
  if (raw.length > 512) {
    return `${label}不能超过 512 个字符`
  }
  if (/[\r\n\0]/.test(raw)) {
    return `${label}不能包含换行`
  }
  let quote = ''
  for (const char of raw) {
    if (quote) {
      if (char === quote) {
        quote = ''
      }
    } else if (char === '"' || char === "'") {
      quote = char
    }
  }
  if (quote) {
    return `${label}中的引号需要成对闭合`
  }
  return ''
}

function validateJvmArgs(raw: string): string {
  return validateArgs(raw, 'JVM 参数')
}

function validate(): string {
  if (!memoryAutoInput.value) {
    const memory = Number(memoryInput.value)
    if (!Number.isInteger(memory) || memory < 512 || memory > 65536) {
      return '内存必须是 512 到 65536 MB 之间的整数'
    }
  }
  const width = Number(windowWidthInput.value)
  const height = Number(windowHeightInput.value)
  if (windowModeInput.value === 'custom') {
    if (!Number.isInteger(width) || width < 320 || width > 7680) {
      return '窗口宽度必须是 320 到 7680 之间的整数'
    }
    if (!Number.isInteger(height) || height < 240 || height > 4320) {
      return '窗口高度必须是 240 到 4320 之间的整数'
    }
  }
  const bedrockWidth = Number(bedrockWindowWidthInput.value)
  const bedrockHeight = Number(bedrockWindowHeightInput.value)
  if (bedrockWindowModeInput.value === 'custom') {
    if (!Number.isInteger(bedrockWidth) || bedrockWidth < 320 || bedrockWidth > 7680) {
      return '窗口宽度必须是 320 到 7680 之间的整数'
    }
    if (!Number.isInteger(bedrockHeight) || bedrockHeight < 240 || bedrockHeight > 4320) {
      return '窗口高度必须是 240 到 4320 之间的整数'
    }
  }
  if (!Number.isInteger(downloadConcurrencyInput.value) || downloadConcurrencyInput.value < 1 || downloadConcurrencyInput.value > 128) {
    return '下载并发必须是 1 到 128 之间的整数'
  }
  if (
    !Number.isInteger(Number(downloadSpeedLimitInput.value)) ||
    Number(downloadSpeedLimitInput.value) < 0 ||
    Number(downloadSpeedLimitInput.value) > 102400
  ) {
    return '下载限速必须是 0 到 102400 KB/s 之间的整数'
  }
  if (backupRetentionInput.value < 0 || backupRetentionInput.value > 20) {
    return '备份保留数量必须是 0 到 20 之间的整数'
  }
  const jvmError = validateJvmArgs(jvmArgsInput.value.trim())
  if (jvmError) {
    return jvmError
  }
  for (const row of visibleStorageRows.value) {
    const value = storageDraft[row.key].trim()
    if (value && !isAbsoluteStoragePath(value)) {
      return `${row.label}必须填写绝对路径`
    }
  }
  return validateArgs(gameArgsInput.value.trim(), '游戏参数')
}

function isAbsoluteStoragePath(value: string): boolean {
  return value.startsWith('/') || value.startsWith('\\\\') || /^[A-Za-z]:[\\/]/.test(value)
}

function storagePayload(field: StorageField): string {
  const value = storageDraft[field].trim()
  return !value || value === storageDefaults.value[field] ? '' : value
}

function resetStorage(field: StorageField): void {
  storageDraft[field] = storageDefaults.value[field]
}

function openStorage(row: { key: StorageField; label: string; dirId: string }): void {
  const draft = storageDraft[row.key].trim()
  const target = isAbsoluteStoragePath(draft) ? draft : resolvedDirectories.value[row.dirId] || ''
  void openManagedPath(target, row.label)
}

async function pickStorage(row: { key: StorageField; label: string; pickerTitle: string }): Promise<void> {
  error.value = ''
  try {
    const selected = await client.pickDirectory(row.pickerTitle)
    if (selected) {
      storageDraft[row.key] = selected
    }
  } catch (cause) {
    error.value = cause instanceof Error ? cause.message : String(cause)
  }
}

function setVersionIsolationMode(value: string): void {
  const mode = value as 'off' | 'moddable' | 'non_release' | 'moddable_non_release' | 'all'
  versionIsolationModeInput.value = mode
  versionIsolationInput.value = mode !== 'off'
}

function persistToggle(key: 'verifyBeforeLaunch' | 'versionIsolation', value: boolean): void {
  if (key === 'verifyBeforeLaunch') {
    verifyBeforeLaunchInput.value = value
  } else {
    versionIsolationInput.value = value
  }
}

async function saveSettings(): Promise<boolean> {
  error.value = ''
  if (!memoryAutoInput.value && Number(memoryInput.value) > memoryAvailableCapMb.value) {
    memoryInput.value = memoryAvailableCapMb.value
  }
  const invalid = validate()
  if (invalid) {
    error.value = invalid
    return false
  }
  saving.value = true
  disarmReset()
  const previousChannel = client.config.value.updateChannel
  try {
    await client.updateConfig({
      memoryMb: Number(memoryInput.value),
      memoryAuto: memoryAutoInput.value,
      javaPath: javaPathInput.value.trim(),
      javaDir: storagePayload('javaDir'),
      bedrockDir: storagePayload('bedrockDir'),
      bedrockDataDir: storagePayload('bedrockDataDir'),
      runtimeDir: runtimeLayerSupported.value ? storagePayload('runtimeDir') : client.config.value.runtimeDir,
      autoDownloadJava: autoDownloadJavaInput.value,
      jvmArgs: jvmArgsInput.value.trim(),
      gameArgs: gameArgsInput.value.trim(),
      disableJavaLaunchWrapper: disableJavaLaunchWrapperInput.value,
      disableLwjglUnsafeAgent: disableLwjglUnsafeAgentInput.value,
      useHighPerformanceGpu: useHighPerformanceGpuInput.value,
      gameLanguage: autoChineseInput.value ? 'zh_cn' : 'en_us',
      versionIsolation: versionIsolationModeInput.value !== 'off',
      versionIsolationMode: versionIsolationModeInput.value,
      processPriority: processPriorityInput.value,
      minimizeOnLaunch: minimizeOnLaunchInput.value,
      minimizeOnClose: minimizeOnCloseInput.value,
      windowMode: windowModeInput.value,
      windowWidth: Number(windowWidthInput.value),
      windowHeight: Number(windowHeightInput.value),
      bedrockWindowMode: bedrockWindowModeInput.value,
      bedrockWindowWidth: Number(bedrockWindowWidthInput.value),
      bedrockWindowHeight: Number(bedrockWindowHeightInput.value),
      verifyBeforeLaunch: verifyBeforeLaunchInput.value,
      autoSelectAfterInstall: autoSelectAfterInstallInput.value,
      downloadConcurrency: Number(downloadConcurrencyInput.value),
      downloadSpeedLimitKbps: Number(downloadSpeedLimitInput.value),
      updateChannel: updateChannelInput.value,
      autoCheckUpdates: autoCheckUpdatesInput.value,
      backupRetention: backupRetentionInput.value,
    })
    const nextLanguage = languageInput.value
    if (nextLanguage !== launcherLanguage.value) {
      setLauncherLanguage(nextLanguage)
    }
    syncFromConfig()
    languageInput.value = nextLanguage
    if (autoCheckUpdatesInput.value && updateChannelInput.value !== previousChannel) {
      void client.checkAppUpdate(updateChannelInput.value)
    }
    showSaved('设置已保存')
    return true
  } catch (cause) {
    error.value = cause instanceof Error ? cause.message : String(cause)
    return false
  } finally {
    saving.value = false
  }
}

async function detectJavaRuntime(): Promise<void> {
  error.value = ''
  javaPathInput.value = javaPathInput.value.trim()
  detecting.value = true
  try {
    await client.updateConfig({ javaPath: javaPathInput.value })
    await client.detectJava()
    const detection = client.javaDetection.value
    if (detection?.available) {
      showSaved(`Java ${detection.version} 可用`)
    } else {
      showSaved('未检测到 Java')
    }
  } catch (cause) {
    error.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    detecting.value = false
  }
}

async function applyDefaults(): Promise<void> {
  saving.value = true
  try {
    await client.updateConfig({ ...defaultSettings })
    syncFromConfig()
    if (autoCheckUpdatesInput.value) {
      void client.checkAppUpdate(updateChannelInput.value)
    }
    showSaved('已恢复默认设置')
  } catch (cause) {
    error.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    saving.value = false
  }
}

function resetDefaults(): void {
  error.value = ''
  if (!resetArmed.value) {
    resetArmed.value = true
    if (resetTimer !== undefined) {
      window.clearTimeout(resetTimer)
    }
    resetTimer = window.setTimeout(() => {
      resetArmed.value = false
      resetTimer = undefined
    }, 4000)
    return
  }
  disarmReset()
  void applyDefaults()
}

function setMemoryPreset(value: number): void {
  memoryInput.value = Math.min(value, memoryPresetLimitMb.value)
}

function setMemoryFromRange(event: Event): void {
  memoryInput.value = Number((event.target as HTMLInputElement).value)
}

function setConcurrencyFromRange(event: Event): void {
  downloadConcurrencyInput.value = Number((event.target as HTMLInputElement).value)
}

function setSpeedLimitPreset(value: number): void {
  downloadSpeedLimitInput.value = value
}

function setProcessPriority(value: string): void {
  processPriorityInput.value = value as ProcessPriority
}

async function checkUpdates(): Promise<void> {
  error.value = ''
  try {
    await client.checkAppUpdate(updateChannelInput.value)
  } catch (cause) {
    error.value = cause instanceof Error ? cause.message : String(cause)
  }
}

async function openUpdateDownload(): Promise<void> {
  if (!currentUpdate.value?.downloadUrl) {
    error.value = '更新包地址尚未配置'
    return
  }
  error.value = ''
  client.showUpdateDialog('available')
}

async function openManagedPath(path: string, label: string): Promise<void> {
  if (!path) {
    return
  }
  error.value = ''
  try {
    const result = await client.openManagedDirectory(path)
    if (result.ok) {
      showSaved(`已打开${label}`)
    } else {
      error.value = result.message
    }
  } catch (cause) {
    error.value = cause instanceof Error ? cause.message : String(cause)
  }
}
</script>

<template>
  <section class="settings-page" aria-label="设置">
    <header class="settings-head">
      <div>
        <h1 class="settings-head__title">{{ aboutCopy.pageTitle }}</h1>
      </div>
    </header>

    <div class="settings-body">
      <nav class="settings-nav" aria-label="设置分类">
        <button
          v-for="item in categories"
          :key="item.id"
          class="settings-nav__item"
          :class="{ 'is-active': activeCategory === item.id }"
          type="button"
          :aria-current="activeCategory === item.id ? 'page' : undefined"
          @click="selectCategory(item.id)"
        >
          <AclIcon :name="item.icon" :size="16" />
          <span>{{ item.label }}</span>
        </button>
      </nav>

      <div ref="settingsPanel" class="settings-panel">
        <template v-if="activeCategory === 'java'">
          <section class="settings-group">
            <h2 class="settings-group__title">Java 运行环境</h2>
            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">Java 运行环境</h3>
              </div>
              <div class="setting-row__control">
                <div class="java-select-row">
                <div ref="javaPickerBox" class="java-select" :class="{ 'is-open': javaPickerOpen }">
                  <button
                    id="settings-java-path"
                    class="java-select__trigger"
                    type="button"
                    :disabled="detecting || saving"
                    aria-haspopup="listbox"
                    :aria-expanded="javaPickerOpen"
                    @click="toggleJavaPicker"
                  >
                    <span class="java-select__value">{{ javaSelectionLabel }}</span>
                    <AclIcon name="chevron_down_20_regular" :size="14" class="java-select__chevron" :class="{ 'is-open': javaPickerOpen }" />
                  </button>
                  <Transition name="java-select-menu">
                    <div v-if="javaPickerOpen" class="java-select__menu" role="listbox" aria-label="Java 运行环境">
                      <button
                        class="java-option"
                        :class="{ 'is-active': !activeJavaCandidate }"
                        type="button"
                        role="option"
                        :aria-selected="!activeJavaCandidate"
                        @click="chooseJavaRuntime('')"
                      >
                        <span class="java-option__name">自动选择</span>
                        <AclIcon v-if="!activeJavaCandidate" name="checkmark_16_regular" :size="13" />
                      </button>
                      <button
                        v-for="item in javaCandidates"
                        :key="item.path"
                        class="java-option"
                        :class="{ 'is-active': activeJavaCandidate?.path === item.path }"
                        type="button"
                        role="option"
                        :aria-selected="activeJavaCandidate?.path === item.path"
                        @click="chooseJavaRuntime(item.path)"
                      >
                        <span class="java-option__copy">
                          <span class="java-option__name">Java {{ item.major }} ({{ item.version }})</span>
                          <span class="java-option__path">{{ item.path }}</span>
                        </span>
                        <AclIcon v-if="activeJavaCandidate?.path === item.path" name="checkmark_16_regular" :size="13" />
                      </button>
                    </div>
                  </Transition>
                </div>
                <button class="secondary-button java-detect-button" type="button" :disabled="detecting || saving" @click="detectJavaRuntime">
                  <AclIcon name="plug_connected_20_regular" :size="14" />
                  <span>{{ detecting ? '检测中' : '检测' }}</span>
                </button>
                </div>
                <p v-if="client.javaDetection.value" class="detect-result" :class="{ 'is-ok': client.javaDetection.value.available }">
                  <AclIcon v-if="client.javaDetection.value.available" name="checkmark_16_regular" :size="13" />
                  <AclIcon v-else name="info_16_regular" :size="13" />
                  <span>{{ javaDetectionLabel }}</span>
                </p>
              </div>
            </div>

            <div class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">自动下载 Java</h3>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <HoverTip text="本地缺少匹配的 Java 时自动下载对应运行时">
                  <label class="switch">
                    <input id="settings-auto-download-java" v-model="autoDownloadJavaInput" type="checkbox" />
                    <span class="switch__track" aria-hidden="true"><span class="switch__thumb" /></span>
                  </label>
                </HoverTip>
              </div>
            </div>

            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">游戏内存</h3>
              </div>
              <div class="setting-row__control">
                <div class="memory-mode segmented" role="group" aria-label="内存分配方式">
                  <button
                    id="settings-memory-auto"
                    class="memory-mode__option choice-segment__option"
                    :class="{ 'is-active': memoryAutoInput }"
                    type="button"
                    :aria-pressed="memoryAutoInput"
                    @click="memoryAutoInput = true"
                  >
                    <AclIcon name="arrow_clockwise_20_regular" :size="13" />
                    <span>自动分配</span>
                  </button>
                  <button
                    id="settings-memory-manual"
                    class="memory-mode__option choice-segment__option"
                    :class="{ 'is-active': !memoryAutoInput }"
                    type="button"
                    :aria-pressed="!memoryAutoInput"
                    @click="memoryAutoInput = false"
                  >
                    <AclIcon name="settings_24_regular" :size="13" />
                    <span>手动设置</span>
                  </button>
                </div>
                <div v-if="memoryAutoInput" class="memory-auto-summary">
                  <div class="memory-auto-summary__value">
                    <strong>{{ memoryRecommendedMb }}</strong>
                    <span>MB</span>
                  </div>

                </div>
                <template v-else>
                  <div class="input-row memory-manual-row">
                    <input
                      id="settings-memory"
                      v-model.number="memoryInput"
                      class="field__input field__input--number"
                      type="number"
                      min="512"
                      max="65536"
                      step="256"
                    />
                    <div class="preset-row" role="group" aria-label="内存预设">
                      <button
                        v-for="preset in memoryPresets"
                        :key="preset"
                        class="preset-chip"
                        :class="{ 'is-active': memoryInput === preset }"
                        type="button"
                        :disabled="preset > memoryPresetLimitMb"
                        :aria-pressed="memoryInput === preset"
                        @click="setMemoryPreset(preset)"
                      >
                        {{ preset >= 1024 ? `${preset / 1024} GB` : `${preset} MB` }}
                      </button>
                    </div>
                  </div>
                  <div class="slider-row">
                    <input
                      id="settings-memory-slider"
                      class="range-input"
                      type="range"
                      min="512"
                      :max="memorySliderMax"
                      step="256"
                      :value="memoryInput"
                      aria-label="内存滑块"
                      @input="setMemoryFromRange"
                    />
                    <span class="range-value">{{ memoryInput }} MB</span>
                  </div>
                  <span class="memory-cap-hint">当前可用上限 {{ memoryAvailableCapMb }} MB，超出时自动下调</span>
                </template>
              </div>
            </div>

            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">JVM 参数</h3>
              </div>
              <div class="setting-row__control">
                <input
                  id="settings-jvm-args"
                  v-model="jvmArgsInput"
                  class="field__input field__input--mono"
                  type="text"
                  maxlength="512"
                  placeholder="-XX:+UseG1GC -Dfile.encoding=UTF-8"
                  aria-label="JVM 参数"
                  autocomplete="off"
                  spellcheck="false"
                />
              </div>
            </div>

            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">游戏参数</h3>
              </div>
              <div class="setting-row__control">
                <input
                  id="settings-game-args"
                  v-model="gameArgsInput"
                  class="field__input field__input--mono"
                  type="text"
                  maxlength="512"
                  placeholder="--demo"
                  aria-label="游戏参数"
                  autocomplete="off"
                  spellcheck="false"
                />
              </div>
            </div>

            <div class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">禁用 Java Launch Wrapper</h3>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <HoverTip text="不使用启动器生成的启动包装类，部分环境出现启动异常时可开启">
                  <label class="check-option">
                    <input id="settings-disable-java-launch-wrapper" v-model="disableJavaLaunchWrapperInput" type="checkbox" aria-label="禁用 Java Launch Wrapper" />
                    <span class="check-option__box" aria-hidden="true"><AclIcon name="checkmark_16_regular" :size="12" /></span>
                  </label>
                </HoverTip>
              </div>
            </div>

            <div class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">禁用 LWJGL Unsafe Agent</h3>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <HoverTip text="关闭 LWJGL 的 Unsafe 内存访问方式，部分显卡驱动下更稳定，通常无需开启">
                  <label class="check-option">
                    <input id="settings-disable-lwjgl-unsafe-agent" v-model="disableLwjglUnsafeAgentInput" type="checkbox" aria-label="禁用 LWJGL Unsafe Agent" />
                    <span class="check-option__box" aria-hidden="true"><AclIcon name="checkmark_16_regular" :size="12" /></span>
                  </label>
                </HoverTip>
              </div>
            </div>

            <div class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">使用高性能显卡</h3>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <HoverTip text="双显卡设备上让游戏使用独立显卡运行，建议保持开启">
                  <label class="check-option">
                    <input id="settings-use-high-performance-gpu" v-model="useHighPerformanceGpuInput" type="checkbox" aria-label="使用高性能显卡" />
                    <span class="check-option__box" aria-hidden="true"><AclIcon name="checkmark_16_regular" :size="12" /></span>
                  </label>
                </HoverTip>
              </div>
            </div>

            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">版本隔离</h3>
              </div>
              <div class="setting-row__control">
                <AclSelect
                  id="settings-version-isolation"
                  :model-value="versionIsolationModeInput"
                  :options="versionIsolationOptions"
                  label="版本隔离"
                  @update:model-value="setVersionIsolationMode"
                />
              </div>
            </div>

            <div class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">游戏语言</h3>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <label class="check-option">
                  <input id="settings-auto-chinese" v-model="autoChineseInput" type="checkbox" />
                  <span class="check-option__box" aria-hidden="true"><AclIcon name="checkmark_16_regular" :size="12" /></span>
                  <span>自动设置为中文</span>
                </label>
              </div>
            </div>

            <div class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">进程优先级</h3>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <AclSelect
                  id="settings-process-priority"
                  :model-value="processPriorityInput"
                  :options="priorityOptions"
                  label="进程优先级"
                  @update:model-value="setProcessPriority"
                />
              </div>
            </div>
          </section>

          <section class="settings-group">
            <h2 class="settings-group__title">Java 版启动</h2>
            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">游戏窗口</h3>
              </div>
              <div class="setting-row__control">
                <div class="segmented" role="group" aria-label="游戏窗口模式">
                  <button
                    id="settings-window-default"
                    class="choice-segment__option"
                    :class="{ 'is-active': windowModeInput === 'default' }"
                    type="button"
                    :aria-pressed="windowModeInput === 'default'"
                    @click="windowModeInput = 'default'"
                  >
                    默认
                  </button>
                  <button
                    id="settings-window-custom"
                    class="choice-segment__option"
                    :class="{ 'is-active': windowModeInput === 'custom' }"
                    type="button"
                    :aria-pressed="windowModeInput === 'custom'"
                    @click="windowModeInput = 'custom'"
                  >
                    自定义
                  </button>
                  <button
                    id="settings-window-fullscreen"
                    class="choice-segment__option"
                    :class="{ 'is-active': windowModeInput === 'fullscreen' }"
                    type="button"
                    :aria-pressed="windowModeInput === 'fullscreen'"
                    @click="windowModeInput = 'fullscreen'"
                  >
                    全屏
                  </button>
                </div>
                <div v-if="windowModeInput === 'custom'" class="window-size-row">
                  <label class="window-size-field">
                    <span>宽</span>
                    <input
                      id="settings-window-width"
                      v-model.number="windowWidthInput"
                      class="field__input field__input--number"
                      type="number"
                      min="320"
                      max="7680"
                      step="10"
                    />
                  </label>
                  <span class="window-size-separator">x</span>
                  <label class="window-size-field">
                    <span>高度</span>
                    <input
                      id="settings-window-height"
                      v-model.number="windowHeightInput"
                      class="field__input field__input--number"
                      type="number"
                      min="240"
                      max="4320"
                      step="10"
                    />
                  </label>
                  <div class="preset-row" role="group" aria-label="窗口尺寸预设">
                    <button class="preset-chip" type="button" @click="windowWidthInput = 1280; windowHeightInput = 720">720p</button>
                    <button class="preset-chip" type="button" @click="windowWidthInput = 1920; windowHeightInput = 1080">1080p</button>
                    <button class="preset-chip" type="button" @click="windowWidthInput = 2560; windowHeightInput = 1440">2K</button>
                  </div>
                </div>
              </div>
            </div>
            <div class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">启动前校验</h3>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <HoverTip text="启动前校验游戏文件，约需几秒">
                  <label class="switch">
                    <input
                      id="settings-verify-before-launch"
                      v-model="verifyBeforeLaunchInput"
                      type="checkbox"
                      @change="persistToggle('verifyBeforeLaunch', verifyBeforeLaunchInput)"
                    />
                    <span class="switch__track" aria-hidden="true"><span class="switch__thumb" /></span>
                  </label>
                </HoverTip>
              </div>
            </div>
          </section>
          <section class="settings-group">
            <h2 class="settings-group__title">Java 版管理</h2>
            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">披风注入</h3>
              </div>
              <div class="setting-row__control">
                <HoverTip text="Fabric / Quilt 启动时自动写入披风，皮肤与披风在皮肤库中切换">
                  <button class="storage-path__button" type="button" @click="client.navigate('skins')">打开皮肤库</button>
                </HoverTip>
              </div>
            </div>
            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">版本内容目录</h3>
              </div>
              <div class="setting-row__control">
                <HoverTip text="快速打开模组、资源包、光影包与存档目录">
                <div class="bedrock-settings-actions">
                  <button class="storage-path__button" type="button" @click="openManagedPath(resolvedDirectories.javaMods || '', '模组目录')">模组</button>
                  <button class="storage-path__button" type="button" @click="openManagedPath(resolvedDirectories.javaResourcePacks || '', '资源包目录')">资源包</button>
                  <button class="storage-path__button" type="button" @click="openManagedPath(resolvedDirectories.javaShaderPacks || '', '光影包目录')">光影</button>
                  <button class="storage-path__button" type="button" @click="openManagedPath(resolvedDirectories.javaSaves || '', '存档目录')">存档</button>
                </div>
                </HoverTip>
              </div>
            </div>
          </section>
        </template>

        <template v-else-if="activeCategory === 'bedrock'">
          <section class="settings-group">
            <h2 class="settings-group__title">游戏窗口</h2>
            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">窗口模式</h3>
              </div>
              <div class="setting-row__control">
                <div class="segmented" role="group" aria-label="基岩版游戏窗口模式">
                  <button
                    id="settings-bedrock-window-default"
                    class="choice-segment__option"
                    :class="{ 'is-active': bedrockWindowModeInput === 'default' }"
                    type="button"
                    :aria-pressed="bedrockWindowModeInput === 'default'"
                    @click="bedrockWindowModeInput = 'default'"
                  >
                    默认
                  </button>
                  <button
                    id="settings-bedrock-window-custom"
                    class="choice-segment__option"
                    :class="{ 'is-active': bedrockWindowModeInput === 'custom' }"
                    type="button"
                    :aria-pressed="bedrockWindowModeInput === 'custom'"
                    @click="bedrockWindowModeInput = 'custom'"
                  >
                    自定义
                  </button>
                  <button
                    id="settings-bedrock-window-fullscreen"
                    class="choice-segment__option"
                    :class="{ 'is-active': bedrockWindowModeInput === 'fullscreen' }"
                    type="button"
                    :aria-pressed="bedrockWindowModeInput === 'fullscreen'"
                    @click="bedrockWindowModeInput = 'fullscreen'"
                  >
                    全屏
                  </button>
                </div>
                <div v-if="bedrockWindowModeInput === 'custom'" class="window-size-row">
                  <label class="window-size-field">
                    <span>宽</span>
                    <input
                      id="settings-bedrock-window-width"
                      v-model.number="bedrockWindowWidthInput"
                      class="field__input field__input--number"
                      type="number"
                      min="320"
                      max="7680"
                      step="10"
                    />
                  </label>
                  <span class="window-size-separator">x</span>
                  <label class="window-size-field">
                    <span>高度</span>
                    <input
                      id="settings-bedrock-window-height"
                      v-model.number="bedrockWindowHeightInput"
                      class="field__input field__input--number"
                      type="number"
                      min="240"
                      max="4320"
                      step="10"
                    />
                  </label>
                  <div class="preset-row" role="group" aria-label="基岩版窗口尺寸预设">
                    <button class="preset-chip" type="button" @click="bedrockWindowWidthInput = 1280; bedrockWindowHeightInput = 720">720p</button>
                    <button class="preset-chip" type="button" @click="bedrockWindowWidthInput = 1920; bedrockWindowHeightInput = 1080">1080p</button>
                    <button class="preset-chip" type="button" @click="bedrockWindowWidthInput = 2560; bedrockWindowHeightInput = 1440">2K</button>
                  </div>
                </div>
              </div>
            </div>
          </section>
          <section class="settings-group">
            <h2 class="settings-group__title">运行环境</h2>
            <div class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">兼容层状态</h3>
                <p class="setting-row__hint">
                  {{ bedrockCompatStatus }}<template v-if="bedrockCompatibility?.runtime?.name"> · {{ bedrockCompatibility.runtime.name }}</template>
                </p>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <div class="bedrock-settings-actions">
                  <button class="storage-path__button" type="button" :disabled="bedrockCompatBusy" @click="refreshBedrockStatus">
                    {{ bedrockCompatBusy ? '处理中' : '刷新状态' }}
                  </button>
                  <button v-if="!bedrockCompatibility?.ready" class="storage-path__button" type="button" :disabled="bedrockCompatBusy" @click="installBedrockStatus">
                    安装兼容层
                  </button>
                </div>
              </div>
            </div>
            <div v-if="bedrockCompatibility?.installPath" class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">安装位置</h3>
                <p class="setting-row__hint bedrock-path__text">{{ bedrockCompatibility.installPath }}</p>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <button class="storage-path__button" type="button" @click="openManagedPath(bedrockCompatibility.installPath, '基岩版兼容层目录')">打开目录</button>
              </div>
            </div>
            <p v-if="bedrockCompatNotice || bedrockCompatError" class="bedrock-settings-feedback" :class="{ 'is-error': bedrockCompatError }" role="status">
              {{ bedrockCompatError || bedrockCompatNotice }}
            </p>
          </section>
          <section v-if="bedrockDirectories.length > 0" class="settings-group">
            <h2 class="settings-group__title">存储位置</h2>
            <div class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">
                  <HoverTip text="在“数据”页可以修改基岩版数据目录，下面的存档、模组、资源包与皮肤包路径会同步更新">修改数据目录</HoverTip>
                </h3>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <button class="storage-path__button" type="button" @click="activeCategory = 'data'">前往数据页</button>
              </div>
            </div>
            <div v-for="item in bedrockDirectories" :key="item.id" class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">{{ item.label }}</h3>
                <p class="setting-row__hint bedrock-path__text">{{ item.path }}</p>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <button class="storage-path__button" type="button" @click="openManagedPath(item.path, item.label)">打开</button>
              </div>
            </div>
          </section>
          <section v-if="bedrockPackQuickLinks.length > 0" class="settings-group">
            <h2 class="settings-group__title">资源目录</h2>
            <div class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">快速打开</h3>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <HoverTip text="资源包、行为包与皮肤包">
                <div class="bedrock-settings-actions">
                  <button
                    v-for="item in bedrockPackQuickLinks"
                    :key="item.id"
                    class="storage-path__button"
                    type="button"
                    @click="openManagedPath(item.path, item.label)"
                  >
                    {{ item.label.replace('目录', '') }}
                  </button>
                </div>
                </HoverTip>
              </div>
            </div>
          </section>
        </template>

        <template v-else-if="activeCategory === 'launch'">
          <section class="settings-group">
            <h2 class="settings-group__title">默认版本</h2>
            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">启动游戏类型</h3>
              </div>
              <div class="setting-row__control">
                <HoverTip text="启动时默认展示的版本类型，启动页切换不会改动这里">
                  <div class="segmented" role="group" aria-label="默认版本类型">
                    <button
                      type="button"
                      class="choice-segment__option"
                      :class="{ 'is-active': client.config.value.startupEdition === 'last' }"
                      :aria-pressed="client.config.value.startupEdition === 'last'"
                      @click="setDefaultEdition('last')"
                    >
                      跟随上次选项
                    </button>
                    <button
                      type="button"
                      class="choice-segment__option"
                      :class="{ 'is-active': client.config.value.startupEdition === 'java' }"
                      :aria-pressed="client.config.value.startupEdition === 'java'"
                      @click="setDefaultEdition('java')"
                    >
                      Java 版
                    </button>
                    <button
                      type="button"
                      class="choice-segment__option"
                      :class="{ 'is-active': client.config.value.startupEdition === 'bedrock' }"
                      :aria-pressed="client.config.value.startupEdition === 'bedrock'"
                      @click="setDefaultEdition('bedrock')"
                    >
                      基岩版
                    </button>
                  </div>
                </HoverTip>
              </div>
            </div>
          </section>
          <section class="settings-group">
            <h2 class="settings-group__title">启动行为</h2>
            <div class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">启动游戏后最小化</h3>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <label class="switch">
                  <input id="settings-minimize-launch" v-model="minimizeOnLaunchInput" type="checkbox" />
                  <span class="switch__track" aria-hidden="true"><span class="switch__thumb" /></span>
                </label>
              </div>
            </div>
            <div class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">关闭启动器后置于后台</h3>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <label class="switch">
                  <input
                    id="settings-minimize-close"
                    type="checkbox"
                    :checked="minimizeOnCloseInput"
                    @change="handleMinimizeOnCloseChange"
                  />
                  <span class="switch__track" aria-hidden="true"><span class="switch__thumb" /></span>
                </label>
              </div>
            </div>
          </section>
        </template>

        <template v-else-if="activeCategory === 'download'">
          <section class="settings-group">
            <h2 class="settings-group__title">版本与安装</h2>
            <div class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">安装后自动选中</h3>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <label class="switch">
                  <input id="settings-auto-select" v-model="autoSelectAfterInstallInput" type="checkbox" />
                  <span class="switch__track" aria-hidden="true"><span class="switch__thumb" /></span>
                </label>
              </div>
            </div>
          </section>

          <section class="settings-group">
            <h2 class="settings-group__title">下载性能</h2>
            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">下载并发</h3>
              </div>
              <div class="setting-row__control">
                <div class="segmented" role="group" aria-label="下载并发数">
                  <button
                    v-for="value in concurrencyPresets"
                    :key="value"
                    class="choice-segment__option"
                    :class="{ 'is-active': downloadConcurrencyInput === value }"
                    :data-concurrency="value"
                    type="button"
                    :aria-pressed="downloadConcurrencyInput === value"
                    @click="downloadConcurrencyInput = value"
                  >
                    {{ value }}
                  </button>
                </div>
                <div class="slider-row">
                  <input
                    id="settings-download-concurrency"
                    class="range-input"
                    type="range"
                    min="1"
                    max="128"
                    step="1"
                    :value="downloadConcurrencyInput"
                    aria-label="下载并发滑块"
                    @input="setConcurrencyFromRange"
                  />
                  <span class="range-value">{{ downloadConcurrencyInput }} 线程</span>
                </div>
              </div>
            </div>
            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">下载限速</h3>
              </div>
              <div class="setting-row__control">
                <div class="input-row memory-manual-row">
                  <input
                    id="settings-download-speed"
                    v-model.number="downloadSpeedLimitInput"
                    class="field__input field__input--number"
                    type="number"
                    min="0"
                    max="102400"
                    step="256"
                    aria-label="下载限速 KB/s"
                  />
                  <span class="field__label">KB/s</span>
                  <div class="preset-row" role="group" aria-label="下载限速预设">
                    <button
                      v-for="preset in speedLimitPresets"
                      :key="preset"
                      class="preset-chip"
                      :class="{ 'is-active': downloadSpeedLimitInput === preset }"
                      type="button"
                      :aria-pressed="downloadSpeedLimitInput === preset"
                      @click="setSpeedLimitPreset(preset)"
                    >
                      {{ preset === 0 ? '不限速' : `${preset / 1024} MB/s` }}
                    </button>
                  </div>
                </div>
              </div>
            </div>
          </section>
        </template>

        <template v-else-if="activeCategory === 'language'">
          <section class="settings-group">
            <h2 class="settings-group__title">启动器语言</h2>
            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">显示语言</h3>
              </div>
              <div class="setting-row__control">
                <div class="segmented" role="group" aria-label="启动器语言">
                  <button
                    id="settings-launcher-language-zh"
                    class="choice-segment__option"
                    :class="{ 'is-active': languageInput === 'zh_cn' }"
                    type="button"
                    :aria-pressed="languageInput === 'zh_cn'"
                    @click="changeLauncherLanguage('zh_cn')"
                  >
                    简体中文
                  </button>
                  <button
                    id="settings-launcher-language-tw"
                    class="choice-segment__option"
                    :class="{ 'is-active': languageInput === 'zh_tw' }"
                    type="button"
                    :aria-pressed="languageInput === 'zh_tw'"
                    @click="changeLauncherLanguage('zh_tw')"
                  >
                    繁體中文
                  </button>
                  <button
                    id="settings-launcher-language-en"
                    class="choice-segment__option"
                    :class="{ 'is-active': languageInput === 'en_us' }"
                    type="button"
                    :aria-pressed="languageInput === 'en_us'"
                    @click="changeLauncherLanguage('en_us')"
                  >
                    English
                  </button>
                </div>
              </div>
            </div>
          </section>
        </template>

        <template v-else-if="activeCategory === 'update'">
          <section class="settings-group">
            <h2 class="settings-group__title">更新检查</h2>
            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">更新通道</h3>
              </div>
              <div class="setting-row__control">
                <div class="segmented" role="group" aria-label="更新通道">
                  <button
                    id="settings-update-channel-stable"
                    class="choice-segment__option"
                    :class="{ 'is-active': updateChannelInput === 'stable' }"
                    type="button"
                    :aria-pressed="updateChannelInput === 'stable'"
                    @click="updateChannelInput = 'stable'"
                  >
                    正式版
                  </button>
                  <button
                    id="settings-update-channel-beta"
                    class="choice-segment__option"
                    :class="{ 'is-active': updateChannelInput === 'beta' }"
                    type="button"
                    :aria-pressed="updateChannelInput === 'beta'"
                    @click="updateChannelInput = 'beta'"
                  >
                    测试版
                  </button>
                </div>
              </div>
            </div>
            <div class="setting-row setting-row--compact">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">自动检查更新</h3>
              </div>
              <div class="setting-row__control setting-row__control--end">
                <label class="switch">
                  <input id="settings-auto-check-updates" v-model="autoCheckUpdatesInput" type="checkbox" />
                  <span class="switch__track" aria-hidden="true"><span class="switch__thumb" /></span>
                </label>
              </div>
            </div>
            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">检查更新</h3>
              </div>
              <div class="setting-row__control">
                <div class="update-box" :class="`is-${currentUpdate?.status ?? 'idle'}`">
                  <div class="update-box__info">
                    <div class="update-box__versions">
                      <span>当前版本 <strong>{{ appVersion }}</strong></span>
                      <span class="update-channel-pill">{{ updateChannelLabel(currentUpdate?.channel ?? updateChannelInput) }}</span>
                    </div>
                    <p class="update-box__status">{{ updateStatusText }}</p>
                    <p class="update-box__meta">
                      <span>{{ updateCheckedLabel }}</span>
                    </p>
                    <p v-if="currentUpdate?.status === 'update-available' && currentUpdate.notes" class="update-box__notes">
                      {{ currentUpdate.notes }}
                    </p>
                  </div>
                  <div class="update-box__actions">
                    <button
                      v-if="canOpenUpdateDownload"
                      class="update-download-button"
                      type="button"
                      @click="openUpdateDownload"
                    >
                      打开下载
                    </button>
                    <button
                      class="update-check-button"
                      type="button"
                      :disabled="client.appUpdateChecking.value"
                      @click="checkUpdates"
                    >
                      <AclIcon name="arrow_clockwise_20_regular" :size="14" />
                      <span>{{ client.appUpdateChecking.value ? '检查中' : '检查更新' }}</span>
                    </button>
                  </div>
                </div>
              </div>
            </div>
          </section>
        </template>

        <template v-else-if="activeCategory === 'data'">
          <section class="settings-group">
            <h2 class="settings-group__title">存档备份</h2>
            <div class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">备份保留数量</h3>
              </div>
              <div class="setting-row__control">
                <div class="segmented" role="group" aria-label="备份保留数量">
                  <button
                    v-for="value in retentionPresets"
                    :key="value"
                    class="choice-segment__option"
                    :class="{ 'is-active': backupRetentionInput === value }"
                    :data-retention="value"
                    type="button"
                    :aria-pressed="backupRetentionInput === value"
                    @click="backupRetentionInput = value"
                  >
                    {{ value === 0 ? '不保留' : `${value} 份` }}
                  </button>
                </div>
              </div>
            </div>
          </section>

          <section class="settings-group">
            <h2 class="settings-group__title">存储位置</h2>
            <div v-for="row in visibleStorageRows" :key="row.key" class="setting-row">
              <div class="setting-row__intro">
                <h3 class="setting-row__title">{{ row.label }}</h3>
                <p v-if="row.hint" class="setting-row__hint">{{ row.hint }}</p>
              </div>
              <div class="setting-row__control">
                <div class="path-row path-row--editable">
                  <input
                    v-model="storageDraft[row.key]"
                    class="path-row__input"
                    :data-storage-path="row.key"
                    type="text"
                    spellcheck="false"
                    :aria-label="row.label"
                  />
                  <button class="storage-path__button" type="button" :data-storage-pick="row.key" @click="pickStorage(row)">选择</button>
                  <button class="storage-path__button" type="button" :data-storage-open="row.key" @click="openStorage(row)">打开</button>
                  <button v-if="storageDraft[row.key].trim() !== storageDefaults[row.key]" class="storage-path__button" type="button" @click="resetStorage(row.key)">默认</button>
                </div>
              </div>
            </div>
          </section>

          <section class="settings-group">
            <h2 class="settings-group__title">数据目录</h2>
            <div
              v-for="directory in managedDirectories"
              :key="directory.id"
              class="setting-row"
            >
              <div class="setting-row__intro">
                <h3 class="setting-row__title">{{ directory.label }}</h3>
              </div>
              <div class="setting-row__control">
                <div class="path-row">
                  <code class="path-row__value" :title="directory.path">{{ directory.path }}</code>
                  <button
                    class="settings-open-directory"
                    type="button"
                    :disabled="!directory.path"
                    @click="openManagedPath(directory.path, directory.label)"
                  >
                    <AclIcon name="folder_open_20_regular" :size="14" />
                    <span>打开目录</span>
                  </button>
                </div>
              </div>
            </div>
          </section>
        </template>

        <template v-else-if="activeCategory === 'tools'">
          <SettingsTools />
        </template>

        <template v-else-if="activeCategory === 'about'">
          <div class="about-page">
            <section class="about-hero">
              <div class="about-hero__brand">
                <img class="about-hero__logo" src="/logo/acl-logo-128.png" alt="All Craft Launcher" draggable="false" />
                <div class="about-hero__copy">
                  <h2 class="about-hero__name">All Craft Launcher</h2>
                  <p class="about-hero__tagline">{{ aboutCopy.tagline }}</p>
                </div>
              </div>
              <div class="about-hero__actions">
                <button class="about-button about-button--primary" type="button" data-about-site @click="openAboutLink(officialSiteUrl)">
                  <AclIcon name="globe_20_regular" :size="14" />
                  <span>{{ aboutCopy.officialSiteButton }}</span>
                </button>
                <button class="about-button" type="button" data-about-feedback :disabled="feedbackBusy" @click="openFeedback">
                  <AclIcon name="contact_card_24_regular" :size="14" />
                  <span>{{ feedbackBusy ? '正在打开' : '问题反馈' }}</span>
                </button>
              </div>
            </section>

            <section class="about-facts">
              <div class="about-fact">
                <span>{{ aboutCopy.version }}</span>
                <strong>{{ appVersion }}</strong>
              </div>
              <div class="about-fact">
                <span>{{ aboutCopy.platform }}</span>
                <strong>{{ platformLabel }}</strong>
              </div>
            </section>

            <section class="about-card">
              <header class="about-card__head">
                <div>
                  <h3>{{ aboutCopy.licensesTitle }}</h3>
                  <p>{{ aboutCopy.licensesSubtitle }}</p>
                </div>
              </header>
              <ul class="about-licenses">
                <li v-for="item in aboutCopyrights" :key="item.name" class="about-license">
                  <div class="about-license__main">
                    <strong>{{ item.name }}</strong>
                    <p>{{ item.owner }}</p>
                    <p>{{ item.license }}</p>
                  </div>
                  <div class="about-license__actions">
                    <button v-if="item.site" type="button" @click="openAboutLink(item.site)">{{ licenseSiteLabel(item) }}</button>
                    <button v-if="item.doc" type="button" @click="openAboutLink(item.doc)">{{ aboutCopy.licenseDoc }}</button>
                  </div>
                </li>
              </ul>
            </section>

            <p class="about-note">{{ aboutCopy.note }}</p>
          </div>
        </template>
      </div>
    </div>

    <footer v-if="activeCategory !== 'tools' && activeCategory !== 'about'" class="settings-footer">
      <button
        class="settings-reset-button"
        :class="{ 'is-armed': resetArmed }"
        type="button"
        :disabled="saving || detecting"
        @click="resetDefaults"
      >
        <AclIcon name="arrow_clockwise_20_regular" :size="14" />
        <span>{{ resetArmed ? '确认恢复默认' : '恢复默认' }}</span>
      </button>
      <div class="settings-footer__feedback">
        <span v-if="error" class="feedback feedback--error" role="alert">
          <AclIcon name="info_16_regular" :size="14" />
          <span>{{ error }}</span>
        </span>
        <span v-else-if="notice" class="feedback" role="status">
          <AclIcon name="checkmark_16_regular" :size="14" />
          <span>{{ notice }}</span>
        </span>
        <span v-else class="settings-footer__hint" :class="{ 'is-dirty': dirty }">
          {{ dirty ? '未保存' : '已保存' }}
        </span>
      </div>
      <button class="primary-button" type="button" :disabled="saving" @click="saveSettings">
        <AclIcon name="checkmark_16_regular" :size="14" />
        <span>{{ saving ? '保存中' : '保存设置' }}</span>
      </button>
    </footer>

    <div v-if="confirmCloseMinimize" class="settings-modal-mask" role="dialog" aria-modal="true" aria-label="关闭启动器后置于后台提示">
      <section class="settings-modal">
        <h2>关闭启动器后置于后台</h2>
        <p>联机会断开</p>
        <footer>
          <button class="settings-modal__button" type="button" @click="confirmCloseMinimize = false">取消</button>
          <button class="settings-modal__primary" type="button" @click="confirmDisableMinimizeOnClose">确定</button>
        </footer>
      </section>
    </div>
  </section>
</template>
<style scoped>
.memory-cap-hint {
  margin-top: 6px;
  font-size: 12px;
  color: var(--text-tertiary);
}
.about-page {
  display: flex;
  flex-direction: column;
  gap: 14px;
  width: 100%;
  max-width: 860px;
  margin: 0 auto;
  padding: 4px 2px 16px;
}

.about-hero {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 24px;
  padding: 26px 28px;
  border: 1px solid var(--border);
  border-radius: calc(var(--radius-lg) + 2px);
  background:
    radial-gradient(90% 160% at 100% 0%, color-mix(in srgb, var(--accent) 15%, transparent) 0%, transparent 58%),
    var(--surface);
}

.about-hero__brand {
  display: flex;
  align-items: center;
  gap: 18px;
  min-width: 0;
}

.about-hero__logo {
  flex: 0 0 auto;
  width: 68px;
  height: 68px;
  border-radius: 18px;
  box-shadow: 0 14px 26px -18px var(--shadow);
}

.about-hero__copy {
  display: flex;
  flex-direction: column;
  gap: 6px;
  min-width: 0;
}

.about-hero__name {
  margin: 0;
  font-family: var(--font-display);
  font-size: 25px;
  font-weight: 760;
  letter-spacing: -0.03em;
  line-height: 1.08;
}

.about-hero__tagline {
  margin: 0;
  color: var(--text-2);
  font-size: 12.5px;
}

.about-hero__actions {
  display: flex;
  align-items: center;
  flex: 0 0 auto;
  gap: 8px;
}

.about-button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 7px;
  height: 36px;
  padding: 0 14px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-2);
  color: var(--text);
  font-size: 12.5px;
  font-weight: 650;
  white-space: nowrap;
  transition: background 140ms ease, border-color 140ms ease, transform 140ms ease;
}

.about-button:hover {
  border-color: color-mix(in srgb, var(--accent) 40%, var(--border));
  background: var(--surface-hover);
}

.about-button:active {
  transform: scale(0.98);
}

.about-button--primary {
  border-color: transparent;
  background: var(--accent);
  color: #fff;
}

.about-button--primary:hover {
  border-color: transparent;
  background: var(--accent-strong);
}



.about-facts {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 12px;
}

.about-fact {
  display: flex;
  flex-direction: column;
  gap: 6px;
  padding: 14px 18px;
  border: 1px solid var(--border);
  border-radius: var(--radius-lg);
  background: var(--surface);
}

.about-fact span {
  color: var(--text-3);
  font-size: 11px;
  font-weight: 600;
}

.about-fact strong {
  color: var(--text);
  font-size: 14px;
  font-weight: 680;
}

.about-card {
  padding: 20px 22px 22px;
  border: 1px solid var(--border);
  border-radius: var(--radius-lg);
  background: var(--surface);
}

.about-card__head {
  margin-bottom: 14px;
}

.about-card__head h3 {
  margin: 0;
  font-family: var(--font-display);
  font-size: 16px;
  font-weight: 720;
  letter-spacing: -0.015em;
}

.about-card__head p {
  margin: 5px 0 0;
  color: var(--text-3);
  font-size: 11.5px;
  line-height: 1.5;
}

.about-licenses {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 10px;
  margin: 0;
  padding: 0;
  list-style: none;
}

.about-license {
  display: flex;
  flex-direction: column;
  justify-content: space-between;
  gap: 10px;
  padding: 13px 15px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface-2);
}

.about-license__main strong {
  display: block;
  margin-bottom: 5px;
  font-size: 13px;
  font-weight: 680;
}

.about-license__main p {
  margin: 2px 0 0;
  color: var(--text-2);
  font-size: 11px;
  line-height: 1.55;
}

.about-license__actions {
  display: flex;
  gap: 7px;
}

.about-license__actions button {
  height: 29px;
  padding: 0 11px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 11px;
  font-weight: 620;
  transition: border-color 140ms ease, color 140ms ease, background 140ms ease;
}

.about-license__actions button:hover {
  border-color: color-mix(in srgb, var(--accent) 42%, var(--border));
  background: var(--surface-hover);
  color: var(--text);
}


.about-source {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  width: 100%;
  padding: 10px 12px;
  border: 1px solid transparent;
  border-radius: 10px;
  background: var(--surface-2);
  color: var(--text-2);
  text-align: left;
  transition: border-color 140ms ease, background 140ms ease, color 140ms ease;
}

.about-source:hover {
  border-color: color-mix(in srgb, var(--accent) 36%, var(--border));
  background: var(--surface-hover);
  color: var(--text);
}

.about-source__copy {
  display: flex;
  flex-direction: column;
  gap: 2px;
  min-width: 0;
}

.about-source__copy strong {
  overflow: hidden;
  font-size: 12px;
  font-weight: 640;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.about-source__copy small {
  color: var(--text-3);
  font-size: 10.5px;
}

.about-note {
  margin: 2px 4px 0;
  color: var(--text-3);
  font-size: 11px;
  line-height: 1.7;
}

@media (max-width: 760px) {
  .about-hero {
    flex-direction: column;
    align-items: flex-start;
    gap: 18px;
    padding: 22px;
  }

  .about-licenses {
    grid-template-columns: 1fr;
  }
}

.settings-page {
  display: flex;
  flex-direction: column;
  height: 100%;
  min-height: 0;
  padding: 14px clamp(22px, 3.4vw, 46px) 8px;
  overflow: hidden;
}

.settings-head {
  display: flex;
  flex: 0 0 auto;
  align-items: flex-end;
  justify-content: space-between;
  gap: 18px;
  width: 100%;
  max-width: 1040px;
  margin: 0 auto;
}

.settings-head__title {
  color: var(--text);
  font-family: var(--font-display);
  font-size: 24px;
  font-weight: 780;
  line-height: 1.15;
  letter-spacing: -0.03em;
}

.settings-head__subtitle {
  margin-top: 5px;
  color: var(--text-2);
  font-size: 12px;
}

.settings-body {
  display: grid;
  grid-template-columns: 168px minmax(0, 1fr);
  gap: 12px;
  flex: 1;
  width: 100%;
  max-width: 1040px;
  min-height: 0;
  margin: 12px auto 0;
}

.settings-nav {
  display: flex;
  flex-direction: column;
  gap: 2px;
  align-self: stretch;
  min-height: 0;
  padding: 6px;
  border: 1px solid var(--border);
  border-radius: var(--radius-lg);
  background: var(--surface);
  overflow-y: auto;
}

.settings-nav__item {
  display: flex;
  flex: 0 0 auto;
  align-items: center;
  gap: 9px;
  width: 100%;
  height: 36px;
  padding: 0 10px;
  border: 0;
  border-radius: 9px;
  background: transparent;
  color: var(--text-2);
  font-size: 12.5px;
  font-weight: 650;
  text-align: left;
  cursor: pointer;
  transition:
    transform 150ms var(--ease-out),
    background 150ms ease,
    color 150ms ease,
    box-shadow 170ms ease;
}

.settings-nav__item:hover {
  background: var(--surface-2);
  color: var(--text);
  transform: translateX(2px);
}

.settings-nav__item.is-active {
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.settings-panel {
  display: flex;
  flex-direction: column;
  min-height: 0;
  padding-right: 2px;
  padding-bottom: 10px;
  overflow-y: auto;
}

.settings-group {
  flex: 0 0 auto;
  border: 1px solid var(--border);
  border-radius: var(--radius-lg);
  background: var(--surface);
  overflow: hidden;
}

.settings-group + .settings-group {
  margin-top: 10px;
}

.settings-group__title {
  margin: 0;
  padding: 10px 16px 8px;
  border-bottom: 1px solid var(--border);
  color: var(--text-3);
  font-size: 10.5px;
  font-weight: 700;
  letter-spacing: 0.06em;
}

.setting-row {
  display: grid;
  grid-template-columns: 176px minmax(0, 1fr);
  gap: 18px;
  align-items: start;
  padding: 11px 16px;
}

.setting-row + .setting-row {
  border-top: 1px solid var(--border);
}

.setting-row--compact {
  align-items: center;
}

.setting-row__intro {
  min-width: 0;
}

.setting-row__title {
  margin: 0;
  color: var(--text);
  font-size: 12.5px;
  font-weight: 680;
  line-height: 1.3;
}

.setting-row__copy,
.setting-row__hint {
  margin-top: 3px;
  color: var(--text-3);
  font-size: 10.5px;
  line-height: 1.45;
}

.setting-row__hint {
  margin: 2px 0 0;
}

.bedrock-settings-actions {
  display: flex;
  align-items: center;
  gap: 8px;
  flex-wrap: wrap;
}

.bedrock-settings-feedback {
  margin: 0;
  padding: 10px 14px;
  color: var(--accent-strong);
  font-size: 11px;
}

.bedrock-settings-feedback.is-error {
  color: var(--danger, #b42318);
}

.setting-row__control {
  display: flex;
  flex-direction: column;
  gap: 7px;
  min-width: 0;
}

.setting-row__control--end {
  align-items: flex-start;
}

.field__label {
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 650;
}

.field__hint {
  color: var(--text-3);
  font-size: 10.5px;
  line-height: 1.45;
}

.field__input {
  width: 100%;
  height: 32px;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface-2);
  color: var(--text);
  font-family: inherit;
  font-size: 12px;
  outline: none;
  transition:
    border-color 140ms ease,
    background 140ms ease;
}

.field__input::placeholder {
  color: var(--text-3);
}

.field__input:focus {
  border-color: color-mix(in srgb, var(--accent) 48%, var(--border));
  background: var(--surface);
}

.field__input--mono {
  font-family: var(--font-mono);
  font-size: 11.5px;
}

.field__input--number {
  width: 96px;
  flex: 0 0 auto;
  font-variant-numeric: tabular-nums;
}

.input-row {
  display: flex;
  align-items: center;
  gap: 8px;
}

.secondary-button,
.settings-open-directory,
.storage-path__button,
.update-check-button,
.update-download-button {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  justify-content: center;
  gap: 6px;
  height: 32px;
  padding: 0 11px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface-2);
  color: var(--text);
  font-family: inherit;
  font-size: 11.5px;
  font-weight: 650;
  cursor: pointer;
  transition:
    background 140ms ease,
    border-color 140ms ease;
}

.secondary-button:hover,
.settings-open-directory:hover,
.storage-path__button:hover,
.update-check-button:hover,
.update-download-button:hover {
  border-color: var(--border-strong);
  background: var(--surface-3);
}

.secondary-button:disabled,
.settings-open-directory:disabled,
.storage-path__button:disabled,
.update-check-button:disabled {
  opacity: 0.55;
  cursor: default;
}

.update-download-button {
  border-color: var(--accent);
  background: var(--accent);
  color: var(--accent-contrast);
}

.update-download-button:hover {
  border-color: var(--accent);
  background: var(--accent-strong);
}

.segmented,
.memory-mode {
  display: inline-flex;
  align-self: flex-start;
  gap: 2px;
  padding: 3px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--segmented-bg);
}

.choice-segment__option {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 5px;
  height: 26px;
  padding: 0 11px;
  border: 0;
  border-radius: 6px;
  background: transparent;
  color: var(--text-2);
  font-family: inherit;
  font-size: 11.5px;
  font-weight: 640;
  cursor: pointer;
  transition:
    background 140ms ease,
    color 140ms ease;
}

.choice-segment__option:hover {
  color: var(--text);
}

.choice-segment__option.is-active {
  background: var(--segmented-thumb);
  color: var(--text);
  box-shadow: 0 1px 2px rgba(0, 0, 0, 0.07);
}

.memory-auto-summary {
  display: flex;
  align-items: center;
  gap: 12px;
  padding: 9px 11px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface-2);
}

.memory-auto-summary__value {
  display: flex;
  align-items: baseline;
  gap: 4px;
  color: var(--accent-strong);
  font-variant-numeric: tabular-nums;
}

.memory-auto-summary__value strong {
  font-family: var(--font-display);
  font-size: 20px;
  font-weight: 760;
  line-height: 1;
}

.memory-auto-summary__value span {
  font-size: 10px;
  font-weight: 650;
}

.memory-auto-summary__copy,
.memory-auto-summary__note {
  color: var(--text-2);
  font-size: 10.5px;
  line-height: 1.45;
}

.memory-manual-row {
  align-items: center;
  flex-wrap: wrap;
}

.preset-row {
  display: flex;
  flex-wrap: wrap;
  gap: 5px;
}

.preset-chip {
  height: 26px;
  padding: 0 9px;
  border: 1px solid var(--border);
  border-radius: 7px;
  background: var(--surface);
  color: var(--text-2);
  font-family: inherit;
  font-size: 10.5px;
  font-weight: 640;
  cursor: pointer;
}

.preset-chip:disabled {
  opacity: 0.42;
  cursor: default;
}

.preset-chip:hover,
.preset-chip.is-active {
  border-color: color-mix(in srgb, var(--accent) 36%, var(--border));
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.detect-result {
  display: flex;
  align-items: center;
  gap: 6px;
  color: var(--text-2);
  font-size: 10.5px;
}

.detect-result.is-ok {
  color: var(--accent-strong);
}

.java-select-row {
  display: flex;
  align-items: center;
  gap: 8px;
  width: 100%;
}

.java-select {
  position: relative;
  flex: 1 1 auto;
  min-width: 0;
}

.java-select__trigger {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  width: 100%;
  min-height: 34px;
  padding: 0 11px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text);
  font: inherit;
  font-size: 12px;
  text-align: left;
  cursor: pointer;
  transition:
    border-color 140ms ease,
    background 140ms ease;
}

.java-select__trigger:hover,
.java-select.is-open .java-select__trigger {
  border-color: var(--border-strong);
  background: var(--surface-2);
}

.java-select__chevron {
  flex: none;
  transition: transform 150ms ease;
}

.java-select__chevron.is-open {
  transform: rotate(180deg);
}

.java-select__trigger:disabled {
  opacity: 0.56;
  cursor: not-allowed;
}

.java-select__value {
  min-width: 0;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.java-select__menu {
  position: absolute;
  top: calc(100% + 6px);
  left: 0;
  right: 0;
  z-index: 40;
  display: flex;
  flex-direction: column;
  gap: 2px;
  max-height: 208px;
  overflow-y: auto;
  padding: 5px;
  border: 1px solid var(--border-strong);
  border-radius: 10px;
  background: var(--surface-overlay);
  box-shadow: 0 10px 28px var(--shadow);
}

.java-option {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  width: 100%;
  padding: 6px 8px;
  border: 1px solid transparent;
  border-radius: 7px;
  background: transparent;
  color: var(--text);
  font: inherit;
  font-size: 11.5px;
  text-align: left;
  cursor: pointer;
  transition: background 120ms ease;
}

.java-option:hover {
  background: var(--surface-2);
}

.java-option.is-active {
  border-color: color-mix(in srgb, var(--accent) 32%, var(--border));
  background: var(--accent-soft);
}

.java-option__copy {
  display: flex;
  flex-direction: column;
  gap: 1px;
  min-width: 0;
}

.java-option__name {
  flex: none;
  font-weight: 600;
}

.java-option__path {
  min-width: 0;
  overflow: hidden;
  color: var(--text-3);
  font-size: 10px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.java-detect-button {
  flex: none;
}

.java-select-menu-enter-active,
.java-select-menu-leave-active {
  transition:
    opacity 130ms ease,
    transform 130ms ease;
}

.java-select-menu-enter-from,
.java-select-menu-leave-to {
  opacity: 0;
  transform: translateY(-4px);
}

.window-size-row {
  display: flex;
  align-items: center;
  flex-wrap: wrap;
  gap: 7px;
}

.window-size-field {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  color: var(--text-3);
  font-size: 10.5px;
}

.window-size-field .field__input--number {
  width: 82px;
}

.window-size-separator {
  color: var(--text-3);
  font-size: 11px;
}

.switch-stack {
  gap: 10px;
  padding-top: 1px;
}

.switch {
  position: relative;
  display: inline-flex;
  align-items: center;
  gap: 8px;
  color: var(--text);
  font-size: 11.5px;
  font-weight: 560;
  cursor: pointer;
}

.switch input {
  position: absolute;
  width: 1px;
  height: 1px;
  opacity: 0;
  pointer-events: none;
}

.switch__track {
  position: relative;
  width: 32px;
  height: 18px;
  border: 1px solid var(--border);
  border-radius: 999px;
  background: var(--surface-3);
  transition:
    background 160ms ease,
    border-color 160ms ease;
}

.switch__thumb {
  position: absolute;
  top: 2px;
  left: 2px;
  width: 12px;
  height: 12px;
  border-radius: 50%;
  background: var(--text-3);
  transition:
    transform 160ms var(--ease-out),
    background 160ms ease;
}

.switch input:checked + .switch__track {
  border-color: var(--accent);
  background: var(--accent);
}

.switch input:checked + .switch__track .switch__thumb {
  transform: translateX(14px);
  background: var(--accent-contrast);
}

.switch input:focus-visible + .switch__track {
  box-shadow: 0 0 0 3px var(--focus-ring);
}

.check-option {
  position: relative;
  display: inline-flex;
  align-items: center;
  gap: 8px;
  color: var(--text);
  font-size: 11.5px;
  font-weight: 560;
  cursor: pointer;
  user-select: none;
}

.check-option input {
  position: absolute;
  width: 1px;
  height: 1px;
  opacity: 0;
  pointer-events: none;
}

.check-option__box {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 18px;
  height: 18px;
  border: 1px solid var(--border-strong);
  border-radius: 5px;
  background: var(--surface-2);
  color: transparent;
  transition:
    background 150ms ease,
    border-color 150ms ease,
    color 150ms ease,
    transform 150ms var(--ease-out);
}

.check-option:hover .check-option__box {
  border-color: var(--accent);
}

.check-option input:active + .check-option__box {
  transform: scale(0.92);
}

.check-option input:checked + .check-option__box {
  border-color: var(--accent);
  background: var(--accent);
  color: var(--accent-contrast);
}

.check-option input:focus-visible + .check-option__box {
  box-shadow: 0 0 0 3px var(--focus-ring);
}

.update-box {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  padding: 11px 12px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-2);
}

.update-box__info {
  min-width: 0;
}

.update-box__versions {
  display: flex;
  align-items: center;
  flex-wrap: wrap;
  gap: 7px;
  color: var(--text-2);
  font-size: 11px;
}

.update-box__versions strong {
  color: var(--text);
  font-family: var(--font-mono);
  font-size: 11.5px;
  font-weight: 700;
}

.update-channel-pill {
  display: inline-flex;
  align-items: center;
  height: 18px;
  padding: 0 6px;
  border-radius: 5px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 9.5px;
  font-weight: 700;
}

.update-box__status {
  margin-top: 5px;
  color: var(--text);
  font-size: 12px;
  font-weight: 640;
}

.update-box.is-up-to-date .update-box__status {
  color: var(--accent-strong);
}

.update-box.is-update-available .update-box__status {
  color: var(--accent-strong);
}

.update-box.is-error .update-box__status,
.update-box.is-offline .update-box__status {
  color: var(--danger);
}

.update-box__meta {
  display: flex;
  flex-wrap: wrap;
  gap: 4px;
  margin-top: 3px;
  color: var(--text-3);
  font-size: 10px;
}

.update-box__notes {
  margin-top: 5px;
  color: var(--text-2);
  font-size: 10.5px;
  line-height: 1.45;
}

.update-box__actions {
  display: flex;
  flex: 0 0 auto;
  align-items: center;
  gap: 6px;
}

.path-row {
  display: flex;
  align-items: center;
  gap: 10px;
  width: 100%;
}

.path-row__value {
  display: flex;
  flex: 1 1 auto;
  align-items: center;
  min-width: 0;
  height: 40px;
  padding: 0 13px;
  border-radius: 10px;
  font-size: 12px;
  line-height: 1.2;
}

.path-row .settings-open-directory,
.path-row .storage-path__button {
  height: 40px;
  padding: 0 14px;
  border-radius: 10px;
  font-size: 12px;
}

.path-row--editable {
  width: 100%;
}

.path-row--editable .path-row__input {
  flex: 1 1 auto;
  min-width: 0;
}

.path-row__input,
.path-row__value {
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-2);
  color: var(--text-2);
  font-family: var(--font-mono);
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.path-row__input {
  height: 40px;
  padding: 0 13px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-2);
  color: var(--text);
  font-family: var(--font-mono);
  font-size: 12px;
  outline: none;
}

.path-row__input:focus {
  border-color: color-mix(in srgb, var(--accent) 48%, var(--border));
  background: var(--surface);
}

.settings-footer {
  display: flex;
  flex: 0 0 auto;
  align-items: center;
  gap: 10px;
  width: 100%;
  max-width: 1040px;
  margin: 0 auto;
  padding: 8px 0 2px;
  border-top: 1px solid var(--border);
}

.settings-reset-button {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  gap: 6px;
  height: 32px;
  padding: 0 10px;
  border: 1px solid transparent;
  border-radius: 8px;
  background: transparent;
  color: var(--text-2);
  font-family: inherit;
  font-size: 11.5px;
  font-weight: 620;
  cursor: pointer;
}

.settings-reset-button:hover {
  background: var(--surface-2);
  color: var(--text);
}

.settings-reset-button.is-armed {
  border-color: color-mix(in srgb, var(--danger) 35%, var(--border));
  background: var(--danger-soft);
  color: var(--danger);
}

.settings-reset-button:disabled {
  opacity: 0.5;
  cursor: default;
}

.settings-footer__feedback {
  display: flex;
  flex: 1;
  align-items: center;
  min-width: 0;
  justify-content: center;
}

.settings-footer__hint {
  color: var(--text-3);
  font-size: 10.5px;
}

.settings-footer__hint.is-dirty {
  color: var(--accent-strong);
  font-weight: 620;
}

.feedback {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  color: var(--accent-strong);
  font-size: 11px;
  font-weight: 620;
}

.feedback--error {
  color: var(--danger);
}

.primary-button {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  justify-content: center;
  gap: 6px;
  height: 34px;
  padding: 0 14px;
  border: 1px solid var(--accent);
  border-radius: 9px;
  background: var(--accent);
  color: var(--accent-contrast);
  font-family: inherit;
  font-size: 12px;
  font-weight: 700;
  cursor: pointer;
  transition:
    background 140ms ease,
    opacity 140ms ease;
}

.primary-button:hover {
  background: var(--accent-strong);
}

.primary-button:disabled {
  opacity: 0.6;
  cursor: default;
}

.slider-row {
  display: flex;
  align-items: center;
  gap: 10px;
  width: 100%;
}

.range-input {
  flex: 1;
  min-width: 0;
  height: 18px;
  margin: 0;
  accent-color: var(--accent);
  cursor: pointer;
}

.range-value {
  flex: 0 0 auto;
  min-width: 68px;
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 650;
  text-align: right;
  font-variant-numeric: tabular-nums;
}

.setting-row__control--end :deep(.acl-select) {
  max-width: 190px;
}

@media (max-width: 1020px) {
  .settings-body {
    grid-template-columns: 150px minmax(0, 1fr);
    gap: 10px;
  }

  .setting-row {
    grid-template-columns: 154px minmax(0, 1fr);
    gap: 14px;
    padding: 10px 14px;
  }
}

@media (max-width: 780px) {
  .settings-page {
    padding-right: 12px;
    padding-left: 12px;
  }

  .settings-body {
    grid-template-columns: 132px minmax(0, 1fr);
    gap: 8px;
  }

  .settings-nav__item {
    gap: 6px;
    padding: 0 8px;
    font-size: 11.5px;
  }

  .setting-row {
    grid-template-columns: minmax(0, 1fr);
    gap: 6px;
    padding: 9px 12px;
  }

  .setting-row__control--end {
    align-items: flex-start;
  }

  .path-row--editable {
    flex-wrap: wrap;
  }

  .path-row--editable .path-row__input {
    flex: 1 1 100%;
  }
}

@media (max-height: 680px) {
  .settings-page {
    padding-top: 8px;
    padding-bottom: 4px;
  }

  .settings-head__title {
    font-size: 21px;
  }

  .settings-body {
    gap: 8px;
    margin-top: 8px;
  }

  .settings-nav {
    gap: 0;
    padding: 4px;
  }

  .settings-nav__item {
    height: 30px;
    font-size: 11.5px;
  }

  .settings-footer {
    padding: 5px 0 1px;
  }

  .settings-reset-button,
  .primary-button {
    height: 30px;
  }
}
</style>
<style scoped>
.settings-modal-mask {
  position: fixed;
  inset: 0;
  z-index: 100;
  display: flex;
  align-items: center;
  justify-content: center;
  background: rgba(15, 23, 42, 0.42);
}

.settings-modal {
  width: min(350px, calc(100vw - 48px));
  padding: 19px 19px 16px;
  border: 1px solid var(--border);
  border-radius: 15px;
  background: var(--surface);
  box-shadow: 0 30px 70px -30px rgba(0, 0, 0, 0.48);
}

.settings-modal h2 {
  margin: 0;
  color: var(--text);
  font-size: 14.5px;
  font-weight: 750;
}

.settings-modal p {
  margin: 7px 0 17px;
  color: var(--text-2);
  font-size: 12.5px;
  line-height: 1.55;
}

.settings-modal footer {
  display: flex;
  justify-content: flex-end;
  gap: 8px;
}

.settings-modal__button,
.settings-modal__primary {
  height: 33px;
  padding: 0 15px;
  border-radius: 9px;
  font: inherit;
  font-size: 12.5px;
  font-weight: 700;
  cursor: pointer;
}

.settings-modal__button {
  border: 1px solid var(--border);
  background: var(--surface);
  color: var(--text-2);
}

.settings-modal__primary {
  border: 0;
  background: var(--accent);
  color: #fff;
}

.bedrock-path__text {
  overflow-wrap: anywhere;
}
</style>

