<script setup lang="ts">
import { computed, nextTick, onBeforeUnmount, onMounted, ref, watch } from 'vue'
import AclIcon from '../components/AclIcon.vue'
import AclDialog from '../components/AclDialog.vue'
import { playPanelReveal, playStaggerReveal } from '../utils/reveal'
import {
  hasResourceCategoryVisited,
  markResourceCategoryVisited,
  readResourceCategoryCache,
  writeResourceCategoryCache,
} from '../utils/resourceCache'
import { launcherLanguage } from '../i18n'
import CompatibilityInstallDialog from '../components/CompatibilityInstallDialog.vue'
import LoaderInstallDialog from '../components/LoaderInstallDialog.vue'
import AclSelect from '../components/AclSelect.vue'
import VersionLogo from '../components/VersionLogo.vue'
import PagerBar from '../components/PagerBar.vue'
import {
  CoreCallError,
  loadRemoteImage,
  useAclClient,
  type BedrockAddonPack,
  type BedrockCatalogVersion,
  type BedrockCompatibility,
  type BedrockResourceItem,
  type DownloadSourceId,
  type DownloadSourceProbeItem,
  type Edition,
  type InstallSummary,
  type JavaCatalog,
  type JavaLoader,
  type LibraryResource,
  type ResourceItem,
  type ResourceKind,
  type ResourceSort,
  type ResourceVersion,
  type VersionEntry,
} from '../composables/useAclClient'

type JavaVersion = JavaCatalog['versions'][number]
type LoaderChoice = JavaLoader | 'vanilla'
type VersionFilter = 'all' | 'release' | 'snapshot' | 'april_fools' | 'legacy'
type DownloadCategory = 'vanilla' | ResourceKind | 'library'

const categoryOptions: Array<{ id: DownloadCategory; label: string; icon: string }> = [
  { id: 'vanilla', label: '游戏', icon: 'cube_24_regular' },
  { id: 'mod', label: '模组', icon: 'puzzle_piece_24_regular' },
  { id: 'shader', label: '光影', icon: 'weather_sunny_24_regular' },
  { id: 'resourcepack', label: '资源包', icon: 'image_multiple_24_regular' },
  { id: 'modpack', label: '整合包', icon: 'box_multiple_24_regular' },
  { id: 'library', label: '我的资源', icon: 'library_24_regular' },
]
const resourceKindLabels: Record<ResourceKind, string> = {
  mod: '模组',
  shader: '光影',
  resourcepack: '资源包',
  modpack: '整合包',
}

const loaderLabels: Record<LoaderChoice, string> = {
  vanilla: '原版',
  fabric: 'Fabric',
  quilt: 'Quilt',
  forge: 'Forge',
  neoforge: 'NeoForge',
}

const filterOptions: Array<{ id: VersionFilter; label: string }> = [
  { id: 'all', label: '全部' },
  { id: 'release', label: '正式版' },
  { id: 'snapshot', label: '快照' },
  { id: 'april_fools', label: '愚人节' },
  { id: 'legacy', label: '远古版' },
]

const downloadSourceFallback: Array<{ id: DownloadSourceId; label: string }> = [
  { id: 'official', label: '官方源' },
  { id: 'bmclapi', label: 'BMCLAPI' },
]

const resourceSortOptions: Array<{ value: ResourceSort; label: string }> = [
  { value: 'relevance', label: '相关度优先' },
  { value: 'downloads', label: '下载量从高到低' },
  { value: 'follows', label: '关注量从高到低' },
  { value: 'updated', label: '最近更新' },
  { value: 'newest', label: '最新发布' },
]

const client = useAclClient()
const requestedInitialTab = client.downloadRequestedTab.value
const tab = ref<Edition>(requestedInitialTab || client.currentEdition.value || 'java')
if (requestedInitialTab) {
  client.downloadRequestedTab.value = ''
}
const activeCategory = ref<DownloadCategory>('vanilla')
const notice = ref('')
const noticeError = ref(false)
const compatDialogOpen = ref(false)
const uninstallDialogOpen = ref(false)
const uninstalling = ref(false)
const versionFilter = ref<VersionFilter>('all')
const installDialogVersion = ref('')
const installDialogLoader = ref<LoaderChoice>('vanilla')
const installingBedrockId = ref('')
const cancellingBedrockId = ref('')
const bedrockCatalogRef = ref<HTMLElement | null>(null)

const resourceQuery = ref('')
const resourceSort = ref<ResourceSort>('downloads')
const resourceItems = ref<ResourceItem[]>([])
const resourceTotal = ref(0)
const resourceLoading = ref(false)
const resourceLoadingMore = ref(false)
const resourceError = ref('')
const resourceLibrary = ref<LibraryResource[]>([])
const libraryLoading = ref(false)
const libraryError = ref('')
const libraryFilter = ref<'all' | ResourceKind>('all')
const pendingLibraryDelete = ref('')
const libraryBusy = ref('')
const libraryImporting = ref(false)
const bedrockLibraryImporting = ref(false)
const libraryVersionId = ref('')
const libraryVersionOpen = ref(false)
const libraryVersionBox = ref<HTMLElement | null>(null)
const RESOURCE_PAGE_SIZE = 24
const RESOURCE_MAX_OFFSET = 5000
let resourceRequestToken = 0
let resourceSearchTimer: ReturnType<typeof setTimeout> | undefined
let restoringResourceCategory = false
const resourceNextOffset = ref(0)
const resourcePage = ref(1)

const resourceDialogOpen = client.resourceInstallDialogOpen
const resourceDialogProject = ref<ResourceItem | null>(null)
const resourceCoverBroken = ref(false)
const brokenCovers = ref<Record<string, boolean>>({})
const resourceSelectedEntryId = ref('')
const resourceVersions = ref<ResourceVersion[]>([])
const resourceVersionLoading = ref(false)
const resourceVersionError = ref('')
const resourceSelectedVersionId = ref('')
const resourceInstalling = ref(false)
const resourceInstallError = ref('')
let resourceVersionToken = 0
const resourceInstallStage = ref('')
const resourceProgressKey = ref('')
const resourceInstallCancelling = ref(false)
let resourceInstallCancelled = false
const shaderLoader = ref<'fabric' | 'neoforge' | 'forge'>('fabric')

const shaderLoaderOptions: Array<'fabric' | 'neoforge' | 'forge'> = ['fabric', 'neoforge', 'forge']

interface ShaderPrerequisiteSpec {
  projectId: string
  name: string
}

const shaderPrerequisiteMap: Record<string, ShaderPrerequisiteSpec[]> = {
  fabric: [
    { projectId: 'P7dR8mSH', name: 'Fabric API' },
    { projectId: 'AANobbMI', name: 'Sodium' },
    { projectId: 'YL57xq9U', name: 'Iris' },
  ],
  quilt: [
    { projectId: 'P7dR8mSH', name: 'Fabric API' },
    { projectId: 'AANobbMI', name: 'Sodium' },
    { projectId: 'YL57xq9U', name: 'Iris' },
  ],
  neoforge: [
    { projectId: 'AANobbMI', name: 'Sodium' },
    { projectId: 'YL57xq9U', name: 'Iris' },
  ],
  forge: [
    { projectId: 'sk9rgfiA', name: 'Embeddium' },
    { projectId: 'GchcoXML', name: 'Oculus' },
  ],
}

function shaderEffectiveLoader(entry: VersionEntry | null): string {
  if (!entry) {
    return 'vanilla'
  }
  const loader = entryLoader(entry)
  return loader === 'vanilla' ? shaderLoader.value : loader
}

function shaderPrerequisiteSpecs(loader: string): ShaderPrerequisiteSpec[] {
  return shaderPrerequisiteMap[loader] ?? []
}

function shaderPrerequisiteQueryLoader(loader: string): string {
  return loader === 'quilt' ? 'fabric' : loader
}

const shaderPrerequisites = computed(() => shaderPrerequisiteSpecs(shaderEffectiveLoader(resourceSelectedEntry.value)))

interface ShaderPrerequisiteChoice {
  versions: ResourceVersion[]
  selectedId: string
  loading: boolean
  error: string
}

const shaderPrerequisiteChoices = ref<Record<string, ShaderPrerequisiteChoice>>({})

const shaderPrerequisiteRows = computed(() =>
  shaderPrerequisites.value.map((prerequisite) => {
    const entry = resourceSelectedEntry.value
    const installed = entry ? installedResourceForVersion(prerequisite.projectId, entry.id) : false
    const choice = shaderPrerequisiteChoices.value[prerequisite.projectId]
    const versions = choice?.versions ?? []
    const selectedId = choice?.selectedId ?? ''
    const selected = versions.find((item) => item.id === selectedId) ?? null
    return {
      ...prerequisite,
      installed,
      loading: choice?.loading ?? false,
      error: choice?.error ?? '',
      versions,
      selectedId,
      selected,
    }
  }),
)

const shaderPrerequisiteBlocked = computed(() => {
  if (activeResourceKind.value !== 'shader' || !resourceSelectedEntry.value) {
    return false
  }
  return shaderPrerequisiteRows.value.some((row) => !row.installed && (!row.selected || row.loading))
})

const shaderLoaderPlanText = computed(() => {
  const entry = resourceSelectedEntry.value
  if (!entry || shaderPrerequisites.value.length === 0) {
    return ''
  }
  const rows = shaderPrerequisiteRows.value
  if (rows.every((row) => row.installed)) {
    return '已安装所需前置模组'
  }
  if (rows.some((row) => !row.installed && row.loading)) {
    return '正在匹配当前游戏版本的前置模组版本'
  }
  const missing = rows.filter((row) => !row.installed)
  if (missing.some((row) => !row.selected)) {
    return '请选择前置模组版本后再安装'
  }
  const labels = missing.map((row) => `${row.name} ${row.selected?.versionNumber || row.selected?.name || ''}`.trim())
  if (launcherLanguage.value === 'en_us') {
    return `Prerequisites to install: ${labels.join('、')}`
  }
  return `将安装所选前置：${labels.join('、')}`
})

function shaderPrerequisiteOptions(projectId: string): Array<{ value: string; label: string; hint?: string }> {
  const choice = shaderPrerequisiteChoices.value[projectId]
  return (choice?.versions || []).map((version, index) => ({
    value: version.id,
    label: `${version.versionNumber || version.name}${index === 0 ? ' · 最新' : ''}`,
    hint: [version.name, formatSize(version.file.size), version.datePublished ? formatResourceDate(version.datePublished) : ''].filter(Boolean).join('，'),
  }))
}

function selectShaderPrerequisite(projectId: string, versionId: string): void {
  const current = shaderPrerequisiteChoices.value[projectId]
  if (!current) {
    return
  }
  shaderPrerequisiteChoices.value = {
    ...shaderPrerequisiteChoices.value,
    [projectId]: { ...current, selectedId: versionId },
  }
}

const modrinthCategoryLabels: Record<string, string> = {
  atmosphere: '氛围',
  bloom: '泛光',
  cartoony: '卡通',
  cartoon: '卡通',
  fantasy: '奇幻',
  realistic: '写实',
  'semi-realistic': '半写实',
  stylized: '风格化',
  'vanilla-like': '原版风',
  vanilla: '原版',
  colorful: '色彩丰富',
  dark: '暗色',
  light: '明亮',
  minimalist: '极简',
  simplistic: '简约',
  soft: '柔和',
  vibrant: '鲜艳',
  water: '水体',
  clouds: '云层',
  shadows: '阴影',
  reflections: '反射',
  lighting: '光照',
  'post-processing': '后期',
  'anti-aliasing': '抗锯齿',
  'path-tracing': '路径追踪',
  'ray-tracing': '光线追踪',
  pbr: '物理渲染',
  performance: '性能',
  hdr: '高动态光照',
  'low-res': '低分辨率',
  'high-res': '高分辨率',
  blocks: '方块',
  items: '物品',
  entities: '实体',
  environment: '环境',
  decorations: '装饰',
  decoration: '装饰',
  fonts: '字体',
  gui: '界面',
  modded: '模组',
  adventure: '冒险',
  combat: '战斗',
  magic: '魔法',
  technology: '科技',
  worldgen: '世界生成',
  optimization: '优化',
  utility: '实用',
  library: '前置库',
  storage: '存储',
  food: '食物',
  mobs: '生物',
  equipment: '装备',
  transportation: '交通',
  automation: '自动化',
  economy: '经济',
  'game-mechanics': '游戏机制',
  management: '管理',
  minigame: '小游戏',
  social: '社交',
  multiplayer: '多人',
  singleplayer: '单人',
  creative: '创造',
  exploration: '探索',
  quests: '任务',
  survival: '生存',
  challenge: '挑战',
  tweaks: '微调',
  fun: '趣味',
  gameplay: '玩法',
  datapack: '数据包',
  rpg: '角色扮演',
  'sci-fi': '科幻',
  horror: '恐怖',
  medieval: '中世纪',
  modern: '现代',
  audio: '音频',
  music: '音乐',
  animated: '动态',
  detailed: '精细',
  traditional: '传统',
  themed: '主题',
  retro: '复古',
  cute: '可爱',
  spooky: '怪诞',
  '3d': '立体',
  adventure_mode: '冒险',
  'eight-bit': '八位',
  'eight_bit': '八位',
  '16-bit': '十六位',
  '16_bit': '十六位',
  '32-bit': '三十二位',
  '32_bit': '三十二位',
  '64-bit': '六十四位',
  '64_bit': '六十四位',
  '128-bit': '一百二十八位',
  '128_bit': '一百二十八位',
  '256-bit': '二百五十六位',
  '256_bit': '二百五十六位',
  '512-bit': '五百一十二位',
  '512_bit': '五百一十二位',
  minecraft: '我的世界',
  'realistic_sky': '写实天空',
  'custom-model': '自定义模型',
  'custom-models': '自定义模型',
  'ore-generation': '矿物生成',
  'world-generation': '世界生成',
  structures: '结构',
  mobs_plus: '更多生物',
  'mob-variants': '生物变种',
  'game-mechanic': '游戏机制',
  'user-interface': '用户界面',
  'quality-of-life': '体验优化',
  'bug-fixes': '问题修复',
  'data-pack': '数据包',
  'mod-support': '模组支持',
  'resource-pack': '资源包',
  'shader-pack': '光影包',
  'modpack-tools': '整合包工具',
  'server-utilities': '服务器工具',
  'client-side': '客户端',
  'server-side': '服务端',
}

const isResourceCategory = computed(() => activeCategory.value !== 'vanilla' && activeCategory.value !== 'library')
const activeResourceKind = computed<ResourceKind>(() => activeCategory.value as ResourceKind)
const resourceHasMore = computed(
  () => resourceNextOffset.value < resourceTotal.value && resourceNextOffset.value < RESOURCE_MAX_OFFSET,
)
const resourceCapped = computed(() => resourceNextOffset.value >= RESOURCE_MAX_OFFSET && resourceTotal.value > RESOURCE_MAX_OFFSET)
const resourcePages = computed(() => {
  const capped = Math.min(resourceTotal.value, RESOURCE_MAX_OFFSET)
  return Math.max(1, Math.ceil(capped / RESOURCE_PAGE_SIZE))
})
const pageTitle = computed(() => {
  if (tab.value === 'bedrock') {
    return '下载基岩版'
  }
  if (activeCategory.value === 'vanilla') {
    return '下载游戏'
  }
  if (activeCategory.value === 'library') {
    return '我的资源'
  }
  return `下载${resourceKindLabels[activeResourceKind.value]}`
})
const installedJavaEntries = computed(() => client.versions.value.java)
const resourceSelectedEntry = computed<VersionEntry | null>(
  () => installedJavaEntries.value.find((item) => item.id === resourceSelectedEntryId.value) ?? null,
)
const resourceDialogEntries = computed(() => {
  const kind = activeResourceKind.value
  if (kind === 'mod' || kind === 'shader' || kind === 'modpack') {
    return installedJavaEntries.value.filter((entry) => entryLoader(entry) !== 'vanilla')
  }
  return installedJavaEntries.value
})
const resourceLibraryReady = ref(false)
const installedLibraryVersions = computed(() => client.versions.value.java)
const currentLibraryVersion = computed(() => installedLibraryVersions.value.find((item) => item.id === libraryVersionId.value) ?? null)
watch(
  installedLibraryVersions,
  (items) => {
    if (items.some((item) => item.id === libraryVersionId.value)) {
      return
    }
    const selected = client.config.value.selectedJavaVersion
    libraryVersionId.value = items.some((item) => item.id === selected) ? selected : items[0]?.id ?? ''
  },
  { immediate: true },
)
function installedResourceForVersion(projectId: string, targetVersionId: string): boolean {
  if (!projectId || !targetVersionId) {
    return false
  }
  return resourceLibrary.value.some((item) => item.projectId === projectId && item.targetVersion === targetVersionId)
}
function installedCopiesForSelectedProject(): LibraryResource[] {
  const project = resourceDialogProject.value
  if (!project) {
    return []
  }
  const kind = activeResourceKind.value
  return resourceLibrary.value.filter(
    (item) => item.kind === kind && (item.projectId === project.id || (!item.projectId && item.title === project.title)),
  )
}
function isResourceInstalledForSelectedEntry(entryId: string): boolean {
  if (!entryId) {
    return false
  }
  return installedCopiesForSelectedProject().some((item) => item.targetVersion === entryId)
}
function isResourceVersionInstalled(versionId: string): boolean {
  const entryId = resourceSelectedEntryId.value
  if (!entryId || !versionId) {
    return false
  }
  return installedCopiesForSelectedProject().some(
    (item) => item.targetVersion === entryId && item.versionId === versionId,
  )
}
const resourceInstallMode = computed<'install' | 'reinstall' | 'upgrade'>(() => {
  const versionId = resourceSelectedVersionId.value
  const entryId = resourceSelectedEntryId.value
  if (!versionId || !entryId) {
    return 'install'
  }
  const copies = installedCopiesForSelectedProject()
  if (copies.some((item) => item.targetVersion === entryId && item.versionId === versionId)) {
    return 'reinstall'
  }
  if (copies.length > 0) {
    return 'upgrade'
  }
  return 'install'
})
const resourceInstallLabel = computed(() => {
  if (resourceInstalling.value) {
    return '正在安装'
  }
  if (resourceInstallMode.value === 'reinstall') {
    return '重新安装'
  }
  if (resourceInstallMode.value === 'upgrade') {
    return '安装新版本'
  }
  return '安装'
})
const activeResourceProgress = computed(() => {
  const key = resourceProgressKey.value
  return key ? client.resourceInstallProgress.value[key] ?? null : null
})
const versionLibrary = computed(() =>
  libraryVersionId.value ? resourceLibrary.value.filter((item) => item.targetVersion === libraryVersionId.value) : [],
)
const filteredLibrary = computed(() =>
  libraryFilter.value === 'all'
    ? versionLibrary.value
    : versionLibrary.value.filter((item) => item.kind === libraryFilter.value),
)
const libraryCounts = computed(() => {
  const counts: Record<'all' | ResourceKind, number> = { all: versionLibrary.value.length, mod: 0, shader: 0, resourcepack: 0, modpack: 0 }
  for (const item of versionLibrary.value) {
    counts[item.kind] += 1
  }
  return counts
})
function chooseLibraryVersion(id: string): void {
  libraryVersionId.value = id
  libraryVersionOpen.value = false
  pendingLibraryDelete.value = ''
  void nextTick(() => revealCatalogRows())
}
function closeLibraryVersionOnOutside(event: PointerEvent): void {
  if (!libraryVersionOpen.value) return
  const target = event.target as Node | null
  if (libraryVersionBox.value && target && libraryVersionBox.value.contains(target)) return
  libraryVersionOpen.value = false
}

const versionQuery = ref('')
const catalogData = client.catalog
const catalogLoading = client.catalogLoading
const catalogError = client.catalogError
const downloadSourceSaving = ref(false)
const currentDownloadSource = computed(() => client.config.value.downloadSource)
const javaVersions = computed(() => catalogData.value?.versions ?? [])
const JAVA_PAGE_SIZE = 40
const BEDROCK_PAGE_SIZE = 30
const javaPage = ref(1)
const bedrockPage = ref(1)
const filteredJavaVersions = computed(() => {
  const query = versionQuery.value.trim().toLowerCase()
  return javaVersions.value.filter((version) => {
    if (query && !version.id.toLowerCase().includes(query)) {
      return false
    }
    const kind = version.iconKind || version.type
    const typeText = String(version.type || '').toLowerCase()
    const idText = String(version.id || '').toLowerCase()
    const legacy = kind === 'old_beta' || kind === 'old_alpha' || kind === 'legacy' ||
      typeText === 'old_beta' || typeText === 'old_alpha' || typeText === 'legacy' ||
      /^(a\d|b\d|c\d|inf-|rd-|classic|alpha|beta)/.test(idText)
    if (versionFilter.value === 'all') {
      return true
    }
    if (versionFilter.value === 'legacy') {
      return legacy
    }
    return kind === versionFilter.value
  })
})
const bedrockCatalogData = client.bedrockCatalog
const bedrockCatalogLoading = client.bedrockCatalogLoading
const bedrockCatalogError = client.bedrockCatalogError
const bedrockQuery = ref('')
const bedrockChannel = ref<'release' | 'preview'>('release')
const bedrockAllRows = computed(() => bedrockCatalogData.value?.versions ?? [])
function bedrockRowIsPreview(item: BedrockCatalogVersion): boolean {
  const channel = String(item.channel || '').toLowerCase()
  const type = String(item.type || '').toLowerCase()
  return channel === 'preview' || channel === 'beta' || type === 'preview' || type === 'beta'
}
const bedrockReleaseCount = computed(() => bedrockAllRows.value.filter((item) => !bedrockRowIsPreview(item)).length)
const bedrockPreviewCount = computed(() => bedrockAllRows.value.filter((item) => bedrockRowIsPreview(item)).length)
const bedrockCatalogRows = computed(() => {
  const query = bedrockQuery.value.trim().toLowerCase()
  const preview = bedrockChannel.value === 'preview'
  const rows = bedrockAllRows.value.filter((item) => bedrockRowIsPreview(item) === preview)
  return query
    ? rows.filter((item) => `${item.id} ${item.title ?? ''} ${item.type}`.toLowerCase().includes(query))
    : rows
})
watch(bedrockChannel, () => {
  bedrockPage.value = 1
})
const javaPageCount = computed(() => Math.max(1, Math.ceil(filteredJavaVersions.value.length / JAVA_PAGE_SIZE)))
const pagedJavaVersions = computed(() => {
  const start = (javaPage.value - 1) * JAVA_PAGE_SIZE
  return filteredJavaVersions.value.slice(start, start + JAVA_PAGE_SIZE)
})
const bedrockPageCount = computed(() => Math.max(1, Math.ceil(bedrockCatalogRows.value.length / BEDROCK_PAGE_SIZE)))
const pagedBedrockRows = computed(() => {
  const start = (bedrockPage.value - 1) * BEDROCK_PAGE_SIZE
  return bedrockCatalogRows.value.slice(start, start + BEDROCK_PAGE_SIZE)
})
watch(filteredJavaVersions, () => {
  javaPage.value = 1
})

watch(javaPageCount, (count) => {
  if (javaPage.value > count) {
    javaPage.value = count
  }
})
watch(bedrockCatalogRows, () => {
  bedrockPage.value = 1
})
watch(bedrockPageCount, (count) => {
  if (bedrockPage.value > count) {
    bedrockPage.value = count
  }
})
const latestRelease = computed(() => catalogData.value?.latest.release ?? '')
const latestReleaseVersion = computed(() => javaVersions.value.find((version) => version.id === latestRelease.value) ?? null)
const installedJavaIds = computed(() => new Set(client.versions.value.java.map((item) => item.id)))
const installedJavaIdList = computed(() => Array.from(installedJavaIds.value))
const installedJavaVersions = computed(() =>
  client.versions.value.java.map((item) => ({
    id: item.id,
    loader: item.loader,
    loaderVersion: item.loaderVersion,
    mcVersion: item.mcVersion,
  })),
)
const installedJavaCount = computed(() => installedJavaIds.value.size)
const selectedJava = computed(() => client.config.value.selectedJavaVersion)
const latestActionLabel = computed(() => {
  const version = latestReleaseVersion.value
  if (!version) {
    return '暂无可用版本'
  }
  if (installedJavaIds.value.has(version.id)) {
    return '已安装最新正式版'
  }
  return '下载最新正式版'
})
const installing = computed(() => client.javaInstallTask.value?.status === 'running')
const selectedBedrock = computed(() => client.config.value.selectedBedrockVersion)
const installedBedrockIds = computed(
  () => new Set(client.versions.value.bedrock.filter((item) => item.hasExecutable !== false).map((item) => item.id)),
)
const bedrockInstalledCount = computed(() => installedBedrockIds.value.size)
type BedrockDownloadSourceId = 'auto' | 'official' | 'xbox-cn'
const bedrockDownloadSource = ref<BedrockDownloadSourceId>('auto')
try {
  const savedBedrockSource = window.localStorage.getItem('acl.bedrockDownloadSource')
  if (savedBedrockSource === 'official' || savedBedrockSource === 'xbox-cn' || savedBedrockSource === 'auto') {
    bedrockDownloadSource.value = savedBedrockSource
  }
} catch {
  void 0
}
watch(bedrockDownloadSource, (value) => {
  try {
    window.localStorage.setItem('acl.bedrockDownloadSource', value)
  } catch {
    void 0
  }
})
const bedrockSourceSelectOptions = [
  { value: 'auto', label: '自动选择', hint: '自动选择延迟最低的线路' },
  { value: 'official', label: '微软官方线路', hint: '使用微软官方分发线路' },
  { value: 'xbox-cn', label: '微软中国线路', hint: '使用国内加速线路' },
]
const bedrockSourceStateText = computed(() => {
  if (bedrockDownloadSource.value === 'official') {
    return '微软官方线路'
  }
  if (bedrockDownloadSource.value === 'xbox-cn') {
    return '微软中国线路'
  }
  return '自动选择'
})
const bedrockReleaseRows = computed(() => bedrockAllRows.value.filter((item) => !bedrockRowIsPreview(item)))
const bedrockLatestItem = computed(() => {
  const rows = bedrockReleaseRows.value
  return rows.find((item) => item.directInstall) ?? rows[0] ?? null
})
const bedrockLatestRelease = computed(() => bedrockLatestItem.value?.id ?? '')
const bedrockLatestBusy = computed(() => {
  const item = bedrockLatestItem.value
  return item ? bedrockIsBusy(item) : false
})
const bedrockLatestActionLabel = computed(() => {
  const item = bedrockLatestItem.value
  if (!item) {
    return '暂无可用版本'
  }
  if (compatibility.value?.native) {
    if (bedrockIsBusy(item)) {
      return `下载中 ${Math.floor(bedrockProgress(item.id)?.percent ?? 0)}%`
    }
    if (!item.directInstall) {
      return '暂无直装包'
    }
    if (installedBedrockIds.value.has(item.id)) {
      return selectedBedrock.value === item.id ? '已选中最新版' : '使用最新版'
    }
    return '下载最新可安装版'
  }
  if (!compatibility.value?.ready) {
    return compatibility.value?.state === 'incomplete' ? '修复兼容层' : '安装兼容层'
  }
  return '下载最新可安装版'
})
const bedrockLatestActionDisabled = computed(() => {
  const item = bedrockLatestItem.value
  return !item || bedrockCatalogActionDisabled(item)
})
function installLatestBedrock(): void {
  const item = bedrockLatestItem.value
  if (!item) {
    return
  }
  void handleBedrockCatalogAction(item)
}

const installedBedrockCount = computed(() => installedBedrockIds.value.size)
const bedrockProgressMap = client.bedrockInstallProgress
const compatibility = computed(() => client.bedrockCompatibility.value)
const bedrockLoading = computed(() => compatibility.value === null)
const bedrockWindows = computed(() => compatibility.value?.native === true)
const bedrockCompatPlatform = computed(
  () => compatibility.value !== null && !compatibility.value.native,
)
const bedrockReady = computed(() => compatibility.value?.ready === true)
const bedrockIncompatible = computed(
  () => compatibility.value !== null && !compatibility.value.compatible,
)
const autoUpdateStatus = client.bedrockAutoUpdateStatus
const autoUpdateNotice = client.bedrockAutoUpdateNotice
const bedrockUpdatePending = computed(
  () =>
    compatibility.value !== null &&
    compatibility.value.compatible &&
    !compatibility.value.native &&
    (compatibility.value.updateAvailable ||
      compatibility.value.state === 'update_available' ||
      autoUpdateStatus.value === 'failed'),
)
const bedrockVersionText = computed(() => {
  const compat = compatibility.value
  if (!compat) {
    return ''
  }
  if (compat.updateAvailable && compat.installedVersion) {
    return `${compat.installedVersion} 到 ${compat.runtime.version}`
  }
  if (compat.ready && compat.installedVersion) {
    return compat.installedVersion
  }
  return compat.runtime.version
})
const bedrockPlatformTitle = computed(() => {
  const platform = compatibility.value?.platform
  if (platform === 'windows') {
    return 'Windows 基岩版'
  }
  if (platform === 'linux') {
    return 'Linux 基岩版'
  }
  if (platform === 'macos') {
    return 'macOS 基岩版'
  }
  return bedrockLoading.value ? 'Minecraft 基岩版' : '基岩版'
})
const bedrockStatusText = computed(() => {
  const compat = compatibility.value
  if (!compat) {
    return '正在读取运行环境'
  }
  if (!compat.compatible) {
    return '当前设备不满足要求'
  }
  if (autoUpdateStatus.value === 'updating') {
    return '正在更新'
  }
  if (bedrockUpdatePending.value) {
    return autoUpdateStatus.value === 'failed' ? '更新失败' : `可更新到 ${compat.runtime.version}`
  }
  if (compat.ready) {
    return '已安装'
  }
  if (compat.state === 'incomplete') {
    return '需要修复'
  }
  return '未安装'
})
const bedrockActionLabel = computed(() => {
  const compat = compatibility.value
  if (!compat) {
    return '正在读取运行环境'
  }
  if (compat.native) {
    if (installedBedrockCount.value > 0) {
      return '启动游戏'
    }
    return '选择版本'
  }
  if (!compat.compatible) {
    return '设备不兼容'
  }
  if (autoUpdateStatus.value === 'updating') {
    return '正在更新兼容层'
  }
  if (bedrockUpdatePending.value) {
    return autoUpdateStatus.value === 'failed'
      ? `重试更新 ${compat.runtime.name}`
      : `更新 ${compat.runtime.name}`
  }
  if (!compat.ready) {
    return compat.state === 'incomplete' ? `修复 ${compat.runtime.name}` : `安装 ${compat.runtime.name}`
  }
})
const bedrockActionDisabled = computed(() => {
  const compat = compatibility.value
  if (!compat) {
    return true
  }
  if (compat.native) {
    return false
  }
  if (autoUpdateStatus.value === 'updating') {
    return true
  }
  return !compat.compatible
})
const bedrockActionIcon = computed(() => {
  const compat = compatibility.value
  if (autoUpdateStatus.value === 'updating' || bedrockUpdatePending.value) {
    return 'arrow_clockwise_20_regular'
  }
  if (compat?.native) {
    return installedBedrockCount.value > 0 ? 'play_24_regular' : 'arrow_download_24_regular'
  }
  if (compat?.compatible && !compat?.ready) {
    return 'arrow_download_24_regular'
  }
  if (compat?.ready) {
  }
  return 'info_16_regular'
})
const downloadPageRoot = ref<HTMLElement | null>(null)
const javaCatalogList = ref<HTMLUListElement | null>(null)
type BedrockSection = 'versions' | 'mods' | 'textures' | 'shaders' | 'maps' | 'loaders' | 'library'
const bedrockSection = ref<BedrockSection>('versions')
const bedrockAddonBusy = ref(false)
const bedrockAddonNotice = ref('')
const bedrockAddonError = ref('')
const bedrockAddonPacks = client.bedrockAddons
const bedrockAddonLoading = client.bedrockAddonsLoading
const bedrockAddonLoadError = client.bedrockAddonsError

function isBedrockShaderPack(pack: { name: string; description: string }): boolean {
  const text = `${pack.name} ${pack.description}`.toLowerCase()
  return /光影|shader|deferred|renderdragon|visual|raytrac|vibrant/.test(text)
}

const bedrockResourcePacks = computed(() => {
  const packs = bedrockAddonPacks.value.packs ?? []
  return packs.filter((pack) => !isBedrockShaderPack(pack))
})

const bedrockShaderPacks = computed(() => {
  const packs = bedrockAddonPacks.value.packs ?? []
  return packs.filter((pack) => isBedrockShaderPack(pack) && pack.kind === 'resource')
})

const bedrockPackQuery = ref('')
const bedrockPackKind = ref<'all' | 'resource' | 'behavior' | 'skin'>('all')
const bedrockAddonsRefreshing = ref(false)
const bedrockResourceSites = [
  { name: 'MCPEDL', note: '基岩版模组、地图与资源包', url: 'https://mcpedl.com/' },
  { name: 'ModBay', note: '基岩版附加包与模组社区', url: 'https://modbay.org/' },
  { name: 'CurseForge Bedrock', note: 'CurseForge 基岩版模组与资源', url: 'https://www.curseforge.com/minecraft-bedrock' },
  { name: 'Planet Minecraft', note: '皮肤、资源包与地图作品', url: 'https://www.planetminecraft.com/' },
  { name: 'Minecraft 官方市场', note: '官方基岩版内容与皮肤', url: 'https://www.minecraft.net/en-us/marketplace' },
  { name: '苦力怕论坛', note: '中文基岩版资源与教程', url: 'https://klpbbs.com/' },
]

const bedrockActivePacks = computed(() => {
  const source = bedrockSection.value === 'shaders' ? bedrockShaderPacks.value : bedrockResourcePacks.value
  const query = bedrockPackQuery.value.trim().toLowerCase()
  const kind = bedrockPackKind.value
  return source.filter((pack) => {
    if (bedrockSection.value !== 'shaders' && kind !== 'all' && pack.kind !== kind) {
      return false
    }
    if (!query) {
      return true
    }
    return `${pack.name || ''} ${pack.description || ''} ${pack.folder || ''}`.toLowerCase().includes(query)
  })
})

async function refreshBedrockAddons(): Promise<void> {
  if (bedrockAddonsRefreshing.value) {
    return
  }
  bedrockAddonsRefreshing.value = true
  bedrockAddonNotice.value = ''
  bedrockAddonError.value = ''
  try {
    await client.loadBedrockAddons()
  } catch (cause) {
    bedrockAddonError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    bedrockAddonsRefreshing.value = false
  }
}

async function openBedrockResourceSite(url: string): Promise<void> {
  try {
    await client.openExternalUrl(url)
  } catch (cause) {
    bedrockAddonError.value = cause instanceof Error ? cause.message : String(cause)
  }
}

function bedrockSectionHint(section: BedrockSection): string {
  if (section === 'mods') return '行为包、模组与整合包'
  if (section === 'shaders') return '渲染与视觉资源包'
  if (section === 'textures') return '材质与贴图资源包'
  if (section === 'maps') return '地图与世界资源'
  if (section === 'loaders') return '兼容层、运行组件与版本源'
  if (section === 'library') return '已安装的基岩版资源'
  return ''
}

function bedrockPackKindLabel(kind: string): string {
  if (kind === 'behavior') return '行为包'
  if (kind === 'skin') return '皮肤包'
  return '资源包'
}

function bedrockLibraryPackMeta(pack: BedrockAddonPack): string {
  const version = pack.version ? `，${pack.version}` : ''
  return `${bedrockPackKindLabel(pack.kind)}${version}，${bedrockPackSize(pack.bytes)}`
}

function bedrockPackSize(bytes: number): string {
  if (!Number.isFinite(bytes) || bytes <= 0) return '0 KB'
  if (bytes >= 1024 * 1024 * 1024) return `${(bytes / (1024 * 1024 * 1024)).toFixed(2)} GB`
  if (bytes >= 1024 * 1024) return `${(bytes / (1024 * 1024)).toFixed(1)} MB`
  const kilobytes = bytes / 1024
  return `${kilobytes >= 100 ? Math.round(kilobytes) : kilobytes.toFixed(1)} KB`
}

async function loadBedrockAddons(): Promise<void> {
  await client.loadBedrockAddons()
}

async function removeBedrockPack(kind: 'resource' | 'behavior' | 'skin', folder: string): Promise<void> {
  bedrockAddonNotice.value = ''
  bedrockAddonError.value = ''
  try {
    await client.removeBedrockAddon(kind, folder)
    bedrockAddonNotice.value = '已删除'
  } catch (cause) {
    bedrockAddonError.value = cause instanceof Error ? cause.message : String(cause)
  }
}

async function removeBedrockLibraryPack(pack: BedrockAddonPack): Promise<void> {
  if (bedrockLibraryBusy.value) return
  const key = `${pack.kind}:${pack.folder}`
  bedrockLibraryBusy.value = key
  try {
    await removeBedrockPack(pack.kind, pack.folder)
    pendingBedrockLibraryDelete.value = ''
  } finally {
    bedrockLibraryBusy.value = ''
  }
}

async function openBedrockRuntimeInstall(): Promise<void> {
  if (bedrockAddonBusy.value) return
  bedrockAddonBusy.value = true
  bedrockAddonNotice.value = ''
  bedrockAddonError.value = ''
  try {
    await client.installBedrockRuntime(true)
    await client.refreshBedrockCompatibility().catch(() => undefined)
    bedrockAddonNotice.value = '兼容层已安装'
  } catch (cause) {
    bedrockAddonError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    bedrockAddonBusy.value = false
  }
}

async function removeBedrockRuntimeFromSection(): Promise<void> {
  uninstallDialogOpen.value = true
}

type BedrockResourceCategory = 'mods' | 'textures' | 'shaders' | 'maps'
const bedrockResourceQueryInput = ref('')
const bedrockResourceQuery = ref('')
const bedrockResourceSort = ref<ResourceSort>('updated')
const bedrockResourcePage = ref(1)
const bedrockResourcePages = ref(1)
const bedrockResourceTotal = ref(0)
const bedrockResourceItems = ref<BedrockResourceItem[]>([])
const bedrockResourceLoading = ref(false)
const bedrockResourceError = ref('')
const bedrockResourceNotice = ref('')
const bedrockResourceInstallingId = ref('')
const bedrockDetailLoading = ref(false)
const brokenBedrockCovers = ref<Record<string, boolean>>({})
const bedrockCoverResolved = ref<Record<string, string>>({})
const bedrockCoverCache = new Map<string, string>()
const bedrockCoverPending = new Set<string>()
const bedrockCoverQueue: string[] = []
let bedrockCoverActive = 0

function pumpBedrockCoverQueue(): void {
  while (bedrockCoverActive < 4 && bedrockCoverQueue.length > 0) {
    const url = bedrockCoverQueue.shift() as string
    bedrockCoverActive += 1
    void loadRemoteImage(url)
      .then((dataUrl) => {
        if (!dataUrl.startsWith('data:image/')) return
        bedrockCoverCache.set(url, dataUrl)
        bedrockCoverResolved.value = { ...bedrockCoverResolved.value, [url]: dataUrl }
      })
      .catch(() => undefined)
      .finally(() => {
        bedrockCoverPending.delete(url)
        bedrockCoverActive -= 1
        pumpBedrockCoverQueue()
      })
  }
}

function ensureBedrockCover(item: BedrockResourceItem): void {
  const url = item.cover
  if (!url) return
  const cached = bedrockCoverCache.get(url)
  if (cached) {
    if (bedrockCoverResolved.value[url] !== cached) {
      bedrockCoverResolved.value = { ...bedrockCoverResolved.value, [url]: cached }
    }
    return
  }
  if (bedrockCoverPending.has(url)) return
  bedrockCoverPending.add(url)
  bedrockCoverQueue.push(url)
  pumpBedrockCoverQueue()
}

function bedrockCoverSrc(item: BedrockResourceItem | null | undefined): string {
  const url = item?.cover
  if (!url) return ''
  return bedrockCoverResolved.value[url] ?? ''
}
type BedrockResourceView = {
  items: BedrockResourceItem[]
  page: number
  pages: number
  total: number
  query: string
  sort: ResourceSort
}
const bedrockResourceViewCache = new Map<BedrockResourceCategory, BedrockResourceView>()
let bedrockResourceRestoring = false
let bedrockDetailToken = 0
const bedrockDetailItem = ref<BedrockResourceItem | null>(null)
const bedrockDetailDownloadIndex = ref(0)
let bedrockResourceToken = 0
let bedrockResourceTimer: ReturnType<typeof setTimeout> | undefined
const bedrockResourceSectionLabels: Record<Exclude<BedrockResourceCategory, never>, string> = {
  mods: '模组',
  shaders: '光影',
  textures: '材质',
  maps: '地图',
}
const bedrockActiveResourceCategory = computed<BedrockResourceCategory | ''>(() => {
  if (bedrockSection.value === 'mods' || bedrockSection.value === 'textures' || bedrockSection.value === 'shaders' || bedrockSection.value === 'maps') {
    return bedrockSection.value
  }
  return ''
})
const bedrockResourceSectionActive = computed(() => bedrockActiveResourceCategory.value !== '')
const bedrockResourceSectionLabel = computed(() => {
  const category = bedrockActiveResourceCategory.value
  return category ? bedrockResourceSectionLabels[category] : '资源'
})
const bedrockLibraryFilter = ref<'all' | 'resource' | 'behavior' | 'skin'>('all')
const pendingBedrockLibraryDelete = ref('')
const bedrockLibraryBusy = ref('')
const bedrockLibraryPacks = computed(() => bedrockAddonPacks.value.packs ?? [])
const bedrockLibraryCounts = computed(() => {
  const counts: Record<'all' | 'resource' | 'behavior' | 'skin', number> = { all: bedrockLibraryPacks.value.length, resource: 0, behavior: 0, skin: 0 }
  for (const pack of bedrockLibraryPacks.value) {
    if (pack.kind === 'behavior' || pack.kind === 'skin') {
      counts[pack.kind] += 1
    } else {
      counts.resource += 1
    }
  }
  return counts
})
const filteredBedrockLibrary = computed(() => (
  bedrockLibraryFilter.value === 'all'
    ? bedrockLibraryPacks.value
    : bedrockLibraryPacks.value.filter((pack) => pack.kind === bedrockLibraryFilter.value)
))
const bedrockDetailDownloads = computed(() => {
  const item = bedrockDetailItem.value
  if (!item) return []
  return Array.isArray(item.downloadsList)
    ? item.downloadsList.filter((entry) => entry && entry.href && entry.internal === true)
    : []
})
const bedrockDetailDownload = computed(() => bedrockDetailDownloads.value[bedrockDetailDownloadIndex.value] ?? bedrockDetailDownloads.value[0] ?? null)
const bedrockDetailPrimaryLabel = computed(() => {
  const item = bedrockDetailItem.value
  if (!item) return ''
  if (bedrockDetailLoading.value) return '读取中'
  if (bedrockResourceInstallingId.value === item.id) return '安装中'
  if (isBedrockResourceInstalled(item)) return '已安装 · 重新安装'
  const target = bedrockDetailDownload.value
  if (!target || !target.internal) return '暂不支持启动器内下载'
  return '下载并安装'
})

function isBedrockResourceInstalled(item: BedrockResourceItem): boolean {
  const title = item.title.trim().toLowerCase()
  if (!title) return false
  return (bedrockAddonPacks.value.packs ?? []).some((pack) => {
    const name = (pack.name || '').trim().toLowerCase()
    return name.length > 0 && (name === title || title.includes(name) || name.includes(title))
  })
}

function deleteBedrockResourceViewCache(category: BedrockResourceCategory | ''): void {
  if (category) {
    bedrockResourceViewCache.delete(category)
  }
}

function restoreBedrockResourceView(category: BedrockResourceCategory, cached: BedrockResourceView): void {
  bedrockResourceRestoring = true
  bedrockResourceQuery.value = cached.query
  bedrockResourceQueryInput.value = cached.query
  bedrockResourceSort.value = cached.sort
  bedrockResourcePage.value = cached.page
  bedrockResourcePages.value = cached.pages
  bedrockResourceTotal.value = cached.total
  bedrockResourceItems.value = cached.items
  bedrockResourceError.value = ''
  bedrockResourceLoading.value = false
  brokenBedrockCovers.value = {}
  for (const item of cached.items) ensureBedrockCover(item)
  void nextTick(() => {
    bedrockResourceRestoring = false
    void category
    revealCatalogRows()
  })
}

async function loadBedrockResources(targetPage = bedrockResourcePage.value): Promise<void> {
  if (bedrockResourceTimer !== undefined) {
    clearTimeout(bedrockResourceTimer)
    bedrockResourceTimer = undefined
  }
  const category = bedrockActiveResourceCategory.value
  if (!category) {
    bedrockResourceLoading.value = false
    bedrockResourceItems.value = []
    return
  }
  const token = ++bedrockResourceToken
  const page = Math.min(833, Math.max(1, Math.floor(Number(targetPage) || 1)))
  const query = bedrockResourceQuery.value.trim()
  const sort = bedrockResourceSort.value
  bedrockResourceLoading.value = true
  bedrockResourceError.value = ''
  bedrockResourceNotice.value = ''
  brokenBedrockCovers.value = {}
  try {
    let result = await client.searchBedrockResources({
      category,
      page,
      sort,
      ...(query ? { q: query } : {}),
    })
    if (token !== bedrockResourceToken || bedrockActiveResourceCategory.value !== category) return
    if (result.items.length === 0 && page === 1 && !query) {
      await new Promise((resolve) => setTimeout(resolve, 360))
      if (token !== bedrockResourceToken || bedrockActiveResourceCategory.value !== category) return
      result = await client.searchBedrockResources({ category, page, sort })
      if (token !== bedrockResourceToken || bedrockActiveResourceCategory.value !== category) return
    }
    const items = Array.isArray(result.items) ? result.items : []
    const pages = Math.max(1, Number(result.pages ?? 1))
    const total = Math.max(items.length, Number(result.total ?? items.length))
    bedrockResourceItems.value = items
    for (const item of items) ensureBedrockCover(item)
    bedrockResourcePage.value = Math.max(1, Number(result.page ?? page))
    bedrockResourcePages.value = pages
    bedrockResourceTotal.value = total
    if (items.length > 0) {
      bedrockResourceViewCache.set(category, {
        items,
        page: bedrockResourcePage.value,
        pages,
        total,
        query,
        sort,
      })
    } else {
      bedrockResourceViewCache.delete(category)
    }
  } catch (cause) {
    if (token !== bedrockResourceToken) return
    deleteBedrockResourceViewCache(category)
    bedrockResourceItems.value = []
    bedrockResourcePages.value = 1
    bedrockResourceTotal.value = 0
    bedrockResourceError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    if (token === bedrockResourceToken) bedrockResourceLoading.value = false
  }
  void nextTick(() => revealCatalogRows())
}

function submitBedrockResourceSearch(): void {
  if (bedrockResourceTimer !== undefined) {
    clearTimeout(bedrockResourceTimer)
    bedrockResourceTimer = undefined
  }
  bedrockResourceQuery.value = bedrockResourceQueryInput.value.trim()
  bedrockResourcePage.value = 1
  bedrockResourceItems.value = []
  deleteBedrockResourceViewCache(bedrockActiveResourceCategory.value)
  void loadBedrockResources(1)
}

function clearBedrockResourceSearch(): void {
  bedrockResourceQueryInput.value = ''
  if (!bedrockResourceQuery.value) return
  bedrockResourceQuery.value = ''
  bedrockResourcePage.value = 1
  bedrockResourceItems.value = []
  deleteBedrockResourceViewCache(bedrockActiveResourceCategory.value)
  void loadBedrockResources(1)
}

function goBedrockResourcePage(page: number): void {
  if (bedrockResourceLoading.value) return
  const next = Math.min(bedrockResourcePages.value, Math.max(1, Math.floor(page)))
  if (next !== bedrockResourcePage.value) {
    void loadBedrockResources(next)
  }
}

watch(bedrockResourceQueryInput, (value) => {
  if (bedrockResourceTimer !== undefined) {
    clearTimeout(bedrockResourceTimer)
  }
  bedrockResourceTimer = setTimeout(() => {
    bedrockResourceTimer = undefined
    const next = value.trim()
    if (next === bedrockResourceQuery.value) return
    bedrockResourceQuery.value = next
    bedrockResourcePage.value = 1
    bedrockResourceItems.value = []
    deleteBedrockResourceViewCache(bedrockActiveResourceCategory.value)
    void loadBedrockResources(1)
  }, 420)
})

async function openBedrockDetail(item: BedrockResourceItem): Promise<void> {
  const token = ++bedrockDetailToken
  bedrockDetailItem.value = item
  bedrockDetailDownloadIndex.value = 0
  bedrockResourceNotice.value = ''
  bedrockResourceError.value = ''
  ensureBedrockCover(item)
  if (Array.isArray(item.downloadsList) && item.downloadsList.length > 0) {
    bedrockDetailLoading.value = false
    return
  }
  bedrockDetailLoading.value = true
  try {
    const detail = await client.loadBedrockResourceDetail(item.url)
    if (detail.cover && !item.cover) {
      item.cover = detail.cover
      item.icon = detail.cover
      ensureBedrockCover(item)
    }
    if (detail.description && !item.description) {
      item.description = detail.description
    }
    item.tags = detail.tags
    item.versions = detail.versions
    item.downloadsList = detail.downloadsList
    if (token === bedrockDetailToken && bedrockDetailItem.value?.id === item.id) {
      bedrockDetailItem.value = { ...item, downloadsList: detail.downloadsList }
    }
  } catch (cause) {
    if (token !== bedrockDetailToken) return
    bedrockResourceError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    if (token === bedrockDetailToken) {
      bedrockDetailLoading.value = false
    }
  }
}

function closeBedrockDetail(): void {
  if (bedrockResourceInstallingId.value) return
  bedrockDetailToken += 1
  bedrockDetailLoading.value = false
  bedrockDetailItem.value = null
}

function selectBedrockDetailDownload(index: number): void {
  if (index >= 0 && index < bedrockDetailDownloads.value.length) {
    bedrockDetailDownloadIndex.value = index
  }
}

async function installBedrockResourceFromMarket(item: BedrockResourceItem, href = ''): Promise<void> {
  if (bedrockResourceInstallingId.value) return
  if (bedrockInstalledCount.value === 0) return
  bedrockResourceInstallingId.value = item.id
  bedrockResourceNotice.value = ''
  bedrockResourceError.value = ''
  try {
    const count = await client.installBedrockResource({ url: item.url, title: item.title, ...(href ? { href } : {}) })
    bedrockResourceNotice.value = count > 1 ? `已安装 ${count} 个资源包` : '安装完成'
    await client.loadBedrockAddons().catch(() => undefined)
  } catch (cause) {
    bedrockResourceError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    bedrockResourceInstallingId.value = ''
  }
}

function installSelectedBedrockDetail(): void {
  const item = bedrockDetailItem.value
  if (!item || bedrockDetailLoading.value) return
  const target = bedrockDetailDownload.value
  if (!target) return
  if (!target.internal) {
    bedrockResourceError.value = '该资源暂不支持启动器内下载'
    return
  }
  if (bedrockInstalledCount.value === 0) return
  void installBedrockResourceFromMarket(item, target.href)
}

function goBedrockVersionsFromDialog(): void {
  if (bedrockResourceInstallingId.value) return
  bedrockDetailToken += 1
  bedrockDetailLoading.value = false
  bedrockDetailItem.value = null
  bedrockSection.value = 'versions'
}

function markBedrockCoverBroken(item: BedrockResourceItem): void {
  brokenBedrockCovers.value = { ...brokenBedrockCovers.value, [item.id]: true }
}

function selectBedrockSection(section: BedrockSection): void {
  bedrockSection.value = section
}

watch(bedrockSection, (section) => {
  if (section === 'mods' || section === 'textures' || section === 'shaders' || section === 'maps') {
    void loadBedrockAddons()
    if (bedrockResourceTimer !== undefined) {
      clearTimeout(bedrockResourceTimer)
      bedrockResourceTimer = undefined
    }
    bedrockResourceToken += 1
    const cached = bedrockResourceViewCache.get(section)
    if (cached && cached.items.length > 0) {
      restoreBedrockResourceView(section, cached)
      return
    }
    bedrockResourceRestoring = true
    bedrockResourceQuery.value = ''
    bedrockResourceQueryInput.value = ''
    bedrockResourceSort.value = 'updated'
    bedrockResourcePage.value = 1
    bedrockResourcePages.value = 1
    bedrockResourceTotal.value = 0
    bedrockResourceItems.value = []
    bedrockResourceError.value = ''
    bedrockResourceLoading.value = false
    void nextTick(() => {
      bedrockResourceRestoring = false
    })
    void loadBedrockResources(1)
  } else if (section === 'library') {
    bedrockAddonNotice.value = ''
    bedrockAddonError.value = ''
    pendingBedrockLibraryDelete.value = ''
    void loadBedrockAddons()
  }
})
watch(bedrockResourceSort, () => {
  if (bedrockResourceRestoring || !bedrockResourceSectionActive.value) return
  bedrockResourcePage.value = 1
  bedrockResourceItems.value = []
  deleteBedrockResourceViewCache(bedrockActiveResourceCategory.value)
  void loadBedrockResources(1)
})
watch(bedrockInstalledCount, (count) => {
  if (count > 0 && bedrockResourceSectionActive.value && !bedrockResourceLoading.value && bedrockResourceItems.value.length === 0 && !bedrockResourceError.value) {
    void loadBedrockResources(1)
  }
})
watch(tab, (next) => {
  if (next === 'bedrock') {
    void loadBedrockAddons()
    if (bedrockResourceSectionActive.value && bedrockResourceItems.value.length === 0 && !bedrockResourceLoading.value) {
      void loadBedrockResources(1)
    }
  }
})

const bedrockCatalogList = ref<HTMLUListElement | null>(null)
const resourceGrid = ref<HTMLElement | null>(null)
const libraryList = ref<HTMLElement | null>(null)
let revealFrame: number | undefined
let revealToken = 0

function cancelRevealFrame(): void {
  if (revealFrame !== undefined && typeof window !== 'undefined') {
    window.cancelAnimationFrame(revealFrame)
  }
  revealFrame = undefined
}

function selectDownloadCategory(id: DownloadCategory): void {
  if (activeCategory.value === id) {
    return
  }
  activeCategory.value = id
}

function revealCatalogRows(): void {
  cancelRevealFrame()
  const token = ++revealToken
  void nextTick(() => {
    if (typeof window === 'undefined' || token !== revealToken) {
      return
    }
    revealFrame = window.requestAnimationFrame(() => {
      revealFrame = undefined
      if (token !== revealToken) {
        return
      }
      if (client.activeNav.value !== 'download') {
        return
      }
      if (javaCatalogList.value) {
        playStaggerReveal(Array.from(javaCatalogList.value.children), {
          fromAbove: true,
          offsetY: -24,
          durationMs: 300,
          staggerMs: 30,
          maxStaggerIndex: 12,
          startScale: 0.975,
        })
      }
      if (bedrockCatalogList.value) {
        playStaggerReveal(Array.from(bedrockCatalogList.value.children), {
          fromAbove: true,
          offsetY: -24,
          durationMs: 300,
          staggerMs: 30,
          maxStaggerIndex: 12,
          startScale: 0.975,
        })
      }
      if (resourceGrid.value) {
        playStaggerReveal(Array.from(resourceGrid.value.children), {
          fromAbove: true,
          offsetY: -20,
          durationMs: 290,
          staggerMs: 26,
          maxStaggerIndex: 11,
          startScale: 0.98,
        })
      }
      if (libraryList.value) {
        playStaggerReveal(Array.from(libraryList.value.children), {
          fromAbove: true,
          offsetY: -20,
          durationMs: 290,
          staggerMs: 26,
          maxStaggerIndex: 11,
          startScale: 0.98,
        })
      }
    })
  })
}

watch(
  [pagedJavaVersions, pagedBedrockRows, tab, javaPage, bedrockPage],
  () => {
    revealCatalogRows()
  },
  { flush: 'post' },
)

watch(
  () => client.activeNav.value,
  (next, previous) => {
    if (next !== 'download' || previous === 'download') {
      return
    }
    void nextTick(() => {
      playPanelReveal(downloadPageRoot.value, { offsetY: 18, durationMs: 280 })
      revealCatalogRows()
    })
  },
  { flush: 'post' },
)

const downloadSourceStateText = computed(() => {
  const mode = currentDownloadSource.value
  if (mode === 'auto') {
    return '自动选择'
  }
  const item = downloadSourceFallback.find((source) => source.id === mode)
  return item?.label || mode
})

const downloadSourceSelectOptions = computed(() => {
  const items = downloadSourceFallback.map((item) => ({
    value: item.id,
    label: item.label,
    hint: item.id === 'official' ? '优先使用官方线路，失败时自动切换 BMCLAPI' : '优先使用 BMCLAPI 镜像，失败时自动切换官方线路',
  }))
  return [
    { value: 'auto', label: '自动选择', hint: '下载时自动测速，选择最快的可用线路' },
    ...items,
  ]
})

const latestActionDisabled = computed(() => {
  const version = latestReleaseVersion.value
  return !version || catalogLoading.value || installedJavaIds.value.has(version.id)
})

function openInstallDialog(versionId?: string, loader: LoaderChoice = 'vanilla'): void {
  const id = versionId || latestReleaseVersion.value?.id
  if (!id) {
    return
  }
  installDialogVersion.value = id
  installDialogLoader.value = loader
  client.javaInstallDialogOpen.value = true
}

function installLatestRelease(): void {
  if (latestReleaseVersion.value) {
    openInstallDialog(latestReleaseVersion.value.id, 'vanilla')
  }
}

onMounted(() => {
  if (catalogData.value === null && !catalogLoading.value) {
    void client.loadJavaCatalog(false)
  }
  revealCatalogRows()
  window.addEventListener('acl:page-display', revealCatalogRows)
  window.addEventListener('acl:page-display', syncRequestedDownloadTab)
  document.addEventListener('pointerdown', closeLibraryVersionOnOutside, true)
})

onBeforeUnmount(() => {
  cancelRevealFrame()
  if (resourceSearchTimer !== undefined) {
    clearTimeout(resourceSearchTimer)
  }
  window.removeEventListener('acl:page-display', revealCatalogRows)
  window.removeEventListener('acl:page-display', syncRequestedDownloadTab)
  document.removeEventListener('pointerdown', closeLibraryVersionOnOutside, true)
})

function syncRequestedDownloadTab(): void {
  const requested = client.downloadRequestedTab.value
  if (requested) {
    tab.value = requested
    client.downloadRequestedTab.value = ''
  }
}

async function chooseDownloadSource(id: DownloadSourceId): Promise<void> {
  if (downloadSourceSaving.value) {
    return
  }
  if (currentDownloadSource.value === id) {
    return
  }
  downloadSourceSaving.value = true
  notice.value = ''
  noticeError.value = false
  try {
    await client.updateConfig({ downloadSource: id })
  } catch (cause) {
    noticeError.value = true
    notice.value = cause instanceof Error ? cause.message : '切换下载源失败'
  } finally {
    downloadSourceSaving.value = false
  }
}

watch(tab, (next, previous) => {
  if (next !== previous) {
    notice.value = ''
    noticeError.value = false
  }
  if (next === 'bedrock' && bedrockCatalogData.value === null && !bedrockCatalogLoading.value) {
    void client.loadBedrockCatalog(false)
  }
  if (next === 'java' && isResourceCategory.value && !hasResourceCategoryVisited(activeResourceKind.value)) {
    enterResourceCategory(activeResourceKind.value)
  }
  if (next === 'java' && activeCategory.value === 'library') {
    void loadLibrary()
  }
})

function applyCachedResourceCategory(kind: ResourceKind): boolean {
  const cached = readResourceCategoryCache(kind)
  restoringResourceCategory = true
  if (!cached) {
    resourceItems.value = []
    resourceTotal.value = 0
    resourceNextOffset.value = 0
    resourcePage.value = 1
    resourceQuery.value = ''
    resourceSort.value = 'downloads'
    resourceError.value = ''
    resourceLoadingMore.value = false
    restoringResourceCategory = false
    return false
  }
  resourceItems.value = cached.items
  resourceTotal.value = cached.total
  resourceNextOffset.value = cached.nextOffset
  resourcePage.value = cached.page
  resourceQuery.value = cached.query
  resourceSort.value = cached.sort
  resourceError.value = ''
  resourceLoadingMore.value = false
  resourceLoading.value = false
  void nextTick(() => {
    restoringResourceCategory = false
    revealCatalogRows()
  })
  return true
}

function enterResourceCategory(kind: ResourceKind): void {
  if (resourceSearchTimer !== undefined) {
    clearTimeout(resourceSearchTimer)
    resourceSearchTimer = undefined
  }
  resourceRequestToken += 1
  const visited = hasResourceCategoryVisited(kind)
  const restored = applyCachedResourceCategory(kind)
  markResourceCategoryVisited(kind)
  if (!restored) {
    void loadResources(1)
    return
  }
  if (!visited) {
    void loadResources(resourcePage.value, { quiet: true })
  }
}

watch(activeCategory, (next) => {
  notice.value = ''
  noticeError.value = false
  if (next === 'library') {
    void loadLibrary()
  } else if (next !== 'vanilla') {
    enterResourceCategory(next as ResourceKind)
  }
})

watch(resourceSort, () => {
  if (restoringResourceCategory) {
    return
  }
  if (isResourceCategory.value) {
    resourcePage.value = 1
    void loadResources(1)
  }
})

async function refreshCatalog(): Promise<void> {
  if (installing.value || catalogLoading.value) {
    return
  }
  notice.value = ''
  noticeError.value = false
  await client.loadJavaCatalog(true)
}

async function refreshBedrockCatalog(): Promise<void> {
  if (bedrockCatalogLoading.value) {
    return
  }
  notice.value = ''
  noticeError.value = false
  await client.loadBedrockCatalog(true)
}

function formatDate(value: string): string {
  return value ? value.slice(0, 10) : '未知日期'
}

function formatType(value: string, kind = ''): string {
  if (kind === 'april_fools') {
    return '愚人节'
  }
  if (value === 'release') {
    return '正式版'
  }
  if (value === 'snapshot') {
    return '快照'
  }
  if (value === 'old_beta') {
    return '旧测试版'
  }
  if (value === 'old_alpha') {
    return '远古版'
  }
  if (value === 'legacy' || kind === 'legacy') {
    return '经典版'
  }
  if (value === 'beta') {
    return '测试版'
  }
  if (value === 'alpha') {
    return '内测版'
  }
  return '其他'
}

function resourceVersionTypeLabel(value: string): string {
  const type = (value || '').toLowerCase()
  if (type === 'release') {
    return '正式版'
  }
  if (type === 'beta') {
    return '测试版'
  }
  if (type === 'alpha') {
    return '内测版'
  }
  return '其他'
}

function bedrockVersionTypeLabel(value: string): string {
  const type = (value || '').toLowerCase()
  if (type === 'release') {
    return '正式版'
  }
  if (type === 'beta') {
    return '测试版'
  }
  if (type === 'preview') {
    return '预览版'
  }
  return '其他'
}

function resourceTagLabel(tag: string): string {
  if (launcherLanguage.value === 'en_us') {
    return tag
  }
  return modrinthCategoryLabels[tag.toLowerCase()] ?? ''
}

function resourceTagList(categories: string[] | undefined): string[] {
  const labels: string[] = []
  for (const tag of categories ?? []) {
    const label = resourceTagLabel(tag)
    if (label && !labels.includes(label)) {
      labels.push(label)
    }
    if (labels.length >= 4) {
      break
    }
  }
  return labels
}

const bedrockCategoryTagWords = new Set([
  'shader', 'shaders', 'shader pack', 'shaderpack', 'mod', 'mods', 'addon', 'addons', 'texture', 'textures',
  'map', 'maps', 'minecraft', 'bedrock', '光影', '模组', '材质', '地图', '附加包', '着色器',
])

function bedrockTagList(item: BedrockResourceItem): string[] {
  const labels: string[] = []
  const categoryLabel = (item.categoryLabel || bedrockResourceSectionLabels[item.category] || '').trim()
  const seen = new Set<string>()
  if (categoryLabel) seen.add(categoryLabel.toLowerCase())
  for (const raw of item.tags ?? []) {
    const source = raw.trim()
    if (!source) continue
    const key = source.toLowerCase()
    if (bedrockCategoryTagWords.has(key) || seen.has(key)) continue
    let label = source
    if (launcherLanguage.value !== 'en_us') {
      const mapped = modrinthCategoryLabels[key] ?? modrinthCategoryLabels[key.replace(/\s+/g, '-')]
      if (!mapped) {
        if (/^[\x20-\x7e]+$/.test(source) && /[a-z]/i.test(source)) continue
        label = source
      } else {
        label = mapped
      }
    }
    const normalized = label.toLowerCase()
    if (seen.has(normalized)) continue
    seen.add(normalized)
    labels.push(label)
    if (labels.length >= 2) break
  }
  return labels
}

function resourceDescription(project: { description?: string }): string {
  return (project.description || '').trim() || 'No description'
}

function versionTypeLabel(version: JavaVersion): string {
  return formatType(version.type, version.iconKind || '')
}

function formatSize(bytes: number): string {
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

function chooseCatalogVersion(version: JavaVersion): void {
  if (catalogLoading.value) {
    return
  }
  notice.value = ''
  noticeError.value = false
  openInstallDialog(version.id, 'vanilla')
}

function handleLoaderInstalled(summary: InstallSummary, loader: LoaderChoice, loaderVersion: string): void {
  noticeError.value = false
  if (loader === 'vanilla') {
    notice.value = client.config.value.autoSelectAfterInstall
      ? `Java ${summary.id} 安装完成 已选中`
      : `Java ${summary.id} 安装完成`
    return
  }
  notice.value = client.config.value.autoSelectAfterInstall
    ? `${loaderLabels[loader]} ${loaderVersion} 安装完成 已选中 ${summary.id}`
    : `${loaderLabels[loader]} ${loaderVersion} 安装完成 ${summary.id}`
}

function formatResourceDate(value?: string): string {
  if (!value) return ''
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return ''
  const month = String(date.getUTCMonth() + 1).padStart(2, '0')
  const day = String(date.getUTCDate()).padStart(2, '0')
  return `${date.getUTCFullYear()}-${month}-${day}`
}

function formatCount(value: number): string {
  if (value >= 100000000) {
    return `${(value / 100000000).toFixed(1)} 亿`
  }
  if (value >= 10000) {
    return `${(value / 10000).toFixed(1)} 万`
  }
  if (value >= 1000) {
    return `${(value / 1000).toFixed(1)}k`
  }
  return String(value)
}

function entryMcVersion(entry: VersionEntry): string {
  return entry.mcVersion || entry.id
}

function entryLoader(entry: VersionEntry): JavaLoader | 'vanilla' {
  const loader = (entry.loader || 'vanilla').toLowerCase()
  return loader === 'fabric' || loader === 'quilt' || loader === 'forge' || loader === 'neoforge' ? loader : 'vanilla'
}

function entryLoaderLabel(entry: VersionEntry): string {
  return loaderLabels[entryLoader(entry)]
}

async function loadResources(targetPage = resourcePage.value, options: { quiet?: boolean } = {}): Promise<void> {
  if (!isResourceCategory.value) {
    return
  }
  if (resourceSearchTimer !== undefined) {
    clearTimeout(resourceSearchTimer)
    resourceSearchTimer = undefined
  }
  const kind = activeResourceKind.value
  const token = ++resourceRequestToken
  if (!options.quiet) {
    resourceError.value = ''
  }
  resourceLoadingMore.value = false
  if (!options.quiet) {
    resourceLoading.value = true
  }
  const page = Math.min(500, Math.max(1, Math.floor(Number(targetPage) || 1)))
  const requestedOffset = (page - 1) * RESOURCE_PAGE_SIZE
  const query = resourceQuery.value.trim()
  const sort = resourceSort.value
  try {
    const result = await client.searchResources(kind, query, {
      sort,
      limit: RESOURCE_PAGE_SIZE,
      offset: requestedOffset,
    })
    if (token !== resourceRequestToken || activeResourceKind.value !== kind) {
      return
    }
    const nextOffset = requestedOffset + RESOURCE_PAGE_SIZE
    resourceItems.value = result.items
    resourceTotal.value = result.total
    resourcePage.value = page
    resourceNextOffset.value = nextOffset
    writeResourceCategoryCache(kind, { items: result.items, total: result.total, page, nextOffset, query, sort })
  } catch (cause) {
    if (token !== resourceRequestToken) {
      return
    }
    if (options.quiet) {
      return
    }
    resourceItems.value = []
    resourceTotal.value = 0
    resourceNextOffset.value = 0
    resourceError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    if (token === resourceRequestToken) {
      resourceLoading.value = false
    }
  }
  void nextTick(() => revealCatalogRows())
}

function goResourcePage(page: number): void {
  if (!isResourceCategory.value || resourceLoading.value) {
    return
  }
  const next = Math.min(resourcePages.value, Math.max(1, Math.floor(page)))
  if (next !== resourcePage.value) {
    void loadResources(next)
  }
}

function scheduleResourceSearch(): void {
  if (!isResourceCategory.value) {
    return
  }
  if (resourceSearchTimer !== undefined) {
    clearTimeout(resourceSearchTimer)
  }
  resourceSearchTimer = setTimeout(() => {
    resourceSearchTimer = undefined
    resourcePage.value = 1
    void loadResources(1)
  }, 380)
}

async function submitResourceSearch(): Promise<void> {
  resourcePage.value = 1
  await loadResources(1)
}

let libraryLoadToken = 0

async function loadLibrary(): Promise<void> {
  const token = ++libraryLoadToken
  libraryError.value = ''
  libraryLoading.value = true
  try {
    const quick = await client.loadResourceLibrary({ quick: true })
    if (token !== libraryLoadToken) {
      return
    }
    resourceLibrary.value = quick.items
    libraryLoading.value = false
    void nextTick(() => revealCatalogRows())
    void client
      .loadResourceLibrary()
      .then((full) => {
        if (token !== libraryLoadToken) {
          return
        }
        resourceLibrary.value = full.items
      })
      .catch(() => {
        void 0
      })
  } catch (cause) {
    if (token !== libraryLoadToken) {
      return
    }
    libraryError.value = cause instanceof Error ? cause.message : String(cause)
    libraryLoading.value = false
  } finally {
    if (token === libraryLoadToken) {
      libraryLoading.value = false
    }
  }
}

function closeResourceDialog(): void {
  if (resourceInstalling.value) {
    void cancelResourceInstallFlow()
    return
  }
  resourceVersionToken += 1
  resourceVersionLoading.value = false
  shaderPrerequisiteChoices.value = {}
  resourceDialogOpen.value = false
}

function minimizeResourceDialog(): void {
  if (resourceInstalling.value) {
    resourceDialogOpen.value = false
    return
  }
  closeResourceDialog()
}

async function cancelResourceInstallFlow(): Promise<void> {
  if (resourceInstallCancelling.value) {
    return
  }
  resourceInstallCancelled = true
  if (!resourceInstalling.value) {
    resourceVersionToken += 1
    resourceVersionLoading.value = false
    resourceDialogOpen.value = false
    return
  }
  resourceInstallCancelling.value = true
  try {
    await client.cancelResourceInstall()
  } catch {
  } finally {
    resourceInstallCancelling.value = false
  }
}

function autoSelectResourceEntry(): void {
  const entries = resourceDialogEntries.value
  if (entries.length === 0) {
    return
  }
  const selected = client.config.value.selectedJavaVersion || ''
  const preferred = entries.find((entry) => entry.id === selected) ?? entries[0]
  if (preferred) {
    void chooseResourceGameVersion(preferred)
  }
}

function openResourceDownload(item: ResourceItem): void {
  resourceVersionToken += 1
  resourceVersionLoading.value = false
  resourceDialogProject.value = item
  resourceSelectedEntryId.value = ''
  resourceSelectedVersionId.value = ''
  resourceVersions.value = []
  resourceVersionError.value = ''
  resourceInstallError.value = ''
  resourceInstallStage.value = ''
  shaderPrerequisiteChoices.value = {}
  shaderLoader.value = 'fabric'
  resourceCoverBroken.value = false
  resourceDialogOpen.value = true
  resourceProgressKey.value = ''
  resourceInstallCancelling.value = false
  resourceInstallCancelled = false
  void loadLibrary()
  autoSelectResourceEntry()
}

async function chooseResourceGameVersion(entry: VersionEntry): Promise<void> {
  if (resourceInstalling.value) {
    return
  }
  const project = resourceDialogProject.value
  if (!project) {
    return
  }
  const token = ++resourceVersionToken
  const kind = activeResourceKind.value
  resourceSelectedEntryId.value = entry.id
  resourceSelectedVersionId.value = ''
  resourceVersions.value = []
  resourceVersionError.value = ''
  resourceInstallError.value = ''
  resourceInstallStage.value = ''
  shaderPrerequisiteChoices.value = {}
  resourceVersionLoading.value = true
  try {
    const result = await client.loadResourceVersions(project.id, kind, entryMcVersion(entry), entryLoader(entry))
    if (token !== resourceVersionToken || !resourceDialogOpen.value) {
      return
    }
    resourceVersions.value = result.versions
    resourceSelectedVersionId.value = result.versions[0]?.id ?? ''
    if (kind === 'shader' && result.versions.length > 0) {
      void loadShaderPrerequisiteChoices(entry, token)
    }
  } catch (cause) {
    if (token !== resourceVersionToken || !resourceDialogOpen.value) {
      return
    }
    resourceVersionError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    if (token === resourceVersionToken) {
      resourceVersionLoading.value = false
    }
  }
}

async function loadShaderPrerequisiteChoices(entry: VersionEntry, token: number): Promise<void> {
  const effectiveLoader = shaderEffectiveLoader(entry)
  const specs = shaderPrerequisiteSpecs(effectiveLoader)
  const queryLoader = shaderPrerequisiteQueryLoader(effectiveLoader)
  const gameVersion = entryMcVersion(entry)
  const initial: Record<string, ShaderPrerequisiteChoice> = {}
  for (const prerequisite of specs) {
    if (installedResourceForVersion(prerequisite.projectId, entry.id)) {
      continue
    }
    initial[prerequisite.projectId] = { versions: [], selectedId: '', loading: true, error: '' }
  }
  shaderPrerequisiteChoices.value = initial
  await Promise.all(
    specs.map(async (prerequisite) => {
      if (installedResourceForVersion(prerequisite.projectId, entry.id)) {
        return
      }
      try {
        const matched = await client.loadResourceVersions(prerequisite.projectId, 'mod', gameVersion, queryLoader)
        if (token !== resourceVersionToken || !resourceDialogOpen.value || resourceSelectedEntryId.value !== entry.id) {
          return
        }
        const selectedId = matched.versions[0]?.id ?? ''
        shaderPrerequisiteChoices.value = {
          ...shaderPrerequisiteChoices.value,
          [prerequisite.projectId]: { versions: matched.versions, selectedId, loading: false, error: '' },
        }
      } catch (cause) {
        if (token !== resourceVersionToken || !resourceDialogOpen.value || resourceSelectedEntryId.value !== entry.id) {
          return
        }
        shaderPrerequisiteChoices.value = {
          ...shaderPrerequisiteChoices.value,
          [prerequisite.projectId]: {
            versions: [],
            selectedId: '',
            loading: false,
            error: cause instanceof Error ? cause.message : String(cause),
          },
        }
      }
    }),
  )
}

async function confirmResourceInstall(): Promise<void> {
  const project = resourceDialogProject.value
  const entry = resourceSelectedEntry.value
  const version = resourceVersions.value.find((item) => item.id === resourceSelectedVersionId.value)
  if (!project || !entry || !version || resourceInstalling.value || resourceVersionLoading.value) {
    return
  }
  const kind = activeResourceKind.value
  if (kind === 'shader' && shaderPrerequisiteBlocked.value) {
    resourceInstallError.value = launcherLanguage.value === 'en_us'
      ? 'Select a prerequisite version for this game version first'
      : '请先选好当前游戏版本的前置模组版本'
    return
  }
  const gameVersion = entryMcVersion(entry)
  const english = launcherLanguage.value === 'en_us'
  resourceInstalling.value = true
  client.resourceInstallTask.value = { title: project.title, progressKey: '' }
  resourceInstallError.value = ''
  resourceInstallStage.value = ''
  resourceInstallCancelled = false
  resourceInstallCancelling.value = false
  resourceProgressKey.value = ''
  const ensureNotCancelled = (): void => {
    if (resourceInstallCancelled) {
      throw new CoreCallError('CANCELLED', 'download cancelled')
    }
  }
  try {
    await loadLibrary()
    ensureNotCancelled()
    const targetVersionId = entry.id
    const targetLoader = entryLoader(entry)
    const prerequisiteNames: string[] = []
    if (kind === 'shader') {
      const loaderName = loaderLabels[targetLoader as LoaderChoice] ?? targetLoader
      for (const prerequisite of shaderPrerequisites.value) {
        ensureNotCancelled()
        if (installedResourceForVersion(prerequisite.projectId, targetVersionId)) {
          continue
        }
        const choice = shaderPrerequisiteChoices.value[prerequisite.projectId]
        const best = choice?.versions.find((item) => item.id === choice.selectedId)
        if (!best) {
          if (english) {
            throw new Error(`${loaderName} ${gameVersion} has no ${prerequisite.name} prerequisite available`)
          }
          throw new Error(`${loaderName} ${gameVersion} 缺少 ${prerequisite.name} 前置`)
        }
        resourceInstallStage.value = english
          ? `Installing prerequisite ${prerequisite.name}`
          : `正在安装前置 ${prerequisite.name}`
        resourceProgressKey.value = `${prerequisite.projectId}:${best.id}`
        if (client.resourceInstallTask.value) client.resourceInstallTask.value = { title: prerequisite.name, progressKey: resourceProgressKey.value }
        await client.installResource({
          projectId: prerequisite.projectId,
          versionId: best.id,
          kind: 'mod',
          gameVersion,
          targetVersion: targetVersionId,
          projectTitle: prerequisite.name,
          projectIcon: '',
          versionName: best.versionNumber || best.name,
        })
        ensureNotCancelled()
        prerequisiteNames.push(prerequisite.name)
      }
    }
    ensureNotCancelled()
    resourceInstallStage.value = kind === 'shader'
      ? (english ? 'Installing shader' : '正在安装光影')
      : (english ? `Installing ${kind}` : `正在安装${resourceKindLabels[kind]}`)
    resourceProgressKey.value = `${project.id}:${version.id}`
    client.resourceInstallTask.value = { title: project.title, progressKey: resourceProgressKey.value }
    await client.installResource({
      projectId: project.id,
      versionId: version.id,
      kind,
      gameVersion,
      targetVersion: targetVersionId,
      projectTitle: project.title,
      projectIcon: project.icon,
      versionName: version.versionNumber || version.name,
    })
    await loadLibrary()
    resourceVersionToken += 1
    resourceVersionLoading.value = false
    resourceDialogOpen.value = false
    noticeError.value = false
    if (english) {
      const prerequisiteText = prerequisiteNames.length > 0 ? ` (with prerequisites ${prerequisiteNames.join(', ')})` : ''
      notice.value = `${project.title} ${version.versionNumber || version.name} installed to ${targetVersionId}${prerequisiteText}`
    } else {
      const prerequisiteText = prerequisiteNames.length > 0 ? `（含前置 ${prerequisiteNames.join('、')}）` : ''
      notice.value = `${project.title} ${version.versionNumber || version.name} 已安装到 ${targetVersionId}${prerequisiteText}`
    }
  } catch (cause) {
    if (!resourceInstallCancelled) {
      resourceInstallError.value = cause instanceof Error ? cause.message : String(cause)
    }
    if (resourceInstallCancelled) {
      resourceVersionToken += 1
      resourceVersionLoading.value = false
      resourceDialogOpen.value = false
      noticeError.value = false
      notice.value = english ? 'Download cancelled' : '已取消下载并删除文件'
    }
  } finally {
    resourceInstalling.value = false
    resourceInstallStage.value = ''
    resourceProgressKey.value = ''
    resourceInstallCancelling.value = false
    client.resourceInstallTask.value = null
  }
}

async function importJavaResources(): Promise<void> {
  if (libraryImporting.value) return
  let paths: string[] = []
  try {
    paths = await client.pickFiles({ title: '导入资源', extensions: ['jar', 'zip', 'mrpack'], multiple: true })
  } catch (cause) {
    libraryError.value = cause instanceof Error ? cause.message : String(cause)
    return
  }
  if (paths.length === 0) return
  libraryImporting.value = true
  libraryError.value = ''
  try {
    const result = await client.importResourceFiles(paths, 'auto')
    await loadLibrary()
    noticeError.value = false
    notice.value = result.imported > 0 ? `已导入 ${result.imported} 个本地资源` : '没有可导入的资源文件'
  } catch (cause) {
    libraryError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    libraryImporting.value = false
  }
}

async function importBedrockResources(): Promise<void> {
  if (bedrockLibraryImporting.value) return
  let paths: string[] = []
  try {
    paths = await client.pickFiles({ title: '导入资源', extensions: ['mcpack', 'mcaddon', 'zip'], multiple: true })
  } catch (cause) {
    bedrockAddonError.value = cause instanceof Error ? cause.message : String(cause)
    return
  }
  if (paths.length === 0) return
  bedrockLibraryImporting.value = true
  bedrockAddonError.value = ''
  bedrockAddonNotice.value = ''
  let imported = 0
  let lastError = ''
  for (const path of paths) {
    try {
      imported += await client.importBedrockAddonLocal(path)
    } catch (cause) {
      lastError = cause instanceof Error ? cause.message : String(cause)
    }
  }
  try {
    await client.loadBedrockAddons()
  } catch {
    
  } finally {
    bedrockLibraryImporting.value = false
  }
  if (lastError) bedrockAddonError.value = lastError
  else bedrockAddonNotice.value = `已导入 ${imported} 个基岩版资源`
}

async function removeLibraryItem(item: LibraryResource): Promise<void> {
  if (libraryBusy.value) {
    return
  }
  const itemKey = `${item.kind}:${item.fileName}`
  libraryBusy.value = itemKey
  libraryError.value = ''
  try {
    await client.removeResource(item.kind, item.fileName)
    pendingLibraryDelete.value = ''
    await loadLibrary()
    noticeError.value = false
    notice.value = `已删除 ${item.title}`
  } catch (cause) {
    libraryError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    libraryBusy.value = ''
  }
}

function bedrockProgress(id: string) {
  return bedrockProgressMap.value[id]
}

function bedrockIsBusy(item: BedrockCatalogVersion): boolean {
  if (installingBedrockId.value === item.id || client.activeBedrockInstallId.value === item.id) {
    return true
  }
  const progress = bedrockProgress(item.id)
  return progress !== undefined && client.activeBedrockInstallId.value === item.id
    && ['probing', 'downloading', 'verifying', 'extracting', 'installing', 'store'].includes(progress.phase)
}

function formatSpeed(bytesPerSecond: number): string {
  if (!Number.isFinite(bytesPerSecond) || bytesPerSecond <= 0) {
    return '连接中'
  }
  return `${(bytesPerSecond / (1024 * 1024)).toFixed(1)} MB/s`
}

function bedrockCatalogActionLabel(item: BedrockCatalogVersion): string {
  if (compatibility.value?.native) {
    if (!item.directInstall) {
      return '暂无安装包'
    }
    if (bedrockIsBusy(item)) {
      const progress = bedrockProgress(item.id)
      if (progress?.phase === 'store') return '安装中'
      if (progress && progress.phase !== 'probing' && progress.phase !== 'downloading') {
        return `${Math.floor(progress.percent ?? 0)}%`
      }
      return progress?.phase === 'probing' ? '准备中' : `${Math.floor(progress?.percent ?? 0)}%`
    }
    if (installedBedrockIds.value.has(item.id)) {
      return selectedBedrock.value === item.id ? '已选中' : '使用此版本'
    }
    return '下载'
  }
  if (!compatibility.value?.ready) {
    return compatibility.value?.state === 'incomplete' ? '修复' : '安装'
  }
  return installedBedrockIds.value.has(item.id) ? '前往启动' : '前往启动'
}

function bedrockCatalogActionDisabled(item: BedrockCatalogVersion): boolean {
  if (compatibility.value?.native) {
    if (client.activeBedrockInstallId.value && client.activeBedrockInstallId.value !== item.id) {
      return true
    }
    return !item.directInstall || bedrockIsBusy(item) || (installedBedrockIds.value.has(item.id) && selectedBedrock.value === item.id)
  }
  return autoUpdateStatus.value === 'updating'
}

function bedrockCatalogTitle(item: BedrockCatalogVersion): string {
  return item.title || `Minecraft 基岩版 ${item.id}`
}

function bedrockRowMeta(item: BedrockCatalogVersion): string {
  const base = `${item.id}，${formatDate(item.releaseTime)}，${bedrockVersionTypeLabel(item.type)}`
  if (item.buildType === 'GDK' || (item.packageName || '').toLowerCase().endsWith('.msixvc')) {
    return item.directInstall ? `${base} · GDK 启动器内解包安装` : `${base} · GDK`
  }
  if (item.directInstall) {
    if (bedrockRowIsPreview(item)) {
      return `${base} · UWP（预览版需商店许可）`
    }
    return `${base} · UWP 可直接启动`
  }
  return base
}

function bedrockProgressLabel(item: BedrockCatalogVersion): string {
  const progress = bedrockProgress(item.id)
  if (!progress) {
    return '准备下载'
  }
  if (progress.phase === 'probing') {
    return '正在准备下载游戏文件'
  }
  if (progress.phase === 'store') {
    return '正在等待 Microsoft Store 安装…'
  }
  if (progress.phase !== 'downloading') {
    return `${progress.label || '正在安装'} ${progress.percent.toFixed(1)}%`
  }
  return `下载中 ${progress.percent.toFixed(1)}% ${formatSize(progress.downloadedBytes)} / ${formatSize(progress.totalBytes)} ${formatSpeed(progress.speedBytesPerSecond)}`
}

async function handleBedrockCatalogAction(item: BedrockCatalogVersion): Promise<void> {
  if (!compatibility.value?.native) {
    handleBedrockAction()
    return
  }
  if (!item.directInstall || bedrockIsBusy(item)) {
    return
  }
  notice.value = ''
  noticeError.value = false
  if (installedBedrockIds.value.has(item.id)) {
    try {
      await client.setEdition('bedrock')
      await client.selectVersion('bedrock', item.id)
      notice.value = `已选择 ${item.id}`
    } catch (cause) {
      noticeError.value = true
      notice.value = cause instanceof Error ? cause.message : String(cause)
    }
    return
  }
  installingBedrockId.value = item.id
  try {
    const summary = await client.installBedrockGame(item.id, false, bedrockDownloadSource.value)
    if (summary.storeInstall && !summary.installed) {
      noticeError.value = false
      notice.value = summary.message || '已打开 Microsoft Store，请在商店完成安装后重试'
      return
    }
    notice.value = client.config.value.autoSelectAfterInstall
      ? `${item.id} 已安装并选中`
      : `${item.id} 已安装`
  } catch (cause) {
    if (cause instanceof CoreCallError && cause.code === 'CANCELLED') {
      noticeError.value = false
      notice.value = '已取消下载'
    } else {
      noticeError.value = true
      notice.value = cause instanceof Error ? cause.message : String(cause)
    }
  } finally {
    installingBedrockId.value = ''
  }
}

async function cancelBedrockDownload(item: BedrockCatalogVersion): Promise<void> {
  if (cancellingBedrockId.value) {
    return
  }
  cancellingBedrockId.value = item.id
  try {
    await client.cancelBedrockGameInstall(item.id)
  } catch (cause) {
    noticeError.value = true
    notice.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    cancellingBedrockId.value = ''
  }
}

async function retryBedrockUpdate(): Promise<void> {
  notice.value = ''
  noticeError.value = false
  const result = await client.autoUpdateBedrockRuntime(true)
  if (client.bedrockAutoUpdateStatus.value === 'updated' && result) {
    const from = result.previousVersion || ''
    noticeError.value = false
    notice.value = from
      ? `${result.runtime.name} 已更新到 ${result.runtime.version}`
      : `${result.runtime.name} 已更新到 ${result.runtime.version}`
  } else if (client.bedrockAutoUpdateStatus.value === 'failed') {
    noticeError.value = true
    notice.value = client.bedrockAutoUpdateNotice.value || '兼容层更新失败'
  }
}

function handleBedrockAction(): void {
  const compat = compatibility.value
  if (!compat) {
    return
  }
  if (compat.native) {
    if (installedBedrockCount.value > 0) {
      const targetId = installedBedrockIds.value.has(selectedBedrock.value)
        ? selectedBedrock.value
        : (client.versions.value.bedrock[0]?.id ?? '')
      void (async () => {
        try {
          await client.setEdition('bedrock')
          if (targetId) {
            await client.selectVersion('bedrock', targetId)
          }
          client.navigate('launch')
        } catch (cause) {
          noticeError.value = true
          notice.value = cause instanceof Error ? cause.message : String(cause)
        }
      })()
      return
    }
    bedrockCatalogRef.value?.scrollIntoView({ behavior: 'smooth', block: 'start' })
    return
  }
  if (!compat.compatible) {
    return
  }
  if (autoUpdateStatus.value === 'updating') {
    return
  }
  if (bedrockUpdatePending.value) {
    void retryBedrockUpdate()
    return
  }
  if (!compat.ready) {
    compatDialogOpen.value = true
    return
  }
  void client.setEdition('bedrock')
  client.navigate('launch')
}

function openUninstallDialog(): void {
  uninstallDialogOpen.value = true
}

async function confirmUninstallRuntime(): Promise<void> {
  if (uninstalling.value) {
    return
  }
  uninstalling.value = true
  notice.value = ''
  noticeError.value = false
  try {
    const result = await client.uninstallBedrockRuntime()
    uninstallDialogOpen.value = false
    notice.value = result.uninstalled
      ? `${result.runtime.name} 已卸载`
      : '未安装'
  } catch (cause) {
    noticeError.value = true
    notice.value = cause instanceof Error ? cause.message : String(cause)
    uninstallDialogOpen.value = false
  } finally {
    uninstalling.value = false
  }
}

async function handleCompatibilityInstalled(result: BedrockCompatibility): Promise<void> {
  compatDialogOpen.value = false
  noticeError.value = false
  const updatedFrom = result.previousVersion && result.previousVersion !== result.runtime.version
  notice.value = updatedFrom
    ? `${result.runtime.name} 已从 ${result.previousVersion} 更新到 ${result.runtime.version}`
    : `${result.runtime.displayName} 已安装`
  try {
    await client.refreshBedrockCompatibility()
    await client.refreshVersions('bedrock')
  } catch {
    notice.value = `${result.runtime.displayName} 已安装`
  }
}
function hideBrokenIcon(event: Event): void {
  const target = event.target as HTMLImageElement | null
  if (target) {
    target.style.visibility = 'hidden'
  }
}
function markCoverBroken(item: ResourceItem, event: Event): void {
  brokenCovers.value[item.id] = true
  hideBrokenIcon(event)
}
function markDialogCoverBroken(event: Event): void {
  resourceCoverBroken.value = true
  hideBrokenIcon(event)
}
function revealImage(event: Event): void {
  const target = event.target as HTMLImageElement | null
  if (target) {
    target.style.visibility = ''
    target.classList.add('is-loaded')
  }
}

</script>

<template>
  <section ref="downloadPageRoot" class="download-page" aria-label="下载游戏">
    <header class="download-head">
      <div>
        <h1 class="download-head__title">{{ pageTitle }}</h1>
      </div>
      <div class="download-tabs" role="tablist" aria-label="游戏类型">
        <button
          class="download-tab"
          :class="{ 'is-active': tab === 'java' }"
          type="button"
          role="tab"
          :aria-selected="tab === 'java'"
          @click="tab = 'java'"
        >
          Java 版
        </button>
        <button
          class="download-tab"
          :class="{ 'is-active': tab === 'bedrock' }"
          type="button"
          role="tab"
          :aria-selected="tab === 'bedrock'"
          @click="tab = 'bedrock'"
        >
          基岩版
        </button>
      </div>
    </header>

    <nav v-if="tab === 'java'" class="download-categories" aria-label="下载分类">
      <button
        v-for="option in categoryOptions"
        :key="option.id"
        class="download-category"
        :class="{ 'is-active': activeCategory === option.id }"
        type="button"
        :data-download-category="option.id"
        :aria-pressed="activeCategory === option.id"
        @click="selectDownloadCategory(option.id)"
      >
        <AclIcon :name="option.icon" :size="16" />
        <span>{{ option.label }}</span>
      </button>
    </nav>

    <div v-if="tab === 'java' && activeCategory === 'vanilla'" class="download-body">
      <aside class="release-ledger" aria-label="版本目录摘要">
        <div>
          <p class="release-ledger__label">最新正式版</p>
          <p class="release-ledger__number">{{ latestRelease || '暂无' }}</p>
        </div>
        <dl class="release-ledger__stats">
          <div>
            <dt>版本数量</dt>
            <dd>{{ javaVersions.length }} 个版本</dd>
          </div>
          <div>
            <dt>已安装</dt>
            <dd>{{ installedJavaCount }} 个版本</dd>
          </div>
          <div>
            <dt>当前版本</dt>
            <dd>{{ selectedJava || '未选择' }}</dd>
          </div>
        </dl>
        <div class="download-source" data-download-source>
          <div class="download-source__head">
            <span class="download-source__label">下载源</span>
            <span class="download-source__state">{{ downloadSourceStateText }}</span>
          </div>
          <AclSelect
            class="download-source__select"
            :model-value="currentDownloadSource"
            :options="downloadSourceSelectOptions"
            :disabled="downloadSourceSaving || client.javaInstallTask.value?.status === 'running'"
            label="下载源"
            data-download-source-option
            @update:model-value="chooseDownloadSource($event as DownloadSourceId)"
          />
        </div>
        <div class="release-ledger__foot">
          <button
            class="release-ledger__primary"
            type="button"
            data-latest-install
            :disabled="latestActionDisabled"
            @click="installLatestRelease"
          >
            <AclIcon name="arrow_download_24_regular" :size="14" />
            <span>{{ latestActionLabel }}</span>
          </button>
          <button class="refresh-button" type="button" :disabled="catalogLoading" @click="refreshCatalog">
            <AclIcon name="arrow_clockwise_20_regular" :size="14" />
            <span>{{ catalogLoading ? '读取中' : '刷新版本目录' }}</span>
          </button>
        </div>
      </aside>

      <div class="download-panel">
        <div class="catalog-head">
          <div>
            <h2 class="catalog-head__title">Java 版本目录</h2>
          </div>
        </div>

        <div class="version-filter-row">
          <div class="version-filters" role="group" aria-label="筛选版本类型">
            <button
              v-for="option in filterOptions"
              :key="option.id"
              type="button"
              :class="{ 'is-active': versionFilter === option.id }"
              :aria-pressed="versionFilter === option.id"
              @click="versionFilter = option.id"
            >
              {{ option.label }}
            </button>
          </div>
          <div class="version-filter-tools">
            <input
              v-model="versionQuery"
              class="version-search"
              data-java-version-search
              type="search"
              placeholder="搜索版本"
              aria-label="搜索 Java 版本"
              spellcheck="false"
            />
            <span class="version-filter-count">{{ filteredJavaVersions.length }} 个</span>
          </div>
        </div>

        <div v-if="catalogError" class="catalog-message catalog-message--error" role="alert">
          <AclIcon name="info_16_regular" :size="16" />
          <span>{{ catalogError }}</span>
        </div>

        <div v-if="catalogLoading && javaVersions.length === 0" class="catalog-table" aria-busy="true" aria-label="正在读取官方版本清单">
          <div class="catalog-columns" aria-hidden="true">
            <span />
            <span>版本</span>
            <span>类型</span>
            <span>发布日期</span>
            <span class="catalog-columns__action">操作</span>
          </div>
          <ul class="catalog-list">
            <li v-for="index in 9" :key="index" class="catalog-row catalog-row--skeleton" aria-hidden="true">
              <span class="acl-skeleton catalog-skeleton__icon" />
              <span class="acl-skeleton catalog-skeleton__id" />
              <span class="acl-skeleton catalog-skeleton__type" />
              <span class="acl-skeleton catalog-skeleton__date" />
              <span class="acl-skeleton catalog-skeleton__action" />
            </li>
          </ul>
        </div>

        <div v-else-if="javaVersions.length === 0" class="catalog-empty">
          <p class="catalog-empty__title">还没有版本目录</p>
          <button type="button" @click="refreshCatalog">读取官方目录</button>
        </div>

        <div v-else-if="filteredJavaVersions.length === 0" class="catalog-empty">
          <p class="catalog-empty__title">没有符合条件的版本</p>
        </div>

        <div v-else class="catalog-table acl-fade-in">
          <div class="catalog-columns" aria-hidden="true">
            <span />
            <span>版本</span>
            <span>类型</span>
            <span>发布日期</span>
            <span class="catalog-columns__action">操作</span>
          </div>
          <ul ref="javaCatalogList" class="catalog-list" aria-label="Java 版官方版本列表">
            <li v-for="version in pagedJavaVersions" :key="version.id" class="catalog-row">
              <VersionLogo
                :icon-kind="version.iconKind"
                :type="version.type"
                :image="version.image"
                :alt="`Java ${version.id} 官方图标`"
                :size="36"
              />
              <span class="catalog-row__id">{{ version.id }}</span>
              <span class="catalog-row__type">{{ versionTypeLabel(version) }}</span>
              <span class="catalog-row__date">{{ formatDate(version.releaseTime) }}</span>
              <button
                class="catalog-row__action"
                type="button"
                :disabled="catalogLoading"
                :aria-label="`下载 Java ${version.id}`"
                @click="chooseCatalogVersion(version)"
              >
                <AclIcon name="arrow_download_24_regular" :size="13" />
                <span>下载</span>
              </button>
            </li>
          </ul>
        </div>

        <PagerBar v-if="javaPageCount > 1" data-java-pagination :page="javaPage" :pages="javaPageCount" @update:page="javaPage = $event" />

        <div v-if="notice" class="download-notice" :class="{ 'is-error': noticeError }" role="status">
          <AclIcon name="info_16_regular" :size="15" />
          <span>{{ notice }}</span>
        </div>
      </div>
    </div>

    <div v-else-if="tab === 'java'" class="resource-download">
      <div v-if="notice" class="download-notice resource-notice" :class="{ 'is-error': noticeError }" role="status">
        <AclIcon name="info_16_regular" :size="15" />
        <span>{{ notice }}</span>
      </div>
      <template v-if="isResourceCategory">
        <header class="resource-toolbar">
          <form class="resource-search" role="search" @submit.prevent="submitResourceSearch">
            <AclIcon name="search_24_regular" :size="17" />
            <input
              v-model="resourceQuery"
              data-resource-search
              type="search"
              :placeholder="`搜索 ${resourceKindLabels[activeResourceKind]}`"
              :aria-label="`搜索 ${resourceKindLabels[activeResourceKind]}`"
              spellcheck="false"
              @input="scheduleResourceSearch"
            />
            <button type="submit" :disabled="resourceLoading">搜索</button>
          </form>
          <div class="resource-toolbar__side">
            <AclSelect
              v-model="resourceSort"
              :options="resourceSortOptions"
              prefix="排序"
              label="排序方式"
              auto
              data-resource-sort
            />
            <span class="resource-toolbar__meta">
              {{ resourceLoading ? '正在加载' : resourceError ? '加载失败' : `${resourceTotal} 项` }}
            </span>
          </div>
        </header>

        <div v-if="resourceError" class="catalog-message catalog-message--error" role="alert">
          <AclIcon name="info_16_regular" :size="16" />
          <span>{{ resourceError }}</span>
          <button type="button" @click="loadResources()">重试</button>
        </div>
        <div v-else-if="resourceLoading && resourceItems.length === 0" class="resource-grid" aria-busy="true" :aria-label="`正在读取 ${resourceKindLabels[activeResourceKind]} 资源`">
          <article v-for="index in 6" :key="index" class="resource-card resource-card--skeleton" aria-hidden="true">
            <div class="resource-skeleton__body">
              <span class="acl-skeleton resource-skeleton__title" />
              <span class="acl-skeleton resource-skeleton__author" />
              <span class="acl-skeleton resource-skeleton__line" />
              <span class="acl-skeleton resource-skeleton__line" />
              <span class="acl-skeleton resource-skeleton__line is-short" />
              <div class="resource-skeleton__tags">
                <span class="acl-skeleton" />
                <span class="acl-skeleton" />
                <span class="acl-skeleton" />
              </div>
              <div class="resource-skeleton__foot">
                <span class="acl-skeleton resource-skeleton__stats" />
                <span class="acl-skeleton resource-skeleton__button" />
              </div>
            </div>
            <span class="resource-skeleton__cover" />
          </article>
        </div>
        <div v-else-if="resourceItems.length === 0" class="resource-state">
          <AclIcon name="search_24_regular" :size="20" />
          <strong>没有找到相关{{ resourceKindLabels[activeResourceKind] }}</strong>
        </div>
        <template v-else>
          <div ref="resourceGrid" class="resource-grid acl-fade-in" :class="{ 'is-loading': resourceLoading }">
            <article
              v-for="item in resourceItems"
              :key="item.id"
              class="resource-card"
              data-resource-card
              role="button"
              tabindex="0"
              @click="openResourceDownload(item)"
              @keydown.enter.prevent="openResourceDownload(item)"
              @keydown.space.prevent="openResourceDownload(item)"
            >
              <div class="resource-card__body">
                <div class="resource-card__title">
                  <strong :title="item.title">{{ item.title }}</strong>
                  <span>{{ item.author || '未知作者' }}{{ formatResourceDate(item.dateModified) ? ` ${formatResourceDate(item.dateModified)}` : '' }}</span>
                </div>
                <p class="resource-card__desc">{{ resourceDescription(item) }}</p>
                <div class="resource-tags">
                  <span v-for="tag in resourceTagList(item.categories)" :key="tag">{{ tag }}</span>
                </div>
                <div class="resource-card__foot">
                  <div class="resource-card__stats">
                    <span class="resource-stat resource-stat--primary" :title="`下载量 ${item.downloads}`">
                      <AclIcon name="arrow_download_24_regular" :size="13" />
                      <b>{{ formatCount(item.downloads) }}</b>
                    </span>
                    <span class="resource-stat" :title="`关注 ${item.follows}`">
                      <AclIcon name="person_24_regular" :size="13" />
                      <span>{{ formatCount(item.follows) }}</span>
                    </span>
                  </div>
                  <button
                    class="resource-install-button"
                    type="button"
                    :disabled="resourceInstalling"
                    :data-resource-download="item.id"
                    @click.stop="openResourceDownload(item)"
                  >
                    <AclIcon name="arrow_download_24_regular" :size="13" />
                    <span>下载</span>
                  </button>
                </div>
              </div>
              <div class="resource-card__cover">
                <span class="resource-card__cover-fallback">
                  <template v-if="!item.cover || brokenCovers[item.id]">
                    <img
                      v-if="item.icon"
                      :src="item.icon"
                      alt=""
                      loading="lazy"
                      decoding="async"
                      referrerpolicy="no-referrer"
                      draggable="false"
                      @load="revealImage"
                      @error="hideBrokenIcon"
                    />
                    <AclIcon v-else :name="categoryOptions.find((entry) => entry.id === activeCategory)?.icon ?? 'puzzle_piece_24_regular'" :size="36" />
                  </template>
                </span>
                <img
                  v-if="item.cover && !brokenCovers[item.id]"
                  data-resource-cover
                  :src="item.cover"
                  alt=""
                  loading="lazy"
                  decoding="async"
                  referrerpolicy="no-referrer"
                  draggable="false"
                  @load="revealImage"
                  @error="markCoverBroken(item, $event)"
                />
              </div>
            </article>
          </div>
          <div class="resource-pager" data-resource-pager>
            <span>共 {{ resourceTotal }} 项{{ resourceCapped ? '（前 5,000 项）' : '' }}</span>
            <PagerBar :page="resourcePage" :pages="resourcePages" :disabled="resourceLoading" @update:page="goResourcePage" />
          </div>
        </template>
      </template>

      <template v-else>
        <header class="library-toolbar">
          <div class="library-toolbar__lead">
            <div ref="libraryVersionBox" class="library-version" :class="{ 'is-open': libraryVersionOpen }">
              <button
                class="library-version__trigger"
                type="button"
                aria-haspopup="listbox"
                :aria-expanded="libraryVersionOpen"
                data-library-version
                @click="libraryVersionOpen = !libraryVersionOpen"
              >
                <VersionLogo :type="currentLibraryVersion?.type || 'release'" :alt="libraryVersionId || '已安装版本'" :size="26" />
                <span class="library-version__copy">
                  <small>已安装版本</small>
                  <strong>{{ libraryVersionId || '选择版本' }}</strong>
                </span>
                <AclIcon name="chevron_down_16_regular" :size="13" />
              </button>
              <Transition name="library-version-menu">
                <div v-if="libraryVersionOpen" class="library-version__menu" role="listbox" aria-label="选择已安装版本">
                  <button
                    v-for="version in installedLibraryVersions"
                    :key="version.id"
                    class="library-version__option"
                    :class="{ 'is-active': version.id === libraryVersionId }"
                    type="button"
                    role="option"
                    :aria-selected="version.id === libraryVersionId"
                    @click="chooseLibraryVersion(version.id)"
                  >
                    <span>{{ version.id }}</span>
                    <AclIcon v-if="version.id === libraryVersionId" name="checkmark_16_regular" :size="13" />
                  </button>
                  <p v-if="installedLibraryVersions.length === 0" class="library-version__empty">还没有已安装的游戏版本</p>
                </div>
              </Transition>
            </div>
            <div class="library-filters" role="tablist" aria-label="资源类型">
            <button
              v-for="item in [{ id: 'all', label: '全部' }, { id: 'mod', label: '模组' }, { id: 'shader', label: '光影' }, { id: 'resourcepack', label: '资源包' }, { id: 'modpack', label: '整合包' }]"
              :key="item.id"
              class="library-filter"
              :class="{ 'is-active': libraryFilter === item.id }"
              type="button"
              role="tab"
              :aria-selected="libraryFilter === item.id"
              @click="libraryFilter = item.id as 'all' | ResourceKind"
            >
                {{ item.label }}
                <span>{{ libraryCounts[item.id as 'all' | ResourceKind] }}</span>
              </button>
            </div>
          </div>
          <div class="library-toolbar__actions">
            <button class="refresh-button import-resource-button" type="button" :disabled="libraryImporting || !libraryVersionId" @click="importJavaResources">
              <AclIcon name="folder_24_regular" :size="13" />
              <span>{{ libraryImporting ? '导入中' : '导入资源' }}</span>
            </button>
            <button class="refresh-button" type="button" :disabled="libraryLoading" @click="loadLibrary">
              <AclIcon name="arrow_clockwise_20_regular" :size="13" />
              <span>{{ libraryLoading ? '读取中' : '刷新' }}</span>
            </button>
          </div>
        </header>

        <div v-if="libraryError" class="catalog-message catalog-message--error" role="alert">
          <AclIcon name="info_16_regular" :size="16" />
          <span>{{ libraryError }}</span>
        </div>
        <div v-else-if="libraryLoading && resourceLibrary.length === 0" class="library-list" aria-busy="true" aria-label="正在读取本地资源">
          <article v-for="index in 4" :key="index" class="library-row library-row--skeleton" aria-hidden="true">
            <span class="acl-skeleton library-skeleton__icon" />
            <div class="library-row__copy">
              <span class="acl-skeleton library-skeleton__title" />
              <span class="acl-skeleton library-skeleton__line" />
            </div>
          </article>
        </div>
        <div v-else-if="filteredLibrary.length === 0" class="resource-state">
          <AclIcon name="library_24_regular" :size="20" />
          <strong>{{ libraryVersionId ? '这个版本还没有已安装的资源' : '先安装一个游戏版本' }}</strong>
          <span v-if="libraryVersionId">{{ libraryVersionId }}</span>
        </div>
        <div v-else ref="libraryList" class="library-list acl-fade-in">
          <article v-for="item in filteredLibrary" :key="`${item.kind}:${item.fileName}`" class="library-row" data-library-row>
            <span class="library-row__icon">
              <AclIcon :name="categoryOptions.find((entry) => entry.id === item.kind)?.icon ?? 'box_24_regular'" :size="18" />
              <img v-if="item.localIcon || item.iconUrl" :src="item.localIcon || item.iconUrl" alt="" loading="lazy" decoding="async" referrerpolicy="no-referrer" draggable="false" @load="revealImage" @error="hideBrokenIcon" />
            </span>
            <div class="library-row__copy">
              <strong>{{ item.title }}</strong>
              <span>{{ item.fileName }}</span>
              <small>
                {{ resourceKindLabels[item.kind] }}
                <template v-if="item.gameVersion">，{{ item.gameVersion }}</template>
                <template v-if="item.versionName">，{{ item.versionName }}</template>，{{ formatSize(item.size) }}
              </small>
            </div>
            <div class="library-row__actions">
              <template v-if="pendingLibraryDelete === `${item.kind}:${item.fileName}`">
                <button class="library-action library-action--danger" type="button" :disabled="libraryBusy === item.kind + ':' + item.fileName" @click="removeLibraryItem(item)">
                  {{ libraryBusy === item.kind + ':' + item.fileName ? '删除中' : '确认删除' }}
                </button>
                <button class="library-action" type="button" @click="pendingLibraryDelete = ''">取消</button>
              </template>
              <button v-else class="library-action" type="button" @click="pendingLibraryDelete = `${item.kind}:${item.fileName}`">删除</button>
            </div>
          </article>
        </div>
      </template>
    </div>

    <div v-else-if="tab === 'bedrock'" class="bedrock-download">
      <nav class="bedrock-subnav" aria-label="基岩版内容分类">
        <button type="button" :class="{ 'is-active': bedrockSection === 'versions' }" @click="selectBedrockSection('versions')">
          <AclIcon name="cube_24_regular" :size="15" /><span>版本</span>
        </button>
        <button type="button" :class="{ 'is-active': bedrockSection === 'mods' }" @click="selectBedrockSection('mods')">
          <AclIcon name="puzzle_piece_24_regular" :size="15" /><span>模组</span>
        </button>
        <button type="button" :class="{ 'is-active': bedrockSection === 'shaders' }" @click="selectBedrockSection('shaders')">
          <AclIcon name="weather_sunny_24_regular" :size="15" /><span>光影</span>
        </button>
        <button type="button" :class="{ 'is-active': bedrockSection === 'textures' }" @click="selectBedrockSection('textures')">
          <AclIcon name="image_multiple_24_regular" :size="15" /><span>材质</span>
        </button>
        <button type="button" :class="{ 'is-active': bedrockSection === 'maps' }" @click="selectBedrockSection('maps')">
          <AclIcon name="globe_20_regular" :size="15" /><span>地图</span>
        </button>
        <button type="button" :class="{ 'is-active': bedrockSection === 'loaders' }" @click="selectBedrockSection('loaders')">
          <AclIcon name="plug_connected_20_regular" :size="15" /><span>加载器</span>
        </button>
        <button type="button" :class="{ 'is-active': bedrockSection === 'library' }" @click="selectBedrockSection('library')">
          <AclIcon name="library_24_regular" :size="15" /><span>我的资源</span>
        </button>
      </nav>
      <template v-if="bedrockSection === 'versions'">
      <div v-if="bedrockCompatPlatform && compatibility" class="bedrock-compat-bar" :class="{ 'is-warn': !bedrockReady }">
        <span class="bedrock-compat-bar__badge">{{ bedrockStatusText }}</span>
        <strong>{{ compatibility.runtime.name }}</strong>
        <span class="bedrock-compat-bar__meta">版本 {{ bedrockVersionText }}</span>
        <span class="bedrock-compat-bar__path" :title="compatibility.installPath || compatibility.runtime.source">{{ compatibility.installPath || '未检测到' }}</span>
        <div class="bedrock-compat-bar__actions">
          <button type="button" :disabled="bedrockActionDisabled" @click="handleBedrockAction">
            <AclIcon :name="bedrockActionIcon" :size="14" />
            <span>{{ bedrockActionLabel }}</span>
          </button>
          <button v-if="bedrockReady" type="button" @click="openUninstallDialog">卸载兼容层</button>
        </div>
      </div>
      <div v-if="notice" class="download-notice bedrock-compat-notice" :class="{ 'is-error': noticeError }" role="status">
        <AclIcon name="info_16_regular" :size="15" />
        <span>{{ notice }}</span>
      </div>
      <div
        v-if="bedrockCompatPlatform && autoUpdateNotice && (autoUpdateStatus === 'updating' || autoUpdateStatus === 'updated' || autoUpdateStatus === 'failed')"
        class="download-notice bedrock-compat-notice"
        :class="{ 'is-error': autoUpdateStatus === 'failed' }"
        role="status"
      >
        <AclIcon :name="autoUpdateStatus === 'failed' ? 'info_16_regular' : 'arrow_clockwise_20_regular'" :size="15" />
        <span>{{ autoUpdateNotice }}</span>
        <button v-if="autoUpdateStatus === 'failed'" type="button" @click="retryBedrockUpdate">重试</button>
      </div>

      <div ref="bedrockCatalogRef" class="download-body download-body--bedrock">
        <aside class="release-ledger" aria-label="基岩版版本摘要">
          <div>
            <p class="release-ledger__label">最新可安装版</p>
            <p class="release-ledger__number">{{ bedrockLatestRelease || '暂无' }}</p>
          </div>
          <dl class="release-ledger__stats">
            <div>
              <dt>版本数量</dt>
              <dd>{{ bedrockAllRows.length }} 个版本</dd>
            </div>
            <div>
              <dt>已安装</dt>
              <dd>{{ installedBedrockCount }} 个版本</dd>
            </div>
            <div>
              <dt>当前版本</dt>
              <dd>{{ selectedBedrock || '未选择' }}</dd>
            </div>
          </dl>
          <div class="download-source" data-bedrock-download-source>
            <div class="download-source__head">
              <span class="download-source__label">下载源</span>
              <span class="download-source__state">{{ bedrockSourceStateText }}</span>
            </div>
            <AclSelect
              class="download-source__select"
              :model-value="bedrockDownloadSource"
              :options="bedrockSourceSelectOptions"
              :disabled="client.activeBedrockInstallId.value !== ''"
              label="基岩版下载源"
              data-bedrock-download-source-option
              @update:model-value="bedrockDownloadSource = $event as BedrockDownloadSourceId"
            />
          </div>
          <div class="release-ledger__foot">
            <button
              class="release-ledger__primary"
              type="button"
              data-bedrock-latest-install
              :disabled="bedrockLatestActionDisabled"
              @click="installLatestBedrock"
            >
              <AclIcon name="arrow_download_24_regular" :size="14" />
              <span>{{ bedrockLatestActionLabel }}</span>
            </button>
            <button class="refresh-button" type="button" :disabled="bedrockCatalogLoading" @click="refreshBedrockCatalog">
              <AclIcon name="arrow_clockwise_20_regular" :size="14" />
              <span>{{ bedrockCatalogLoading ? '读取中' : '刷新版本目录' }}</span>
            </button>
          </div>
        </aside>
        <div class="download-panel bedrock-panel">
          <div class="catalog-head">
            <div>
              <h2 class="catalog-head__title">基岩版版本目录</h2>
            </div>
            <div class="bedrock-channel-tabs" role="tablist" aria-label="基岩版版本类型">
              <button type="button" role="tab" :aria-selected="bedrockChannel === 'release'" :class="{ 'is-active': bedrockChannel === 'release' }" @click="bedrockChannel = 'release'">正式版 <span>{{ bedrockReleaseCount }}</span></button>
              <button type="button" role="tab" :aria-selected="bedrockChannel === 'preview'" :class="{ 'is-active': bedrockChannel === 'preview' }" @click="bedrockChannel = 'preview'">预览版 <span>{{ bedrockPreviewCount }}</span></button>
            </div>
          </div>
          <div class="version-filter-row bedrock-filter-row">
            <input
              v-model="bedrockQuery"
              class="version-search"
              data-bedrock-version-search
              type="search"
              placeholder="搜索基岩版版本"
              aria-label="搜索基岩版版本"
              spellcheck="false"
            />
            <span class="bedrock-catalog__count">{{ bedrockCatalogRows.length }} 个</span>
          </div>
          <div v-if="bedrockCatalogError" class="catalog-message catalog-message--error" role="alert">
            <AclIcon name="info_16_regular" :size="15" />
            <span>{{ bedrockCatalogError }}</span>
            <button type="button" @click="refreshBedrockCatalog">重试</button>
          </div>
          <ul v-else-if="bedrockCatalogLoading && bedrockCatalogRows.length === 0" class="bedrock-catalog__list" aria-busy="true" aria-label="正在读取基岩版目录">
            <li v-for="index in 8" :key="index" class="bedrock-row bedrock-row--skeleton" aria-hidden="true">
              <span class="acl-skeleton bedrock-skeleton__icon" />
              <div class="bedrock-row__copy">
                <span class="acl-skeleton bedrock-skeleton__title" />
                <span class="acl-skeleton bedrock-skeleton__line" />
              </div>
              <span class="acl-skeleton bedrock-skeleton__action" />
            </li>
          </ul>
          <ul v-else-if="bedrockCatalogRows.length > 0" ref="bedrockCatalogList" class="bedrock-catalog__list acl-fade-in">
            <li
              v-for="item in pagedBedrockRows"
              :key="item.id"
              class="bedrock-row"
              :class="{
                'is-installed': installedBedrockIds.has(item.id),
                'is-downloading': bedrockIsBusy(item),
                'is-unavailable': bedrockWindows && !item.directInstall,
              }"
            >
              <VersionLogo icon-kind="bedrock" :image="item.image" :alt="`基岩版 ${item.id} 官方图标`" :size="42" />
              <div class="bedrock-row__copy">
                <strong>{{ bedrockCatalogTitle(item) }}</strong>
                <span>{{ bedrockRowMeta(item) }}</span>
                <div v-if="bedrockWindows && !installedBedrockIds.has(item.id) && bedrockProgress(item.id)" class="bedrock-row__progress">
                  <div class="bedrock-row__progress-head">
                    <span>{{ bedrockProgressLabel(item) }}</span>
                    <div class="bedrock-row__progress-end">
                      <span v-if="bedrockProgress(item.id)?.mirror">{{ bedrockProgress(item.id)?.mirror }}</span>
                      <button
                        class="bedrock-row__cancel"
                        type="button"
                        :disabled="cancellingBedrockId === item.id"
                        @click="cancelBedrockDownload(item)"
                      >
                        {{ cancellingBedrockId === item.id ? '取消中' : '取消' }}
                      </button>
                    </div>
                  </div>
                  <div class="bedrock-row__bar" role="progressbar" :aria-valuenow="Math.round(bedrockProgress(item.id)?.percent ?? 0)" aria-valuemin="0" aria-valuemax="100">
                    <i :style="{ transform: `scaleX(${Math.max(0.02, Math.min(1, (bedrockProgress(item.id)?.percent ?? 0) / 100))})` }" />
                  </div>
                </div>
              </div>
              <button
                class="bedrock-row__action"
                :class="{ 'is-installed': installedBedrockIds.has(item.id) }"
                type="button"
                :disabled="bedrockCatalogActionDisabled(item)"
                @click="handleBedrockCatalogAction(item)"
              >
                {{ bedrockCatalogActionLabel(item) }}
              </button>
            </li>
          </ul>
          <div v-else class="bedrock-catalog__state">{{ bedrockQuery.trim() ? '没有匹配的基岩版版本' : '暂无基岩版版本' }}</div>
          <PagerBar v-if="bedrockPageCount > 1" data-bedrock-pagination :page="bedrockPage" :pages="bedrockPageCount" @update:page="bedrockPage = $event" />
        </div>
      </div>

      </template>

      <template v-else-if="bedrockResourceSectionActive">
        <section class="bedrock-market">
            <header class="resource-toolbar bedrock-market__toolbar">
              <form class="resource-search" role="search" @submit.prevent="submitBedrockResourceSearch">
                <AclIcon name="search_24_regular" :size="17" />
                <input
                  v-model="bedrockResourceQueryInput"
                  type="search"
                  :placeholder="`搜索基岩版${bedrockResourceSectionLabel}`"
                  :aria-label="`搜索基岩版${bedrockResourceSectionLabel}`"
                  spellcheck="false"
                  autocomplete="off"
                />
                <button type="submit" :disabled="bedrockResourceLoading">搜索</button>
              </form>
              <div class="resource-toolbar__side">
                <AclSelect
                  v-model="bedrockResourceSort"
                  :options="resourceSortOptions"
                  prefix="排序"
                  label="排序方式"
                  auto
                  data-bedrock-resource-sort
                />
                <span class="resource-toolbar__meta">
                  {{ bedrockResourceLoading ? '正在加载' : bedrockResourceError ? '加载失败' : `${bedrockResourceTotal} 项` }}
                </span>
              </div>
            </header>

            <p v-if="bedrockResourceNotice" class="download-notice bedrock-market__notice" role="status">
              <AclIcon name="checkmark_16_regular" :size="14" />
              <span>{{ bedrockResourceNotice }}</span>
            </p>
            <p v-if="bedrockResourceError" class="download-notice bedrock-market__notice is-error" role="alert">
              <AclIcon name="info_16_regular" :size="14" />
              <span>{{ bedrockResourceError }}</span>
              <button type="button" class="bedrock-market__retry" @click="loadBedrockResources(bedrockResourcePage)">重试</button>
            </p>

            <div v-if="bedrockResourceLoading && bedrockResourceItems.length === 0" class="resource-grid" aria-busy="true" aria-label="正在读取基岩版资源">
              <article v-for="index in 6" :key="index" class="resource-card resource-card--skeleton" aria-hidden="true">
                <div class="resource-skeleton__body">
                  <span class="acl-skeleton resource-skeleton__title" />
                  <span class="acl-skeleton resource-skeleton__author" />
                  <span class="acl-skeleton resource-skeleton__line" />
                  <span class="acl-skeleton resource-skeleton__line" />
                  <span class="acl-skeleton resource-skeleton__line is-short" />
                  <div class="resource-skeleton__tags">
                    <span class="acl-skeleton" />
                    <span class="acl-skeleton" />
                    <span class="acl-skeleton" />
                  </div>
                  <div class="resource-skeleton__foot">
                    <span class="acl-skeleton resource-skeleton__stats" />
                    <span class="acl-skeleton resource-skeleton__button" />
                  </div>
                </div>
                <span class="resource-skeleton__cover" />
              </article>
            </div>
            <div v-else-if="bedrockResourceItems.length === 0" class="resource-state">
              <AclIcon name="search_24_regular" :size="20" />
              <strong>{{ bedrockResourceError ? '资源加载失败' : (bedrockResourceQuery ? '没有找到相关资源' : '暂无资源') }}</strong>
              <button
                v-if="!bedrockResourceQuery && !bedrockResourceError"
                type="button"
                class="bedrock-market__retry"
                data-bedrock-empty-retry
                @click="loadBedrockResources(bedrockResourcePage)"
              >
                重新加载
              </button>
            </div>
            <template v-else>
              <div class="resource-grid acl-fade-in" :class="{ 'is-loading': bedrockResourceLoading }">
                <article
                  v-for="item in bedrockResourceItems"
                  :key="item.id"
                  class="resource-card"
                  role="button"
                  tabindex="0"
                  @click="openBedrockDetail(item)"
                  @keydown.enter.prevent="openBedrockDetail(item)"
                  @keydown.space.prevent="openBedrockDetail(item)"
                >
                  <div class="resource-card__body">
                    <div class="resource-card__title">
                      <strong :title="item.title">{{ item.title }}</strong>
                      <span>{{ item.author || '未知作者' }}{{ item.dateCreated ? ` ${formatResourceDate(item.dateCreated)}` : '' }}</span>
                    </div>
                    <p class="resource-card__desc">{{ item.description || '基岩版附加包资源' }}</p>
                    <div class="resource-tags">
                      <span>{{ item.categoryLabel || bedrockResourceSectionLabel }}</span>
                      <span v-for="tag in bedrockTagList(item)" :key="tag">{{ tag }}</span>
                      <span v-if="item.likes > 0">好评 {{ formatCount(item.likes) }}</span>
                    </div>
                    <div class="resource-card__foot">
                      <div class="resource-card__stats">
                        <span class="resource-stat resource-stat--primary" :title="`浏览量 ${item.downloads}`">
                          <AclIcon name="arrow_download_24_regular" :size="13" />
                          <b>{{ formatCount(item.downloads) }}</b>
                        </span>
                        <span class="resource-stat" :title="`评论 ${item.follows}`">
                          <AclIcon name="person_24_regular" :size="13" />
                          <span>{{ formatCount(item.follows) }}</span>
                        </span>
                      </div>
                      <button
                        class="resource-install-button"
                        type="button"
                        :disabled="Boolean(bedrockResourceInstallingId)"
                        @click.stop="openBedrockDetail(item)"
                      >
                        <AclIcon name="arrow_download_24_regular" :size="13" />
                        <span>下载</span>
                      </button>
                    </div>
                  </div>
                  <div class="resource-card__cover">
                    <span class="resource-card__cover-fallback">
                      <template v-if="!bedrockCoverSrc(item) || brokenBedrockCovers[item.id]">
                        <AclIcon name="puzzle_piece_24_regular" :size="36" />
                      </template>
                    </span>
                    <img
                      v-if="bedrockCoverSrc(item) && !brokenBedrockCovers[item.id]"
                      :src="bedrockCoverSrc(item)"
                      alt=""
                      loading="lazy"
                      decoding="async"
                      referrerpolicy="no-referrer"
                      draggable="false"
                      @load="revealImage"
                      @error="markBedrockCoverBroken(item)"
                    />
                  </div>
                </article>
              </div>
              <div class="resource-pager">
                <span>第 {{ bedrockResourcePage }} / {{ bedrockResourcePages }} 页</span>
                <PagerBar :page="bedrockResourcePage" :pages="bedrockResourcePages" :disabled="bedrockResourceLoading" @update:page="goBedrockResourcePage" />
              </div>
            </template>

        </section>
      </template>

      <template v-else-if="bedrockSection === 'library'">
        <section class="bedrock-library">
          <header class="library-toolbar">
            <div class="library-toolbar__lead">
              <div class="library-version">
                <div class="library-version__trigger bedrock-library-summary">
                  <AclIcon name="library_24_regular" :size="20" />
                  <span class="library-version__copy">
                    <small>已安装资源</small>
                    <strong>{{ bedrockLibraryPacks.length }} 个资源包</strong>
                  </span>
                </div>
              </div>
              <div class="library-filters" role="tablist" aria-label="资源类型">
                <button
                  v-for="item in [{ id: 'all', label: '全部' }, { id: 'resource', label: '资源包' }, { id: 'behavior', label: '行为包' }, { id: 'skin', label: '皮肤包' }]"
                  :key="item.id"
                  class="library-filter"
                  :class="{ 'is-active': bedrockLibraryFilter === item.id }"
                  type="button"
                  role="tab"
                  :aria-selected="bedrockLibraryFilter === item.id"
                  @click="bedrockLibraryFilter = item.id as 'all' | 'resource' | 'behavior' | 'skin'"
                >
                  {{ item.label }}
                  <span>{{ bedrockLibraryCounts[item.id as 'all' | 'resource' | 'behavior' | 'skin'] }}</span>
                </button>
              </div>
            </div>
            <div class="library-toolbar__actions">
              <button class="refresh-button import-resource-button" type="button" :disabled="bedrockLibraryImporting" @click="importBedrockResources">
                <AclIcon name="folder_24_regular" :size="13" />
                <span>{{ bedrockLibraryImporting ? '导入中' : '导入资源' }}</span>
              </button>
              <button class="refresh-button" type="button" :disabled="bedrockAddonsRefreshing" @click="refreshBedrockAddons">
                <AclIcon name="arrow_clockwise_20_regular" :size="13" />
                <span>{{ bedrockAddonsRefreshing ? '读取中' : '刷新' }}</span>
              </button>
            </div>
          </header>

          <div v-if="bedrockAddonError || bedrockAddonLoadError" class="catalog-message catalog-message--error" role="alert">
            <AclIcon name="info_16_regular" :size="16" />
            <span>{{ bedrockAddonError || bedrockAddonLoadError }}</span>
            <button type="button" @click="refreshBedrockAddons">重试</button>
          </div>
          <div v-else-if="bedrockAddonLoading && bedrockLibraryPacks.length === 0" class="library-list" aria-busy="true" aria-label="正在读取已安装资源">
            <article v-for="index in 4" :key="index" class="library-row library-row--skeleton" aria-hidden="true">
              <span class="acl-skeleton library-skeleton__icon" />
              <div class="library-row__copy">
                <span class="acl-skeleton library-skeleton__title" />
                <span class="acl-skeleton library-skeleton__line" />
              </div>
            </article>
          </div>
          <div v-else-if="filteredBedrockLibrary.length === 0" class="resource-state">
            <AclIcon name="library_24_regular" :size="20" />
            <strong>{{ bedrockLibraryFilter === 'all' ? '还没有已安装的基岩版资源' : `还没有已安装的${bedrockPackKindLabel(bedrockLibraryFilter)}` }}</strong>
          </div>
          <div v-else class="library-list acl-fade-in">
            <article
              v-for="pack in filteredBedrockLibrary"
              :key="`${pack.kind}:${pack.folder}`"
              class="library-row"
              data-bedrock-library-row
            >
              <span class="library-row__icon">
                <AclIcon :name="pack.kind === 'resource' ? 'color_24_regular' : pack.kind === 'behavior' ? 'puzzle_piece_24_regular' : 'person_24_regular'" :size="18" />
                <img v-if="pack.icon" :src="pack.icon" alt="" loading="lazy" decoding="async" referrerpolicy="no-referrer" draggable="false" @load="revealImage" @error="hideBrokenIcon" />
              </span>
              <div class="library-row__copy">
                <strong>{{ pack.name || pack.folder }}</strong>
                <span>{{ pack.folder }}</span>
                <small>{{ bedrockLibraryPackMeta(pack) }}</small>
              </div>
              <div class="library-row__actions">
                <template v-if="pendingBedrockLibraryDelete === `${pack.kind}:${pack.folder}`">
                  <button
                    class="library-action library-action--danger"
                    type="button"
                    :disabled="bedrockLibraryBusy === `${pack.kind}:${pack.folder}`"
                    @click="removeBedrockLibraryPack(pack)"
                  >
                    {{ bedrockLibraryBusy === `${pack.kind}:${pack.folder}` ? '删除中' : '确认删除' }}
                  </button>
                  <button class="library-action" type="button" @click="pendingBedrockLibraryDelete = ''">取消</button>
                </template>
                <button v-else class="library-action" type="button" @click="pendingBedrockLibraryDelete = `${pack.kind}:${pack.folder}`">删除</button>
              </div>
            </article>
          </div>
        </section>
      </template>

      <template v-else>
        <section class="bedrock-addons bedrock-loaders">
          <header class="bedrock-addons__head">
            <div>
              <h2>加载器与运行组件</h2>
              <p>基岩版 PC 版由官方运行时直接启动，兼容层用于跨平台运行与版本适配。</p>
            </div>
          </header>
          <ul class="bedrock-loader-list">
            <li>
              <div class="bedrock-loader__copy">
                <strong>{{ compatibility?.runtime.name || '基岩版兼容层' }}</strong>
                <span>版本 {{ bedrockVersionText }} · {{ bedrockStatusText }}</span>
                <small v-if="compatibility?.installPath">{{ compatibility.installPath }}</small>
              </div>
              <div class="bedrock-loader__actions">
                <button type="button" :disabled="bedrockAddonBusy" @click="openBedrockRuntimeInstall">
                  {{ compatibility?.ready ? '更新组件' : '安装组件' }}
                </button>
                <button v-if="bedrockReady" type="button" @click="removeBedrockRuntimeFromSection">卸载</button>
              </div>
            </li>
            <li>
              <div class="bedrock-loader__copy">
                <strong>GDK Links</strong>
                <span>基岩版官方版本索引，用于读取正式版与预览版清单</span>
              </div>
              <div class="bedrock-loader__actions">
                <button type="button" @click="client.openExternalUrl('https://github.com/MinecraftBedrockArchiver/GdkLinks')">查看来源</button>
              </div>
            </li>
            <li>
              <div class="bedrock-loader__copy">
                <strong>mcappx</strong>
                <span>基岩版安装包元数据与校验信息</span>
              </div>
              <div class="bedrock-loader__actions">
                <button type="button" @click="client.openExternalUrl('https://mcappx.com')">查看来源</button>
              </div>
            </li>
          </ul>
          <p v-if="bedrockAddonError || bedrockAddonNotice" class="bedrock-addon__message" :class="{ 'is-error': bedrockAddonError }" role="status">{{ bedrockAddonError || bedrockAddonNotice }}</p>
        </section>
      </template>

      <CompatibilityInstallDialog
        :open="compatDialogOpen"
        :compatibility="compatibility"
        @close="compatDialogOpen = false"
        @installed="handleCompatibilityInstalled"
      />

      <AclDialog
        :open="uninstallDialogOpen"
        title="卸载兼容层"
        width="460px"
        @close="!uninstalling && (uninstallDialogOpen = false)"
      >
        <p class="uninstall-dialog__text">
          删除 {{ compatibility?.runtime.name || '兼容层' }} 和基岩版运行文件 存档保留
        </p>
        <template #footer>
          <button class="resource-dialog__cancel" type="button" :disabled="uninstalling" @click="uninstallDialogOpen = false">取消</button>
          <button class="uninstall-dialog__confirm" type="button" :disabled="uninstalling" @click="confirmUninstallRuntime">
            {{ uninstalling ? '正在卸载' : '卸载' }}
          </button>
        </template>
      </AclDialog>
    </div>

    <LoaderInstallDialog
      :open="client.javaInstallDialogOpen.value"
      :versions="javaVersions"
      :initial-version="installDialogVersion"
      :initial-loader="installDialogLoader"
      :installed-ids="installedJavaIdList"
      :installed-versions="installedJavaVersions"
      @close="client.javaInstallDialogOpen.value = false"
      @minimize="client.javaInstallDialogOpen.value = false"
      @installed="handleLoaderInstalled"
    />

    <AclDialog
      :open="resourceDialogOpen"
      :title="resourceDialogProject?.title || '安装资源'"
      width="700px"
      @close="minimizeResourceDialog"
    >
      <div v-if="resourceDialogProject" class="resource-dialog">
        <header class="resource-dialog__project">
          <span class="resource-dialog__icon">
            <AclIcon :name="categoryOptions.find((entry) => entry.id === activeCategory)?.icon ?? 'puzzle_piece_24_regular'" :size="20" />
            <img v-if="resourceDialogProject.icon" :src="resourceDialogProject.icon" alt="" draggable="false" @load="revealImage" @error="hideBrokenIcon" />
          </span>
          <div>
            <strong>{{ resourceDialogProject.title }}</strong>
            <span>{{ resourceDialogProject.author || '未知作者' }} {{ resourceKindLabels[activeResourceKind] }} 下载 {{ formatCount(resourceDialogProject.downloads) }} 关注 {{ formatCount(resourceDialogProject.follows) }}</span>
          </div>
        </header>
        <section class="resource-dialog__details" aria-label="资源介绍">
          <p class="resource-dialog__description">{{ resourceDescription(resourceDialogProject) }}</p>
          <div v-if="resourceTagList(resourceDialogProject.categories).length" class="resource-dialog__tags">
            <span v-for="tag in resourceTagList(resourceDialogProject.categories)" :key="`tag-${tag}`">{{ tag }}</span>
          </div>
          <div v-if="resourceDialogProject.versions.length" class="resource-dialog__version-tags">
            <span v-for="version in resourceDialogProject.versions.slice(0, 24)" :key="`ver-${version}`">{{ version }}</span>
          </div>
          <dl class="resource-dialog__meta">
            <div><dt>下载量</dt><dd>{{ formatCount(resourceDialogProject.downloads) }}</dd></div>
            <div><dt>关注量</dt><dd>{{ formatCount(resourceDialogProject.follows) }}</dd></div>
            <div v-if="resourceDialogProject.dateModified"><dt>最近更新</dt><dd>{{ formatResourceDate(resourceDialogProject.dateModified) }}</dd></div>
          </dl>
        </section>
        <section class="resource-dialog__section" aria-label="选择已安装的游戏版本">
          <div class="resource-dialog__head">
            <h4>游戏版本</h4>
            <span>{{ resourceDialogEntries.length }} 个可用</span>
          </div>
          <div v-if="resourceDialogEntries.length === 0" class="resource-dialog__empty">
            <span>{{ activeResourceKind === 'resourcepack' ? '还没有安装 Java 版本' : '还没有安装含模组加载器的版本' }}</span>
            <button type="button" @click="closeResourceDialog(); activeCategory = 'vanilla'">前往下载游戏</button>
          </div>
          <div v-else class="resource-dialog__games">
            <button
              v-for="entry in resourceDialogEntries"
              :key="entry.id"
              class="resource-dialog__game"
              :class="{ 'is-selected': resourceSelectedEntryId === entry.id }"
              type="button"
              :disabled="resourceInstalling"
              :data-resource-game="entry.id"
              @click="chooseResourceGameVersion(entry)"
            >
              <VersionLogo :icon-kind="entry.type" :type="entry.type" :alt="entry.id" :size="28" />
              <span class="resource-dialog__game-copy">
                <strong>{{ entry.id }}</strong>
                <small>{{ entryMcVersion(entry) }}，{{ entryLoaderLabel(entry) }}</small>
              </span>
              <small v-if="isResourceInstalledForSelectedEntry(entry.id)" class="resource-dialog__installed-tag">已安装</small>
              <AclIcon v-if="resourceSelectedEntryId === entry.id" name="checkmark_16_regular" :size="13" />
            </button>
          </div>
        </section>

        <section
          v-if="resourceSelectedEntry && activeResourceKind === 'shader' && !resourceVersionLoading && resourceVersions.length > 0"
          class="resource-dialog__section resource-shader-setup"
          aria-label="光影前置"
        >
          <div class="resource-dialog__head">
            <h4>光影前置</h4>
            <span>当前加载器 {{ entryLoaderLabel(resourceSelectedEntry) }}</span>
          </div>
          <div v-if="shaderPrerequisiteRows.length > 0" class="resource-shader-prereq-list">
            <div
              v-for="prerequisite in shaderPrerequisiteRows"
              :key="prerequisite.projectId"
              class="resource-shader-prereq-row"
            >
              <span class="resource-shader-prereq-name">{{ prerequisite.name }}</span>
              <span v-if="prerequisite.installed" class="resource-shader-prereq-installed">
                <AclIcon name="checkmark_16_regular" :size="11" />
                <span>已安装</span>
              </span>
              <span v-else-if="prerequisite.loading" class="resource-shader-prereq-state">正在匹配版本</span>
              <span v-else-if="prerequisite.error" class="resource-shader-prereq-state is-error">{{ prerequisite.error }}</span>
              <span v-else-if="prerequisite.versions.length === 0" class="resource-shader-prereq-state is-error">当前游戏版本无可用版本</span>
              <AclSelect
                v-else
                class="resource-shader-prereq-select"
                :model-value="prerequisite.selectedId"
                :options="shaderPrerequisiteOptions(prerequisite.projectId)"
                :disabled="resourceInstalling"
                :aria-label="`${prerequisite.name} 版本`"
                @update:model-value="selectShaderPrerequisite(prerequisite.projectId, $event)"
              />
            </div>
          </div>
          <small v-if="shaderLoaderPlanText" class="resource-shader-plan" :class="{ 'is-warning': shaderPrerequisiteBlocked && !shaderPrerequisiteRows.some((row) => row.loading) }">
            {{ shaderLoaderPlanText }}
          </small>
        </section>
        <div v-if="resourceDialogProject.cover && !resourceCoverBroken" class="resource-dialog__cover">
          <img :src="resourceDialogProject.cover" alt="" draggable="false" @load="revealImage" @error="markDialogCoverBroken" />
        </div>

        <section v-if="resourceSelectedEntry" class="resource-dialog__section" aria-label="选择资源版本">
          <div class="resource-dialog__head">
            <h4>匹配的{{ resourceKindLabels[activeResourceKind] }}版本</h4>
            <button type="button" :disabled="resourceVersionLoading || resourceInstalling" @click="chooseResourceGameVersion(resourceSelectedEntry)">
              <AclIcon name="arrow_clockwise_20_regular" :size="12" />
              <span>{{ resourceVersionLoading ? '匹配中' : '刷新' }}</span>
            </button>
          </div>
          <div v-if="resourceVersionLoading" class="resource-dialog__state">
            <span class="resource-state__spinner" aria-hidden="true" />
            <span>正在匹配 {{ resourceSelectedEntry.id }} 的版本</span>
          </div>
          <div v-else-if="resourceVersionError" class="resource-dialog__state is-error">{{ resourceVersionError }}</div>
          <div v-else-if="resourceVersions.length === 0" class="resource-dialog__state">
            <span v-if="(activeResourceKind === 'mod' || activeResourceKind === 'modpack') && entryLoader(resourceSelectedEntry) === 'vanilla'">
              原版不支持 {{ resourceKindLabels[activeResourceKind] }} 请选择加载器版本
            </span>
            <span v-else>当前游戏版本没有可用的{{ resourceKindLabels[activeResourceKind] }}版本</span>
          </div>
          <ul v-else class="resource-dialog__versions" role="listbox">
            <li v-for="version in resourceVersions" :key="version.id">
              <button
                type="button"
                role="option"
                :aria-selected="resourceSelectedVersionId === version.id"
                class="resource-dialog__version"
                :class="{ 'is-selected': resourceSelectedVersionId === version.id }"
                :disabled="resourceInstalling"
                :data-resource-version="version.id"
                @click="resourceSelectedVersionId = version.id"
              >
                <span class="resource-dialog__version-copy">
                  <strong>{{ version.versionNumber || version.name }}</strong>
                  <small>{{ version.name }}，{{ formatSize(version.file.size) }}</small>
                </span>
                <small v-if="isResourceVersionInstalled(version.id)" class="resource-dialog__installed-tag">已安装</small>
                <small class="resource-dialog__version-type">{{ resourceVersionTypeLabel(version.versionType) }}</small>
                <AclIcon v-if="resourceSelectedVersionId === version.id" name="checkmark_16_regular" :size="13" />
              </button>
            </li>
          </ul>
        </section>

        <div v-if="resourceInstalling" class="resource-dialog__stage" role="status">
          <span class="resource-state__spinner" aria-hidden="true" />
          <span>{{ resourceInstallStage }}</span>
          <template v-if="activeResourceProgress">
            <span>{{ Math.round(activeResourceProgress.percent) }}%</span>
            <span v-if="activeResourceProgress.speedBytesPerSecond > 0">{{ formatSpeed(activeResourceProgress.speedBytesPerSecond) }}</span>
          </template>
        </div>
        <div v-if="resourceInstalling && activeResourceProgress" class="resource-dialog__progress" aria-hidden="true">
          <span :style="{ width: `${Math.max(2, Math.min(100, activeResourceProgress.percent))}%` }" />
        </div>

        <p v-if="resourceInstallError" class="resource-dialog__error" role="alert">
          <AclIcon name="info_16_regular" :size="14" />
          <span>{{ resourceInstallError }}</span>
        </p>
      </div>

      <template #footer>
        <button class="resource-dialog__cancel" type="button" @click="closeResourceDialog">
          {{ resourceInstalling || resourceInstallCancelling ? '取消下载' : '取消' }}
        </button>
        <button
          class="resource-dialog__confirm"
          type="button"
          :disabled="!resourceSelectedVersionId || resourceVersionLoading || resourceInstalling || shaderPrerequisiteBlocked"
          @click="confirmResourceInstall"
        >
          <span v-if="resourceInstalling" class="resource-state__spinner resource-state__spinner--light" aria-hidden="true" />
          <AclIcon v-else :name="resourceInstallMode === 'reinstall' ? 'arrow_clockwise_20_regular' : 'arrow_download_24_regular'" :size="14" />
          <span>{{ resourceInstallLabel }}</span>
        </button>
      </template>
    </AclDialog>

    <Teleport to="body">
      <div v-if="bedrockDetailItem" class="bedrock-detail-modal" role="presentation" @click.self="closeBedrockDetail">
        <section class="bedrock-detail-dialog" role="dialog" aria-modal="true" :aria-label="bedrockDetailItem.title">
          <button type="button" class="bedrock-detail-close" aria-label="关闭" :disabled="Boolean(bedrockResourceInstallingId)" @click="closeBedrockDetail">
            <AclIcon name="dismiss_16_regular" :size="16" />
          </button>
          <div class="bedrock-detail-hero">
            <div class="bedrock-detail-cover">
              <span class="resource-card__cover-fallback">
                <AclIcon v-if="!bedrockCoverSrc(bedrockDetailItem) || brokenBedrockCovers[bedrockDetailItem.id]" name="puzzle_piece_24_regular" :size="42" />
              </span>
              <img
                v-if="bedrockCoverSrc(bedrockDetailItem) && !brokenBedrockCovers[bedrockDetailItem.id]"
                :src="bedrockCoverSrc(bedrockDetailItem)"
                alt=""
                referrerpolicy="no-referrer"
                draggable="false"
                @error="markBedrockCoverBroken(bedrockDetailItem)"
              />
            </div>
            <div class="bedrock-detail-heading">
              <span class="bedrock-detail-chip">{{ bedrockDetailItem.categoryLabel || bedrockResourceSectionLabel }}</span>
              <h2>{{ bedrockDetailItem.title }}</h2>
              <p>{{ bedrockDetailItem.author || '未知作者' }}<template v-if="bedrockDetailItem.dateCreated"> · {{ formatResourceDate(bedrockDetailItem.dateCreated) }}</template></p>
              <div class="resource-tags">
                <span v-for="tag in (bedrockDetailItem.tags ?? []).slice(0, 8)" :key="tag">{{ tag }}</span>
                <span v-if="bedrockDetailItem.likes > 0">好评 {{ formatCount(bedrockDetailItem.likes) }}</span>
                <span>{{ formatCount(bedrockDetailItem.downloads) }} 浏览</span>
              </div>
            </div>
          </div>
          <div class="bedrock-detail-body">
            <section class="bedrock-detail-section">
              <h3>介绍</h3>
              <p>{{ bedrockDetailItem.description || '暂无介绍' }}</p>
            </section>
            <section v-if="(bedrockDetailItem.versions ?? []).length > 0" class="bedrock-detail-section">
              <h3>支持版本</h3>
              <div class="bedrock-detail-versions">
                <span v-for="version in (bedrockDetailItem.versions ?? []).slice(0, 24)" :key="version">{{ version }}</span>
              </div>
            </section>
            <section class="bedrock-detail-section">
              <h3>选择版本</h3>
              <div v-if="bedrockDetailLoading" class="bedrock-detail-empty bedrock-detail-loading" role="status" data-bedrock-detail-loading>
                <span class="resource-state__spinner" aria-hidden="true" />
                <span>正在读取下载版本</span>
              </div>
              <div v-else-if="bedrockDetailDownloads.length > 0" class="bedrock-detail-downloads">
                <button
                  v-for="(download, index) in bedrockDetailDownloads"
                  :key="`${download.href}-${index}`"
                  type="button"
                  class="bedrock-detail-download"
                  :class="{ 'is-selected': bedrockDetailDownloadIndex === index }"
                  :disabled="Boolean(bedrockResourceInstallingId)"
                  @click="selectBedrockDetailDownload(index)"
                >
                  <span class="bedrock-detail-download__copy">
                    <strong>{{ download.label || bedrockDetailItem.title }}</strong>
                    <small>{{ download.meta || download.label }}</small>
                  </span>
                  <AclIcon v-if="bedrockDetailDownloadIndex === index" name="checkmark_16_regular" :size="14" />
                </button>
              </div>
              <div v-else class="bedrock-detail-empty">该资源暂不支持启动器内下载</div>
            </section>
            <section class="bedrock-detail-section">
              <h3>游戏版本</h3>
              <div v-if="bedrockInstalledCount === 0" class="bedrock-detail-empty">当前未安装版本</div>
              <div v-else class="bedrock-detail-versions">
                <span v-for="version in client.versions.value.bedrock.slice(0, 8)" :key="version.id">{{ version.id }}</span>
              </div>
            </section>
            <p v-if="bedrockResourceNotice" class="download-notice bedrock-market__notice" role="status">
              <AclIcon name="checkmark_16_regular" :size="14" />
              <span>{{ bedrockResourceNotice }}</span>
            </p>
            <p v-if="bedrockResourceError" class="download-notice bedrock-market__notice is-error" role="alert">
              <AclIcon name="info_16_regular" :size="14" />
              <span>{{ bedrockResourceError }}</span>
            </p>
          </div>
          <footer class="bedrock-detail-footer">
            <button type="button" class="bedrock-detail-cancel" :disabled="Boolean(bedrockResourceInstallingId)" @click="closeBedrockDetail">取消</button>
            <button
              v-if="bedrockInstalledCount === 0"
              type="button"
              class="bedrock-detail-install"
              @click="goBedrockVersionsFromDialog"
            >
              <AclIcon name="arrow_download_24_regular" :size="14" />
              <span>前往版本下载</span>
            </button>
            <button
              v-else
              type="button"
              class="bedrock-detail-install"
              :disabled="Boolean(bedrockResourceInstallingId) || bedrockDetailLoading || !bedrockDetailDownload"
              @click="installSelectedBedrockDetail"
            >
              <span v-if="bedrockResourceInstallingId === bedrockDetailItem.id" class="resource-state__spinner resource-state__spinner--light" aria-hidden="true" />
              <AclIcon v-else name="arrow_download_24_regular" :size="14" />
              <span>{{ bedrockDetailPrimaryLabel }}</span>
            </button>
          </footer>
        </section>
      </div>
    </Teleport>
  </section>
</template>

<style scoped>
.bedrock-subnav {
  display: flex;
  gap: 4px;
  padding: 4px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface);
  width: fit-content;
}

.bedrock-subnav button {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  height: 32px;
  padding: 0 14px;
  border-radius: 9px;
  color: var(--text-2);
  font-size: 12.5px;
  font-weight: 650;
  transition: background 140ms ease, color 140ms ease;
}

.bedrock-subnav button:hover {
  color: var(--text);
  background: var(--surface-2);
}

.bedrock-subnav button.is-active {
  background: var(--accent);
  color: #fff;
}

.bedrock-addons {
  padding: 22px 24px;
  border: 1px solid var(--border);
  border-radius: var(--radius-lg);
  background: var(--surface);
}

.bedrock-addons__head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 18px;
  margin-bottom: 16px;
}

.bedrock-addons__head h2 {
  margin: 0;
  font-family: var(--font-display);
  font-size: 18px;
  font-weight: 720;
}

.bedrock-addons__head p {
  margin: 5px 0 0;
  color: var(--text-3);
  font-size: 12px;
}

.bedrock-addons__folders {
  display: flex;
  flex-wrap: wrap;
  gap: 7px;
}

.bedrock-addons__folders button,
.bedrock-loader__actions button {
  height: 31px;
  padding: 0 11px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface-2);
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 620;
}

.bedrock-addons__folders button:hover,
.bedrock-loader__actions button:hover:not(:disabled) {
  border-color: color-mix(in srgb, var(--accent) 40%, var(--border));
  color: var(--text);
}

.bedrock-addon__import {
  display: flex;
  gap: 8px;
}

.bedrock-addon__import input {
  flex: 1;
  min-width: 0;
  height: 38px;
  padding: 0 12px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-2);
  color: var(--text);
  font-size: 12.5px;
  outline: none;
}

.bedrock-addon__import input:focus {
  border-color: color-mix(in srgb, var(--accent) 50%, var(--border));
}

.bedrock-addon__import button {
  display: inline-flex;
  align-items: center;
  gap: 7px;
  height: 38px;
  padding: 0 16px;
  border-radius: 10px;
  background: var(--accent);
  color: #fff;
  font-size: 12.5px;
  font-weight: 660;
  white-space: nowrap;
}

.bedrock-addon__import button:disabled {
  opacity: 0.6;
}

.bedrock-addon__message {
  margin: 10px 0 0;
  color: var(--text-2);
  font-size: 12px;
}

.bedrock-addon__message.is-error {
  color: #b42318;
}

.bedrock-addons__empty {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 6px;
  margin-top: 18px;
  padding: 36px 16px;
  border: 1px dashed var(--border-strong);
  border-radius: 12px;
  color: var(--text-3);
  font-size: 12px;
  text-align: center;
}

.bedrock-addons__empty strong {
  color: var(--text-2);
  font-size: 13px;
}

.bedrock-pack-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 10px;
  margin: 16px 0 0;
  padding: 0;
  list-style: none;
}

.bedrock-pack {
  display: flex;
  align-items: center;
  gap: 12px;
  min-width: 0;
  padding: 12px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface-2);
}

.bedrock-pack__icon {
  display: flex;
  flex: 0 0 44px;
  align-items: center;
  justify-content: center;
  width: 44px;
  height: 44px;
  overflow: hidden;
  border-radius: 10px;
  background: var(--surface);
  color: var(--text-3);
}

.bedrock-pack__icon img {
  width: 100%;
  height: 100%;
  object-fit: cover;
}

.bedrock-pack__copy {
  display: flex;
  flex: 1;
  flex-direction: column;
  gap: 3px;
  min-width: 0;
}

.bedrock-pack__copy strong,
.bedrock-pack__copy p {
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.bedrock-pack__copy strong {
  font-size: 12.5px;
  font-weight: 680;
}

.bedrock-pack__copy p {
  margin: 0;
  color: var(--text-2);
  font-size: 11px;
}

.bedrock-pack__copy span {
  color: var(--text-3);
  font-size: 10.5px;
}

.bedrock-pack__remove {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  justify-content: center;
  width: 30px;
  height: 30px;
  border-radius: 8px;
  color: var(--text-3);
}

.bedrock-pack__remove:hover {
  background: color-mix(in srgb, #b42318 12%, transparent);
  color: #b42318;
}

.bedrock-loader-list {
  display: flex;
  flex-direction: column;
  gap: 9px;
  margin: 0;
  padding: 0;
  list-style: none;
}

.bedrock-loader-list > li {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 16px;
  padding: 14px 16px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface-2);
}

.bedrock-loader__copy {
  display: flex;
  flex-direction: column;
  gap: 3px;
  min-width: 0;
}

.bedrock-loader__copy strong {
  font-size: 13px;
  font-weight: 680;
}

.bedrock-loader__copy span,
.bedrock-loader__copy small {
  overflow: hidden;
  color: var(--text-2);
  font-size: 11.5px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.bedrock-loader__copy small {
  color: var(--text-3);
  font-size: 10.5px;
}

.bedrock-loader__actions {
  display: flex;
  flex: 0 0 auto;
  gap: 7px;
}

.bedrock-channel-tabs {
  display: inline-flex;
  gap: 3px;
  padding: 3px;
  border-radius: 9px;
  background: var(--segmented-bg);
}

.bedrock-channel-tabs button {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  height: 26px;
  padding: 0 11px;
  border-radius: 6px;
  color: var(--text-2);
  font-size: 11px;
  font-weight: 640;
}

.bedrock-channel-tabs button span {
  opacity: 0.72;
  font-size: 10px;
}

.bedrock-channel-tabs button.is-active {
  background: var(--segmented-thumb);
  color: var(--accent-strong);
  box-shadow: 0 1px 2px rgba(14, 30, 18, 0.12);
}

.bedrock-license-notice {
  display: flex;
  align-items: center;
  gap: 7px;
  margin: 10px 0 0;
  padding: 9px 12px;
  border: 1px solid rgba(190, 90, 50, 0.22);
  border-radius: 9px;
  background: rgba(190, 90, 50, 0.08);
  color: #9a4a27;
  font-size: 12px;
}

.download-page {
  display: flex;
  flex-direction: column;
  height: 100%;
  padding: 16px clamp(28px, 4vw, 52px) 4px;
}

.download-head {
  display: flex;
  align-items: flex-end;
  justify-content: space-between;
  gap: 20px;
  flex: 0 0 auto;
}

.download-head__title {
  color: var(--text);
  font-family: var(--font-display);
  font-size: 24px;
  font-weight: 780;
  line-height: 1.15;
  letter-spacing: -0.03em;
}

.download-head__subtitle {
  margin-top: 5px;
  color: var(--text-2);
  font-size: 12px;
  line-height: 1.5;
}

.download-tabs {
  display: flex;
  width: auto;
  min-width: 172px;
  height: 34px;
  padding: 3px;
  border-radius: 9px;
  background: var(--segmented-bg);
}

.download-tab {
  flex: 1 1 auto;
  padding: 0 12px;
  border-radius: 6px;
  white-space: nowrap;
  color: var(--text-2);
  font-size: 12px;
  font-weight: 620;
  transition:
    transform 150ms var(--ease-out),
    background 150ms ease,
    color 150ms ease,
    box-shadow 170ms ease;
}

.download-tab:hover:not(.is-active) {
  color: var(--text);
}

.download-tab.is-active {
  background: var(--segmented-thumb);
  color: var(--accent-strong);
  font-weight: 700;
  box-shadow: 0 1px 2px rgba(14, 30, 18, 0.12);
  animation: download-tab-pop 260ms cubic-bezier(0.34, 1.56, 0.64, 1);
}

@keyframes download-tab-pop {
  0% {
    transform: scale(0.95);
  }
  100% {
    transform: scale(1);
  }
}

.download-body {
  display: grid;
  grid-template-columns: 230px minmax(0, 1fr);
  gap: 14px;
  flex: 1;
  min-height: 0;
  margin-top: 14px;
}

.release-ledger {
  display: flex;
  flex-direction: column;
  justify-content: flex-start;
  min-width: 0;
  min-height: 0;
  padding: 18px;
  overflow-y: auto;
  border: 1px solid var(--border);
  border-radius: var(--radius-lg);
  background: var(--surface);
}

.release-ledger__label {
  color: var(--text-3);
  font-size: 11px;
  font-weight: 600;
}

.release-ledger__number {
  margin-top: 6px;
  color: var(--text);
  font-family: var(--font-display);
  font-size: 44px;
  font-weight: 800;
  line-height: 1;
  letter-spacing: -0.05em;
  font-variant-numeric: tabular-nums;
}

.release-ledger__stats {
  display: flex;
  flex-direction: column;
  gap: 0;
  margin: 18px 0 0;
  border-top: 1px solid var(--border);
}

.release-ledger__stats > div {
  display: flex;
  align-items: baseline;
  justify-content: space-between;
  gap: 10px;
  padding: 8px 0;
  border-bottom: 1px solid var(--border);
}

.release-ledger__stats dt {
  color: var(--text-3);
  font-size: 11px;
}

.release-ledger__stats dd {
  margin: 0;
  color: var(--text);
  font-size: 11.5px;
  font-weight: 650;
  font-variant-numeric: tabular-nums;
}

.download-source {
  margin-top: 20px;
  padding-top: 14px;
  border-top: 1px solid var(--border);
}

.download-source__select {
  display: block;
  margin-top: 18px;
}

.download-source__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 6px;
}

.download-source__label {
  color: var(--text-3);
  font-size: 11px;
  font-weight: 600;
}

.download-source__state {
  min-width: 0;
  overflow: hidden;
  color: var(--text-2);
  font-size: 10px;
  font-weight: 600;
  font-variant-numeric: tabular-nums;
  white-space: nowrap;
  text-overflow: ellipsis;
  transition: color 140ms ease;
}

.download-source__state.is-probing {
  color: var(--accent);
}

.download-source__options {
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: 4px;
  margin-top: 8px;
  padding: 3px;
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  background: var(--surface-2);
}

.download-source__option {
  min-height: 24px;
  padding: 2px 4px;
  border: 0;
  border-radius: calc(var(--radius-sm) - 3px);
  background: transparent;
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 600;
  line-height: 1.1;
  transition:
    background 140ms ease,
    color 140ms ease,
    box-shadow 140ms ease;
}

.download-source__option:hover:not(:disabled) {
  color: var(--text);
}

.download-source__option.is-active {
  background: var(--surface);
  color: var(--text);
  box-shadow: 0 1px 2px rgba(15, 23, 42, 0.08);
}

.download-source__option:disabled {
  opacity: 0.6;
}

.release-ledger__foot {
  display: grid;
  gap: 8px;
  margin-top: auto;
  padding-top: 14px;
}

.release-ledger__primary {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  width: 100%;
  min-height: 36px;
  padding: 6px 10px;
  border: 1px solid color-mix(in srgb, var(--accent) 42%, var(--border));
  border-radius: var(--radius-sm);
  background: var(--accent);
  color: #fff;
  font-size: 11.5px;
  font-weight: 680;
  line-height: 1.25;
  transition:
    background 130ms ease,
    opacity 130ms ease;
}

.release-ledger__primary:hover:not(:disabled) {
  background: var(--accent-strong);
}

.release-ledger__primary:disabled {
  border-color: var(--border);
  background: var(--surface-2);
  color: var(--text-3);
}

.refresh-button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  width: 100%;
  height: 34px;
  padding: 0 11px;
  border: 1px solid var(--border-strong);
  border-radius: var(--radius-sm);
  background: var(--surface);
  color: var(--text);
  font-size: 11.5px;
  font-weight: 650;
  transition:
    background 130ms ease,
    border-color 130ms ease;
}

.refresh-button:hover:not(:disabled) {
  background: var(--surface-2);
}

.refresh-button:disabled {
  opacity: 0.55;
}

.release-ledger__note {
  margin-top: 9px;
  color: var(--text-3);
  font-size: 10.5px;
  line-height: 1.55;
}

.download-panel {
  display: flex;
  flex-direction: column;
  min-width: 0;
  min-height: 0;
  padding: 15px 16px 14px;
  border: 1px solid var(--border);
  border-radius: var(--radius-lg);
  background: var(--surface);
}

.catalog-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 14px;
  flex: 0 0 auto;
  padding-bottom: 11px;
}

.catalog-head__title {
  color: var(--text);
  font-size: 14.5px;
  font-weight: 720;
}

.catalog-head__meta {
  margin-top: 2px;
  color: var(--text-3);
  font-size: 10.5px;
}

.loader-selector {
  display: flex;
  align-items: center;
  gap: 3px;
  padding: 3px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-inset);
}

.loader-option {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  height: 30px;
  padding: 0 8px 0 6px;
  border-radius: 7px;
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 640;
  transition: background 120ms ease, color 120ms ease, box-shadow 120ms ease;
}

.loader-option img {
  display: block;
  width: 22px;
  height: 22px;
  object-fit: contain;
  border-radius: 4px;
}

.loader-option img.is-wordmark {
  width: 38px;
  height: 18px;
  border-radius: 0;
}

.loader-option:hover {
  background: var(--surface-2);
  color: var(--text);
}

.loader-option.is-active {
  background: var(--surface);
  color: var(--accent-strong);
  box-shadow: 0 1px 2px rgba(14, 30, 18, 0.12), 0 0 0 1px var(--border);
}

.version-filter-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  flex: 0 0 auto;
  padding-bottom: 9px;
}

.version-manager {
  position: relative;
  flex: 0 0 auto;
}

.version-manager__button {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  height: 28px;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: 999px;
  background: var(--surface);
  color: var(--text);
  font-size: 11px;
  font-weight: 650;
  transition:
    border-color 130ms ease,
    background 130ms ease,
    transform 130ms var(--ease-out);
}

.version-manager__button:hover,
.version-manager__button[aria-expanded="true"] {
  border-color: var(--border-strong);
  background: var(--surface-2);
}

.version-manager__button:active {
  transform: scale(0.96);
}

.version-manager__menu {
  position: absolute;
  top: calc(100% + 6px);
  left: 0;
  z-index: 40;
  display: flex;
  flex-direction: column;
  gap: 2px;
  width: 178px;
  padding: 8px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface-overlay);
  box-shadow: 0 18px 40px -22px rgba(5, 12, 7, 0.45);
}

.version-manager__title {
  padding: 2px 6px 5px;
  color: var(--text-3);
  font-size: 10px;
  font-weight: 650;
}

.version-manager__toggle {
  display: flex;
  align-items: center;
  gap: 8px;
  height: 30px;
  padding: 0 6px;
  border-radius: 8px;
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 600;
  text-align: left;
  transition:
    background 120ms ease,
    color 120ms ease;
}

.version-manager__toggle:hover {
  background: var(--surface-2);
  color: var(--text);
}

.version-manager__track {
  position: relative;
  flex: 0 0 auto;
  width: 26px;
  height: 15px;
  border-radius: 999px;
  background: var(--border-strong);
  transition: background 150ms ease;
}

.version-manager__track > span {
  position: absolute;
  top: 2px;
  left: 2px;
  width: 11px;
  height: 11px;
  border-radius: 50%;
  background: #fff;
  box-shadow: 0 1px 2px rgba(0, 0, 0, 0.22);
  transition: transform 170ms var(--ease-out);
}

.version-manager__toggle.is-on {
  color: var(--text);
}

.version-manager__toggle.is-on .version-manager__track {
  background: var(--accent);
}

.version-manager__toggle.is-on .version-manager__track > span {
  transform: translateX(11px);
}

.version-manager__summary {
  flex: 1;
  min-width: 0;
  overflow: hidden;
  color: var(--text-3);
  font-size: 10px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.version-menu-enter-active,
.version-menu-leave-active {
  transition:
    opacity 130ms ease,
    transform 150ms var(--ease-out);
}

.version-menu-enter-from,
.version-menu-leave-to {
  opacity: 0;
  transform: translateY(-5px) scale(0.97);
}

.version-filters {
  display: flex;
  align-items: center;
  gap: 4px;
}

.version-filters button {
  height: 25px;
  padding: 0 9px;
  border-radius: 999px;
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 600;
  transition:
    transform 140ms var(--ease-out),
    background 140ms ease,
    color 140ms ease,
    box-shadow 160ms ease;
}

.version-filters button:hover {
  background: var(--surface-2);
  color: var(--text);
}

.version-filters button.is-active {
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-weight: 680;
  box-shadow: inset 0 0 0 1px color-mix(in srgb, var(--accent) 16%, transparent);
}

.version-filter-tools {
  display: flex;
  align-items: center;
  gap: 8px;
  min-width: 0;
}

.version-filter-count {
  flex: 0 0 auto;
  color: var(--text-3);
  font-size: 10px;
  font-variant-numeric: tabular-nums;
}

.version-search {
  width: 126px;
  height: 26px;
  min-width: 0;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: 999px;
  background: var(--surface-2);
  color: var(--text);
  font-size: 10.5px;
  outline: none;
  transition:
    border-color 130ms ease,
    background 130ms ease;
}

.version-search::placeholder {
  color: var(--text-3);
}

.version-search:focus {
  border-color: color-mix(in srgb, var(--accent) 38%, var(--border));
  background: var(--surface);
}

.version-logo {
  border-radius: 9px;
}

.install-progress {
  margin-bottom: 10px;
  padding: 10px 12px 9px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface-2);
}

.install-progress__head {
  display: flex;
  align-items: center;
  gap: 7px;
  color: var(--accent-strong);
  font-size: 11.5px;
  font-weight: 650;
}

.install-progress__spinner {
  width: 12px;
  height: 12px;
  flex: 0 0 12px;
  border: 1.5px solid var(--accent-soft-2);
  border-top-color: var(--accent);
  border-radius: 50%;
  animation: install-spin 0.85s linear infinite;
}

@keyframes install-spin {
  to {
    transform: rotate(360deg);
  }
}

.install-progress__track {
  position: relative;
  height: 3px;
  margin-top: 8px;
  overflow: hidden;
  background: var(--surface-3);
}

.install-progress__track span {
  position: absolute;
  inset: 0 auto 0 0;
  width: 42%;
  background: var(--accent);
  animation: install-slide 1.25s cubic-bezier(0.4, 0, 0.2, 1) infinite;
}

@keyframes install-slide {
  from {
    transform: translateX(-110%);
  }
  to {
    transform: translateX(260%);
  }
}

.install-progress__hint {
  margin-top: 7px;
  color: var(--text-3);
  font-size: 10.5px;
  line-height: 1.5;
}

.catalog-table {
  display: flex;
  flex: 1;
  flex-direction: column;
  min-height: 0;
}

.catalog-columns {
  display: grid;
  grid-template-columns: 36px minmax(0, 1fr) 58px 92px 104px;
  gap: 8px;
  align-items: center;
  padding: 0 8px 6px;
  border-bottom: 1px solid var(--border);
  color: var(--text-3);
  font-size: 10px;
  font-weight: 600;
}

.catalog-columns__action {
  padding-right: 8px;
  text-align: right;
}

.catalog-list {
  display: flex;
  flex-direction: column;
  flex: 1;
  min-height: 0;
  margin: 0;
  padding: 0;
  overflow: auto;
  list-style: none;
}

.catalog-row {
  display: grid;
  grid-template-columns: 36px minmax(0, 1fr) 58px 92px 104px;
  gap: 8px;
  align-items: center;
  min-height: 48px;
  padding: 6px 8px;
  border-bottom: 1px solid var(--border);
  transition:
    background 130ms ease,
    transform 170ms var(--ease-out);
}

.catalog-row:hover {
  background: var(--surface-2);
  transform: translateX(2px);
}

.catalog-row__id {
  overflow: hidden;
  color: var(--text);
  font-family: var(--font-display);
  font-size: 13px;
  font-weight: 720;
  font-variant-numeric: tabular-nums;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.catalog-row__type,
.catalog-row__date {
  color: var(--text-2);
  font-size: 11px;
  font-variant-numeric: tabular-nums;
}

.catalog-row__date {
  color: var(--text-3);
}

.catalog-row__installed {
  color: var(--text-3);
  font-size: 10.5px;
  font-weight: 550;
}

.catalog-row__installed.is-installed {
  color: var(--accent-strong);
  font-weight: 680;
}

.catalog-row__action {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  justify-self: end;
  margin-right: 8px;
  gap: 4px;
  height: 30px;
  padding: 0 8px;
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  background: var(--surface);
  color: var(--text);
  font-size: 11px;
  font-weight: 640;
  transition:
    transform 140ms var(--ease-out),
    background 130ms ease,
    border-color 130ms ease,
    color 130ms ease,
    box-shadow 160ms ease;
}

.catalog-row__action:hover:not(:disabled) {
  border-color: var(--border-strong);
  background: var(--surface-2);
  box-shadow: 0 5px 12px -8px var(--shadow);
}

.catalog-row__action:disabled {
  opacity: 0.55;
}

.catalog-row__action.is-busy {
  border-color: var(--accent);
  background: var(--accent);
  color: var(--accent-contrast);
}

.catalog-message,
.download-notice {
  animation: acl-content-in 220ms var(--ease-out) both;
  display: flex;
  align-items: flex-start;
  gap: 7px;
  margin-top: 10px;
  padding: 9px 10px;
  border: 1px solid color-mix(in srgb, var(--accent) 20%, transparent);
  border-radius: 8px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 11px;
  line-height: 1.5;
}

.catalog-message--error,
.download-notice.is-error {
  border-color: color-mix(in srgb, var(--danger) 24%, transparent);
  background: var(--danger-soft);
  color: var(--danger);
}

.catalog-message .acl-icon,
.download-notice .acl-icon {
  margin-top: 1px;
  flex: 0 0 auto;
}

.catalog-empty {
  display: flex;
  flex: 1;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  padding: 30px;
  color: var(--text-2);
  text-align: center;
}

.catalog-empty__title {
  color: var(--text);
  font-size: 14px;
  font-weight: 700;
}

.catalog-empty__copy {
  margin-top: 5px;
  color: var(--text-3);
  font-size: 11.5px;
}

.catalog-empty button {
  height: 32px;
  margin-top: 13px;
  padding: 0 12px;
  border-radius: var(--radius-sm);
  background: var(--accent);
  color: var(--accent-contrast);
  font-size: 11.5px;
  font-weight: 680;
}

.bedrock-download {
  display: flex;
  flex: 1;
  flex-direction: column;
  align-items: stretch;
  gap: 12px;
  min-height: 0;
  margin-top: 14px;
  padding: 1px 2px 10px;
  overflow: auto;
}

.bedrock-card {
  display: grid;
  grid-template-columns: 244px minmax(0, 1fr);
  flex: 0 0 auto;
  width: min(980px, 100%);
  margin: 0 auto;
  border: 1px solid var(--border);
  border-radius: var(--radius-lg);
  background: var(--surface);
  overflow: hidden;
}

.bedrock-card__identity {
  display: flex;
  flex-direction: column;
  align-items: flex-start;
  padding: 26px 24px;
  border-right: 1px solid var(--border);
  background: var(--surface-2);
}

.bedrock-card__slot {
  display: grid;
  place-items: center;
  width: 84px;
  height: 84px;
  border: 1px solid var(--border-strong);
  border-radius: 16px;
  background: var(--surface);
}

.bedrock-card__logo {
  width: 64px;
  height: 64px;
  border-radius: 12px;
}

.bedrock-card__title {
  margin-top: 16px;
  color: var(--text);
  font-family: var(--font-display);
  font-size: 21px;
  font-weight: 780;
  letter-spacing: -0.03em;
}

.bedrock-card__copy {
  margin-top: 8px;
  color: var(--text-2);
  font-size: 11.5px;
  line-height: 1.7;
}

.bedrock-card__flow {
  display: flex;
  flex-direction: column;
  align-items: flex-start;
  padding: 22px 26px;
}


.bedrock-card__actions {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  gap: 8px;
  margin-top: 16px;
}

.bedrock-card__action {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  height: 36px;
  padding: 0 13px;
  border-radius: var(--radius-sm);
  background: var(--accent);
  color: var(--accent-contrast);
  font-size: 12px;
  font-weight: 680;
  transition: background 130ms ease;
}

.bedrock-card__action:hover:not(:disabled) {
  background: var(--accent-strong);
}

.bedrock-card__action:disabled {
  opacity: 0.55;
  cursor: not-allowed;
}

.bedrock-card__secondary {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  height: 36px;
  padding: 0 12px;
  border: 1px solid var(--border-strong);
  border-radius: var(--radius-sm);
  background: var(--surface);
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 610;
  cursor: pointer;
  transition:
    color 130ms ease,
    background 130ms ease;
}

.bedrock-card__secondary:hover {
  color: var(--text);
  background: var(--surface-2);
}

.compat-card-status {
  display: grid;
  gap: 8px;
  width: 100%;
  margin-top: 12px;
  padding: 10px 11px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-2);
}

.compat-card-status__head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 10px;
}

.compat-card-status__identity {
  display: grid;
  gap: 2px;
  min-width: 0;
}

.compat-card-status__identity strong {
  color: var(--text);
  font-size: 11.5px;
  font-weight: 660;
}

.compat-card-status__identity span {
  color: var(--text-3);
  font-size: 10px;
}

.compat-card-status__badge {
  flex: 0 0 auto;
  padding: 2px 7px;
  border-radius: 999px;
  background: var(--segmented-bg);
  color: var(--text-2);
  font-size: 10px;
  font-weight: 620;
}

.compat-card-status__badge.is-ready {
  background: rgba(72, 163, 91, 0.14);
  color: #2f7d43;
}

.compat-card-status__badge.is-warn {
  background: rgba(202, 138, 48, 0.14);
  color: #98621d;
}

.compat-card-status__facts {
  display: grid;
  grid-template-columns: minmax(0, 1fr);
  gap: 4px 14px;
  margin: 0;
}

.compat-card-status__facts div {
  display: flex;
  align-items: baseline;
  gap: 5px;
  min-width: 0;
}

.compat-card-status__facts dt {
  flex: 0 0 auto;
  color: var(--text-3);
  font-size: 10px;
}

.compat-card-status__facts dd {
  min-width: 0;
  margin: 0;
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 580;
}

.compat-card-status__path {
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.compat-card-status__blockers {
  margin: 0;
  padding: 0 0 0 16px;
  color: var(--danger);
  font-size: 10.5px;
  line-height: 1.5;
}

.bedrock-card__notice {
  width: 100%;
  margin-top: 10px;
}

.compat-update-banner {
  display: flex;
  align-items: flex-start;
  gap: 7px;
  width: 100%;
  margin-top: 8px;
  padding: 7px 9px;
  border: 1px solid color-mix(in srgb, var(--accent) 18%, transparent);
  border-radius: 9px;
  color: var(--accent-strong);
  background: var(--accent-soft);
  font-size: 10.5px;
  line-height: 1.5;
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
  padding: 1px 7px;
  border-radius: 6px;
  color: inherit;
  font-size: 10px;
  font-weight: 650;
  text-decoration: underline;
  text-underline-offset: 2px;
}

.bedrock-card__note {
  margin-top: 8px;
  color: var(--text-3);
  font-size: 10.5px;
  line-height: 1.5;
}

.download-body--bedrock {
  margin-top: 12px;
}

.download-body--bedrock .release-ledger {
  padding: 14px;
}

.download-body--bedrock .release-ledger__number {
  overflow: hidden;
  margin-top: 3px;
  font-size: clamp(22px, 2.5vw, 32px);
  line-height: 1.08;
  letter-spacing: -0.04em;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.download-body--bedrock .release-ledger__stats {
  margin-top: 9px;
}

.download-body--bedrock .release-ledger__stats > div {
  padding: 5px 0;
}

.download-body--bedrock .download-source {
  margin-top: 9px;
  padding-top: 9px;
}

.download-body--bedrock .download-source__select {
  margin-top: 8px;
}

.download-body--bedrock .release-ledger__foot {
  gap: 6px;
  margin-top: auto;
  padding-top: 8px;
}

.download-body--bedrock .release-ledger__primary {
  min-height: 32px;
  padding: 4px 8px;
}

.download-body--bedrock .release-ledger__foot .refresh-button {
  height: 29px;
}

.bedrock-panel {
  overflow-y: auto;
}

.bedrock-panel .bedrock-catalog__list {
  grid-template-columns: minmax(0, 1fr);
  padding: 0 2px 4px 0;
}

.bedrock-filter-row {
  padding-bottom: 10px;
}

.bedrock-filter-row .version-search {
  flex: 1;
  width: auto;
  height: 30px;
}

.bedrock-filter-row .bedrock-catalog__count {
  flex: 0 0 auto;
  color: var(--text-3);
  font-size: 11px;
}

.bedrock-catalog {
  display: grid;
  gap: 8px;
  flex: 0 0 auto;
  width: min(980px, 100%);
  margin: 0 auto;
  padding: 14px 16px;
  border: 1px solid var(--border);
  border-radius: var(--radius-lg);
  background: var(--surface);
}

.bedrock-catalog__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 18px;
}

.bedrock-catalog__head h2 {
  color: var(--text);
  font-size: 14px;
  font-weight: 720;
}

.bedrock-catalog__head p {
  margin-top: 2px;
  color: var(--text-3);
  font-size: 10.5px;
}

.bedrock-catalog__head .refresh-button {
  flex: 0 0 auto;
  width: auto;
  height: 30px;
  padding: 0 11px;
}

.bedrock-catalog__tools {
  display: flex;
  align-items: center;
  gap: 8px;
}

.bedrock-catalog__tools .version-search {
  height: 30px;
}

.bedrock-catalog__state {
  display: grid;
  place-items: center;
  min-height: 84px;
  border: 1px dashed var(--border);
  border-radius: 10px;
  color: var(--text-3);
  font-size: 11.5px;
}

.bedrock-catalog__list {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 6px;
  margin: 0;
  padding: 0;
  list-style: none;
}

.bedrock-row {
  display: flex;
  align-items: center;
  gap: 9px;
  min-width: 0;
  padding: 6px 7px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  transition:
    background 130ms ease,
    border-color 130ms ease,
    transform 170ms var(--ease-out);
}

.bedrock-row:hover {
  border-color: var(--border-strong);
  background: var(--surface-2);
  transform: translateX(2px);
}

.bedrock-row__copy {
  display: grid;
  flex: 1;
  gap: 2px;
  min-width: 0;
}

.bedrock-row__copy strong {
  overflow: hidden;
  color: var(--text);
  font-size: 10.5px;
  font-weight: 650;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.bedrock-row__copy span {
  color: var(--text-3);
  font-size: 9.5px;
  font-variant-numeric: tabular-nums;
}

.bedrock-row__action {
  flex: 0 0 auto;
  height: 25px;
  padding: 0 8px;
  border: 1px solid var(--border);
  border-radius: 7px;
  background: var(--surface);
  color: var(--accent-strong);
  font-size: 10px;
  font-weight: 650;
}

.bedrock-row__action:hover:not(:disabled) {
  border-color: color-mix(in srgb, var(--accent) 32%, var(--border));
  background: var(--accent-soft);
}

.bedrock-row__action:disabled {
  opacity: 0.52;
  cursor: default;
}

.bedrock-row.is-installed {
  border-color: color-mix(in srgb, var(--accent) 26%, var(--border));
}

.bedrock-row.is-installed .bedrock-row__action {
  border-color: color-mix(in srgb, var(--accent) 26%, var(--border));
  background: var(--accent-soft);
}

.bedrock-row.is-unavailable {
  opacity: 0.72;
}

.bedrock-row.is-downloading {
  grid-column: 1 / -1;
  background: var(--surface-2);
}

.bedrock-row__progress {
  display: grid;
  gap: 5px;
  margin-top: 5px;
}

.bedrock-row__progress-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  color: var(--text-2);
  font-size: 9.5px;
  font-variant-numeric: tabular-nums;
}

.bedrock-row__progress-head > span:first-child {
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.bedrock-row__progress-end {
  display: flex;
  align-items: center;
  gap: 8px;
  flex: 0 0 auto;
  min-width: 0;
}

.bedrock-row__progress-end span {
  overflow: hidden;
  max-width: 150px;
  color: var(--text-3);
  text-overflow: ellipsis;
  white-space: nowrap;
}

.bedrock-row__cancel {
  height: 21px;
  padding: 0 7px;
  border: 1px solid var(--border);
  border-radius: 6px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 9.5px;
  font-weight: 600;
}

.bedrock-row__cancel:hover:not(:disabled) {
  border-color: var(--border-strong);
  color: var(--text);
}

.bedrock-row__cancel:disabled {
  opacity: 0.55;
}

.bedrock-row__bar {
  height: 4px;
  overflow: hidden;
  border-radius: 999px;
  background: var(--surface-3);
}

.bedrock-row__bar i {
  display: block;
  width: 100%;
  height: 100%;
  border-radius: inherit;
  background: var(--accent);
  transform-origin: left center;
  will-change: transform;
  transition: transform 220ms linear;
}

@media (max-height: 700px) {
  .download-page {
    padding-top: 10px;
  }

  .download-head__title {
    font-size: 21px;
  }

  .download-body {
    margin-top: 10px;
  }

  .download-categories {
    margin-top: 8px;
  }

  .release-ledger {
    padding: 14px;
  }

  .release-ledger__number {
    margin-top: 4px;
    font-size: 32px;
  }

  .release-ledger__stats {
    margin-top: 8px;
  }

  .release-ledger__stats > div {
    padding: 5px 0;
  }

  .download-source {
    margin-top: 8px;
    padding-top: 8px;
  }

  .download-source__options {
    margin-top: 6px;
  }

  .release-ledger__foot {
    gap: 6px;
    padding-top: 8px;
  }

  .release-ledger__primary {
    min-height: 32px;
  }

  .refresh-button {
    height: 30px;
  }

  .bedrock-card__identity,
  .bedrock-card__flow {
    padding-top: 18px;
    padding-bottom: 18px;
  }
}

@media (max-width: 780px) {
  .download-page {
    overflow-y: auto;
  }

  .download-head {
    flex-wrap: wrap;
    gap: 10px;
  }

  .download-body {
    flex: 0 0 auto;
    grid-template-columns: minmax(0, 1fr);
    min-height: auto;
  }

  .release-ledger {
    overflow: visible;
  }

  .release-ledger__stats {
    flex-flow: row wrap;
    gap: 6px 18px;
    margin-top: 10px;
    padding-top: 8px;
    border-top: 1px solid var(--border);
  }

  .release-ledger__stats > div {
    flex: 1 1 auto;
    justify-content: flex-start;
    gap: 6px;
    padding: 0;
    border-bottom: 0;
  }

  .release-ledger__foot {
    grid-template-columns: minmax(0, 1fr) minmax(0, 1fr);
    margin-top: 10px;
    padding-top: 0;
  }

  .download-panel {
    min-height: 360px;
  }
}

@media (max-width: 620px) {
  .catalog-columns,
  .catalog-row {
    grid-template-columns: 36px minmax(0, 1fr) 52px 76px;
  }

  .catalog-columns > span:nth-child(4),
  .catalog-row > .catalog-row__date {
    display: none;
  }
}

.download-categories {
  display: flex;
  align-items: center;
  gap: 4px;
  flex: 0 0 auto;
  width: fit-content;
  max-width: 100%;
  margin-top: 12px;
  padding: 4px;
  overflow-x: auto;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface);
  scrollbar-width: none;
}

.download-categories::-webkit-scrollbar {
  display: none;
}

.download-category {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  height: 30px;
  padding: 0 11px;
  border-radius: 8px;
  color: var(--text-2);
  font-size: 12px;
  font-weight: 620;
  white-space: nowrap;
  transition:
    transform 150ms var(--ease-out),
    background 150ms ease,
    color 150ms ease,
    box-shadow 170ms ease;
}

.download-category:hover {
  color: var(--text);
  background: var(--surface-2);
  transform: translateY(-1px);
}

.download-category.is-active {
  box-shadow: inset 0 0 0 1px color-mix(in srgb, var(--accent) 18%, transparent);
}

.download-category.is-active {
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-weight: 700;
}

.resource-download {
  display: flex;
  flex-direction: column;
  flex: 1;
  min-height: 0;
  margin-top: 14px;
  padding: 2px 12px 88px 2px;
  overflow-y: auto;
  scrollbar-width: thin;
}

.resource-toolbar,
.library-toolbar {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 14px;
  flex: 0 0 auto;
  margin-bottom: 12px;
}

.resource-notice {
  position: sticky;
  top: 2px;
  z-index: 7;
  flex: 0 0 auto;
  margin: 0 0 10px;
  box-shadow: 0 12px 24px -20px var(--shadow);
}

.resource-search {
  display: flex;
  align-items: center;
  gap: 9px;
  flex: 1;
  max-width: 520px;
  height: 40px;
  padding: 0 6px 0 13px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface);
  color: var(--text-3);
  box-shadow: 0 10px 24px -22px var(--shadow);
  transition: border-color 140ms ease, box-shadow 140ms ease;
}

.resource-search:focus-within {
  border-color: color-mix(in srgb, var(--accent) 46%, var(--border));
  box-shadow: 0 0 0 3px var(--accent-soft);
}

.resource-search input {
  flex: 1;
  min-width: 0;
  border: 0;
  background: transparent;
  color: var(--text);
  font-size: 13.5px;
  outline: none;
}

.resource-search button {
  height: 28px;
  padding: 0 15px;
  border-radius: 9px;
  background: var(--accent);
  color: #fff;
  font-size: 12px;
  font-weight: 650;
  transition: filter 140ms ease, opacity 140ms ease;
}

.resource-search button:hover:not(:disabled) {
  filter: brightness(1.05);
}

.resource-search button:disabled {
  opacity: 0.5;
}

.resource-toolbar__side {
  display: flex;
  align-items: center;
  gap: 10px;
  flex-shrink: 0;
}

.resource-toolbar__meta {
  color: var(--text-3);
  font-size: 11.5px;
  font-weight: 600;
  white-space: nowrap;
}

.resource-state {
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 7px;
  min-height: 220px;
  color: var(--text-3);
  font-size: 12px;
}

.resource-state strong {
  color: var(--text);
  font-size: 13px;
}

.resource-state__spinner {
  width: 16px;
  height: 16px;
  border: 2px solid var(--border);
  border-top-color: var(--accent);
  border-radius: 50%;
  animation: resource-spin 800ms linear infinite;
}

.resource-state__spinner--light {
  border-color: rgb(255 255 255 / 35%);
  border-top-color: #fff;
}

@keyframes resource-spin {
  to {
    transform: rotate(360deg);
  }
}

.resource-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 14px;
  transition: opacity 160ms ease;
}

.resource-grid.is-loading {
  opacity: 0.72;
}

.resource-card {
  display: grid;
  grid-template-columns: minmax(0, 1fr) 176px;
  min-width: 0;
  min-height: 168px;
  overflow: hidden;
  border: 1px solid var(--border);
  border-radius: 16px;
  background: var(--surface);
  box-shadow: 0 16px 34px -30px var(--shadow);
  cursor: pointer;
  transition: border-color 160ms ease, transform 180ms var(--ease-out), box-shadow 180ms ease;
}

.resource-card:hover {
  border-color: color-mix(in srgb, var(--accent) 30%, var(--border));
  transform: translateY(-2px);
  box-shadow: 0 22px 38px -28px var(--shadow);
}

.resource-card:focus-visible {
  outline: 2px solid var(--accent);
  outline-offset: 2px;
}

.resource-card:active {
  transform: translateY(-1px) scale(0.992);
  transition-duration: 90ms;
}

.resource-card__body {
  display: flex;
  flex-direction: column;
  gap: 8px;
  min-width: 0;
  padding: 15px 14px 13px 16px;
}

.resource-card__title {
  display: flex;
  flex-direction: column;
  gap: 3px;
  min-width: 0;
}

.resource-card__title strong {
  overflow: hidden;
  color: var(--text);
  font-size: 15px;
  font-weight: 720;
  line-height: 1.25;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.resource-card__title span {
  overflow: hidden;
  color: var(--text-3);
  font-size: 11.5px;
  font-weight: 550;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.resource-card__desc {
  display: -webkit-box;
  min-height: 56px;
  margin: 0;
  overflow: hidden;
  color: var(--text-2);
  font-size: 12px;
  line-height: 1.55;
  -webkit-box-orient: vertical;
  -webkit-line-clamp: 3;
}

.resource-card__foot {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  margin-top: auto;
  padding-top: 2px;
}

.resource-card__stats {
  display: flex;
  align-items: center;
  gap: 12px;
  min-width: 0;
  color: var(--text-3);
  font-size: 11.5px;
  font-weight: 600;
  white-space: nowrap;
}

.resource-stat {
  display: inline-flex;
  align-items: center;
  gap: 4px;
}

.resource-stat--primary {
  color: var(--accent-strong);
}

.resource-stat--primary b {
  font-size: 12px;
  font-weight: 720;
}

.resource-tags {
  display: flex;
  flex-wrap: wrap;
  gap: 5px;
  min-width: 0;
}

.resource-tags span {
  padding: 3px 7px;
  border-radius: 6px;
  background: var(--surface-inset);
  color: var(--text-3);
  font-size: 10px;
  font-weight: 600;
  white-space: nowrap;
}

.resource-install-button {
  display: inline-flex;
  align-items: center;
  gap: 4px;
  flex-shrink: 0;
  height: 31px;
  padding: 0 12px;
  border-radius: 9px;
  background: var(--accent);
  color: #fff;
  font-size: 12px;
  font-weight: 650;
  transition: filter 140ms ease, transform 140ms ease;
}

.resource-install-button:hover {
  filter: brightness(1.06);
}

.resource-install-button:active {
  transform: scale(0.97);
}

.resource-card__cover {
  position: relative;
  overflow: hidden;
  background: linear-gradient(135deg, color-mix(in srgb, var(--accent) 18%, var(--surface-2)), var(--surface-3) 58%, color-mix(in srgb, var(--accent) 30%, var(--surface-2)));
}

.resource-card__cover::after {
  content: '';
  position: absolute;
  inset: 0;
  box-shadow: inset 1px 0 0 rgb(255 255 255 / 26%);
  pointer-events: none;
}

.resource-card__cover-fallback {
  position: absolute;
  inset: 0;
  display: flex;
  align-items: center;
  justify-content: center;
  color: color-mix(in srgb, var(--accent-strong) 62%, transparent);
}

.resource-card__cover-fallback img {
  width: 72px;
  height: 72px;
  border-radius: 16px;
  object-fit: contain;
  opacity: 0;
  filter: drop-shadow(0 8px 14px rgb(0 0 0 / 18%));
  transition: transform 260ms var(--ease-out), opacity 180ms ease;
}

.resource-card__cover-fallback img.is-loaded {
  opacity: 1;
}

.resource-card:hover .resource-card__cover-fallback img {
  transform: scale(1.06);
}

.resource-card__cover > img {
  position: absolute;
  inset: 0;
  width: 100%;
  height: 100%;
  object-fit: cover;
  opacity: 0;
  transition: transform 260ms var(--ease-out), opacity 220ms ease;
}

.resource-card__cover > img.is-loaded {
  opacity: 1;
}

.resource-card:hover .resource-card__cover > img {
  transform: scale(1.035);
}

.resource-more {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 6px;
  padding: 18px 0 6px;
  color: var(--text-3);
  font-size: 11px;
  font-weight: 600;
}

.resource-more button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 7px;
  height: 34px;
  padding: 0 22px;
  border: 1px solid var(--border);
  border-radius: 999px;
  background: var(--surface);
  color: var(--text);
  font-size: 12px;
  font-weight: 650;
  transition: border-color 140ms ease, background 140ms ease;
}

.resource-more button:hover:not(:disabled) {
  border-color: var(--border-strong);
  background: var(--surface-2);
}

.resource-more button:disabled {
  opacity: 0.65;
}

.resource-more .resource-state__spinner {
  width: 13px;
  height: 13px;
}

.resource-more--done {
  padding-bottom: 10px;
}

.resource-dialog__icon,
.library-row__icon {
  position: relative;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
  width: 38px;
  height: 38px;
  overflow: hidden;
  border-radius: 10px;
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.resource-dialog__icon img,
.library-row__icon img {
  position: absolute;
  inset: 0;
  width: 100%;
  height: 100%;
  object-fit: cover;
  opacity: 0;
  transition: opacity 180ms ease;
}

.resource-dialog__icon img.is-loaded,
.library-row__icon img.is-loaded {
  opacity: 1;
}

.library-toolbar__lead {
  display: flex;
  align-items: center;
  gap: 12px;
  flex-wrap: wrap;
  min-width: 0;
}

.library-version {
  position: relative;
  flex: 0 0 auto;
}

.library-version__trigger {
  display: flex;
  align-items: center;
  gap: 9px;
  min-width: 186px;
  max-width: 280px;
  height: 42px;
  padding: 0 10px 0 7px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface);
  color: var(--text);
  text-align: left;
  box-shadow: 0 8px 20px -20px var(--shadow);
  transition:
    border-color 160ms ease,
    box-shadow 180ms ease,
    transform 170ms var(--ease-out),
    background 160ms ease;
}

.library-version__trigger:hover,
.library-version.is-open .library-version__trigger {
  border-color: color-mix(in srgb, var(--accent) 38%, var(--border));
  background: var(--surface);
  box-shadow: 0 0 0 3px var(--accent-soft);
}

.library-version__trigger:active {
  transform: scale(0.985);
}

.library-version__copy {
  display: flex;
  flex: 1;
  flex-direction: column;
  min-width: 0;
  gap: 1px;
}

.library-version__copy small {
  color: var(--text-3);
  font-size: 9.5px;
  font-weight: 650;
  letter-spacing: 0.03em;
}

.library-version__copy strong {
  overflow: hidden;
  color: var(--text);
  font-size: 11.5px;
  font-weight: 680;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.library-version__trigger > .acl-icon {
  color: var(--text-3);
  transition: transform 190ms var(--ease-out);
}

.library-version.is-open .library-version__trigger > .acl-icon {
  transform: rotate(180deg);
}

.library-version__menu {
  position: absolute;
  top: calc(100% + 7px);
  left: 0;
  z-index: 40;
  display: flex;
  flex-direction: column;
  gap: 3px;
  width: 286px;
  max-height: 268px;
  padding: 6px;
  overflow-y: auto;
  border: 1px solid var(--border);
  border-radius: 14px;
  background: var(--surface);
  box-shadow: 0 18px 42px -18px var(--shadow);
  transform-origin: top left;
  scrollbar-width: thin;
}

.library-version__option {
  display: flex;
  align-items: center;
  gap: 9px;
  width: 100%;
  min-height: 38px;
  padding: 5px 8px;
  border-radius: 9px;
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 630;
  text-align: left;
  transition: background 140ms ease, color 140ms ease, transform 150ms var(--ease-out);
}

.library-version__option > span {
  flex: 1;
  min-width: 0;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.library-version__option:hover {
  background: var(--surface-2);
  color: var(--text);
  transform: translateX(2px);
}

.library-version__option.is-active {
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.library-version__empty {
  margin: 0;
  padding: 12px 8px;
  color: var(--text-3);
  font-size: 11px;
  text-align: center;
}

.library-version-menu-enter-active,
.library-version-menu-leave-active {
  transition: opacity 150ms ease, transform 170ms var(--ease-out);
}

.library-version-menu-enter-from,
.library-version-menu-leave-to {
  opacity: 0;
  transform: translateY(-5px) scale(0.975);
}

.library-filters {
  display: flex;
  align-items: center;
  gap: 4px;
  flex-wrap: wrap;
}

.library-toolbar .refresh-button {
  flex: 0 0 auto;
  width: auto;
  height: 30px;
  padding: 0 12px;
}

.library-filter {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  height: 30px;
  padding: 0 10px;
  border: 1px solid transparent;
  border-radius: 9px;
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 620;
}

.library-filter span {
  color: var(--text-3);
  font-size: 10px;
}

.library-filter:hover {
  background: var(--surface);
}

.library-filter.is-active {
  border-color: color-mix(in srgb, var(--accent) 32%, var(--border));
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.library-list {
  display: flex;
  flex-direction: column;
  gap: 8px;
}

.library-row {
  display: flex;
  align-items: center;
  gap: 11px;
  padding: 11px 13px;
  border: 1px solid var(--border);
  border-radius: 13px;
  background: var(--surface);
  transition:
    transform 170ms var(--ease-out),
    border-color 160ms ease,
    box-shadow 180ms ease;
}

.library-row:hover {
  border-color: var(--border-strong);
  transform: translateY(-1px);
  box-shadow: 0 10px 20px -18px var(--shadow);
}

.library-row__copy {
  display: flex;
  flex-direction: column;
  gap: 2px;
  flex: 1;
  min-width: 0;
}

.library-row__copy strong {
  overflow: hidden;
  color: var(--text);
  font-size: 12.5px;
  font-weight: 700;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.library-row__copy span,
.library-row__copy small {
  overflow: hidden;
  color: var(--text-3);
  font-size: 10.5px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.library-row__actions {
  display: flex;
  align-items: center;
  gap: 6px;
  flex-shrink: 0;
}

.library-action {
  height: 28px;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: 8px;
  color: var(--text-2);
  font-size: 11px;
  font-weight: 600;
  transition:
    transform 130ms var(--ease-out),
    background 140ms ease,
    border-color 140ms ease,
    color 140ms ease;
}

.library-action:hover:not(:disabled) {
  background: var(--surface-2);
  color: var(--text);
}

.library-action--danger {
  border-color: color-mix(in srgb, #c94a38 35%, var(--border));
  background: #c94a38;
  color: #fff;
}

.resource-dialog {
  display: grid;
  gap: 13px;
}

.resource-dialog__project {
  display: flex;
  align-items: center;
  gap: 10px;
  padding: 10px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface-inset);
}

.resource-dialog__project > div {
  display: flex;
  flex-direction: column;
  gap: 2px;
  min-width: 0;
}

.resource-dialog__project strong {
  color: var(--text);
  font-size: 13px;
  font-weight: 700;
}

.resource-dialog__project span {
  color: var(--text-3);
  font-size: 10.5px;
}

.resource-dialog__cover {
  height: 128px;
  overflow: hidden;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface-3);
}

.resource-dialog__cover img {
  display: block;
  width: 100%;
  height: 100%;
  object-fit: cover;
  opacity: 0;
  transition: opacity 180ms ease;
}

.resource-dialog__cover img.is-loaded {
  opacity: 1;
}

.resource-dialog__details {
  display: flex;
  flex-direction: column;
  gap: 9px;
  padding: 12px 14px;
  border: 1px solid var(--border);
  border-radius: 11px;
  background: var(--surface-2);
}

.resource-dialog__description {
  margin: 0;
  color: var(--text-2);
  font-size: 12px;
  line-height: 1.65;
  white-space: pre-wrap;
}

.resource-dialog__tags {
  display: flex;
  flex-wrap: wrap;
  gap: 5px;
}

.resource-dialog__tags span {
  padding: 3px 7px;
  border-radius: 6px;
  background: var(--surface-inset);
  color: var(--text-3);
  font-size: 10px;
  font-weight: 600;
}

.resource-dialog__version-tags {
  display: flex;
  flex-wrap: wrap;
  gap: 6px;
  margin-top: 8px;
}

.resource-dialog__version-tags span {
  padding: 2px 7px;
  border: 1px solid var(--border);
  border-radius: 6px;
  color: var(--text-2);
  font-size: 11px;
  line-height: 1.5;
}

.resource-dialog__tags span.is-version {
  color: var(--accent-strong);
}

.resource-dialog__meta {
  display: flex;
  flex-wrap: wrap;
  gap: 14px;
  margin: 0;
}

.resource-dialog__meta div {
  display: inline-flex;
  align-items: baseline;
  gap: 5px;
}

.resource-dialog__meta dt {
  color: var(--text-3);
  font-size: 10px;
}

.resource-dialog__meta dd {
  margin: 0;
  color: var(--text);
  font-size: 11px;
  font-weight: 650;
}

.resource-dialog__section {
  display: flex;
  flex-direction: column;
  gap: 8px;
}

.resource-dialog__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
}

.resource-dialog__head h4 {
  margin: 0;
  color: var(--text);
  font-size: 12px;
  font-weight: 700;
}

.resource-dialog__head span {
  color: var(--text-3);
  font-size: 10.5px;
}

.resource-dialog__head button {
  display: inline-flex;
  align-items: center;
  gap: 4px;
  height: 24px;
  padding: 0 7px;
  border-radius: 7px;
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 600;
}

.resource-dialog__games {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 6px;
  max-height: 138px;
  overflow-y: auto;
  padding: 1px 8px 1px 1px;
  scrollbar-width: thin;
}

.resource-dialog__game {
  display: flex;
  align-items: center;
  gap: 7px;
  min-width: 0;
  min-height: 46px;
  padding: 6px 8px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  color: var(--text);
  text-align: left;
}

.resource-dialog__game:hover:not(:disabled) {
  border-color: var(--border-strong);
}

.resource-dialog__game.is-selected {
  border-color: color-mix(in srgb, var(--accent) 45%, var(--border));
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.resource-dialog__game-copy {
  display: flex;
  flex-direction: column;
  gap: 1px;
  flex: 1;
  min-width: 0;
}

.resource-dialog__game-copy strong {
  overflow: hidden;
  font-size: 11.5px;
  font-weight: 700;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.resource-dialog__game-copy small {
  overflow: hidden;
  color: var(--text-3);
  font-size: 10px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.resource-dialog__empty {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  padding: 12px;
  border: 1px dashed var(--border);
  border-radius: 11px;
  color: var(--text-2);
  font-size: 11.5px;
}

.resource-dialog__empty button {
  height: 28px;
  padding: 0 10px;
  border-radius: 8px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 11px;
  font-weight: 650;
}

.resource-dialog__versions {
  display: flex;
  flex-direction: column;
  gap: 5px;
  max-height: 168px;
  margin: 0;
  padding: 1px 8px 1px 1px;
  overflow-y: auto;
  list-style: none;
  scrollbar-width: thin;
}

.resource-dialog__version {
  display: flex;
  align-items: center;
  gap: 8px;
  width: 100%;
  padding: 7px 9px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  color: var(--text);
  text-align: left;
}

.resource-dialog__version:hover:not(:disabled) {
  border-color: var(--border-strong);
}

.resource-dialog__version.is-selected {
  border-color: color-mix(in srgb, var(--accent) 45%, var(--border));
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.resource-dialog__version-copy {
  display: flex;
  flex-direction: column;
  gap: 1px;
  flex: 1;
  min-width: 0;
}

.resource-dialog__version-copy strong {
  font-size: 11.5px;
  font-weight: 700;
}

.resource-dialog__version-copy small,
.resource-dialog__version-type {
  overflow: hidden;
  color: var(--text-3);
  font-size: 10px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.resource-dialog__version-type {
  flex-shrink: 0;
}

.resource-dialog__state {
  display: flex;
  align-items: center;
  gap: 6px;
  min-height: 42px;
  color: var(--text-3);
  font-size: 11.5px;
}

.resource-dialog__state.is-error,
.resource-dialog__error {
  color: #c94a38;
}

.resource-shader-setup {
  padding: 10px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface-inset);
}

.resource-shader-loader {
  display: flex;
  flex-direction: column;
  gap: 7px;
}

.resource-shader-loader p {
  margin: 0;
  color: var(--text-2);
  font-size: 11px;
  line-height: 1.55;
}

.resource-shader-loader__options {
  display: flex;
  gap: 5px;
}

.resource-shader-loader__options button {
  height: 26px;
  padding: 0 11px;
  border: 1px solid var(--border);
  border-radius: 999px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 11px;
  font-weight: 630;
  transition:
    border-color 120ms ease,
    background 120ms ease,
    color 120ms ease,
    transform 120ms var(--ease-out);
}

.resource-shader-loader__options button:hover:not(:disabled) {
  border-color: var(--border-strong);
  color: var(--text);
}

.resource-shader-loader__options button.is-selected {
  border-color: color-mix(in srgb, var(--accent) 45%, var(--border));
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.resource-shader-loader__options button:active:not(:disabled) {
  transform: scale(0.95);
}

.resource-dialog__installed-tag {
  flex-shrink: 0;
  padding: 2px 6px;
  border-radius: 999px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 9.5px;
  font-weight: 700;
  line-height: 1.25;
}

.resource-shader-prereq-list {
  display: flex;
  flex-direction: column;
  gap: 6px;
  margin-top: 8px;
}

.resource-shader-prereq-row {
  display: flex;
  align-items: center;
  gap: 10px;
  min-height: 34px;
}

.resource-shader-prereq-name {
  flex: 0 0 88px;
  color: var(--text);
  font-size: 11.5px;
  font-weight: 680;
}

.resource-shader-prereq-installed {
  display: inline-flex;
  align-items: center;
  gap: 4px;
  color: var(--accent-strong);
  font-size: 11px;
  font-weight: 650;
}

.resource-shader-prereq-state {
  color: var(--text-3);
  font-size: 11px;
}

.resource-shader-prereq-state.is-error {
  color: #c94a38;
}

.resource-shader-prereq-select {
  flex: 1;
  min-width: 0;
}

.resource-shader-plan {
  display: block;
  margin-top: 8px;
}

.resource-shader-plan.is-warning {
  color: #b8731a;
}

.resource-shader-prereqs {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
}

.resource-shader-prereqs > span {
  color: var(--text-2);
  font-size: 11px;
  font-weight: 600;
}

.resource-shader-prereqs__list {
  display: flex;
  flex-wrap: wrap;
  gap: 5px;
}

.resource-shader-prereq {
  display: inline-flex;
  align-items: center;
  gap: 3px;
  height: 22px;
  padding: 0 8px;
  border-radius: 999px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 10.5px;
  font-weight: 650;
}

.resource-shader-plan {
  color: var(--text-3);
  font-size: 10.5px;
  line-height: 1.5;
}

.resource-dialog__stage {
  display: flex;
  align-items: center;
  flex-wrap: wrap;
  gap: 8px;
  margin: 0;
  color: var(--text-2);
  font-size: 12px;
  font-weight: 600;
}

.resource-dialog__progress {
  height: 6px;
  overflow: hidden;
  border-radius: 999px;
  background: var(--surface-3);
}

.resource-dialog__progress > span {
  display: block;
  height: 100%;
  border-radius: inherit;
  background: var(--accent);
  transition: width 160ms linear;
}

.resource-install-button.is-installed,
.resource-install-button:disabled {
  border-color: var(--border);
  background: var(--surface-2);
  color: var(--text-3);
  cursor: default;
  transform: none;
}

.resource-shader-prereq.is-installed {
  color: var(--accent-strong);
}

.resource-dialog__error {
  display: flex;
  align-items: center;
  gap: 6px;
  margin: 0;
  font-size: 11.5px;
  font-weight: 600;
}

.resource-dialog__cancel,
.uninstall-dialog__text {
  color: var(--text-2);
  font-size: 13px;
  line-height: 1.65;
}

.uninstall-dialog__confirm {
  height: 34px;
  padding: 0 16px;
  border: 1px solid var(--danger);
  border-radius: 9px;
  background: var(--danger);
  color: #fff;
  font-family: inherit;
  font-size: 12px;
  font-weight: 680;
  cursor: pointer;
}

.uninstall-dialog__confirm:disabled {
  opacity: 0.55;
  cursor: default;
}

.resource-dialog__confirm {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  height: 34px;
  padding: 0 16px;
  border-radius: 10px;
  font-size: 12.5px;
  font-weight: 650;
}

.resource-dialog__cancel {
  color: var(--text-2);
}

.resource-dialog__confirm {
  background: var(--accent);
  color: #fff;
}

.resource-dialog__confirm:disabled {
  opacity: 0.45;
}


.catalog-row--skeleton {
  pointer-events: none;
}

.catalog-skeleton__icon {
  width: 30px;
  height: 30px;
  border-radius: 8px;
}

.catalog-skeleton__id {
  width: 58%;
  height: 13px;
}

.catalog-skeleton__type {
  width: 32px;
  height: 10px;
}

.catalog-skeleton__date {
  width: 64px;
  height: 10px;
}

.catalog-skeleton__state {
  width: 34px;
  height: 10px;
}

.catalog-skeleton__action {
  justify-self: end;
  width: 64px;
  height: 28px;
  border-radius: 8px;
}

.resource-card--skeleton {
  cursor: default;
  pointer-events: none;
}

.resource-skeleton__body {
  display: flex;
  flex-direction: column;
  gap: 8px;
  min-width: 0;
  padding: 15px 14px 13px 16px;
}

.resource-skeleton__title {
  width: 66%;
  height: 17px;
  margin-bottom: 2px;
}

.resource-skeleton__author {
  width: 34%;
  height: 10px;
}

.resource-skeleton__line {
  width: 96%;
  height: 10px;
}

.resource-skeleton__line.is-short {
  width: 62%;
}

.resource-skeleton__tags {
  display: flex;
  gap: 6px;
  margin-top: 3px;
}

.resource-skeleton__tags span {
  width: 42px;
  height: 17px;
  border-radius: 999px;
}

.resource-skeleton__foot {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  margin-top: auto;
  padding-top: 2px;
}

.resource-skeleton__stats {
  width: 86px;
  height: 14px;
}

.resource-skeleton__button {
  width: 62px;
  height: 28px;
  border-radius: 8px;
}

.resource-skeleton__cover {
  background: color-mix(in srgb, var(--text-3) 15%, var(--surface-2));
  animation: acl-skeleton-pulse 1.35s ease-in-out infinite;
}

.library-row--skeleton {
  pointer-events: none;
}

.library-skeleton__icon {
  flex: 0 0 auto;
  width: 38px;
  height: 38px;
  border-radius: 10px;
}

.library-skeleton__title {
  width: 46%;
  height: 12px;
  margin-bottom: 4px;
}

.library-skeleton__line {
  width: 68%;
  height: 10px;
}

.bedrock-row--skeleton {
  pointer-events: none;
}

.bedrock-skeleton__icon {
  flex: 0 0 auto;
  width: 42px;
  height: 42px;
  border-radius: 10px;
}

.bedrock-skeleton__title {
  width: 56%;
  height: 11px;
}

.bedrock-skeleton__line {
  width: 72%;
  height: 9px;
}

.bedrock-skeleton__action {
  flex: 0 0 auto;
  width: 46px;
  height: 25px;
  border-radius: 7px;
}

@media (max-width: 920px) {
  .resource-grid {
    grid-template-columns: 1fr;
  }
}

@media (max-width: 700px) {
  .resource-grid,
  .resource-dialog__games {
    grid-template-columns: 1fr;
  }

  .resource-toolbar,
  .library-toolbar {
    align-items: flex-start;
    flex-direction: column;
  }

  .library-toolbar__lead,
  .library-version,
  .library-version__trigger {
    width: 100%;
    max-width: none;
  }

  .library-version__menu {
    width: min(100%, 320px);
  }

  .resource-toolbar__side {
    width: 100%;
    justify-content: space-between;
  }

  .resource-search {
    max-width: none;
    width: 100%;
  }

  .resource-card {
    grid-template-columns: minmax(0, 1fr) 132px;
  }
}

.catalog-pagination {
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 10px;
  padding: 10px 0 2px;
  color: var(--text-3);
  font-size: 11px;
  font-weight: 600;
}

.catalog-pagination button {
  height: 28px;
  padding: 0 12px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 11px;
  font-weight: 600;
  transition:
    transform 130ms var(--ease-out),
    background 140ms ease,
    border-color 140ms ease,
    color 140ms ease;
}

.catalog-pagination button:hover:not(:disabled) {
  background: var(--surface-2);
  color: var(--text);
}

.catalog-pagination button:disabled {
  opacity: 0.45;
}

.bedrock-catalog__count {
  color: var(--text-3);
  font-size: 11px;
  font-weight: 600;
}

@media (max-height: 600px) {
  .release-ledger {
    padding: 11px 12px;
  }

  .release-ledger__number {
    margin-top: 2px;
    font-size: 28px;
  }

  .release-ledger__stats {
    margin-top: 6px;
  }

  .release-ledger__stats > div {
    padding: 3px 0;
  }

  .download-source {
    margin-top: 6px;
    padding-top: 6px;
  }

  .download-source__options {
    margin-top: 4px;
  }

  .release-ledger__foot {
    gap: 5px;
    margin-top: 6px;
    padding-top: 5px;
  }

  .release-ledger__primary {
    min-height: 30px;
  }

  .refresh-button {
    height: 26px;
  }
}

.bedrock-addon__toolbar {
  display: flex;
  align-items: center;
  gap: 8px;
  flex-wrap: wrap;
}

.bedrock-addon__search {
  display: flex;
  align-items: center;
  gap: 6px;
  flex: 1;
  min-width: 180px;
  height: 34px;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text-3);
}

.bedrock-addon__search input {
  flex: 1;
  min-width: 0;
  border: 0;
  outline: 0;
  background: transparent;
  color: var(--text);
  font-size: 12.5px;
}

.bedrock-addon__kinds {
  display: flex;
  gap: 4px;
  padding: 3px;
  border-radius: 9px;
  background: var(--surface-2);
}

.bedrock-addon__kinds button {
  padding: 5px 10px;
  border-radius: 6px;
  color: var(--text-3);
  font-size: 12px;
  font-weight: 600;
}

.bedrock-addon__kinds button.is-active {
  background: var(--surface);
  color: var(--text);
  box-shadow: 0 2px 6px -4px var(--shadow);
}

.bedrock-addon__refresh {
  display: grid;
  place-items: center;
  width: 34px;
  height: 34px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text-2);
}

.bedrock-addon__refresh:hover {
  background: var(--surface-2);
}

.bedrock-sites {
  margin-top: 8px;
  padding-top: 18px;
  border-top: 1px solid var(--border);
}

.bedrock-sites__head h3 {
  margin: 0;
  font-size: 14px;
  font-weight: 720;
}

.bedrock-sites__head p {
  margin: 4px 0 12px;
  color: var(--text-3);
  font-size: 12px;
}

.bedrock-site-grid {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(220px, 1fr));
  gap: 8px;
}

.bedrock-site {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  padding: 11px 12px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  text-align: left;
  color: var(--text-2);
}

.bedrock-site:hover {
  border-color: var(--border-strong);
  background: var(--surface-2);
}

.bedrock-site__copy {
  display: flex;
  flex-direction: column;
  gap: 2px;
  min-width: 0;
}

.bedrock-site__copy strong {
  font-size: 12.5px;
  color: var(--text);
}

.bedrock-site__copy small {
  font-size: 11px;
  color: var(--text-3);
}

.bedrock-compat-bar {
  display: flex;
  align-items: center;
  flex-wrap: wrap;
  gap: 8px 10px;
  flex: 0 0 auto;
  margin-bottom: 10px;
  padding: 7px 12px;
  border: 1px solid var(--border);
  border-radius: 11px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 11.5px;
}

.bedrock-compat-bar.is-warn {
  border-color: color-mix(in srgb, var(--warning, #c88a1a) 35%, var(--border));
}

.bedrock-compat-bar__badge {
  padding: 2px 8px;
  border-radius: 999px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 10.5px;
  font-weight: 700;
}

.bedrock-compat-bar.is-warn .bedrock-compat-bar__badge {
  background: color-mix(in srgb, #c88a1a 14%, transparent);
  color: #a06a08;
}

.bedrock-compat-bar strong {
  color: var(--text);
  font-size: 12px;
  font-weight: 700;
}

.bedrock-compat-bar__meta {
  flex: 0 0 auto;
}

.bedrock-compat-bar__path {
  flex: 1 1 180px;
  min-width: 0;
  overflow: hidden;
  color: var(--text-3);
  text-overflow: ellipsis;
  white-space: nowrap;
}

.bedrock-compat-bar__actions {
  display: flex;
  align-items: center;
  gap: 6px;
  flex: 0 0 auto;
  margin-left: auto;
}

.bedrock-compat-bar__actions button {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  height: 28px;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 11px;
  font-weight: 650;
}

.bedrock-compat-bar__actions button:hover:not(:disabled) {
  background: var(--surface-2);
  color: var(--text);
}

.bedrock-compat-bar__actions button:disabled {
  opacity: 0.5;
}

.bedrock-compat-notice {
  margin-bottom: 8px;
  flex: 0 0 auto;
}

.bedrock-market {
  display: flex;
  flex-direction: column;
  flex: 1;
  min-height: 0;
}

.bedrock-market__toolbar {
  flex-wrap: wrap;
}

.bedrock-market__notice {
  margin-bottom: 8px;
  flex: 0 0 auto;
}

.bedrock-market__retry {
  margin-left: auto;
  padding: 2px 9px;
  border-radius: 7px;
  background: var(--surface-2);
  color: var(--text);
  font-size: 11px;
  font-weight: 650;
}

.resource-state .bedrock-market__retry {
  margin-top: 4px;
  margin-left: 0;
}

.bedrock-detail-empty .resource-state__spinner {
  width: 14px;
  height: 14px;
  flex: 0 0 auto;
}


.resource-pager {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 2px;
  flex: 0 0 auto;
  padding: 7px 0 2px;
  color: var(--text-3);
  font-size: 11px;
  font-weight: 600;
}

@media (max-width: 680px) {
  .resource-toolbar {
    gap: 8px;
  }
}

.bedrock-library {
  display: flex;
  flex: 1;
  flex-direction: column;
  min-height: 0;
}

.bedrock-library-summary {
  cursor: default;
}

.bedrock-library-summary:hover {
  border-color: var(--border);
  background: var(--surface);
  box-shadow: 0 8px 20px -20px var(--shadow);
}

.bedrock-library-summary:active {
  transform: none;
}

.bedrock-library-summary > .acl-icon {
  flex: 0 0 auto;
  color: var(--text-3);
}

.bedrock-market-locked {
  display: grid;
  flex: 1;
  min-height: 360px;
  place-items: center;
}

.bedrock-market-locked .resource-state {
  gap: 10px;
  padding: 42px 24px;
}

.bedrock-market-locked .resource-state span {
  color: var(--text-3);
  font-size: 12.5px;
}

.bedrock-market-locked .resource-state__action {
  margin-top: 4px;
  padding: 8px 16px;
  border: 0;
  border-radius: 10px;
  background: var(--text);
  color: var(--surface);
  font-size: 12.5px;
  font-weight: 650;
  cursor: pointer;
}

.bedrock-detail-modal {
  position: fixed;
  inset: 0;
  z-index: 1400;
  display: grid;
  padding: 24px;
  place-items: center;
  background: rgba(16, 18, 22, 0.42);
  backdrop-filter: blur(6px);
}

.bedrock-detail-dialog {
  position: relative;
  display: flex;
  flex-direction: column;
  width: min(760px, 100%);
  max-height: min(84vh, 780px);
  overflow: hidden;
  border: 1px solid var(--border);
  border-radius: 22px;
  background: var(--surface);
  box-shadow: 0 28px 80px rgba(10, 14, 20, 0.24);
}

.bedrock-detail-close {
  position: absolute;
  top: 14px;
  right: 14px;
  z-index: 2;
  display: grid;
  width: 32px;
  height: 32px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  color: var(--text-2);
  place-items: center;
  cursor: pointer;
}

.bedrock-detail-hero {
  display: grid;
  grid-template-columns: 230px minmax(0, 1fr);
  gap: 18px;
  padding: 20px 20px 16px;
  border-bottom: 1px solid var(--border);
}

.bedrock-detail-cover {
  position: relative;
  display: grid;
  aspect-ratio: 16 / 10;
  overflow: hidden;
  border: 1px solid var(--border);
  border-radius: 14px;
  background: linear-gradient(135deg, #eef0f3, #e2e5ea);
  place-items: center;
}

.bedrock-detail-cover img {
  position: absolute;
  inset: 0;
  width: 100%;
  height: 100%;
  object-fit: cover;
}

.bedrock-detail-heading {
  display: flex;
  flex-direction: column;
  gap: 8px;
  min-width: 0;
  padding-right: 28px;
}

.bedrock-detail-chip {
  align-self: flex-start;
  padding: 3px 8px;
  border-radius: 7px;
  background: var(--surface-2);
  color: var(--text-2);
  font-size: 11px;
  font-weight: 650;
}

.bedrock-detail-heading h2 {
  margin: 0;
  color: var(--text);
  font-size: 21px;
  font-weight: 720;
  line-height: 1.3;
}

.bedrock-detail-heading p {
  margin: 0;
  color: var(--text-3);
  font-size: 12.5px;
}

.bedrock-detail-body {
  display: flex;
  flex: 1;
  flex-direction: column;
  gap: 16px;
  overflow-y: auto;
  padding: 18px 20px;
}

.bedrock-detail-section {
  display: flex;
  flex-direction: column;
  gap: 8px;
}

.bedrock-detail-section h3 {
  margin: 0;
  color: var(--text);
  font-size: 13px;
  font-weight: 700;
}

.bedrock-detail-section p {
  margin: 0;
  color: var(--text-2);
  font-size: 13px;
  line-height: 1.75;
  white-space: pre-wrap;
}

.bedrock-detail-versions {
  display: flex;
  flex-wrap: wrap;
  gap: 6px;
}

.bedrock-detail-versions span {
  padding: 4px 8px;
  border-radius: 7px;
  background: var(--surface-2);
  color: var(--text-2);
  font-size: 11.5px;
}

.bedrock-detail-downloads {
  display: grid;
  gap: 7px;
}

.bedrock-detail-download {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  width: 100%;
  padding: 10px 12px;
  border: 1px solid var(--border);
  border-radius: 11px;
  background: var(--surface);
  color: var(--text);
  text-align: left;
  cursor: pointer;
}

.bedrock-detail-download.is-selected {
  border-color: var(--text);
  background: var(--surface-2);
}

.bedrock-detail-download__copy {
  display: flex;
  flex-direction: column;
  gap: 2px;
  min-width: 0;
}

.bedrock-detail-download__copy strong {
  overflow: hidden;
  font-size: 12.5px;
  font-weight: 650;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.bedrock-detail-download__copy small {
  color: var(--text-3);
  font-size: 11px;
}

.bedrock-detail-empty {
  display: flex;
  align-items: center;
  gap: 8px;
  color: var(--text-3);
  font-size: 12.5px;
}

.bedrock-detail-footer {
  display: flex;
  justify-content: flex-end;
  gap: 9px;
  padding: 14px 20px;
  border-top: 1px solid var(--border);
}

.bedrock-detail-footer button {
  padding: 9px 16px;
  border-radius: 11px;
  font-size: 12.5px;
  font-weight: 650;
  cursor: pointer;
}

.bedrock-detail-cancel {
  border: 1px solid var(--border);
  background: var(--surface);
  color: var(--text-2);
}

.bedrock-detail-install {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  border: 0;
  background: var(--text);
  color: var(--surface);
}

.bedrock-detail-install:disabled {
  opacity: 0.55;
  cursor: default;
}

@media (max-width: 680px) {
  .bedrock-detail-hero {
    grid-template-columns: 1fr;
  }
}

.library-toolbar__actions {
  display: flex;
  align-items: center;
  gap: 8px;
}

.import-resource-button {
  border-color: color-mix(in srgb, var(--accent) 24%, var(--border));
  color: var(--accent-strong);
  background: var(--accent-soft);
}

.import-resource-button:disabled {
  opacity: 0.5;
}
</style>