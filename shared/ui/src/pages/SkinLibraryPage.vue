<script lang="ts">
import type { RemoteSkinSummary as LibrarySkinSummary } from '../composables/useAclClient'
import { isDocumentVisible, onDocumentVisibility } from '../utils/visibility'

interface LibrarySnapshot {
  skins: LibrarySkinSummary[]
  total: number
  page: number
  pages: number
}

const librarySnapshots = new Map<string, LibrarySnapshot>()
const LIBRARY_SNAPSHOT_LIMIT = 12

function rememberLibrarySnapshot(key: string, snapshot: LibrarySnapshot): void {
  if (librarySnapshots.has(key)) {
    librarySnapshots.delete(key)
  }
  librarySnapshots.set(key, snapshot)
  while (librarySnapshots.size > LIBRARY_SNAPSHOT_LIMIT) {
    const oldest = librarySnapshots.keys().next().value
    if (oldest === undefined) {
      break
    }
    librarySnapshots.delete(oldest)
  }
}
</script>

<script setup lang="ts">
import { computed, nextTick, onBeforeUnmount, onMounted, ref, watch } from 'vue'
import AclIcon from '../components/AclIcon.vue'
import PageLoading from '../components/PageLoading.vue'
import SkinFace from '../components/SkinFace.vue'
import SkinPreview3D from '../components/SkinPreview3D.vue'
import AclSelect from '../components/AclSelect.vue'
import PagerBar from '../components/PagerBar.vue'
import MicrosoftDeviceDialog from '../components/MicrosoftDeviceDialog.vue'
import { useMicrosoftDeviceLogin } from '../composables/useMicrosoftDeviceLogin'
import {
  SKIN_LIBRARY_MAX_CAPE_PAGES,
  SKIN_LIBRARY_MAX_CAPES,
  SKIN_LIBRARY_MAX_SKIN_PAGES,
  SKIN_LIBRARY_MAX_SKINS,
  SKIN_LIBRARY_PAGE_SIZE,
  useAclClient,
  type MicrosoftCape,
  type OfflineCape,
  type RemoteSkinSummary,
  type SkinImportMetadata,
  type SkinInfo,
  type SkinLibrarySort,
} from '../composables/useAclClient'
import {
  isSupportedSkinSize,
  loadSkinImage,
  normalizeCapeFile,
  normalizeCapeDataUrl,
  normalizeSkinImage,
  readFileAsDataUrl,
} from '../utils/skin'
import { playStaggerReveal } from '../utils/reveal'
import {
  rememberSkinTexture,
  rememberSkinThumb,
  skinTextureCache,
  skinThumbCache,
} from '../utils/remoteSkinCache'

type BrowserTab = 'library' | 'official' | 'mine' | 'capes'
type LibraryMode = 'recommend' | 'all'
type LibraryFilter = 'all' | 'wide' | 'slim'
type CapeSort = SkinLibrarySort
type MineScope = 'microsoft' | 'offline'
type MineEdition = 'java' | 'bedrock'
type CapeScope = 'official' | 'offline' | 'littleskin'
type DialogMode = 'import' | 'edit' | null
interface CapeChoice {
  id: string
  name: string
  url: string
}

type RemoteSkin = RemoteSkinSummary

const RECOMMEND_LIMIT = 100
const RECOMMEND_REFRESH_MS = 60_000
const RECOMMEND_PAGES = 5
const librarySortOptions: Array<{ value: SkinLibrarySort; label: string }> = [
  { value: 'random', label: '随机' },
  { value: 'likes', label: '下载量：高到低' },
  { value: 'likes_asc', label: '下载量：低到高' },
  { value: 'time', label: '时间：新到旧' },
  { value: 'time_asc', label: '时间：旧到新' },
]
const capeSortOptions = librarySortOptions
const OFFICIAL_SKIN_HISTORY_KEY = 'acl.microsoftOfficialSkins.v1'
const OFFICIAL_SKIN_HISTORY_ACCOUNT_KEY = 'acl.microsoftOfficialSkins.v1.account'

const client = useAclClient()
const isOnline = client.isOnline
const selectedId = computed(() => client.config.value.skinId)
const current = client.currentSkin
const skinList = client.skins
function normalizeMojangCapeUrl(url: string): string {
  if (!url) {
    return ''
  }
  return url.replace(/^http:\/\/textures\.minecraft\.net\//i, 'https://textures.minecraft.net/')
}
const microsoftLinked = computed(() => client.accounts.value.microsoft.linked)
const accountIsOfficial = computed(() => client.accountGroup.value === 'official')
const isMicrosoftActive = computed(() => accountIsOfficial.value && microsoftLinked.value)
const microsoftProfile = client.microsoftProfile
const microsoftSkin = computed(() => microsoftProfile.value.skin)
const microsoftCapes = computed(() =>
  microsoftProfile.value.capes.map((cape) => ({ ...cape, url: normalizeMojangCapeUrl(cape.url) })),
)
const microsoftCapeSources = ref<Record<string, string>>({})
const microsoftCapeFailed = ref<Record<string, boolean>>({})
const microsoftCapePending = new Set<string>()
const microsoftCapeQueue: string[] = []
let microsoftCapeActive = 0

function pumpMicrosoftCapeQueue(): void {
  while (microsoftCapeActive < 4 && microsoftCapeQueue.length > 0) {
    const url = microsoftCapeQueue.shift() as string
    microsoftCapeActive += 1
    void client
      .loadRemoteImage(url)
      .then((dataUrl) => {
        if (!dataUrl.startsWith('data:image/')) {
          throw new Error('invalid image')
        }
        microsoftCapeSources.value = { ...microsoftCapeSources.value, [url]: dataUrl }
      })
      .catch(() => {
        microsoftCapeFailed.value = { ...microsoftCapeFailed.value, [url]: true }
      })
      .finally(() => {
        microsoftCapePending.delete(url)
        microsoftCapeActive -= 1
        pumpMicrosoftCapeQueue()
      })
  }
}

function ensureMicrosoftCape(cape: MicrosoftCape): void {
  const url = normalizeMojangCapeUrl(cape.url)
  if (!url || microsoftCapeSources.value[url] || microsoftCapeFailed.value[url] || microsoftCapePending.has(url)) {
    return
  }
  microsoftCapePending.add(url)
  microsoftCapeQueue.push(url)
  pumpMicrosoftCapeQueue()
}

function microsoftCapeSrc(cape: MicrosoftCape): string {
  const url = normalizeMojangCapeUrl(cape.url)
  return url ? microsoftCapeSources.value[url] ?? '' : ''
}

function microsoftCapeFailedFor(cape: MicrosoftCape): boolean {
  const url = normalizeMojangCapeUrl(cape.url)
  return Boolean(url && microsoftCapeFailed.value[url])
}

watch(
  microsoftCapes,
  (capes) => {
    for (const cape of capes) {
      ensureMicrosoftCape(cape)
    }
  },
  { immediate: true },
)
const offlineCapes = client.offlineCapes
const officialSkins = computed(() => skinList.value.filter((skin) => (skin.source ?? 'official') === 'official'))
const mineSkins = computed(() => skinList.value.filter((skin) => (skin.source ?? 'official') !== 'official'))
const selectedSkin = computed(() => skinList.value.find((skin) => skin.id === selectedId.value) ?? current.value)
const libraryOffline = computed(() => !isOnline.value || libraryError.value === '当前无网络')
const showLibraryLoading = computed(() => activeTab.value === 'library' && libraryLoading.value && libraryItems.value.length === 0 && isOnline.value && !libraryError.value)
const savedOfficialSkins = computed(() => {
  if (!microsoftLinked.value) {
    return []
  }
  const currentSkin = microsoftSkin.value
  const currentKey = currentSkin ? officialSkinKey(currentSkin) : ''
  const seen = new Set<string>()
  return officialSkinHistory.value.filter((skin) => {
    const key = officialSkinKey(skin)
    if (officialHistoryIsCurrent(skin) || key === currentKey || seen.has(key)) {
      return false
    }
    seen.add(key)
    return true
  })
})
const microsoftSkinDisplay = computed<SkinInfo | null>(() => {
  if (!microsoftLinked.value) {
    return null
  }
  const active = microsoftSkin.value
  if (!active) {
    return active
  }
  const activeKey = officialSkinKey(active)
  const known = officialSkinHistory.value.find((item) => officialSkinKey(item) === activeKey)
  return known?.name ? { ...active, name: known.name } : active
})
const microsoftSkinCount = computed(() => (microsoftSkinDisplay.value ? 1 : 0) + savedOfficialSkins.value.length)

const activeTab = ref<BrowserTab>('library')
const libraryMode = ref<LibraryMode>('recommend')
const mineScope = ref<MineScope>('microsoft')
const mineEdition = ref<MineEdition>('java')
const bedrockSkinPacks = computed(() => (client.bedrockAddons.value.packs ?? []).filter((pack) => pack.kind === 'skin'))
const bedrockSkinLoading = client.bedrockAddonsLoading
const bedrockSkinError = client.bedrockAddonsError
async function refreshBedrockSkins(): Promise<void> {
  await client.loadBedrockAddons().catch(() => undefined)
}
function setMineEdition(edition: MineEdition): void {
  mineEdition.value = edition
  if (edition === 'bedrock') {
    void refreshBedrockSkins()
  }
}
watch([activeTab, mineScope, mineEdition], ([tab, scope, edition]) => {
  if (tab === 'mine' && scope === 'microsoft' && edition === 'bedrock') {
    void refreshBedrockSkins()
  }
})
const officialSkinHistory = ref<SkinInfo[]>([])
const capeScope = ref<CapeScope>('official')
const officialCapeEdition = ref<'java' | 'bedrock'>('java')
const previewCape = ref<CapeChoice | null>(null)
const capeApplying = ref(false)
const littleCapes = ref<RemoteSkinSummary[]>([])
const littleCapesLoading = ref(false)
const littleCapesError = ref('')
const littleCapesLoaded = ref(false)
const littleCapeMap = ref<Record<string, string>>({})
const activeLittleCapeTid = computed(() => {
  const currentCapeId = client.config.value.capeId || ''
  if (!currentCapeId) {
    return ''
  }
  const map = littleCapeMap.value
  return Object.keys(map).find((tid) => map[tid] === currentCapeId) || ''
})
const capeDialogOpen = ref(false)
const capeFormName = ref('')
const capeFormDataUrl = ref('')
const capeFormFileName = ref('')
const capeFormError = ref('')
const capeFormBusy = ref(false)
let capeFileInputKey = 0
const resultsRef = ref<HTMLDivElement | null>(null)
const preview3d = ref<InstanceType<typeof SkinPreview3D> | null>(null)

const libraryItems = ref<RemoteSkin[]>([])
const libraryFilter = ref<LibraryFilter>('all')
const libraryFilters: Array<{ id: LibraryFilter; label: string }> = [
  { id: 'all', label: '全部' },
  { id: 'wide', label: '宽臂' },
  { id: 'slim', label: '细臂' },
]
const filteredLibraryItems = computed(() => {
  if (libraryFilter.value === 'wide') {
    return libraryItems.value.filter((item) => item.model !== 'slim')
  }
  if (libraryFilter.value === 'slim') {
    return libraryItems.value.filter((item) => item.model === 'slim')
  }
  return libraryItems.value
})
const libraryCountText = computed(() => {
  if (libraryOffline.value || libraryError.value) {
    return ''
  }
  if (libraryLoading.value && libraryItems.value.length === 0) {
    return ''
  }
  const loaded = filteredLibraryItems.value.length
  if (libraryMode.value === 'recommend') {
    return `已显示 ${loaded} 款皮肤`
  }
  const pageText = `第 ${libraryPage.value} / ${libraryPages.value} 页`
  if (libraryFilter.value !== 'all') {
    return `${pageText} · 本页 ${loaded} 款`
  }
  if (searchQuery.value) {
    return `${pageText} · 已加载 ${loaded} 款皮肤`
  }
  const total = libraryTotal.value > 0 ? Math.min(libraryTotal.value, SKIN_LIBRARY_MAX_SKINS) : loaded
  return `${pageText} · 已收录 ${formatNumber(total)} 款皮肤`
})
const capeCountText = computed(() => {
  if (capeScope.value === 'official') {
    if (officialCapeEdition.value === 'bedrock') {
      return microsoftLinked.value ? '正版基岩披风' : '未登录微软账号'
    }
    return `微软披风 ${microsoftCapes.value.length} 款`
  }
  if (capeScope.value === 'offline') {
    return `离线披风 ${offlineCapes.value.length} 款`
  }
  if (littleCapesLoading.value && littleCapes.value.length === 0) {
    return '正在加载 LittleSkin 披风'
  }
  if (littleCapesMode.value === 'recommend') {
    return `已显示 ${littleCapes.value.length} 款披风`
  }
  const pageText = `第 ${littleCapesPage.value} / ${littleCapesPages.value} 页`
  if (littleCapesQuery.value) {
    return `${pageText} · 已加载 ${littleCapes.value.length} 款披风`
  }
  const total = littleCapesTotal.value > 0 ? Math.min(littleCapesTotal.value, SKIN_LIBRARY_MAX_CAPES) : littleCapes.value.length
  return `${pageText} · 已收录 ${formatNumber(total)} 款披风`
})
const littleCapesQueryInput = ref('')
const littleCapesQuery = ref('')
const littleCapesMode = ref<LibraryMode>('recommend')
const littleCapesSort = ref<CapeSort>('likes')
const littleCapeSeed = ref(Math.floor(Math.random() * 900000) + 1000)
const littleCapesPage = ref(1)
const littleCapesPages = ref(1)
const littleCapesTotal = ref(0)
const librarySort = ref<SkinLibrarySort>('likes')
const librarySeed = ref(Math.floor(Math.random() * 900000) + 1000)
let littleCapeSearchTimer: number | undefined
let littleCapeRequestSeq = 0
const libraryTotal = ref(0)
const libraryPage = ref(1)
const libraryPages = ref(1)
const libraryLoading = ref(false)
let libraryScrollRaf = 0
const libraryError = ref('')
const recommendUpdatedAt = ref('')
const searchInput = ref('')
const searchQuery = ref('')
let searchTimer: number | undefined
let recommendTimer: number | undefined
let documentVisible = isDocumentVisible()
let removeVisibilityListener: (() => void) | null = null
let requestSeq = 0

const previewOverride = ref<SkinInfo | null>(null)
const selectedRemoteId = ref('')
const previewLoadingId = ref('')
const previewError = ref('')
const usingPreview = ref(false)
let previewSeq = 0
const thumbFailed = ref<Record<string, boolean>>({})
const thumbSources = ref<Record<string, string>>({})
interface ThumbTask {
  item: RemoteSkin
  generation: number
}
let thumbGeneration = 0
let thumbActive = 0
const thumbQueue: ThumbTask[] = []
const thumbPending = new Set<string>()

function resetThumbQueue(): void {
  thumbGeneration += 1
  thumbQueue.length = 0
  thumbPending.clear()
}

function queueLibraryThumbs(items: RemoteSkin[]): void {
  const next = { ...thumbSources.value }
  let changed = false
  for (const item of items) {
    const url = item.render_url
    if (!url || next[item.id] || thumbFailed.value[item.id] || thumbPending.has(item.id)) {
      continue
    }
    const cached = skinThumbCache.get(url)
    if (cached) {
      next[item.id] = cached
      changed = true
      continue
    }
    thumbPending.add(item.id)
    thumbQueue.push({ item, generation: thumbGeneration })
  }
  if (changed) {
    thumbSources.value = next
  }
  void pumpThumbQueue()
}

async function pumpThumbQueue(): Promise<void> {
  while (thumbActive < 4 && thumbQueue.length > 0) {
    const task = thumbQueue.shift()
    if (!task) {
      return
    }
    const { item, generation } = task
    const url = item.render_url
    if (!url) {
      thumbPending.delete(item.id)
      continue
    }
    thumbActive += 1
    void (async () => {
      try {
        const dataUrl = await client.loadRemoteSkinImage(url)
        rememberSkinThumb(url, dataUrl)
        if (generation === thumbGeneration) {
          thumbSources.value = { ...thumbSources.value, [item.id]: dataUrl }
        }
      } catch {
        if (generation === thumbGeneration) {
          markThumbFailed(item.id)
        }
      } finally {
        thumbActive -= 1
        if (generation === thumbGeneration) {
          thumbPending.delete(item.id)
        }
        void pumpThumbQueue()
      }
    })()
  }
}

const statusMessage = ref('')
const statusError = ref(false)
let statusTimer: number | undefined
const pendingDeleteId = ref('')
const deletingId = ref('')

const dialogMode = ref<DialogMode>(null)
const dialogEditId = ref('')
const dialogEditSkin = ref<SkinInfo | null>(null)
const formName = ref('')
const formModel = ref<'wide' | 'slim'>('wide')
const formDataUrl = ref('')
const formFileName = ref('')
const formResolution = ref('')
const formError = ref('')
const formBusy = ref(false)
const lookupUsername = ref('')
const lookupBusy = ref(false)
const lookupError = ref('')
const officialLookupName = ref('')
const officialLookupBusy = ref(false)
const officialLookupSaving = ref(false)
const officialLookupError = ref('')
const officialLookupResult = ref<{ name: string; model: 'wide' | 'slim'; dataUrl: string; sourceUrl: string } | null>(null)

const displayPreview = computed<SkinInfo>(() => {
  if (previewOverride.value) {
    return previewOverride.value
  }
  const active = current.value
  if (isMicrosoftActive.value && active.source === 'microsoft' && microsoftSkinDisplay.value && active.texture === microsoftSkinDisplay.value.texture) {
    return microsoftSkinDisplay.value
  }
  return active
})
const previewIsOverride = computed(() => previewOverride.value !== null)
const previewSourceLabel = computed(() => {
  const skin = displayPreview.value
  const source = skin.source ?? 'official'
  if (source === 'official') {
    return 'Mojang'
  }
  if (source === 'microsoft') {
    return '微软账号'
  }
  return skin.sourceLabel || (source === 'library' ? '皮肤站' : '本地')
})
const previewSourceUrl = computed(() => {
  if (!previewIsOverride.value) {
    return ''
  }
  return previewOverride.value?.sourceUrl ?? ''
})
const previewIsCurrent = computed(() => {
  const preview = previewOverride.value
  if (isMicrosoftActive.value) {
    const active = microsoftSkin.value
    if (!active?.texture) {
      return false
    }
    if (!preview) {
      return true
    }
    return preview.texture === active.texture && preview.model === active.model
  }
  if (!preview) {
    return true
  }
  if (preview.remoteId) {
    const installed = installedForRemoteId(preview.remoteId)
    return Boolean(installed && installed.id === selectedId.value)
  }
  return preview.id === selectedId.value
})
const useButtonLabel = computed(() => {
  if (previewLoadingId.value) {
    return '读取中'
  }
  if (usingPreview.value) {
    return isMicrosoftActive.value ? '同步中' : '应用中'
  }
  if (previewIsCurrent.value) {
    return '使用中'
  }
  return '使用'
})
const useButtonDisabled = computed(
  () => previewLoadingId.value !== '' || usingPreview.value || previewIsCurrent.value || !displayPreview.value.texture,
)
const capeIsCurrent = computed(() => {
  const targetId = previewCape.value?.id ?? ''
  const currentCapeId = client.config.value.capeId || ''
  if (capeScope.value === 'official') {
    if (officialCapeEdition.value === 'bedrock') {
      return false
    }
    if (isMicrosoftActive.value) {
      return targetId === (microsoftProfile.value.activeCapeId || '')
    }
    const copied = readMicrosoftCapeCopies()[targetId] || ''
    return Boolean(targetId && copied && currentCapeId === copied)
  }
  if (capeScope.value === 'littleskin') {
    const tid = targetId.startsWith('littleskin:') ? targetId.slice('littleskin:'.length) : ''
    if (!tid) {
      return !currentCapeId
    }
    return Boolean(currentCapeId) && activeLittleCapeTid.value === tid
  }
  return targetId === currentCapeId
})
watch(activeTab, async (tab) => {
  if (tab === 'capes') {
    await nextTick()
    preview3d.value?.setView('back')
  }
})
const stageSkin = computed<SkinInfo>(() => (activeTab.value === 'capes' ? current.value : displayPreview.value))
const stageCape = computed<CapeChoice | null>(() => {
  if (activeTab.value === 'capes') {
    return previewCape.value && previewCape.value.id && previewCape.value.url ? previewCape.value : null
  }
  const cape = client.activeCape.value
  return cape ? { id: cape.id, name: cape.name, url: normalizeMojangCapeUrl(cape.url) } : null
})
const stageTitle = computed(() => {
  if (activeTab.value !== 'capes') {
    return displayPreview.value.name
  }
  if (previewCape.value?.name) {
    return previewCape.value.name
  }
  if (capeScope.value === 'official' && officialCapeEdition.value === 'bedrock') {
    return microsoftLinked.value ? '正版基岩披风' : '未登录微软账号'
  }
  if (client.config.value.capeId) {
    return client.selectedOfflineCape.value?.name || '披风'
  }
  return '不使用披风'
})
const stageMeta = computed(() => {
  if (activeTab.value !== 'capes') {
    return `${previewSourceLabel.value}${displayPreview.value.author ? `，${displayPreview.value.author}` : ''}，${modelLabel(displayPreview.value.model)}`
  }
  if (capeScope.value === 'official') {
    return officialCapeEdition.value === 'bedrock' ? '基岩版 · 正版账户' : '微软账号'
  }
  const currentCapeId = client.config.value.capeId || ''
  if (!previewCape.value) {
    if (currentCapeId && activeLittleCapeTid.value) {
      return 'LittleSkin 披风'
    }
    if (currentCapeId && client.selectedOfflineCape.value) {
      return '离线披风'
    }
    return '无披风'
  }
  if (activeLittleCapeTid.value) {
    return 'LittleSkin 披风'
  }
  return capeScope.value === 'littleskin' ? 'LittleSkin 披风' : '离线披风'
})
const stageActionLabel = computed(() => {
  if (activeTab.value !== 'capes') {
    return useButtonLabel.value
  }
  if (capeApplying.value) {
    return '同步中'
  }
  if (capeScope.value === 'official' && officialCapeEdition.value === 'bedrock') {
    return microsoftLinked.value ? '刷新' : '登录'
  }
  if (capeScope.value === 'official' && !microsoftLinked.value) {
    return '登录'
  }
  if (capeIsCurrent.value) {
    return '使用中'
  }
  return previewCape.value?.id ? '使用' : '不使用披风'
})
const stageActionDisabled = computed(() => {
  if (activeTab.value !== 'capes') {
    return useButtonDisabled.value
  }
  if (capeApplying.value) {
    return true
  }
  if (capeScope.value === 'official' && officialCapeEdition.value === 'bedrock') {
    return capeApplying.value
  }
  if (capeScope.value === 'official' && !microsoftLinked.value) {
    return false
  }
  return capeIsCurrent.value
})
const modalPreviewSkin = computed<SkinInfo>(() => {
  if (dialogMode.value === 'edit') {
    const base = dialogEditSkin.value ?? displayPreview.value
    return {
      ...base,
      name: formName.value.trim() || base.name,
      model: formModel.value,
    }
  }
  return {
    id: 'import-preview',
    name: formName.value.trim() || '新皮肤',
    model: formModel.value,
    face: formDataUrl.value,
    texture: formDataUrl.value,
    source: 'offline',
  }
})
const dialogTitle = computed(() => (dialogMode.value === 'edit' ? '编辑皮肤信息' : '导入自定义皮肤'))

function officialSkinKey(skin: SkinInfo): string {
  return `${skin.model}:${officialSkinHash(normalizedOfficialTexture(skin))}`
}

function loadOfficialSkinHistory(): void {
  if (typeof window === 'undefined') {
    return
  }
  try {
    const raw = window.localStorage.getItem(OFFICIAL_SKIN_HISTORY_KEY)
    if (!raw) {
      return
    }
    const recordOwner = window.localStorage.getItem(OFFICIAL_SKIN_HISTORY_ACCOUNT_KEY) || ''
    const activeOwner = String(client.accounts.value.microsoft.account?.id || '')
    if (recordOwner && activeOwner && recordOwner !== activeOwner) {
      officialSkinHistory.value = []
      window.localStorage.removeItem(OFFICIAL_SKIN_HISTORY_KEY)
      return
    }
    const parsed = JSON.parse(raw) as unknown
    if (!Array.isArray(parsed)) {
      return
    }
    officialSkinHistory.value = parsed
      .filter((item): item is SkinInfo => Boolean(item && typeof item === 'object' && typeof (item as SkinInfo).texture === 'string' && typeof (item as SkinInfo).face === 'string'))
      .slice(0, 8)
  } catch {
    officialSkinHistory.value = []
  }
}

function persistOfficialSkinHistory(): void {
  if (typeof window === 'undefined') {
    return
  }
  try {
    window.localStorage.setItem(OFFICIAL_SKIN_HISTORY_KEY, JSON.stringify(officialSkinHistory.value.slice(0, 8)))
    const activeOwner = String(client.accounts.value.microsoft.account?.id || '')
    if (activeOwner) {
      window.localStorage.setItem(OFFICIAL_SKIN_HISTORY_ACCOUNT_KEY, activeOwner)
    }
  } catch {
  }
}

function officialSkinHash(key: string): string {
  let hash = 0
  for (let index = 0; index < key.length; index += 1) {
    hash = (Math.imul(hash, 31) + key.charCodeAt(index)) | 0
  }
  return (hash >>> 0).toString(36)
}

function normalizedOfficialTexture(skin: SkinInfo): string {
  return (skin.texture || '').replace(/\s+/g, '')
}

function rememberOfficialSkin(skin: SkinInfo | null | undefined, preferredName = ''): void {
  if (!microsoftLinked.value || !skin?.texture || !skin.face) {
    return
  }
  const key = officialSkinKey(skin)
  const existing = officialSkinHistory.value.find((item) => officialSkinKey(item) === key)
  const entry: SkinInfo = {
    ...skin,
    id: `official-saved-${officialSkinHash(key)}`,
    name: preferredName.trim() || existing?.name || skin.name,
    source: 'microsoft',
    sourceLabel: '微软账号',
    editable: false,
  }
  const cleanName = preferredName.trim()
  const rest = officialSkinHistory.value.filter((item) => {
    if (officialSkinKey(item) === key) {
      return false
    }
    return !(cleanName && item.name === cleanName && item.model === skin.model)
  })
  officialSkinHistory.value = [entry, ...rest]
    .filter((item, index, list) => list.findIndex((other) => officialSkinKey(other) === officialSkinKey(item)) === index)
    .slice(0, 8)
  persistOfficialSkinHistory()
}

function officialHistoryIsCurrent(skin: SkinInfo): boolean {
  const active = microsoftSkin.value
  return Boolean(active && officialSkinKey(active) === officialSkinKey(skin))
}

function previewMatchesSkin(skin: SkinInfo): boolean {
  const preview = previewOverride.value
  return Boolean(preview && preview.texture === skin.texture && preview.model === skin.model)
}

watch(
  () => microsoftSkin.value,
  (skin) => {
    if (microsoftLinked.value && skin?.texture) {
      rememberOfficialSkin(skin)
    }
  },
)

function showStatus(message: string, isError = false): void {
  statusMessage.value = message
  statusError.value = isError
  if (statusTimer !== undefined) {
    window.clearTimeout(statusTimer)
  }
  statusTimer = window.setTimeout(() => {
    statusMessage.value = ''
  }, isError ? 5200 : 3200)
}

function modelLabel(model?: string): string {
  return model === 'slim' ? '细臂' : '宽臂'
}

function authorName(item: RemoteSkin): string {
  if (typeof item.author === 'string') {
    return item.author || '匿名作者'
  }
  return item.author?.display_name || item.author?.username || '匿名作者'
}

function formatNumber(value: number): string {
  return new Intl.NumberFormat('zh-CN').format(Math.max(0, Math.round(value)))
}

function markThumbLoaded(event: Event): void {
  const image = event.target as HTMLImageElement | null
  image?.classList.add('is-loaded')
}

function markThumbFailed(id: string): void {
  thumbFailed.value = { ...thumbFailed.value, [id]: true }
}

function installedForRemoteId(remoteId: string): SkinInfo | undefined {
  return skinList.value.find((skin) => skin.remoteId === remoteId)
}

function remoteIsSelected(item: RemoteSkin): boolean {
  if (selectedRemoteId.value) {
    return selectedRemoteId.value === item.id
  }
  const installed = installedForRemoteId(item.id)
  return Boolean(installed && installed.id === selectedId.value)
}

function isNetworkFailure(cause: unknown): boolean {
  if (!isOnline.value) {
    return true
  }
  const message = cause instanceof Error ? cause.message : String(cause)
  return /failed to fetch|networkerror|network request failed|load failed|aborted|timed out|当前无网络/i.test(message)
}

function artTint(item: RemoteSkin): Record<string, string> {
  const palette = (item.palette ?? []).filter((color) => /^#[0-9a-f]{6}$/i.test(color)).slice(0, 2)
  if (palette.length === 0) {
    return {}
  }
  const backdrop = palette[1] ? palette[1].slice(0, 7) + '1f' : 'transparent'
  return { background: `linear-gradient(145deg, ${palette[0]}30, ${backdrop})` }
}

function formatClock(date = new Date()): string {
  return date.toLocaleTimeString('zh-CN', { hour: '2-digit', minute: '2-digit', hour12: false })
}

function librarySortSeed(): number {
  return librarySort.value === 'random' ? librarySeed.value : 7919
}

async function fetchRecommendItems(): Promise<RemoteSkin[]> {
  const prefetched = await client.consumeSkinLibraryPrefetch()
  const pageNumbers = prefetched ? [2, 3, 4, 5] : [1, 2, 3, 4, 5]
  const results = await Promise.all(
    pageNumbers.map((page) => client.searchSkinLibrary({ page, sort: 'likes' }).catch(() => null)),
  )
  const combined = [...(prefetched?.skins ?? []), ...results.flatMap((result) => result?.skins ?? [])]
  const seen = new Set<string>()
  const unique: RemoteSkin[] = []
  for (const item of combined) {
    if (!item || !item.id || !item.skin_png_url || seen.has(item.id)) {
      continue
    }
    seen.add(item.id)
    unique.push(item)
  }
  return unique
    .sort((left, right) => Number(right.likes ?? 0) - Number(left.likes ?? 0) || right.id.localeCompare(left.id))
    .slice(0, RECOMMEND_LIMIT)
}

async function loadLibrary(
  page = 1,
  mode: LibraryMode = libraryMode.value,
  silent = false,
): Promise<void> {
  if (!isOnline.value) {
    requestSeq += 1
    resetThumbQueue()
    libraryLoading.value = false
    libraryError.value = ''
    libraryItems.value = []
    libraryTotal.value = 0
    libraryPage.value = 1
    libraryPages.value = 1
    return
  }
  const seq = ++requestSeq
  resetThumbQueue()
  thumbFailed.value = {}
  const maxPages = SKIN_LIBRARY_MAX_SKIN_PAGES
  const targetPage = mode === 'recommend' ? 1 : Math.min(maxPages, Math.max(1, Math.floor(Number(page) || 1)))
  const cacheKey = `${librarySort.value}:${librarySortSeed()}:${searchQuery.value}:${targetPage}`
  const snapshot = mode === 'all' ? librarySnapshots.get(cacheKey) : undefined
  if (snapshot) {
    libraryItems.value = snapshot.skins
    libraryTotal.value = snapshot.total
    libraryPage.value = snapshot.page
    libraryPages.value = snapshot.pages
    queueLibraryThumbs(libraryItems.value)
  }
  libraryLoading.value = !snapshot
  if (!silent) {
    libraryError.value = ''
  }
  try {
    if (mode === 'recommend') {
      const recommended = await fetchRecommendItems()
      if (seq !== requestSeq) {
        return
      }
      const valid = recommended.filter((item) => item && item.id && item.skin_png_url)
      libraryItems.value = valid
      libraryTotal.value = valid.length
      libraryPage.value = 1
      libraryPages.value = 1
      recommendUpdatedAt.value = formatClock()
      queueLibraryThumbs(valid)
    } else {
      const raw = await client.searchSkinLibrary({
        page: targetPage,
        sort: librarySort.value,
        ...(librarySort.value === 'random' ? { seed: librarySeed.value } : {}),
        ...(searchQuery.value ? { q: searchQuery.value } : {}),
      })
      if (seq !== requestSeq) {
        return
      }
      const items = Array.isArray(raw.skins) ? raw.skins.filter((item) => item && item.id && item.skin_png_url) : []
      libraryItems.value = items
      queueLibraryThumbs(items)
      const rawPage = Math.floor(Number(raw.page ?? targetPage)) || targetPage
      const rawPages = Math.floor(Number(raw.pages ?? raw.totalPages ?? rawPage)) || rawPage
      const rawTotal = Math.floor(Number(raw.total ?? 0))
      libraryPage.value = Math.min(maxPages, Math.max(1, rawPage))
      libraryPages.value = Math.min(maxPages, Math.max(libraryPage.value, rawPages))
      libraryTotal.value = rawTotal > 0
        ? Math.min(SKIN_LIBRARY_MAX_SKINS, rawTotal)
        : Math.min(SKIN_LIBRARY_MAX_SKINS, libraryPage.value * SKIN_LIBRARY_PAGE_SIZE)
      rememberLibrarySnapshot(cacheKey, {
        skins: libraryItems.value,
        total: libraryTotal.value,
        page: libraryPage.value,
        pages: libraryPages.value,
      })
    }
    libraryError.value = ''
  } catch (cause) {
    if (seq !== requestSeq) {
      return
    }
    libraryError.value = isNetworkFailure(cause) ? '当前无网络' : cause instanceof Error ? cause.message : String(cause)
    libraryItems.value = []
    libraryTotal.value = 0
    libraryPage.value = targetPage
    libraryPages.value = targetPage
  } finally {
    if (seq === requestSeq) {
      libraryLoading.value = false
    }
  }
}

function onLibrarySortChange(value: string): void {
  setLibrarySort(value as SkinLibrarySort)
}

function setLibrarySort(sort: SkinLibrarySort): void {
  if (librarySort.value === sort) {
    return
  }
  librarySort.value = sort
  if (sort === 'random') {
    librarySeed.value = Math.floor(Math.random() * 900000) + 1000
  }
  libraryMode.value = 'all'
  libraryFilter.value = 'all'
  selectedRemoteId.value = ''
  void loadLibrary(1, 'all')
}

function switchLibraryMode(mode: LibraryMode): void {
  if (libraryMode.value === mode) {
    return
  }
  libraryMode.value = mode
  libraryFilter.value = 'all'
  selectedRemoteId.value = ''
  libraryItems.value = []
  libraryTotal.value = 0
  libraryPage.value = 1
  libraryPages.value = 1
  libraryError.value = ''
  if (mode === 'recommend') {
    searchInput.value = ''
    searchQuery.value = ''
    void loadLibrary(1, 'recommend')
  } else {
    void loadLibrary(1, 'all')
  }
}

async function refreshRecommend(): Promise<void> {
  if (!isOnline.value) {
    await client.refreshNetworkStatus()
  }
  if (!isOnline.value) {
    return
  }
  void loadLibrary(1, 'recommend', true)
}

async function retryLibrary(): Promise<void> {
  if (!isOnline.value) {
    await client.refreshNetworkStatus()
    return
  }
  void loadLibrary(libraryMode.value === 'recommend' ? 1 : libraryPage.value, libraryMode.value)
}

function revealLibraryCards(): void {
  if (
    client.activeNav.value !== 'skins' ||
    activeTab.value !== 'library' ||
    showLibraryLoading.value ||
    libraryOffline.value ||
    Boolean(libraryError.value)
  ) {
    return
  }
  void nextTick(() => {
    if (
      client.activeNav.value !== 'skins' ||
      activeTab.value !== 'library' ||
      showLibraryLoading.value ||
      libraryOffline.value ||
      Boolean(libraryError.value)
    ) {
      return
    }
    const cards = Array.from(resultsRef.value?.querySelectorAll<HTMLElement>('.skin-grid .skin-card') ?? [])
    playStaggerReveal(cards)
  })
}

function submitSearch(): void {
  if (searchTimer !== undefined) {
    window.clearTimeout(searchTimer)
  }
  const next = searchInput.value.trim()
  if (!next) {
    clearSearch()
    return
  }
  libraryMode.value = 'all'
  libraryFilter.value = 'all'
  if (next === searchQuery.value && libraryItems.value.length > 0) {
    return
  }
  searchQuery.value = next
  selectedRemoteId.value = ''
  void loadLibrary(1, 'all')
}

function clearSearch(): void {
  searchInput.value = ''
  searchQuery.value = ''
  selectedRemoteId.value = ''
  if (libraryMode.value === 'all') {
    libraryFilter.value = 'all'
    void loadLibrary(1, 'all')
  }
}

function goLibraryPage(page: number): void {
  if (libraryMode.value !== 'all' || libraryLoading.value) {
    return
  }
  const next = Math.min(libraryPages.value, Math.max(1, Math.floor(Number(page) || 1)))
  if (next === libraryPage.value) {
    return
  }
  void loadLibrary(next, 'all')
  resultsRef.value?.scrollTo({ top: 0, behavior: 'smooth' })
}

watch(searchInput, (value) => {
  if (searchTimer !== undefined) {
    window.clearTimeout(searchTimer)
  }
  searchTimer = window.setTimeout(() => {
    const next = value.trim()
    if (next === searchQuery.value) {
      return
    }
    if (next) {
      libraryMode.value = 'all'
      libraryFilter.value = 'all'
      searchQuery.value = next
      selectedRemoteId.value = ''
      void loadLibrary(1, 'all')
    } else if (libraryMode.value === 'all' && searchQuery.value) {
      searchQuery.value = ''
      selectedRemoteId.value = ''
      void loadLibrary(1, 'all')
    }
  }, 420)
})

watch(isOnline, (online) => {
  if (!online) {
    requestSeq += 1
    resetThumbQueue()
    libraryLoading.value = false
    libraryError.value = ''
    libraryItems.value = []
    libraryTotal.value = 0
    libraryPage.value = 1
    libraryPages.value = 1
    previewError.value = ''
    return
  }
  if (activeTab.value === 'library') {
    void loadLibrary(libraryMode.value === 'recommend' ? 1 : libraryPage.value, libraryMode.value)
  }
})

watch(libraryLoading, (loadingNow) => {
  if (!loadingNow) {
    revealLibraryCards()
  }
})

watch([libraryMode, searchQuery, libraryFilter], () => {
  revealLibraryCards()
})

function syncCapePreview(): void {
  if (capeScope.value === 'official') {
    if (officialCapeEdition.value === 'bedrock') {
      previewCape.value = null
      return
    }
    const active = client.activeMicrosoftCape.value
    previewCape.value = active ? { id: active.id, name: active.alias || '披风', url: normalizeMojangCapeUrl(active.url) } : null
    return
  }
  if (capeScope.value === 'littleskin') {
    const tid = activeLittleCapeTid.value
    if (!tid || !client.config.value.capeId) {
      previewCape.value = null
      return
    }
    const source = littleCapes.value.find((item) => item.id === tid)
    if (source) {
      previewCape.value = { id: `littleskin:${source.id}`, name: source.name || '披风', url: source.skin_png_url }
      return
    }
    const mappedId = littleCapeMap.value[tid]
    const imported = mappedId ? client.offlineCapes.value.find((cape) => cape.id === mappedId) : undefined
    previewCape.value = imported
      ? { id: `littleskin:${tid}`, name: imported.name, url: imported.url }
      : null
    return
  }
  const selected = client.selectedOfflineCape.value
  previewCape.value = selected ? { id: selected.id, name: selected.name, url: selected.url } : null
}

watch(activeTab, (tab) => {
  if (tab === 'library' && isOnline.value && libraryItems.value.length === 0 && !libraryLoading.value && !libraryError.value) {
    void loadLibrary(1, libraryMode.value)
  }
  if (tab === 'library') {
    revealLibraryCards()
  }
  if (tab === 'capes') {
    capeScope.value = microsoftLinked.value ? 'official' : 'offline'
    syncCapePreview()
  } else {
    previewCape.value = null
  }
})

watch(capeScope, () => {
  if (activeTab.value === 'capes') {
    syncCapePreview()
  }
})

watch(
  () => client.config.value.capeId,
  () => {
    if (activeTab.value === 'capes') {
      syncCapePreview()
    }
  },
)

watch(
  () => client.accounts.value.microsoft.linked,
  () => {
    previewOverride.value = null
    selectedRemoteId.value = ''
    if (activeTab.value === 'capes') {
      if (!microsoftLinked.value) {
        capeScope.value = 'offline'
      }
      syncCapePreview()
    }
  },
)

watch(
  () => client.accountGroup.value,
  (group) => {
    previewOverride.value = null
    selectedRemoteId.value = ''
    previewError.value = ''
    usingPreview.value = false
    mineScope.value = 'microsoft'
    if (activeTab.value === 'capes') {
      capeScope.value = microsoftLinked.value ? 'official' : 'offline'
      syncCapePreview()
      revealSelectedCapeCard()
    }
  },
)

function startRecommendTimer(): void {
  if (recommendTimer !== undefined) return
  recommendTimer = window.setInterval(() => {
    if (
      documentVisible &&
      client.activeNav.value === 'skins' &&
      activeTab.value === 'library' &&
      libraryMode.value === 'recommend' &&
      isOnline.value &&
      !libraryLoading.value
    ) {
      void loadLibrary(1, 'recommend', true)
    }
  }, RECOMMEND_REFRESH_MS)
}

function stopRecommendTimer(): void {
  if (recommendTimer === undefined) return
  window.clearInterval(recommendTimer)
  recommendTimer = undefined
}

function syncRecommendTimer(): void {
  if (documentVisible && client.activeNav.value === 'skins') {
    startRecommendTimer()
    return
  }
  stopRecommendTimer()
}

onMounted(() => {
  documentVisible = isDocumentVisible()
  refreshLittleCapeMap()
  try {
    localStorage.removeItem('acl.littleCapeTid')
  } catch {
  }
  loadOfficialSkinHistory()
  if (microsoftLinked.value && microsoftSkin.value?.texture) {
    rememberOfficialSkin(microsoftSkin.value)
  }
  if (isOnline.value) {
    void loadLibrary(1, libraryMode.value)
  }
  if (client.activeNav.value === 'skins') {
    revealLibraryCards()
  }
  syncRecommendTimer()
  removeVisibilityListener = onDocumentVisibility((visible) => {
    if (documentVisible === visible) return
    documentVisible = visible
    if (visible && client.activeNav.value === 'skins') {
      revealLibraryCards()
      if (activeTab.value === 'library' && libraryMode.value === 'recommend' && isOnline.value && !libraryLoading.value) {
        void loadLibrary(1, 'recommend', true)
      }
    }
    syncRecommendTimer()
  })
})

watch(
  () => client.activeNav.value,
  (next, previous) => {
    if (next === 'skins' && previous !== 'skins') {
      revealLibraryCards()
      syncRecommendTimer()
      return
    }
    if (next !== 'skins') {
      stopRecommendTimer()
    }
  },
)

onBeforeUnmount(() => {
  if (searchTimer !== undefined) {
    window.clearTimeout(searchTimer)
  }
  stopRecommendTimer()
  removeVisibilityListener?.()
  removeVisibilityListener = null
  if (statusTimer !== undefined) {
    window.clearTimeout(statusTimer)
  }
  previewSeq += 1
  requestSeq += 1
  if (libraryScrollRaf) {
    window.cancelAnimationFrame(libraryScrollRaf)
    libraryScrollRaf = 0
  }
  if (littleCapeSearchTimer !== undefined) {
    window.clearTimeout(littleCapeSearchTimer)
  }
})

function previewOwnSkin(skin: SkinInfo): void {
  previewSeq += 1
  previewLoadingId.value = ''
  previewError.value = ''
  selectedRemoteId.value = ''
  previewOverride.value = { ...skin }
}

function selectOfficialOrMine(skin: SkinInfo): void {
  previewOwnSkin(skin)
}

function remotePreviewSkin(item: RemoteSkin, texture: string, installed?: SkinInfo): SkinInfo {
  return {
    id: installed?.id ?? '',
    name: item.name || '未命名皮肤',
    model: item.model === 'slim' ? 'slim' : 'wide',
    face: texture,
    texture,
    source: 'library',
    sourceLabel: 'LittleSkin 皮肤站',
    sourceUrl: item.page_url ?? '',
    author: authorName(item),
    remoteId: item.id,
    editable: Boolean(installed),
  }
}

async function selectRemote(item: RemoteSkin): Promise<void> {
  previewError.value = ''
  selectedRemoteId.value = item.id
  const cached = skinTextureCache.get(item.skin_png_url)
  if (cached) {
    previewOverride.value = remotePreviewSkin(item, cached, installedForRemoteId(item.id))
    previewLoadingId.value = ''
    return
  }
  const seq = ++previewSeq
  previewLoadingId.value = item.id
  try {
    if (!isOnline.value) {
      await client.refreshNetworkStatus()
    }
    if (seq !== previewSeq) {
      return
    }
    if (!isOnline.value) {
      throw new Error('当前无网络')
    }
    const texture = await client.loadRemoteSkinTexture(item.skin_png_url)
    rememberSkinTexture(item.skin_png_url, texture)
    if (seq !== previewSeq) {
      return
    }
    previewOverride.value = remotePreviewSkin(item, texture, installedForRemoteId(item.id))
  } catch (cause) {
    if (seq !== previewSeq) {
      return
    }
    selectedRemoteId.value = ''
    previewError.value = isNetworkFailure(cause) ? '当前无网络' : cause instanceof Error ? cause.message : String(cause)
    showStatus(previewError.value === '当前无网络' ? '当前无网络' : '贴图加载失败', true)
  } finally {
    if (seq === previewSeq) {
      previewLoadingId.value = ''
    }
  }
}

async function usePreview(): Promise<void> {
  if (useButtonDisabled.value) {
    return
  }
  const preview = previewOverride.value
  if (!preview) {
    return
  }
  if ((isMicrosoftActive.value || preview.remoteId) && !isOnline.value) {
    previewError.value = '当前无网络'
    showStatus('当前无网络', true)
    return
  }
  const applyingSkin: SkinInfo = { ...displayPreview.value }
  usingPreview.value = true
  previewError.value = ''
  try {
    if (isMicrosoftActive.value) {
      const result = await client.applyMicrosoftSkin(applyingSkin)
      const syncedSkin = result.profile?.skin
      rememberOfficialSkin(syncedSkin ? { ...syncedSkin, name: applyingSkin.name } : applyingSkin, applyingSkin.name)
      previewOverride.value = null
      selectedRemoteId.value = ''
      showStatus(result.message)
      return
    }
    if (preview.source === 'microsoft') {
      if (!isOnline.value && !preview.texture.startsWith('data:image/')) {
        previewError.value = '当前无网络'
        showStatus('当前无网络', true)
        return
      }
      const dataUrl = preview.texture.startsWith('data:image/') ? preview.texture : await client.loadRemoteSkinTexture(preview.texture)
      const imported = await client.importOfflineSkin(
        (preview.name || '微软皮肤').slice(0, 16),
        preview.model === 'slim' ? 'slim' : 'wide',
        dataUrl,
        { source: 'offline', sourceLabel: '微软账号' },
      )
      previewOverride.value = { ...imported }
      selectedRemoteId.value = ''
      showStatus(`已应用 ${imported.name}`)
      return
    }
    if (preview.remoteId) {
      const installed = installedForRemoteId(preview.remoteId)
      if (installed) {
        await client.selectSkin(installed.id)
        previewOverride.value = { ...installed }
      } else {
        const metadata: SkinImportMetadata = {
          source: 'library',
          sourceLabel: preview.sourceLabel || 'LittleSkin 皮肤站',
          sourceUrl: preview.sourceUrl || '',
          author: preview.author || '',
          remoteId: preview.remoteId,
        }
        const imported = await client.importOfflineSkin(
          (preview.name || '皮肤站皮肤').slice(0, 16),
          preview.model === 'slim' ? 'slim' : 'wide',
          preview.texture,
          metadata,
        )
        previewOverride.value = { ...imported }
      }
      showStatus(`已应用 ${preview.name.slice(0, 16)}`)
    } else {
      await client.selectSkin(preview.id)
      const latest = skinList.value.find((skin) => skin.id === preview.id)
      previewOverride.value = latest ? { ...latest } : { ...preview }
      showStatus(`已应用皮肤 ${preview.name}`)
    }
  } catch (cause) {
    const message = isNetworkFailure(cause) ? '当前无网络' : cause instanceof Error ? cause.message : String(cause)
    previewError.value = message
    showStatus(message, true)
  } finally {
    usingPreview.value = false
  }
}

async function openSource(): Promise<void> {
  if (!previewSourceUrl.value) {
    return
  }
  try {
    await client.openExternalUrl(previewSourceUrl.value)
  } catch (cause) {
    showStatus(cause instanceof Error ? cause.message : String(cause), true)
  }
}

async function fetchOfflineOfficialSkin(): Promise<void> {
  const username = officialLookupName.value.trim()
  officialLookupError.value = ''
  if (!username) {
    officialLookupError.value = '请输入正版用户名'
    return
  }
  if (!/^[A-Za-z0-9_]{1,16}$/.test(username)) {
    officialLookupError.value = '用户名只能包含字母、数字和下划线，最多 16 个字符'
    return
  }
  if (!isOnline.value) {
    officialLookupError.value = '当前无网络'
    return
  }
  officialLookupBusy.value = true
  officialLookupResult.value = null
  try {
    const result = await client.lookupOfficialSkin(username)
    const image = await loadSkinImage(result.dataUrl)
    if (!isSupportedSkinSize(image.naturalWidth, image.naturalHeight)) {
      officialLookupError.value = '获取到的皮肤尺寸不受支持'
      return
    }
    const dataUrl = normalizeSkinImage(image)
    const model = result.model === 'SLIM' ? 'slim' : 'wide'
    officialLookupResult.value = { name: result.name, model, dataUrl, sourceUrl: result.sourceUrl }
    previewOverride.value = {
      id: `official-lookup-${result.name}`,
      name: result.name,
      model,
      face: dataUrl,
      texture: dataUrl,
      source: 'official',
      sourceLabel: '正版档案',
      sourceUrl: result.sourceUrl,
    }
    selectedRemoteId.value = ''
    activeTab.value = 'mine'
    mineScope.value = 'offline'
    await nextTick()
    preview3d.value?.setView('front')
  } catch (cause) {
    officialLookupError.value = isNetworkFailure(cause) ? '当前无网络' : cause instanceof Error ? cause.message : String(cause)
  } finally {
    officialLookupBusy.value = false
  }
}

async function saveOfflineOfficialSkin(): Promise<void> {
  const result = officialLookupResult.value
  if (!result || officialLookupSaving.value) {
    if (!result) {
      officialLookupError.value = '请先获取正版皮肤'
    }
    return
  }
  officialLookupSaving.value = true
  officialLookupError.value = ''
  try {
    const imported = await client.importOfflineSkin(result.name.slice(0, 16), result.model, result.dataUrl, {
      source: 'offline',
      sourceLabel: '正版档案',
      sourceUrl: result.sourceUrl,
    })
    previewOverride.value = { ...imported }
    activeTab.value = 'mine'
    mineScope.value = 'offline'
    showStatus(`已保存到我的皮肤 ${imported.name}`)
  } catch (cause) {
    officialLookupError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    officialLookupSaving.value = false
  }
}

function openImportDialog(): void {
  dialogMode.value = 'import'
  dialogEditId.value = ''
  dialogEditSkin.value = null
  formName.value = ''
  formModel.value = 'wide'
  formDataUrl.value = ''
  formFileName.value = ''
  formResolution.value = ''
  formError.value = ''
  lookupUsername.value = ''
  lookupBusy.value = false
  lookupError.value = ''
}

function openEditDialog(skin: SkinInfo): void {
  dialogMode.value = 'edit'
  dialogEditId.value = skin.id
  dialogEditSkin.value = { ...skin }
  formName.value = skin.name
  formModel.value = skin.model === 'slim' ? 'slim' : 'wide'
  formDataUrl.value = skin.texture
  formFileName.value = ''
  formResolution.value = '已保存的 64x64 皮肤'
  formError.value = ''
}

function closeDialog(): void {
  if (formBusy.value) {
    return
  }
  dialogMode.value = null
  dialogEditId.value = ''
  dialogEditSkin.value = null
  formError.value = ''
}

async function handleFile(event: Event): Promise<void> {
  const input = event.target as HTMLInputElement
  const file = input.files?.[0]
  formError.value = ''
  if (!file) {
    return
  }
  if (file.type !== 'image/png' && !file.name.toLowerCase().endsWith('.png')) {
    formError.value = '请选择 PNG 格式的皮肤文件'
    input.value = ''
    return
  }
  if (file.size > 512 * 1024) {
    formError.value = 'PNG 文件不能超过 512 KB'
    input.value = ''
    return
  }
  try {
    const rawDataUrl = await readFileAsDataUrl(file)
    const image = await loadSkinImage(rawDataUrl)
    if (!isSupportedSkinSize(image.naturalWidth, image.naturalHeight)) {
      formError.value = '皮肤尺寸需要是 64x64、64x32，或同布局的高清 PNG'
      input.value = ''
      return
    }
    formDataUrl.value = normalizeSkinImage(image)
    formFileName.value = file.name
    formResolution.value = `${image.naturalWidth}x${image.naturalHeight}`
    if (!formName.value.trim()) {
      formName.value = file.name.replace(/\.png$/i, '').slice(0, 16)
    }
  } catch (cause) {
    formError.value = cause instanceof Error ? cause.message : '读取皮肤失败'
    formDataUrl.value = ''
    formFileName.value = ''
  }
}

async function lookupSkinByUsername(): Promise<void> {
  const username = lookupUsername.value.trim()
  lookupError.value = ''
  if (!username) {
    lookupError.value = '请输入正版用户名'
    return
  }
  if (!/^[A-Za-z0-9_]{1,16}$/.test(username)) {
    lookupError.value = '用户名只能包含字母、数字和下划线，最多 16 个字符'
    return
  }
  lookupBusy.value = true
  try {
    const result = await client.lookupOfficialSkin(username)
    const lookupImage = await loadSkinImage(result.dataUrl)
    if (!isSupportedSkinSize(lookupImage.naturalWidth, lookupImage.naturalHeight)) {
      lookupError.value = '获取到的皮肤尺寸不受支持'
      return
    }
    formDataUrl.value = normalizeSkinImage(lookupImage)
    formResolution.value = `${lookupImage.naturalWidth}x${lookupImage.naturalHeight}`
    formName.value = result.name.slice(0, 16)
    formModel.value = result.model === 'SLIM' ? 'slim' : 'wide'
    formFileName.value = `${result.name} 的正版皮肤`
    formResolution.value = '正版档案 64x64'
    formError.value = ''
  } catch (cause) {
    lookupError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    lookupBusy.value = false
  }
}

async function submitDialog(): Promise<void> {
  const name = formName.value.trim()
  if (!name) {
    formError.value = '请填写皮肤名称'
    return
  }
  if (name.length > 16) {
    formError.value = '皮肤名称最多 16 个字符'
    return
  }
  if (dialogMode.value === 'import' && !formDataUrl.value) {
    formError.value = '请先选择 PNG 皮肤文件'
    return
  }
  formBusy.value = true
  formError.value = ''
  try {
    if (dialogMode.value === 'edit') {
      const updated = await client.updateOfflineSkin(dialogEditId.value, name, formModel.value)
      if (previewOverride.value?.id === updated.id) {
        previewOverride.value = { ...updated }
      }
      showStatus(`已更新皮肤 ${updated.name}`)
    } else {
      const imported = await client.importOfflineSkin(name, formModel.value, formDataUrl.value, {
        source: 'offline',
        sourceLabel: '自定义导入',
      })
      previewOverride.value = { ...imported }
      selectedRemoteId.value = ''
      activeTab.value = 'mine'
      mineScope.value = 'offline'
      showStatus(`已导入并使用皮肤 ${imported.name}`)
    }
    formBusy.value = false
    closeDialog()
  } catch (cause) {
    formError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    formBusy.value = false
  }
}

async function removeSkin(id: string): Promise<void> {
  if (pendingDeleteId.value !== id) {
    pendingDeleteId.value = id
    return
  }
  deletingId.value = id
  try {
    await client.removeOfflineSkin(id)
    pendingDeleteId.value = ''
    if (previewOverride.value?.id === id) {
      previewOverride.value = null
    }
    showStatus('已删除该皮肤')
  } catch (cause) {
    showStatus(cause instanceof Error ? cause.message : String(cause), true)
  } finally {
    deletingId.value = ''
  }
}

function previewCapeItem(cape: MicrosoftCape | OfflineCape): void {
  previewCape.value = { id: cape.id, name: 'alias' in cape ? cape.alias || '披风' : cape.name, url: normalizeMojangCapeUrl(cape.url) }
  preview3d.value?.setView('back')
}

function previewLittleCape(cape: RemoteSkinSummary): void {
  previewCape.value = { id: `littleskin:${cape.id}`, name: cape.name || '披风', url: cape.skin_png_url }
  preview3d.value?.setView('back')
}

function littleCapeSeedValue(): number {
  return littleCapesSort.value === 'random' ? littleCapeSeed.value : 7919
}

async function loadLittleCapes(force = false, targetPage = 1): Promise<void> {
  if (littleCapesLoading.value) {
    return
  }
  const mode = littleCapesMode.value
  if (!force && littleCapesLoaded.value) {
    return
  }
  const seq = ++littleCapeRequestSeq
  littleCapesLoading.value = true
  littleCapesError.value = ''
  try {
    if (mode === 'recommend') {
      const pageNumbers = [1, 2, 3, 4, 5]
      const results = await Promise.all(
        pageNumbers.map((page) => client.searchSkinLibrary({ page, sort: 'likes', kind: 'cape' }).catch(() => null)),
      )
      if (seq !== littleCapeRequestSeq) {
        return
      }
      const seen = new Set<string>()
      const combined: RemoteSkinSummary[] = []
      for (const item of results.flatMap((result) => result?.skins ?? [])) {
        if (!item || item.model !== 'cape' || !item.id || seen.has(item.id)) {
          continue
        }
        seen.add(item.id)
        combined.push(item)
      }
      littleCapes.value = combined
        .sort((left, right) => Number(right.likes ?? 0) - Number(left.likes ?? 0) || right.id.localeCompare(left.id))
        .slice(0, RECOMMEND_LIMIT)
      littleCapesPage.value = 1
      littleCapesPages.value = 1
      littleCapesTotal.value = littleCapes.value.length
    } else {
      const maxPages = SKIN_LIBRARY_MAX_CAPE_PAGES
      const page = Math.min(maxPages, Math.max(1, Math.floor(Number(targetPage) || 1)))
      const result = await client.searchSkinLibrary({
        page,
        sort: littleCapesSort.value,
        kind: 'cape',
        ...(littleCapesSort.value === 'random' ? { seed: littleCapeSeed.value } : {}),
        ...(littleCapesQuery.value ? { q: littleCapesQuery.value } : {}),
      })
      if (seq !== littleCapeRequestSeq) {
        return
      }
      littleCapes.value = result.skins.filter((item) => item && item.model === 'cape' && item.id)
      const rawPage = Math.floor(Number(result.page ?? page)) || page
      const rawPages = Math.floor(Number(result.pages ?? result.totalPages ?? rawPage)) || rawPage
      const rawTotal = Math.floor(Number(result.total ?? 0))
      littleCapesPage.value = Math.min(maxPages, Math.max(1, rawPage))
      littleCapesPages.value = Math.min(maxPages, Math.max(littleCapesPage.value, rawPages))
      littleCapesTotal.value = rawTotal > 0
        ? Math.min(SKIN_LIBRARY_MAX_CAPES, rawTotal)
        : Math.min(SKIN_LIBRARY_MAX_CAPES, littleCapesPage.value * SKIN_LIBRARY_PAGE_SIZE)
    }
    littleCapesLoaded.value = true
    if (activeTab.value === 'capes' && capeScope.value === 'littleskin') {
      syncCapePreview()
    }
  } catch (cause) {
    if (seq !== littleCapeRequestSeq) {
      return
    }
    littleCapes.value = []
    littleCapesTotal.value = 0
    littleCapesPage.value = 1
    littleCapesPages.value = 1
    littleCapesError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    if (seq === littleCapeRequestSeq) {
      littleCapesLoading.value = false
    }
  }
}

function goLittleCapePage(page: number): void {
  if (littleCapesMode.value !== 'all' || littleCapesLoading.value) {
    return
  }
  const next = Math.min(littleCapesPages.value, Math.max(1, Math.floor(Number(page) || 1)))
  if (next === littleCapesPage.value) {
    return
  }
  void loadLittleCapes(true, next)
  resultsRef.value?.scrollTo({ top: 0, behavior: 'smooth' })
}

function switchLittleCapeMode(mode: LibraryMode): void {
  if (littleCapesMode.value === mode) {
    return
  }
  littleCapesMode.value = mode
  littleCapesLoaded.value = false
  littleCapesQueryInput.value = ''
  littleCapesQuery.value = ''
  littleCapes.value = []
  littleCapesPage.value = 1
  littleCapesPages.value = 1
  littleCapesTotal.value = 0
  syncCapePreview()
  void loadLittleCapes(true, 1)
}

function onLittleCapeSortChange(value: string): void {
  setLittleCapeSort(value as CapeSort)
}

function setLittleCapeSort(sort: CapeSort): void {
  if (littleCapesSort.value === sort) {
    return
  }
  littleCapesSort.value = sort
  if (sort === 'random') {
    littleCapeSeed.value = Math.floor(Math.random() * 900000) + 1000
  }
  littleCapesMode.value = 'all'
  littleCapesLoaded.value = false
  littleCapes.value = []
  littleCapesPage.value = 1
  littleCapesPages.value = 1
  littleCapesTotal.value = 0
  syncCapePreview()
  void loadLittleCapes(true, 1)
}

function submitLittleCapeSearch(): void {
  if (littleCapeSearchTimer !== undefined) {
    window.clearTimeout(littleCapeSearchTimer)
    littleCapeSearchTimer = undefined
  }
  const next = littleCapesQueryInput.value.trim()
  if (!next) {
    clearLittleCapeSearch()
    return
  }
  littleCapesMode.value = 'all'
  if (next === littleCapesQuery.value && littleCapesLoaded.value) {
    return
  }
  littleCapesQuery.value = next
  littleCapesLoaded.value = false
  littleCapes.value = []
  littleCapesPage.value = 1
  littleCapesPages.value = 1
  littleCapesTotal.value = 0
  syncCapePreview()
  void loadLittleCapes(true, 1)
}

function clearLittleCapeSearch(): void {
  littleCapesQueryInput.value = ''
  if (littleCapeSearchTimer !== undefined) {
    window.clearTimeout(littleCapeSearchTimer)
    littleCapeSearchTimer = undefined
  }
  if (!littleCapesQuery.value) {
    return
  }
  littleCapesQuery.value = ''
  littleCapesLoaded.value = false
  littleCapes.value = []
  littleCapesPage.value = 1
  littleCapesPages.value = 1
  littleCapesTotal.value = 0
  syncCapePreview()
  void loadLittleCapes(true, 1)
}

function revealSelectedCapeCard(): void {
  void nextTick(() => {
    const card = document.querySelector('.cape-card.is-selected')
    if (card && typeof card.scrollIntoView === 'function') {
      card.scrollIntoView({ block: 'nearest' })
    }
  })
}

function setOfficialCapeEdition(edition: 'java' | 'bedrock'): void {
  officialCapeEdition.value = edition
  syncCapePreview()
  revealSelectedCapeCard()
}

function setCapeScope(scope: CapeScope): void {
  capeScope.value = scope
  if (scope === 'littleskin') {
    void loadLittleCapes()
  }
  syncCapePreview()
  revealSelectedCapeCard()
}

function readLittleCapeMap(): Record<string, string> {
  try {
    const parsed = JSON.parse(localStorage.getItem('acl.littleSkinCapes.v1') || '{}')
    return parsed && typeof parsed === 'object' ? parsed as Record<string, string> : {}
  } catch {
    return {}
  }
}

function refreshLittleCapeMap(): void {
  littleCapeMap.value = readLittleCapeMap()
}

function removeLittleCapeMapping(offlineId: string): void {
  const map = readLittleCapeMap()
  let changed = false
  for (const tid of Object.keys(map)) {
    if (map[tid] === offlineId) {
      delete map[tid]
      changed = true
    }
  }
  if (changed) {
    localStorage.setItem('acl.littleSkinCapes.v1', JSON.stringify(map))
    refreshLittleCapeMap()
  }
}

function readMicrosoftCapeCopies(): Record<string, string> {
  try {
    const parsed = JSON.parse(localStorage.getItem('acl.microsoftCapeCopies.v1') || '{}')
    return parsed && typeof parsed === 'object' ? parsed as Record<string, string> : {}
  } catch {
    return {}
  }
}

function previewNoCape(): void {
  previewCape.value = null
}

async function useCape(): Promise<void> {
  if (stageActionDisabled.value) {
    return
  }
  if (capeScope.value === 'official' && officialCapeEdition.value === 'bedrock') {
    if (!microsoftLinked.value) {
      loginMicrosoftFromSkin()
      return
    }
    if (!isOnline.value) {
      showStatus('当前无网络', true)
      return
    }
    capeApplying.value = true
    try {
      await client.refreshMicrosoftProfile()
      syncCapePreview()
      showStatus('已刷新正版账户')
    } catch (cause) {
      showStatus(isNetworkFailure(cause) ? '当前无网络' : cause instanceof Error ? cause.message : String(cause), true)
    } finally {
      capeApplying.value = false
    }
    return
  }
  if (capeScope.value === 'official' && !microsoftLinked.value) {
    loginMicrosoftFromSkin()
    return
  }
  if (capeScope.value === 'official' && !isOnline.value) {
    showStatus('当前无网络', true)
    return
  }
  capeApplying.value = true
  try {
    if (capeScope.value === 'official' && isMicrosoftActive.value) {
      const result = await client.applyMicrosoftCape(previewCape.value?.id ?? '')
      const active = result.profile.capes.find((cape) => cape.id === result.profile.activeCapeId)
      previewCape.value = active ? { id: active.id, name: active.alias || '披风', url: normalizeMojangCapeUrl(active.url) } : null
      showStatus(result.message)
    } else if (capeScope.value === 'official') {
      const selectedCape = previewCape.value
      if (!selectedCape?.id || !selectedCape.url) {
        await client.selectOfflineCape('')
        showStatus('已选择不使用披风')
        return
      }
      const copies = readMicrosoftCapeCopies()
      let offlineId = copies[selectedCape.id] || ''
      const existing = offlineId ? client.offlineCapes.value.find((cape) => cape.id === offlineId) : undefined
      if (!existing) {
        const dataUrl = await normalizeCapeDataUrl(await client.loadRemoteSkinImage(selectedCape.url))
        const imported = await client.importOfflineCape((selectedCape.name || '披风').trim().slice(0, 28) || '披风', dataUrl)
        offlineId = imported.id
        copies[selectedCape.id] = offlineId
        localStorage.setItem('acl.microsoftCapeCopies.v1', JSON.stringify(copies))
      }
      await client.selectOfflineCape(offlineId)
      showStatus(`已使用披风 ${selectedCape.name || ''}`)
    } else if (capeScope.value === 'littleskin') {
      const targetId = previewCape.value?.id ?? ''
      const tid = targetId.startsWith('littleskin:') ? targetId.slice('littleskin:'.length) : ''
      if (!tid) {
        await client.selectOfflineCape('')
        previewCape.value = null
        syncCapePreview()
        showStatus('已选择不使用披风')
        return
      }
      const source = littleCapes.value.find((item) => item.id === tid)
      const map = readLittleCapeMap()
      let importedId = map[tid] || ''
      const existing = importedId ? client.offlineCapes.value.find((cape) => cape.id === importedId) : undefined
      if (!existing) {
        if (!source) {
          showStatus('披风数据已失效，请重新选择', true)
          return
        }
        const dataUrl = await normalizeCapeDataUrl(await client.loadRemoteSkinImage(source.skin_png_url))
        const name = (source.name || '披风').trim().slice(0, 28) || '披风'
        const imported = await client.importOfflineCape(name, dataUrl)
        importedId = imported.id
        map[tid] = importedId
        localStorage.setItem('acl.littleSkinCapes.v1', JSON.stringify(map))
        refreshLittleCapeMap()
      }
      await client.selectOfflineCape(importedId)
      syncCapePreview()
      showStatus(`已选择 LittleSkin 披风 ${source?.name || existing?.name || previewCape.value?.name || ''}`)
    } else {
      const targetId = previewCape.value?.id ?? ''
      await client.selectOfflineCape(targetId)
      syncCapePreview()
      const activeName = previewCape.value?.name || client.selectedOfflineCape.value?.name || ''
      showStatus(targetId ? `已选择离线披风 ${activeName}` : '已选择不使用披风')
    }
  } catch (cause) {
    showStatus(isNetworkFailure(cause) ? '当前无网络' : cause instanceof Error ? cause.message : String(cause), true)
  } finally {
    capeApplying.value = false
  }
}

const microsoftDevice = useMicrosoftDeviceLogin()
const skinMicrosoftBusy = computed(() => microsoftDevice.starting.value)

async function loginMicrosoftFromSkin(): Promise<void> {
  await microsoftDevice.start(async () => {
    await client.refreshMicrosoftProfile().catch(() => undefined)
    syncCapePreview()
    showStatus('已登录微软账号')
  })
}

async function refreshOfficialProfile(): Promise<void> {
  if (!microsoftLinked.value) {
    loginMicrosoftFromSkin()
    return
  }
  try {
    await client.refreshMicrosoftProfile()
    syncCapePreview()
    showStatus('已刷新')
  } catch (cause) {
    showStatus(isNetworkFailure(cause) ? '当前无网络' : cause instanceof Error ? cause.message : String(cause), true)
  }
}

function openCapeDialog(): void {
  capeFormName.value = ''
  capeFormDataUrl.value = ''
  capeFormFileName.value = ''
  capeFormError.value = ''
  capeDialogOpen.value = true
}

function closeCapeDialog(): void {
  if (capeFormBusy.value) {
    return
  }
  capeDialogOpen.value = false
  capeFormError.value = ''
}

async function handleCapeFile(event: Event): Promise<void> {
  const input = event.target as HTMLInputElement
  const file = input.files?.[0]
  capeFormError.value = ''
  if (!file) {
    return
  }
  try {
    capeFormDataUrl.value = await normalizeCapeFile(file)
    capeFormFileName.value = file.name
    if (!capeFormName.value.trim()) {
      capeFormName.value = file.name.replace(/\.png$/i, '').slice(0, 32)
    }
  } catch (cause) {
    capeFormError.value = cause instanceof Error ? cause.message : '读取披风失败'
    capeFormDataUrl.value = ''
    capeFormFileName.value = ''
    input.value = ''
  }
}

async function submitCapeDialog(): Promise<void> {
  const name = capeFormName.value.trim()
  if (!name) {
    capeFormError.value = '请填写披风名称'
    return
  }
  if (name.length > 32) {
    capeFormError.value = '披风名称最多 32 个字符'
    return
  }
  if (!capeFormDataUrl.value) {
    capeFormError.value = '请先选择 2:1 PNG 披风图片（最高 2048x1024）'
    return
  }
  capeFormBusy.value = true
  try {
    const imported = await client.importOfflineCape(name, capeFormDataUrl.value)
    capeDialogOpen.value = false
    activeTab.value = 'capes'
    capeScope.value = 'offline'
    previewCape.value = { id: imported.id, name: imported.name, url: imported.url }
    showStatus(`已导入离线披风 ${imported.name}，Java 与基岩通用`)
  } catch (cause) {
    capeFormError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    capeFormBusy.value = false
  }
}

async function removeCape(cape: OfflineCape): Promise<void> {
  try {
    removeLittleCapeMapping(cape.id)
    await client.removeOfflineCape(cape.id)
    if (previewCape.value?.id === cape.id) {
      syncCapePreview()
    }
    showStatus(`已删除离线披风 ${cape.name}`)
  } catch (cause) {
    showStatus(cause instanceof Error ? cause.message : String(cause), true)
  }
}

function setView(view: 'front' | 'back'): void {
  preview3d.value?.setView(view)
}
</script>

<template>
  <section class="skins-page" :class="{ 'is-page-loading': showLibraryLoading }" aria-label="皮肤库">
    <div v-if="showLibraryLoading" class="skin-page-loading">
      <PageLoading />
    </div>

    <aside class="skin-stage-card" aria-label="当前皮肤 3D 预览">
      <header class="skin-stage-card__head">
        <span class="skin-stage-card__eyebrow">3D 预览</span>
        <div class="skin-stage-card__views" role="group" aria-label="切换预览角度">
          <button type="button" @click="setView('front')">正面</button>
          <button type="button" @click="setView('back')">背面</button>
        </div>
      </header>

      <div class="skin-stage-card__viewport">
        <SkinPreview3D ref="preview3d" :skin="stageSkin" :cape="stageCape" :active="client.activeNav.value === 'skins'" />
        <div v-if="previewLoadingId" class="skin-stage-card__loading" role="status">
          <span class="skin-spinner" aria-hidden="true" />
          <span>读取皮肤贴图</span>
        </div>
        <div class="skin-stage-card__avatar" :title="`${stageSkin.name} 头像预览`" :aria-label="`${stageSkin.name} 头像预览`">
          <SkinFace :skin="stageSkin" />
        </div>
      </div>

      <div class="skin-stage-card__identity">
        <h2 :title="stageTitle">{{ stageTitle }}</h2>
        <p :title="stageMeta">
          <span>{{ stageMeta }}</span>
        </p>
      </div>

      <button
        class="skin-use-button"
        type="button"
        :disabled="stageActionDisabled"
        @click="activeTab === 'capes' ? useCape() : usePreview()"
      >
        <AclIcon :name="(activeTab === 'capes' ? capeIsCurrent : previewIsCurrent) ? 'checkmark_16_regular' : 'arrow_download_24_regular'" :size="15" />
        <span>{{ stageActionLabel }}</span>
      </button>

      <div class="skin-stage-card__links">
        <template v-if="activeTab === 'capes'">
          <button v-if="capeScope === 'offline'" type="button" class="skin-link-button" @click="openCapeDialog">
            <AclIcon name="add_20_regular" :size="14" />
            <span>导入披风</span>
          </button>
          <button v-else-if="capeScope === 'official' && officialCapeEdition === 'java'" type="button" class="skin-link-button" @click="refreshOfficialProfile">
            <AclIcon name="arrow_clockwise_20_regular" :size="14" />
            <span>同步</span>
          </button>
        </template>
        <template v-else>
          <button v-if="previewSourceUrl" type="button" class="skin-link-button" @click="openSource">
            <AclIcon name="globe_20_regular" :size="14" />
            <span>打开来源</span>
          </button>
          <button v-if="activeTab === 'mine' && mineScope === 'microsoft'" type="button" class="skin-link-button" :disabled="!isOnline" @click="refreshOfficialProfile">
            <AclIcon name="arrow_clockwise_20_regular" :size="14" />
            <span>同步</span>
          </button>
          <button v-else type="button" class="skin-link-button" @click="openImportDialog">
            <AclIcon name="add_20_regular" :size="14" />
            <span>导入皮肤</span>
          </button>
        </template>
      </div>

    </aside>

    <div class="skin-browser">
      <header class="skin-browser__top">
        <div class="skin-browser__title">
          <h1 class="skin-browser__heading">皮肤库</h1>
        </div>
        <div class="skin-browser__controls">
          <div class="skin-tabs" role="tablist" aria-label="皮肤来源">
            <button
              type="button"
              role="tab"
              :aria-selected="activeTab === 'library'"
              :class="{ 'is-active': activeTab === 'library' }"
              @click="activeTab = 'library'"
            >
              皮肤站
            </button>
            <button
              type="button"
              role="tab"
              :aria-selected="activeTab === 'official'"
              :class="{ 'is-active': activeTab === 'official' }"
              @click="activeTab = 'official'"
            >
              官方
            </button>
            <button
              type="button"
              role="tab"
              :aria-selected="activeTab === 'mine'"
              :class="{ 'is-active': activeTab === 'mine' }"
              @click="activeTab = 'mine'"
            >
              我的
            </button>
            <button
              type="button"
              role="tab"
              :aria-selected="activeTab === 'capes'"
              :class="{ 'is-active': activeTab === 'capes' }"
              @click="activeTab = 'capes'"
            >
              披风
            </button>
          </div>
          <button v-if="(activeTab !== 'mine' || mineScope === 'offline') && (activeTab !== 'capes' || capeScope === 'offline')" class="skin-import-button" type="button" @click="activeTab === 'capes' ? openCapeDialog() : openImportDialog()">
            <AclIcon name="add_20_regular" :size="14" />
            <span>{{ activeTab === 'capes' ? '导入披风' : '导入皮肤' }}</span>
          </button>
        </div>
      </header>

      <div v-if="activeTab === 'library' && !showLibraryLoading" class="skin-search-row">
        <div class="skin-feed-tabs" role="tablist" aria-label="皮肤站榜单">
          <button
            type="button"
            role="tab"
            :aria-selected="libraryMode === 'recommend'"
            :class="{ 'is-active': libraryMode === 'recommend' }"
            @click="switchLibraryMode('recommend')"
          >
            推荐
          </button>
          <button
            type="button"
            role="tab"
            :aria-selected="libraryMode === 'all'"
            :class="{ 'is-active': libraryMode === 'all' }"
            @click="switchLibraryMode('all')"
          >
            全部
          </button>
        </div>
        <form class="skin-search" role="search" @submit.prevent="submitSearch">
          <svg class="skin-search__icon" viewBox="0 0 20 20" aria-hidden="true">
            <path d="M8.5 3a5.5 5.5 0 1 0 3.332 9.874l3.647 3.647a.75.75 0 1 0 1.06-1.06l-3.647-3.648A5.5 5.5 0 0 0 8.5 3ZM4 8.5a4.5 4.5 0 1 1 9 0 4.5 4.5 0 0 1-9 0Z" />
          </svg>
          <input
            v-model="searchInput"
            type="search"
            placeholder="搜索皮肤"
            aria-label="搜索皮肤站皮肤"
            autocomplete="off"
            spellcheck="false"
          />
          <button v-if="searchInput" type="button" class="skin-search__clear" aria-label="清空搜索" @click="clearSearch">
            <AclIcon name="dismiss_16_regular" :size="13" />
          </button>
          <button type="submit" class="skin-search__submit">搜索</button>
        </form>
      </div>

      <div v-if="activeTab === 'library' && !libraryOffline && !libraryError && !showLibraryLoading" class="skin-model-filters" role="group" aria-label="皮肤模型筛选">
        <button
          v-for="item in libraryFilters"
          :key="item.id"
          type="button"
          class="skin-model-filter"
          :class="{ 'is-active': libraryFilter === item.id }"
          :aria-pressed="libraryFilter === item.id"
          @click="libraryFilter = item.id"
        >
          {{ item.label }}
        </button>
        <AclSelect
          v-if="libraryMode === 'all'"
          class="skin-sort-select"
          :model-value="librarySort"
          :options="librarySortOptions"
          prefix="排序"
          label="皮肤排序"
          auto
          @update:model-value="onLibrarySortChange"
        />
        <span v-if="libraryCountText" class="skin-filter-count">{{ libraryCountText }}</span>
      </div>

      <div v-if="statusMessage" class="skin-status" :class="{ 'is-error': statusError }" role="status">
        <AclIcon :name="statusError ? 'info_16_regular' : 'checkmark_16_regular'" :size="14" />
        <span>{{ statusMessage }}</span>
      </div>
      <div v-if="previewError && !statusMessage" class="skin-status is-error" role="alert">
        <AclIcon name="info_16_regular" :size="14" />
        <span>{{ previewError }}</span>
      </div>

      <div ref="resultsRef" class="skin-results" :class="{ 'is-library': activeTab === 'library' }">
        <template v-if="activeTab === 'library'">
          <div v-if="libraryOffline" class="skin-empty skin-empty--offline" role="alert">
            <span class="skin-empty__icon"><AclIcon name="globe_20_regular" :size="24" /></span>
            <strong>当前无网络</strong>
            <button type="button" class="skin-empty__action" @click="retryLibrary">重试</button>
          </div>

          <div v-else-if="libraryError" class="skin-empty skin-empty--error" role="alert">
            <span class="skin-empty__icon"><AclIcon name="info_16_regular" :size="24" /></span>
            <strong>加载失败</strong>
            <button type="button" class="skin-empty__action" @click="retryLibrary">重试</button>
          </div>

          <div v-else-if="libraryItems.length === 0" class="skin-empty">
            <span class="skin-empty__icon"><AclIcon name="globe_20_regular" :size="24" /></span>
            <strong>{{ libraryMode === 'recommend' ? '暂无皮肤' : '未找到皮肤' }}</strong>
            <button v-if="libraryMode === 'all' && searchQuery" type="button" class="skin-empty__action" @click="clearSearch">查看全部</button>
          </div>

          <div v-else-if="filteredLibraryItems.length === 0" class="skin-empty">
            <span class="skin-empty__icon"><AclIcon name="globe_20_regular" :size="24" /></span>
            <strong>没有符合条件的皮肤</strong>
            <button type="button" class="skin-empty__action" @click="libraryFilter = 'all'">查看全部</button>
          </div>

          <div v-else class="skin-grid">
            <button
              v-for="item in filteredLibraryItems"
              :key="item.id"
              class="skin-card"
              :class="{
                'is-selected': remoteIsSelected(item),
                'is-installed': Boolean(installedForRemoteId(item.id)),
              }"
              type="button"
              :aria-pressed="remoteIsSelected(item)"
              :aria-label="`预览 ${item.name}`"
              @click="selectRemote(item)"
            >
              <span class="skin-card__art" :style="artTint(item)">
                <img
                  v-if="thumbSources[item.id] && !thumbFailed[item.id]"
                  :src="thumbSources[item.id]"
                  :alt="`${item.name} 皮肤渲染图`"
                  loading="lazy"
                  decoding="async"
                  draggable="false"
                  @load="markThumbLoaded"
                  @error="markThumbFailed(item.id)"
                />
                <span class="skin-card__art-fallback" aria-hidden="true">{{ item.name.slice(0, 2).toUpperCase() }}</span>
                <span class="skin-card__model">{{ modelLabel(item.model) }}<template v-if="item.hd"> 高清</template></span>
                <span v-if="previewLoadingId === item.id" class="skin-card__loading" aria-hidden="true">
                  <span class="skin-spinner skin-spinner--small" />
                </span>
              </span>
              <span class="skin-card__copy">
                <span class="skin-card__name">
                  <strong :title="item.name">{{ item.name }}</strong>
                  <span v-if="installedForRemoteId(item.id)" class="skin-card__badge" :class="{ 'is-current': !isMicrosoftActive && installedForRemoteId(item.id)?.id === selectedId }">
                    <AclIcon name="checkmark_16_regular" :size="11" />
                    <span>{{ !isMicrosoftActive && installedForRemoteId(item.id)?.id === selectedId ? '使用中' : '已安装' }}</span>
                  </span>
                </span>
                <small>
                  <span>{{ authorName(item) }}</span>
                  <span>{{ formatNumber(item.likes ?? 0) }} 赞</span>
                </small>
              </span>
            </button>
          </div>
        </template>

        <template v-else-if="activeTab === 'official'">
          <div class="skin-grid skin-grid--official">
            <button
              v-if="isMicrosoftActive && microsoftSkinDisplay"
              class="skin-card skin-card--face skin-card--microsoft"
              :class="{ 'is-selected': previewIsCurrent }"
              type="button"
              :aria-pressed="previewIsCurrent"
              aria-label="预览当前微软皮肤"
              @click="previewOwnSkin(microsoftSkinDisplay)"
            >
              <span class="skin-card__face-art">
                <SkinFace :skin="microsoftSkinDisplay" />
              </span>
              <span class="skin-card__copy">
                <span class="skin-card__name">
                  <strong :title="microsoftSkinDisplay.name">{{ microsoftSkinDisplay.name }}</strong>
                  <span class="skin-card__badge is-current">
                    <AclIcon name="checkmark_16_regular" :size="11" />
                    <span>使用中</span>
                  </span>
                </span>
                <small>微软账号 {{ modelLabel(microsoftSkinDisplay.model) }}</small>
              </span>
            </button>
            <button
              v-for="skin in officialSkins"
              :key="skin.id"
              class="skin-card skin-card--face"
              :class="{ 'is-selected': previewOverride?.id === skin.id || (!isMicrosoftActive && !previewOverride && skin.id === selectedId) }"
              type="button"
              :aria-pressed="previewOverride?.id === skin.id || (!isMicrosoftActive && !previewOverride && skin.id === selectedId)"
              :aria-label="`预览 ${skin.name}`"
              @click="selectOfficialOrMine(skin)"
            >
              <span class="skin-card__face-art">
                <SkinFace :skin="skin" />
              </span>
              <span class="skin-card__copy">
                <span class="skin-card__name">
                  <strong>{{ skin.name }}</strong>
                  <span v-if="!isMicrosoftActive && skin.id === selectedId" class="skin-card__badge is-current">
                    <AclIcon name="checkmark_16_regular" :size="11" />
                    <span>使用中</span>
                  </span>
                </span>
                <small>Mojang，{{ modelLabel(skin.model) }}</small>
              </span>
            </button>
          </div>
        </template>

        <template v-else-if="activeTab === 'mine'">
          <div class="mine-toolbar">
            <div class="cape-scope" role="tablist" aria-label="我的皮肤类型">
              <button
                type="button"
                role="tab"
                :aria-selected="mineScope === 'microsoft'"
                :class="{ 'is-active': mineScope === 'microsoft' }"
                @click="mineScope = 'microsoft'"
              >
                微软皮肤
                <span>{{ microsoftSkinCount }}</span>
              </button>
              <button
                type="button"
                role="tab"
                :aria-selected="mineScope === 'offline'"
                :class="{ 'is-active': mineScope === 'offline' }"
                @click="mineScope = 'offline'"
              >
                离线皮肤
                <span>{{ mineSkins.length }}</span>
              </button>
            </div>
          </div>

          <template v-if="mineScope === 'offline'">
            <form class="skin-search mine-official-lookup" role="search" @submit.prevent="fetchOfflineOfficialSkin">
              <input
                v-model="officialLookupName"
                data-official-skin-username
                type="text"
                maxlength="16"
                placeholder="输入正版用户名"
                aria-label="输入正版用户名"
                autocomplete="off"
                spellcheck="false"
              />
              <button type="submit" :disabled="officialLookupBusy">{{ officialLookupBusy ? '获取中' : '获取皮肤' }}</button>
              <button type="button" :disabled="officialLookupSaving || !officialLookupResult" @click="saveOfflineOfficialSkin">
                {{ officialLookupSaving ? '保存中' : '保存到我的皮肤' }}
              </button>
            </form>
            <p v-if="officialLookupError" class="skin-form__error mine-official-lookup__error" role="alert">{{ officialLookupError }}</p>
            <div v-if="mineSkins.length === 0" class="skin-empty">
              <span class="skin-empty__icon"><AclIcon name="folder_open_20_regular" :size="24" /></span>
              <strong>暂无离线皮肤</strong>
              <button type="button" class="skin-empty__action" @click="openImportDialog">导入皮肤</button>
            </div>
            <div v-else class="skin-grid skin-grid--mine">
              <article
                v-for="skin in mineSkins"
                :key="skin.id"
                class="skin-own-card"
                :class="{ 'is-selected': previewOverride?.id === skin.id }"
              >
                <button
                  class="skin-own-card__select"
                  type="button"
                  :aria-pressed="previewOverride?.id === skin.id"
                  @click="selectOfficialOrMine(skin)"
                >
                  <span class="skin-card__face-art">
                    <SkinFace :skin="skin" />
                  </span>
                  <span class="skin-card__copy">
                    <span class="skin-card__name">
                      <strong>{{ skin.name }}</strong>
                      <span v-if="!isMicrosoftActive && skin.id === selectedId" class="skin-card__badge is-current">
                        <AclIcon name="checkmark_16_regular" :size="11" />
                        <span>使用中</span>
                      </span>
                    </span>
                    <small>{{ skin.source === 'library' ? skin.sourceLabel || '皮肤站' : skin.sourceLabel || '自定义导入' }} {{ modelLabel(skin.model) }}</small>
                  </span>
                </button>
                <div class="skin-own-card__tools">
                  <button type="button" @click="openEditDialog(skin)">编辑</button>
                  <button
                    type="button"
                    class="skin-own-card__remove"
                    :class="{ 'is-armed': pendingDeleteId === skin.id }"
                    :disabled="deletingId === skin.id"
                    @click="removeSkin(skin.id)"
                  >
                    {{ deletingId === skin.id ? '删除中' : pendingDeleteId === skin.id ? '确认删除' : '删除' }}
                  </button>
                </div>
              </article>
            </div>
          </template>

          <template v-else>
            <div class="cape-scope mine-edition" role="tablist" aria-label="微软皮肤细分">
              <button
                type="button"
                role="tab"
                :aria-selected="mineEdition === 'java'"
                :class="{ 'is-active': mineEdition === 'java' }"
                @click="setMineEdition('java')"
              >
                Java 皮肤
                <span>{{ microsoftSkinCount }}</span>
              </button>
              <button
                type="button"
                role="tab"
                :aria-selected="mineEdition === 'bedrock'"
                :class="{ 'is-active': mineEdition === 'bedrock' }"
                @click="setMineEdition('bedrock')"
              >
                基岩皮肤
                <span>{{ bedrockSkinPacks.length }}</span>
              </button>
            </div>

            <template v-if="mineEdition === 'java'">
              <div v-if="!microsoftLinked" class="skin-empty">
                <span class="skin-empty__icon"><AclIcon name="person_24_regular" :size="24" /></span>
                <strong>未登录微软账号</strong>
                <button type="button" class="skin-empty__action" @click="loginMicrosoftFromSkin()">登录</button>
              </div>
              <div v-else-if="!microsoftSkinDisplay" class="skin-empty">
                <span class="skin-empty__icon"><AclIcon name="person_24_regular" :size="24" /></span>
                <strong>未获取到皮肤</strong>
                <button type="button" class="skin-empty__action" @click="refreshOfficialProfile">同步</button>
              </div>
              <template v-else>
                <div class="bedrock-skin-bar">
                  <button type="button" class="skin-ghost-button" :disabled="!isOnline" @click="refreshOfficialProfile">
                    <AclIcon name="arrow_clockwise_20_regular" :size="13" />
                    <span>同步</span>
                  </button>
                </div>
                <div class="skin-grid skin-grid--official">
                  <button
                    class="skin-card skin-card--face skin-card--microsoft"
                    :class="{ 'is-selected': previewIsCurrent }"
                    type="button"
                    :aria-pressed="previewIsCurrent"
                    aria-label="预览当前微软皮肤"
                    @click="previewOwnSkin(microsoftSkinDisplay)"
                  >
                    <span class="skin-card__face-art">
                      <SkinFace :skin="microsoftSkinDisplay" />
                    </span>
                    <span class="skin-card__copy">
                      <span class="skin-card__name">
                        <strong :title="microsoftSkinDisplay.name">{{ microsoftSkinDisplay.name }}</strong>
                        <span v-if="isMicrosoftActive && previewIsCurrent" class="skin-card__badge is-current">
                          <AclIcon name="checkmark_16_regular" :size="11" />
                          <span>使用中</span>
                        </span>
                      </span>
                      <small>微软账号 {{ modelLabel(microsoftSkinDisplay.model) }}</small>
                    </span>
                  </button>
                  <button
                    v-for="skin in savedOfficialSkins"
                    :key="skin.id"
                    class="skin-card skin-card--face"
                    :class="{ 'is-selected': previewMatchesSkin(skin) }"
                    type="button"
                    :aria-pressed="previewMatchesSkin(skin)"
                    :aria-label="`预览微软皮肤 ${skin.name}`"
                    @click="previewOwnSkin(skin)"
                  >
                    <span class="skin-card__face-art">
                      <SkinFace :skin="skin" />
                    </span>
                    <span class="skin-card__copy">
                      <strong :title="skin.name">{{ skin.name }}</strong>
                      <small>已保存 {{ modelLabel(skin.model) }}</small>
                    </span>
                  </button>
                </div>
              </template>
            </template>

            <template v-else>
              <div class="bedrock-skin-bar">
                <button type="button" class="skin-ghost-button" :disabled="bedrockSkinLoading" @click="refreshBedrockSkins">
                  <AclIcon name="arrow_clockwise_20_regular" :size="13" />
                  <span>{{ bedrockSkinLoading ? '读取中' : '刷新' }}</span>
                </button>
              </div>
              <div class="skin-grid skin-grid--official">
                <article class="skin-card skin-card--bedrock" data-bedrock-local-skin>
                  <span class="skin-card__face-art"><SkinFace :skin="current" /></span>
                  <span class="skin-card__copy">
                    <span class="skin-card__name">
                      <strong>Java 同步皮肤</strong>
                      <span class="skin-card__badge is-current">
                        <AclIcon name="checkmark_16_regular" :size="11" />
                        <span>本地</span>
                      </span>
                    </span>
                    <small>基岩本地皮肤包 ACL-Local，无需登录微软账号；在基岩更衣室选择，受信任皮肤服务器可能忽略本地皮肤</small>
                  </span>
                </article>
              </div>
              <p v-if="bedrockSkinError" class="skin-form__error mine-official-lookup__error" role="alert">{{ bedrockSkinError }}</p>
              <div v-if="bedrockSkinLoading && bedrockSkinPacks.length === 0" class="skin-empty">
                <span class="spinner" aria-hidden="true"></span>
                <strong>正在读取基岩皮肤</strong>
              </div>
              <div v-else-if="bedrockSkinPacks.length === 0" class="skin-empty">
                <span class="skin-empty__icon"><AclIcon name="person_24_regular" :size="24" /></span>
                <strong>暂无额外基岩皮肤包</strong>
                <small>可在基岩资源中心的“我的资源”导入皮肤包，进入游戏更衣室使用</small>
              </div>
              <div v-else class="skin-grid skin-grid--official">
                <article v-for="pack in bedrockSkinPacks" :key="pack.id" class="skin-card skin-card--bedrock">
                  <span class="skin-card__face-art skin-card__pack-icon">
                    <img v-if="pack.icon" :src="pack.icon" :alt="pack.name" loading="lazy" />
                    <AclIcon v-else name="person_24_regular" :size="28" />
                  </span>
                  <span class="skin-card__copy">
                    <span class="skin-card__name">
                      <strong :title="pack.name">{{ pack.name }}</strong>
                      <span class="skin-card__badge is-current">
                        <AclIcon name="checkmark_16_regular" :size="11" />
                        <span>已安装</span>
                      </span>
                    </span>
                    <small>{{ pack.description || '基岩皮肤包' }}</small>
                  </span>
                </article>
              </div>
            </template>
          </template>
        </template>

        <template v-else>
          <div class="cape-toolbar">
            <div class="cape-scope" role="tablist" aria-label="披风模式">
              <button
                type="button"
                role="tab"
                :aria-selected="capeScope === 'official'"
                :class="{ 'is-active': capeScope === 'official' }"
                @click="setCapeScope('official')"
              >
                微软披风
              </button>
              <button
                type="button"
                role="tab"
                :aria-selected="capeScope === 'offline'"
                :class="{ 'is-active': capeScope === 'offline' }"
                @click="setCapeScope('offline')"
              >
                离线披风
              </button>
              <button
                type="button"
                role="tab"
                :aria-selected="capeScope === 'littleskin'"
                :class="{ 'is-active': capeScope === 'littleskin' }"
                @click="setCapeScope('littleskin')"
              >
                LittleSkin 披风
              </button>
            </div>
            <span class="skin-filter-count">{{ capeCountText }}</span>
          </div>
          <p class="cape-requirement">披风显示需含模组加载器的版本</p>

          <div v-if="capeScope === 'littleskin'" class="cape-browser-bar">
            <div class="skin-feed-tabs" role="tablist" aria-label="LittleSkin 披风榜单">
              <button
                type="button"
                role="tab"
                :aria-selected="littleCapesMode === 'recommend'"
                :class="{ 'is-active': littleCapesMode === 'recommend' }"
                @click="switchLittleCapeMode('recommend')"
              >
                推荐
              </button>
              <button
                type="button"
                role="tab"
                :aria-selected="littleCapesMode === 'all'"
                :class="{ 'is-active': littleCapesMode === 'all' }"
                @click="switchLittleCapeMode('all')"
              >
                全部
              </button>
            </div>
            <form class="skin-search cape-search" role="search" @submit.prevent="submitLittleCapeSearch">
              <svg class="skin-search__icon" viewBox="0 0 20 20" aria-hidden="true">
                <path d="M8.5 3a5.5 5.5 0 1 0 3.332 9.874l3.647 3.647a.75.75 0 1 0 1.06-1.06l-3.647-3.648A5.5 5.5 0 0 0 8.5 3ZM4 8.5a4.5 4.5 0 1 1 9 0 4.5 4.5 0 0 1-9 0Z" />
              </svg>
              <input
                v-model="littleCapesQueryInput"
                type="search"
                placeholder="搜索 LittleSkin 披风"
                aria-label="搜索 LittleSkin 披风"
                autocomplete="off"
                spellcheck="false"
              />
              <button v-if="littleCapesQueryInput" type="button" class="skin-search__clear" aria-label="清空搜索" @click="clearLittleCapeSearch">
                <AclIcon name="dismiss_16_regular" :size="13" />
              </button>
              <button type="submit" class="skin-search__submit">搜索</button>
            </form>
            <AclSelect
              v-if="littleCapesMode === 'all'"
              class="skin-sort-select"
              :model-value="littleCapesSort"
              :options="capeSortOptions"
              prefix="排序"
              label="披风排序"
              auto
              @update:model-value="onLittleCapeSortChange"
            />
          </div>

          <template v-if="capeScope === 'official'">
            <div class="cape-scope mine-edition cape-official-editions" role="tablist" aria-label="微软披风细分">
              <button
                type="button"
                role="tab"
                :aria-selected="officialCapeEdition === 'java'"
                :class="{ 'is-active': officialCapeEdition === 'java' }"
                @click="setOfficialCapeEdition('java')"
              >
                Java 披风
              </button>
              <button
                type="button"
                role="tab"
                :aria-selected="officialCapeEdition === 'bedrock'"
                :class="{ 'is-active': officialCapeEdition === 'bedrock' }"
                @click="setOfficialCapeEdition('bedrock')"
              >
                基岩披风
              </button>
            </div>
            <template v-if="officialCapeEdition === 'bedrock'">
              <div v-if="!microsoftLinked" class="skin-empty">
                <span class="skin-empty__icon"><AclIcon name="person_24_regular" :size="24" /></span>
                <strong>未登录微软账号</strong>
                <button type="button" class="skin-empty__action" @click="loginMicrosoftFromSkin()">登录</button>
              </div>
              <div v-else class="skin-empty cape-bedrock-account">
                <span class="skin-empty__icon"><AclIcon name="person_24_regular" :size="24" /></span>
                <strong>已登录正版账户 · {{ client.accounts.value.microsoft.account?.name || '微软账号' }}</strong>
                <p class="cape-requirement">这里只显示登录后的正版账户状态，不放置任何内置或离线披风。基岩版商城披风与角色创建器 3D 装饰由游戏内更衣室管理，启动器不会伪造列表。</p>
                <p class="cape-requirement">需要 Java 与基岩通用的离线披风，请切换到「离线披风」选项卡选择或导入。</p>
                <button type="button" class="skin-empty__action" @click="refreshOfficialProfile()">刷新正版账户</button>
              </div>
            </template>
            <div v-else-if="!microsoftLinked" class="skin-empty">
              <span class="skin-empty__icon"><AclIcon name="person_24_regular" :size="24" /></span>
              <strong>未登录微软账号</strong>
              <button type="button" class="skin-empty__action" @click="loginMicrosoftFromSkin()">登录</button>
            </div>
            <div v-else class="cape-grid">
              <button
                type="button"
                class="cape-card"
                :class="{ 'is-selected': capeIsCurrent && !previewCape?.id }"
                :aria-pressed="capeIsCurrent && !previewCape?.id"
                @click="previewNoCape"
              >
                <span class="cape-card__art cape-card__art--none"><AclIcon name="dismiss_16_regular" :size="22" /></span>
                <span class="cape-card__copy">
                  <strong>不使用披风</strong>
                  <small>无披风</small>
                </span>
              </button>
              <button
                v-for="cape in microsoftCapes"
                :key="cape.id"
                type="button"
                class="cape-card"
                :class="{ 'is-selected': previewCape?.id === cape.id }"
                :aria-pressed="previewCape?.id === cape.id"
                :aria-label="`预览 ${cape.alias || '披风'}`"
                @click="previewCapeItem(cape)"
              >
                <span class="cape-card__art">
                  <span
                    v-if="microsoftCapeSrc(cape)"
                    class="cape-face"
                    :style="{ backgroundImage: `url(&quot;${microsoftCapeSrc(cape)}&quot;)` }"
                    role="img"
                    :aria-label="cape.alias || '披风'"
                  />
                  <AclIcon v-else-if="microsoftCapeFailedFor(cape)" name="image_multiple_24_regular" :size="22" />
                  <span v-else class="skin-spinner skin-spinner--small" aria-hidden="true" />
                </span>
                <span class="cape-card__copy">
                  <strong>{{ cape.alias || '披风' }}</strong>
                  <small>{{ cape.active ? '当前' : '未使用' }}</small>
                </span>
              </button>
            </div>
          </template>

          <template v-else-if="capeScope === 'littleskin'">
            <div v-if="littleCapesLoading && littleCapes.length === 0" class="skin-empty">
              <span class="skin-spinner" />
              <strong>正在加载 LittleSkin 披风</strong>
            </div>
            <div v-else-if="littleCapesError" class="skin-empty skin-empty--error" role="alert">
              <span class="skin-empty__icon"><AclIcon name="info_16_regular" :size="24" /></span>
              <strong>加载失败</strong>
              <button type="button" class="skin-empty__action" @click="loadLittleCapes(true)">重试</button>
            </div>
            <div v-else-if="littleCapes.length === 0" class="skin-empty">
              <span class="skin-empty__icon"><AclIcon name="globe_20_regular" :size="24" /></span>
              <strong>暂无披风</strong>
            </div>
            <template v-else>
              <div class="cape-grid">
                <button
                  type="button"
                  class="cape-card"
                  :class="{ 'is-selected': capeIsCurrent && !previewCape?.id }"
                  :aria-pressed="capeIsCurrent && !previewCape?.id"
                  @click="previewNoCape"
                >
                  <span class="cape-card__art cape-card__art--none"><AclIcon name="dismiss_16_regular" :size="22" /></span>
                  <span class="cape-card__copy">
                    <strong>不使用披风</strong>
                    <small>无披风</small>
                  </span>
                </button>
                <button
                  v-for="cape in littleCapes"
                  :key="cape.id"
                  type="button"
                  class="cape-card"
                  :class="{ 'is-selected': previewCape?.id === `littleskin:${cape.id}` }"
                  :aria-pressed="previewCape?.id === `littleskin:${cape.id}`"
                  :aria-label="`预览 ${cape.name || '披风'}`"
                  @click="previewLittleCape(cape)"
                >
                  <span class="cape-card__art">
                    <img
                      :class="cape.render_url ? 'is-render-preview' : 'is-full-cape'"
                      :src="cape.render_url || cape.skin_png_url"
                      :alt="cape.name || '披风'"
                      draggable="false"
                      loading="lazy"
                    />
                  </span>
                  <span class="cape-card__copy">
                    <strong>{{ cape.name || '披风' }}</strong>
                    <small>{{ typeof cape.author === 'string' ? cape.author : cape.author?.username || 'LittleSkin' }} · {{ formatNumber(cape.likes ?? 0) }} 收藏</small>
                  </span>
                </button>
              </div>
              <div v-if="littleCapesMode === 'all'" class="skin-library-pager">
                <PagerBar
                  :page="littleCapesPage"
                  :pages="littleCapesPages"
                  :disabled="littleCapesLoading"
                  @update:page="goLittleCapePage"
                />
              </div>
            </template>
          </template>

          <template v-else>
            <p class="cape-requirement">离线披风由 Java 与基岩本地皮肤包共用；内置与导入的披风都会同步到两端。</p>
            <div class="cape-grid">
              <button
                type="button"
                class="cape-card"
                :class="{ 'is-selected': capeIsCurrent && !previewCape?.id }"
                :aria-pressed="capeIsCurrent && !previewCape?.id"
                @click="previewNoCape"
              >
                <span class="cape-card__art cape-card__art--none"><AclIcon name="dismiss_16_regular" :size="22" /></span>
                <span class="cape-card__copy">
                  <strong>不使用披风</strong>
                  <small>无披风</small>
                </span>
              </button>
              <article
                v-for="cape in offlineCapes"
                :key="cape.id"
                class="cape-card cape-card--offline"
                :class="{ 'is-selected': previewCape?.id === cape.id }"
              >
                <button type="button" class="cape-card__select" :aria-pressed="previewCape?.id === cape.id" @click="previewCapeItem(cape)">
                  <span class="cape-card__art">
                    <span class="cape-face" :style="{ backgroundImage: `url(&quot;${cape.url}&quot;)` }" role="img" :aria-label="cape.name" />
                  </span>
                  <span class="cape-card__copy">
                    <strong>{{ cape.name }}</strong>
                    <small>{{ client.config.value.capeId === cape.id ? '当前 · 双端通用' : cape.builtin ? '内置 · 双端通用' : '自定义 · 双端通用' }}</small>
                  </span>
                </button>
                <button
                  v-if="cape.editable"
                  type="button"
                  class="cape-card__remove"
                  aria-label="删除自定义披风"
                  @click="removeCape(cape)"
                >
                  <AclIcon name="subtract_16_regular" :size="13" />
                </button>
              </article>
            </div>
          </template>
        </template>
      </div>

      <footer v-if="activeTab === 'library' && libraryMode === 'all' && !libraryOffline && !libraryError && libraryItems.length > 0" class="skin-library-pager">
        <PagerBar :page="libraryPage" :pages="libraryPages" :disabled="libraryLoading" @update:page="goLibraryPage" />
      </footer>
    </div>

    <Teleport to="body">
      <div v-if="dialogMode" class="skin-modal" role="presentation" @click.self="closeDialog">
        <section class="skin-dialog" role="dialog" aria-modal="true" :aria-label="dialogTitle">
          <header class="skin-dialog__head">
            <div>
              <h2>{{ dialogTitle }}</h2>
              <p v-if="dialogMode === 'import'">PNG 64x64 或 64x32 最大 512 KB</p>
            </div>
            <button type="button" class="skin-dialog__close" aria-label="关闭" :disabled="formBusy" @click="closeDialog">
              <AclIcon name="dismiss_16_regular" :size="15" />
            </button>
          </header>

          <div class="skin-dialog__body">
            <div class="skin-dialog__preview">
              <SkinPreview3D v-if="modalPreviewSkin.texture" :key="modalPreviewSkin.texture" :skin="modalPreviewSkin" compact />
              <span v-if="!modalPreviewSkin.texture" class="skin-dialog__preview-empty">选择 PNG 后预览</span>
            </div>
            <form class="skin-form" @submit.prevent="submitDialog">
              <div v-if="dialogMode === 'import'" class="skin-lookup">
                <span class="skin-lookup__label">获取正版皮肤</span>
                <div class="skin-lookup__row">
                  <input v-model="lookupUsername" type="text" maxlength="16" placeholder="输入正版用户名" autocomplete="off" spellcheck="false" @keydown.enter.prevent="lookupSkinByUsername" />
                  <button type="button" :disabled="lookupBusy" @click="lookupSkinByUsername">{{ lookupBusy ? '获取中' : '获取' }}</button>
                </div>
                <p v-if="lookupError" class="skin-form__error" role="alert">{{ lookupError }}</p>
              </div>
              <label v-if="dialogMode === 'import'" class="skin-dropzone">
                <input type="file" accept="image/png,.png" @change="handleFile" />
                <span class="skin-dropzone__icon"><AclIcon name="arrow_download_24_regular" :size="18" /></span>
                <span class="skin-dropzone__copy">
                  <strong>{{ formFileName || '选择 PNG 皮肤文件' }}</strong>
                  <small v-if="formResolution">原图 {{ formResolution }} 转为 64x64</small>
                </span>
              </label>

              <label class="skin-field">
                <span>皮肤名称</span>
                <input v-model="formName" type="text" maxlength="16" placeholder="最多 16 个字符" autocomplete="off" />
              </label>

              <div class="skin-field">
                <span>手臂模型</span>
                <div class="skin-model-choice" role="group" aria-label="选择皮肤手臂模型">
                  <button type="button" :class="{ 'is-active': formModel === 'wide' }" :aria-pressed="formModel === 'wide'" @click="formModel = 'wide'">
                    宽臂
                  </button>
                  <button type="button" :class="{ 'is-active': formModel === 'slim' }" :aria-pressed="formModel === 'slim'" @click="formModel = 'slim'">
                    细臂
                  </button>
                </div>
              </div>

              <p v-if="formError" class="skin-form__error" role="alert">{{ formError }}</p>

              <footer class="skin-form__actions">
                <button type="button" class="skin-button-ghost" :disabled="formBusy" @click="closeDialog">取消</button>
                <button type="submit" class="skin-button-primary" :disabled="formBusy || (dialogMode === 'import' && !formDataUrl)">
                  {{ formBusy ? '处理中' : dialogMode === 'edit' ? '保存修改' : '导入并使用' }}
                </button>
              </footer>
            </form>
          </div>
        </section>
      </div>
    </Teleport>

    <Teleport to="body">
      <div v-if="capeDialogOpen" class="skin-modal" role="presentation" @click.self="closeCapeDialog">
        <section class="skin-dialog cape-dialog" role="dialog" aria-modal="true" aria-label="导入离线披风">
          <header class="skin-dialog__head">
            <div>
              <h2>导入离线披风</h2>
              <p>PNG 64x32 或同比例高清，最大 2 MB</p>
            </div>
            <button type="button" class="skin-dialog__close" aria-label="关闭" :disabled="capeFormBusy" @click="closeCapeDialog">
              <AclIcon name="dismiss_16_regular" :size="15" />
            </button>
          </header>
          <div class="skin-dialog__body">
            <div class="skin-dialog__preview">
              <SkinPreview3D
                v-if="capeFormDataUrl"
                :key="`${current.id}-${capeFormDataUrl}`"
                :skin="current"
                :cape="{ id: 'cape-preview', name: capeFormName || '披风预览', url: capeFormDataUrl }"
                compact
              />
              <span v-else class="cape-dialog__flat-preview">选择 PNG 后预览披风</span>
            </div>
            <form class="skin-form" @submit.prevent="submitCapeDialog">
              <label class="skin-dropzone">
                <input type="file" accept="image/png,.png" @change="handleCapeFile" />
                <span class="skin-dropzone__icon"><AclIcon name="arrow_download_24_regular" :size="18" /></span>
                <span class="skin-dropzone__copy">
                  <strong>{{ capeFormFileName || '选择 PNG 披风文件' }}</strong>
                  <small>64x32 PNG</small>
                </span>
              </label>
              <label class="skin-field">
                <span>披风名称</span>
                <input v-model="capeFormName" type="text" maxlength="16" placeholder="最多 16 个字符" autocomplete="off" />
              </label>
              <p v-if="capeFormError" class="skin-form__error" role="alert">{{ capeFormError }}</p>
              <footer class="skin-form__actions">
                <button type="button" class="skin-button-ghost" :disabled="capeFormBusy" @click="closeCapeDialog">取消</button>
                <button type="submit" class="skin-button-primary" :disabled="capeFormBusy || !capeFormDataUrl">
                  {{ capeFormBusy ? '处理中' : '导入披风' }}
                </button>
              </footer>
            </form>
          </div>
        </section>
      </div>
    </Teleport>
    <MicrosoftDeviceDialog
      :open="microsoftDevice.open.value"
      :device="microsoftDevice.device.value"
      :waiting="microsoftDevice.waiting.value"
      :error="microsoftDevice.error.value"
      :copied="microsoftDevice.copied.value"
      :opening-browser="microsoftDevice.openingBrowser.value"
      @copy="microsoftDevice.copyCode"
      @reopen="microsoftDevice.reopen"
      @cancel="microsoftDevice.cancel"
      @retry="microsoftDevice.retry"
    />
  </section>
</template>

<style scoped>
.skin-lookup {
  display: flex;
  flex-direction: column;
  gap: 6px;
}

.skin-lookup__label {
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 600;
}

.skin-lookup__row {
  display: flex;
  gap: 8px;
}

.skin-lookup__row input {
  flex: 1;
  min-width: 0;
  height: 34px;
  padding: 0 11px;
  border: 1px solid var(--border-strong);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text);
  font-size: 12.5px;
  outline: none;
}

.skin-lookup__row input:focus {
  border-color: var(--accent);
}

.skin-lookup__row button {
  height: 34px;
  padding: 0 15px;
  border-radius: 9px;
  background: var(--accent);
  color: #fff;
  font-size: 12px;
  font-weight: 680;
}

.skin-lookup__row button:disabled {
  opacity: 0.6;
}

.skins-page {
  display: grid;
  grid-template-columns: 268px minmax(0, 1fr);
  gap: 20px;
  height: 100%;
  padding: 10px clamp(24px, 3.4vw, 44px) 6px;
}

.skins-page.is-page-loading {
  grid-template-columns: minmax(0, 1fr);
}

.skins-page.is-page-loading > .skin-stage-card,
.skins-page.is-page-loading > .skin-browser {
  display: none;
}

.skin-page-loading {
  display: flex;
  grid-column: 1 / -1;
  min-height: 0;
  height: 100%;
}

.skin-stage-card {
  display: flex;
  flex-direction: column;
  align-self: start;
  min-height: 0;
  padding: 14px;
  border: 1px solid var(--border);
  border-radius: 18px;
  background: var(--surface);
  box-shadow: 0 18px 42px -34px var(--shadow);
}

.skin-stage-card__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
}

.skin-stage-card__eyebrow {
  color: var(--text-2);
  font-size: 11px;
  font-weight: 700;
  letter-spacing: 0.04em;
}

.skin-stage-card__views {
  display: inline-flex;
  gap: 2px;
  padding: 2px;
  border-radius: 7px;
  background: var(--surface-2);
}

.skin-stage-card__views button {
  height: 23px;
  padding: 0 8px;
  border-radius: 5px;
  color: var(--text-3);
  font-size: 10.5px;
  font-weight: 620;
  transition: background 120ms ease, color 120ms ease;
}

.skin-stage-card__views button:hover {
  background: var(--surface);
  color: var(--text);
}

.skin-stage-card__viewport {
  position: relative;
  height: clamp(236px, 38vh, 304px);
  margin-top: 4px;
  overflow: hidden;
  border-radius: 13px;
  background:
    radial-gradient(circle at 50% 38%, color-mix(in srgb, var(--accent) 7%, transparent), transparent 58%),
    linear-gradient(160deg, var(--surface-2), color-mix(in srgb, var(--surface-2) 68%, var(--surface)));
}

.skin-stage-card__loading {
  position: absolute;
  inset: 0;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 8px;
  background: color-mix(in srgb, var(--surface) 74%, transparent);
  color: var(--text-2);
  font-size: 11px;
  font-weight: 600;
}

.skin-stage-card__identity {
  padding: 12px 2px 0;
}

.skin-stage-card__identity h2 {
  display: -webkit-box;
  overflow: hidden;
  color: var(--text);
  font-family: var(--font-display);
  font-size: 19px;
  font-weight: 790;
  line-height: 1.22;
  letter-spacing: -0.03em;
  overflow-wrap: anywhere;
  -webkit-box-orient: vertical;
  -webkit-line-clamp: 2;
}

.skin-stage-card__identity p {
  overflow: hidden;
  margin-top: 5px;
  color: var(--text-3);
  font-size: 11px;
  font-weight: 540;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.skin-use-button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 7px;
  width: 100%;
  height: 38px;
  margin-top: 13px;
  border-radius: 9px;
  background: var(--accent);
  color: var(--accent-contrast);
  font-size: 12.5px;
  font-weight: 690;
  box-shadow: 0 10px 20px -14px var(--accent-strong);
  transition: background 140ms ease, transform 140ms var(--ease-out), opacity 140ms ease;
}

.skin-use-button:hover:not(:disabled) {
  background: var(--accent-strong);
}

.skin-use-button:active:not(:disabled) {
  transform: scale(0.985);
}

.skin-use-button:disabled {
  background: var(--surface-3);
  color: var(--text-2);
  box-shadow: none;
  cursor: default;
}

.skin-stage-card__links {
  display: flex;
  flex-wrap: wrap;
  gap: 6px 14px;
  margin-top: 11px;
  padding: 0 2px;
}

.skin-link-button {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  color: var(--text-2);
  font-size: 11px;
  font-weight: 610;
  transition: color 120ms ease;
}

.skin-link-button:hover {
  color: var(--accent-strong);
}


.skin-browser {
  display: flex;
  flex-direction: column;
  min-width: 0;
  min-height: 0;
}

.skin-browser__top {
  display: flex;
  align-items: flex-end;
  justify-content: space-between;
  gap: 14px;
  flex: 0 0 auto;
}

.skin-browser__title {
  min-width: 0;
}

.skin-browser__heading {
  color: var(--text);
  font-family: var(--font-display);
  font-size: 23px;
  font-weight: 790;
  line-height: 1.1;
  letter-spacing: -0.035em;
}

.skin-browser__title p {
  margin-top: 5px;
  color: var(--text-3);
  font-size: 11px;
  line-height: 1.5;
}

.skin-browser__controls {
  display: flex;
  align-items: center;
  gap: 8px;
  flex: 0 0 auto;
}

.skin-tabs {
  display: inline-flex;
  padding: 3px;
  border-radius: 9px;
  background: var(--segmented-bg);
}

.skin-tabs button {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  height: 29px;
  padding: 0 11px;
  border-radius: 7px;
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 640;
  white-space: nowrap;
  transition: background 140ms ease, color 140ms ease, box-shadow 140ms ease;
}

.skin-tabs button span {
  color: var(--text-3);
  font-size: 10px;
  font-variant-numeric: tabular-nums;
}

.skin-tabs button:hover {
  color: var(--text);
}

.skin-tabs button.is-active {
  background: var(--segmented-thumb);
  color: var(--text);
  box-shadow: 0 1px 4px var(--shadow-soft);
}

.skin-tabs button.is-active span {
  color: var(--accent-strong);
}

.skin-import-button {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  height: 35px;
  padding: 0 11px;
  border: 1px solid var(--border-strong);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text);
  font-size: 11.5px;
  font-weight: 650;
  transition: background 120ms ease, border-color 120ms ease;
}

.skin-import-button:hover {
  background: var(--surface-2);
  border-color: color-mix(in srgb, var(--accent) 35%, var(--border));
}

.skin-search-row {
  display: flex;
  align-items: center;
  gap: 10px;
  flex: 0 0 auto;
  margin-top: 11px;
}

.skin-search {
  position: relative;
  display: flex;
  align-items: center;
  flex: 1;
  height: 36px;
  min-width: 0;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface);
  transition: border-color 140ms ease, box-shadow 140ms ease;
}

.skin-search:focus-within {
  border-color: color-mix(in srgb, var(--accent) 62%, var(--border));
  box-shadow: 0 0 0 3px color-mix(in srgb, var(--accent) 11%, transparent);
}

.skin-search__icon {
  width: 16px;
  height: 16px;
  flex: 0 0 16px;
  margin-left: 11px;
  fill: var(--text-3);
}

.skin-search input {
  flex: 1;
  width: 100%;
  height: 100%;
  min-width: 0;
  padding: 0 8px;
  border: 0;
  background: transparent;
  color: var(--text);
  font-size: 12px;
  outline: none;
}

.skin-search input::placeholder {
  color: var(--text-3);
}

.skin-search input::-webkit-search-cancel-button {
  display: none;
}

.skin-search__clear {
  display: grid;
  place-items: center;
  width: 24px;
  height: 24px;
  border-radius: 50%;
  color: var(--text-3);
}

.skin-search__clear:hover {
  background: var(--surface-2);
  color: var(--text);
}

.skin-search__submit {
  height: 28px;
  margin-right: 3px;
  padding: 0 12px;
  border-radius: 7px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 11px;
  font-weight: 680;
  transition: background 120ms ease;
}

.skin-search__submit:hover {
  background: var(--accent-soft-2);
}

.skin-search-row__meta {
  flex: 0 0 auto;
  color: var(--text-3);
  font-size: 10.5px;
  font-variant-numeric: tabular-nums;
  white-space: nowrap;
}

.skin-model-filters {
  display: flex;
  align-items: center;
  flex-wrap: wrap;
  gap: 6px;
  flex: 0 0 auto;
  margin-top: 9px;
}

.skin-model-filter {
  height: 27px;
  padding: 0 11px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 11px;
  font-weight: 600;
  transition: background 120ms ease, border-color 120ms ease, color 120ms ease;
}

.skin-model-filter:hover {
  border-color: color-mix(in srgb, var(--accent) 35%, var(--border));
  color: var(--text);
}

.skin-model-filter.is-active {
  border-color: color-mix(in srgb, var(--accent) 45%, var(--border));
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-weight: 680;
}

.skin-filter-count {
  margin-left: auto;
  color: var(--text-3);
  font-size: 10.5px;
  font-variant-numeric: tabular-nums;
  white-space: nowrap;
}

.cape-browser-bar {
  display: flex;
  align-items: center;
  flex-wrap: wrap;
  gap: 8px;
  margin: 0 2px 12px;
}

.cape-search {
  flex: 1 1 180px;
  min-width: 160px;
}

.cape-sort {
  display: flex;
  align-items: center;
  gap: 6px;
  flex: 0 0 auto;
}

.skin-load-more {
  display: flex;
  justify-content: center;
  padding: 14px 0 4px;
}

.skin-load-more .skin-ghost-button {
  height: 32px;
  padding: 0 18px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 11px;
  font-weight: 650;
}

.skin-load-more .skin-ghost-button:hover:not(:disabled) {
  background: var(--surface-2);
  color: var(--text);
}

.skin-load-more .skin-ghost-button:disabled {
  opacity: 0.5;
}

.skin-status {
  display: flex;
  align-items: center;
  gap: 7px;
  flex: 0 0 auto;
  margin-top: 9px;
  padding: 7px 10px;
  border: 1px solid color-mix(in srgb, var(--accent) 20%, var(--border));
  border-radius: 8px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 11px;
  font-weight: 600;
}

.skin-status.is-error {
  border-color: color-mix(in srgb, var(--danger) 24%, var(--border));
  background: var(--danger-soft);
  color: var(--danger);
}

.skin-results {
  flex: 1;
  min-height: 0;
  margin-top: 11px;
  padding: 1px 4px 8px 1px;
  overflow: auto;
  scrollbar-gutter: stable;
}

.skin-grid {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(132px, 1fr));
  gap: 11px;
  transition: opacity 150ms ease;
}

.skin-grid.is-refreshing {
  opacity: 0.56;
  pointer-events: none;
}

.skin-card {
  display: flex;
  flex-direction: column;
  min-width: 0;
  padding: 7px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface);
  text-align: left;
  transition:
    border-color 140ms ease,
    box-shadow 140ms ease,
    transform 150ms var(--ease-out),
    background 140ms ease;
}

.skin-card:hover {
  border-color: var(--border-strong);
  box-shadow: 0 12px 26px -22px var(--shadow);
  transform: translateY(-2px);
}

.skin-card.is-selected {
  border-color: var(--accent);
  background: color-mix(in srgb, var(--accent-soft) 36%, var(--surface));
  box-shadow: 0 0 0 2px color-mix(in srgb, var(--accent) 16%, transparent);
}

.skin-card__art {
  position: relative;
  display: grid;
  place-items: center;
  width: 100%;
  aspect-ratio: 1 / 0.92;
  overflow: hidden;
  border-radius: 8px;
  background:
    linear-gradient(145deg, color-mix(in srgb, var(--accent-soft) 55%, var(--surface-2)), var(--surface-2));
}

.skin-card__art img {
  position: relative;
  z-index: 1;
  width: 86%;
  height: 92%;
  object-fit: contain;
  opacity: 0;
  filter: drop-shadow(0 8px 7px color-mix(in srgb, var(--text) 12%, transparent));
  transition: transform 180ms var(--ease-out), opacity 180ms ease;
}

.skin-card__art img.is-loaded {
  opacity: 1;
}

.skin-card:hover .skin-card__art img {
  transform: scale(1.045);
}

.skin-card__art-fallback {
  position: absolute;
  color: color-mix(in srgb, var(--text-3) 62%, transparent);
  font-family: var(--font-display);
  font-size: 22px;
  font-weight: 760;
  letter-spacing: 0.03em;
}

.skin-card__art img.is-loaded ~ .skin-card__art-fallback {
  display: none;
}

.skin-card__model {
  position: absolute;
  top: 6px;
  left: 6px;
  padding: 2px 5px;
  border-radius: 5px;
  background: color-mix(in srgb, var(--surface) 86%, transparent);
  color: var(--text-2);
  font-size: 9px;
  font-weight: 650;
  line-height: 1.3;
}

.skin-card__name {
  display: flex;
  align-items: center;
  gap: 5px;
  min-width: 0;
}

.skin-card__name strong {
  flex: 1 1 auto;
  min-width: 0;
}

.skin-card__badge {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  gap: 3px;
  padding: 2px 5px;
  border-radius: 5px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 9px;
  font-weight: 660;
  line-height: 1.3;
  box-shadow: 0 2px 8px var(--shadow-soft);
}

.skin-card__badge.is-current {
  background: var(--accent);
  color: var(--accent-contrast);
}

.skin-card__loading {
  position: absolute;
  inset: 0;
  display: grid;
  place-items: center;
  background: color-mix(in srgb, var(--surface) 64%, transparent);
}

.skin-card__copy {
  display: flex;
  flex-direction: column;
  gap: 3px;
  min-width: 0;
  padding: 8px 2px 2px;
}

.skin-card__copy strong {
  overflow: hidden;
  color: var(--text);
  font-size: 11.5px;
  font-weight: 670;
  line-height: 1.35;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.skin-card__copy small {
  display: flex;
  align-items: center;
  gap: 4px;
  overflow: hidden;
  color: var(--text-3);
  font-size: 9.5px;
  font-weight: 520;
  line-height: 1.4;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.skin-card__copy small span:first-child {
  overflow: hidden;
  text-overflow: ellipsis;
}

.skin-card--face .skin-card__face-art,
.skin-own-card__select .skin-card__face-art {
  position: relative;
  display: grid;
  place-items: center;
  aspect-ratio: 1 / 0.92;
  border-radius: 8px;
  background:
    radial-gradient(circle at 50% 44%, color-mix(in srgb, var(--accent) 11%, transparent), transparent 64%),
    var(--surface-2);
}

.skin-card__face-art .skin-face {
  width: 58%;
  height: auto;
  aspect-ratio: 1;
  border-radius: 9px;
  box-shadow: 0 8px 18px -12px var(--shadow);
}

.skin-card.is-selected .skin-meta-dot {
  background: var(--accent);
}

.skin-own-card {
  display: flex;
  flex-direction: column;
  padding: 7px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface);
  transition: border-color 140ms ease, box-shadow 140ms ease, background 140ms ease;
}

.skin-own-card.is-selected {
  border-color: var(--accent);
  background: color-mix(in srgb, var(--accent-soft) 36%, var(--surface));
  box-shadow: 0 0 0 2px color-mix(in srgb, var(--accent) 16%, transparent);
}

.skin-own-card__select {
  display: flex;
  flex-direction: column;
  min-width: 0;
  text-align: left;
}

.skin-own-card__tools {
  display: flex;
  justify-content: flex-end;
  gap: 5px;
  margin-top: 7px;
  padding-top: 7px;
  border-top: 1px solid var(--border);
}

.skin-own-card__tools button {
  height: 24px;
  padding: 0 8px;
  border: 1px solid var(--border);
  border-radius: 6px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 10px;
  font-weight: 610;
  transition: background 120ms ease, color 120ms ease, border-color 120ms ease;
}

.skin-own-card__tools button:hover {
  background: var(--surface-2);
  color: var(--text);
}

.skin-own-card__tools .skin-own-card__remove:hover {
  border-color: color-mix(in srgb, var(--danger) 30%, var(--border));
  color: var(--danger);
}

.skin-own-card__tools .skin-own-card__remove.is-armed {
  border-color: var(--danger);
  background: var(--danger-soft);
  color: var(--danger);
}

.skin-empty {
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  min-height: 250px;
  padding: 26px;
  border: 1px dashed var(--border-strong);
  border-radius: 14px;
  background: color-mix(in srgb, var(--surface) 62%, transparent);
  text-align: center;
}

.skin-empty__icon {
  display: grid;
  place-items: center;
  width: 46px;
  height: 46px;
  margin-bottom: 10px;
  border-radius: 13px;
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.skin-empty strong {
  color: var(--text);
  font-size: 13px;
  font-weight: 700;
}

.skin-empty p {
  max-width: 340px;
  margin-top: 5px;
  color: var(--text-3);
  font-size: 11px;
  line-height: 1.6;
}

.skin-empty__action {
  height: 32px;
  margin-top: 12px;
  padding: 0 13px;
  border-radius: 8px;
  background: var(--accent);
  color: var(--accent-contrast);
  font-size: 11px;
  font-weight: 660;
}

.skin-empty__action:hover {
  background: var(--accent-strong);
}

.skin-pagination {
  display: flex;
  align-items: center;
  justify-content: space-between;
  flex: 0 0 auto;
  min-height: 35px;
  padding: 6px 2px 0;
  border-top: 1px solid var(--border);
  color: var(--text-3);
  font-size: 10.5px;
  font-variant-numeric: tabular-nums;
}

.skin-pagination__actions {
  display: flex;
  gap: 6px;
}

.skin-pagination__actions button {
  height: 26px;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: 7px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 620;
  transition: background 120ms ease, color 120ms ease;
}

.skin-pagination__actions button:hover:not(:disabled) {
  background: var(--surface-2);
  color: var(--text);
}

.skin-pagination__actions button:disabled {
  opacity: 0.4;
  cursor: default;
}

.skin-spinner {
  display: inline-block;
  width: 20px;
  height: 20px;
  border: 2px solid color-mix(in srgb, var(--accent) 24%, transparent);
  border-top-color: var(--accent);
  border-radius: 50%;
  animation: skin-spin 0.75s linear infinite;
}

.skin-spinner--small {
  width: 16px;
  height: 16px;
}

@keyframes skin-spin {
  to { transform: rotate(360deg); }
}

.skin-modal {
  position: fixed;
  inset: 0;
  z-index: 300;
  display: grid;
  place-items: center;
  padding: 24px;
  background: color-mix(in srgb, #0d1510 52%, transparent);
}

.skin-dialog {
  width: min(640px, 100%);
  overflow: hidden;
  border: 1px solid var(--border-strong);
  border-radius: 18px;
  background: var(--surface-overlay);
  box-shadow: 0 28px 70px -28px rgba(9, 18, 12, 0.55);
}

.skin-dialog__head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 16px;
  padding: 18px 20px 14px;
  border-bottom: 1px solid var(--border);
}

.skin-dialog__head h2 {
  color: var(--text);
  font-family: var(--font-display);
  font-size: 18px;
  font-weight: 780;
  letter-spacing: -0.025em;
}

.skin-dialog__head p {
  margin-top: 4px;
  color: var(--text-3);
  font-size: 11px;
  line-height: 1.5;
}

.skin-dialog__close {
  display: grid;
  place-items: center;
  width: 28px;
  height: 28px;
  flex: 0 0 28px;
  border-radius: 7px;
  color: var(--text-2);
}

.skin-dialog__close:hover {
  background: var(--surface-2);
  color: var(--text);
}

.skin-dialog__body {
  display: grid;
  grid-template-columns: 190px minmax(0, 1fr);
  gap: 18px;
  padding: 16px 20px 20px;
}

.skin-dialog__preview {
  display: grid;
  place-items: center;
  min-height: 242px;
  overflow: hidden;
  border: 1px solid var(--border);
  border-radius: 13px;
  background:
    radial-gradient(circle at 50% 40%, color-mix(in srgb, var(--accent) 9%, transparent), transparent 62%),
    var(--surface-2);
}

.skin-dialog__preview-empty {
  color: var(--text-3);
  font-size: 11px;
}

.skin-form {
  display: flex;
  flex-direction: column;
  gap: 12px;
  min-width: 0;
}

.skin-dropzone {
  display: flex;
  align-items: center;
  gap: 10px;
  padding: 10px 11px;
  border: 1px dashed var(--border-strong);
  border-radius: 10px;
  background: var(--surface-2);
  cursor: pointer;
  transition: border-color 130ms ease, background 130ms ease;
}

.skin-dropzone:hover {
  border-color: color-mix(in srgb, var(--accent) 56%, var(--border));
  background: var(--accent-soft);
}

.skin-dropzone input {
  position: absolute;
  width: 1px;
  height: 1px;
  overflow: hidden;
  opacity: 0;
  pointer-events: none;
}

.skin-dropzone__icon {
  display: grid;
  place-items: center;
  width: 34px;
  height: 34px;
  flex: 0 0 34px;
  border-radius: 9px;
  background: var(--surface);
  color: var(--accent-strong);
}

.skin-dropzone__copy {
  display: flex;
  flex-direction: column;
  gap: 2px;
  min-width: 0;
}

.skin-dropzone__copy strong {
  overflow: hidden;
  color: var(--text);
  font-size: 11.5px;
  font-weight: 660;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.skin-dropzone__copy small {
  color: var(--text-3);
  font-size: 10px;
  line-height: 1.4;
}

.skin-field {
  display: flex;
  flex-direction: column;
  gap: 6px;
}

.skin-field > span {
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 660;
}

.skin-field > input {
  width: 100%;
  height: 36px;
  padding: 0 11px;
  border: 1px solid var(--border-strong);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text);
  font-size: 12px;
  outline: none;
  transition: border-color 130ms ease, box-shadow 130ms ease;
}

.skin-field > input:focus {
  border-color: color-mix(in srgb, var(--accent) 65%, var(--border));
  box-shadow: 0 0 0 3px color-mix(in srgb, var(--accent) 10%, transparent);
}

.skin-model-choice {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 7px;
}

.skin-model-choice button {
  display: flex;
  flex-direction: column;
  align-items: flex-start;
  gap: 2px;
  padding: 9px 10px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text);
  font-size: 11.5px;
  font-weight: 660;
  text-align: left;
  transition: border-color 130ms ease, background 130ms ease;
}

.skin-model-choice button small {
  color: var(--text-3);
  font-size: 9.5px;
  font-weight: 520;
}

.skin-model-choice button:hover {
  border-color: var(--border-strong);
}

.skin-model-choice button.is-active {
  border-color: var(--accent);
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.skin-model-choice button.is-active small {
  color: color-mix(in srgb, var(--accent-strong) 74%, var(--text-3));
}

.skin-form__error {
  padding: 7px 9px;
  border-radius: 8px;
  background: var(--danger-soft);
  color: var(--danger);
  font-size: 10.5px;
  line-height: 1.45;
}

.skin-form__actions {
  display: flex;
  justify-content: flex-end;
  gap: 8px;
  margin-top: auto;
  padding-top: 4px;
}

.skin-button-ghost,
.skin-button-primary {
  height: 35px;
  padding: 0 14px;
  border-radius: 8px;
  font-size: 11.5px;
  font-weight: 670;
  transition: background 130ms ease, opacity 130ms ease;
}

.skin-button-ghost {
  border: 1px solid var(--border-strong);
  background: var(--surface);
  color: var(--text-2);
}

.skin-button-ghost:hover:not(:disabled) {
  background: var(--surface-2);
}

.skin-button-primary {
  background: var(--accent);
  color: var(--accent-contrast);
}

.skin-button-primary:hover:not(:disabled) {
  background: var(--accent-strong);
}

.skin-button-ghost:disabled,
.skin-button-primary:disabled {
  opacity: 0.5;
  cursor: default;
}


.skin-card--microsoft {
  border-color: color-mix(in srgb, var(--accent) 36%, var(--border));
  background: color-mix(in srgb, var(--accent-soft) 52%, var(--surface));
}

.cape-toolbar {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 14px;
  min-height: 34px;
  margin: 0 8px 12px 2px;
}

.cape-scope {
  display: inline-flex;
  align-items: center;
  gap: 3px;
  padding: 3px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface-2);
}

.cape-scope button {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  height: 27px;
  padding: 0 10px;
  border: 0;
  border-radius: 6px;
  background: transparent;
  color: var(--text-3);
  font-size: 11.5px;
  font-weight: 620;
  cursor: pointer;
}

.cape-scope button span {
  color: var(--text-3);
  font-size: 10px;
  font-variant-numeric: tabular-nums;
}

.cape-scope button.is-active {
  background: var(--surface);
  color: var(--text);
  box-shadow: 0 1px 3px rgba(15, 23, 42, 0.08);
}

.cape-toolbar__hint {
  overflow: hidden;
  margin: 0;
  color: var(--text-3);
  font-size: 10.5px;
  line-height: 1.3;
  text-align: right;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.cape-grid {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(210px, 1fr));
  gap: 10px;
  padding: 2px 8px 18px 2px;
}

.cape-card {
  position: relative;
  display: flex;
  align-items: center;
  gap: 10px;
  min-height: 76px;
  padding: 9px;
  border: 1px solid var(--border);
  border-radius: 11px;
  background: var(--surface);
  color: inherit;
  text-align: left;
  cursor: pointer;
  transition: border-color 140ms ease, background 140ms ease, transform 140ms ease;
}

.cape-card:hover {
  border-color: var(--border-strong);
  transform: translateY(-1px);
}

.cape-card.is-selected {
  border-color: var(--accent);
  background: color-mix(in srgb, var(--accent-soft) 56%, var(--surface));
}

.cape-card--offline {
  padding: 0;
}

.cape-card__select {
  display: flex;
  align-items: center;
  gap: 10px;
  width: 100%;
  min-height: 74px;
  padding: 9px;
  border: 0;
  border-radius: 10px;
  background: transparent;
  color: inherit;
  text-align: left;
  cursor: pointer;
}

.cape-card__art {
  position: relative;
  display: grid;
  flex: 0 0 88px;
  place-items: center;
  width: 88px;
  height: 56px;
  overflow: hidden;
  border: 1px solid var(--border);
  border-radius: 8px;
  background:
    linear-gradient(45deg, color-mix(in srgb, var(--text) 4%, transparent) 25%, transparent 25% 75%, color-mix(in srgb, var(--text) 4%, transparent) 75%) 0 0 / 12px 12px,
    var(--surface-2);
}

.cape-card__art img {
  width: 100%;
  height: 100%;
  object-fit: fill;
  image-rendering: pixelated;
}

.cape-card__art img.is-render-preview {
  object-fit: contain;
  image-rendering: auto;
}

.cape-face {
  width: auto;
  height: 100%;
  aspect-ratio: 10 / 16;
  border-radius: 3px;
  background-repeat: no-repeat;
  background-size: 640% 200%;
  background-position: 1.852% 6.25%;
  box-shadow: 0 2px 6px color-mix(in srgb, var(--text) 18%, transparent);
  image-rendering: pixelated;
}

.cape-card__art--none {
  color: var(--text-3);
}

.cape-card__copy {
  display: flex;
  flex-direction: column;
  gap: 3px;
  min-width: 0;
}

.cape-card__copy strong {
  overflow: hidden;
  color: var(--text);
  font-size: 12.5px;
  font-weight: 660;
  line-height: 1.25;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.cape-card__copy small {
  overflow: hidden;
  color: var(--text-3);
  font-size: 10.5px;
  line-height: 1.3;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.cape-card__remove {
  position: absolute;
  top: 6px;
  right: 6px;
  display: grid;
  width: 22px;
  height: 22px;
  place-items: center;
  border: 1px solid var(--border);
  border-radius: 6px;
  background: var(--surface);
  color: var(--text-3);
  cursor: pointer;
}

.cape-card__remove:hover {
  border-color: color-mix(in srgb, #d9534f 45%, var(--border));
  color: #d9534f;
}

.cape-dialog__flat-preview {
  color: var(--text-3);
  font-size: 11px;
}

@media (max-width: 1040px) {
  .cape-toolbar__hint {
    display: none;
  }
}

.skin-stage-card__avatar {
  position: absolute;
  right: 10px;
  bottom: 10px;
  z-index: 2;
  width: 42px;
  height: 42px;
  padding: 3px;
  border: 1px solid color-mix(in srgb, var(--border-strong) 70%, var(--surface));
  border-radius: 11px;
  background: var(--surface);
  box-shadow: 0 8px 18px -10px var(--shadow);
  pointer-events: none;
}

.skin-stage-card__avatar .skin-face {
  border-radius: 7px;
}

.skin-stage-card__avatar .skin-face__fallback {
  font-size: 1rem;
}

.skin-feed-tabs {
  display: inline-flex;
  flex: 0 0 auto;
  gap: 2px;
  height: 36px;
  padding: 3px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface-2);
}

.skin-feed-tabs button {
  height: 28px;
  padding: 0 10px;
  border-radius: 6px;
  color: var(--text-3);
  font-size: 11px;
  font-weight: 660;
  transition: background 120ms ease, color 120ms ease, box-shadow 120ms ease;
}

.skin-feed-tabs button:hover {
  color: var(--text);
}

.skin-feed-tabs button.is-active {
  background: var(--surface);
  color: var(--text);
  box-shadow: 0 1px 3px var(--shadow-soft);
}

.skin-feed-refresh {
  display: grid;
  place-items: center;
  flex: 0 0 auto;
  width: 32px;
  height: 32px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text-2);
  transition: background 120ms ease, color 120ms ease;
}

.skin-feed-refresh:hover:not(:disabled) {
  background: var(--surface-2);
  color: var(--text);
}

.skin-feed-refresh:disabled {
  opacity: 0.45;
  cursor: default;
}

.skin-feed-refresh .is-spinning {
  animation: skin-spin 0.85s linear infinite;
}

.skin-empty--offline .skin-empty__icon,
.skin-empty--error .skin-empty__icon {
  background: var(--danger-soft);
  color: var(--danger);
}

.skin-empty__action:disabled {
  opacity: 0.45;
  cursor: default;
}

.mine-toolbar {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 14px;
  min-height: 34px;
  margin: 0 8px 12px 2px;
}


.mine-edition {
  margin: 0 4px 12px 1px;
}

.skin-card--bedrock {
  padding: 7px;
  cursor: default;
}

.skin-card__pack-icon {
  position: relative;
  display: grid;
  place-items: center;
  aspect-ratio: 1 / 0.92;
  overflow: hidden;
  border-radius: 8px;
  background: var(--surface-2);
  color: var(--text-3);
}

.skin-card__pack-icon img {
  width: 100%;
  height: 100%;
  object-fit: cover;
}

.bedrock-skin-bar {
  display: flex;
  align-items: center;
  justify-content: flex-end;
  gap: 12px;
  margin: 0 4px 8px 1px;
}

.bedrock-skin-bar__note {
  margin: 0;
  color: var(--text-2);
  font-size: 10.5px;
  line-height: 1.5;
}

.bedrock-skin-bar__note span {
  display: inline-block;
  margin-right: 6px;
  padding: 1px 6px;
  border-radius: 5px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 10px;
  font-weight: 680;
}

.skin-ghost-button {
  display: inline-flex;
  align-items: center;
  flex: 0 0 auto;
  gap: 5px;
  height: 29px;
  padding: 0 10px;
  border: 1px solid var(--border-strong);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text);
  font-size: 10.5px;
  font-weight: 640;
  transition: background 120ms ease;
}

.skin-ghost-button:hover:not(:disabled) {
  background: var(--surface-2);
}

.skin-ghost-button:disabled {
  opacity: 0.45;
  cursor: default;
}

.bedrock-skin-hint {
  margin: 10px 2px 0;
  color: var(--text-3);
  font-size: 10.5px;
  line-height: 1.5;
}

@media (max-width: 1040px) {
  .skins-page {
    grid-template-columns: 244px minmax(0, 1fr);
    gap: 16px;
    padding-right: 22px;
    padding-left: 22px;
  }

  .skin-browser__title p {
    display: none;
  }
}

@media (max-height: 700px) {
  .skins-page {
    padding-top: 4px;
  }

  .skin-stage-card {
    padding: 12px;
  }


  .skin-stage-card__viewport {
    height: 232px;
  }
}

@media (max-width: 820px) {
  .skins-page {
    grid-template-columns: minmax(0, 1fr);
    grid-auto-rows: max-content;
    align-content: start;
    gap: 14px;
    padding: 8px 16px 18px;
    overflow-y: auto;
  }

  .skin-stage-card {
    width: 100%;
    min-height: auto;
  }

  .skin-browser {
    min-height: auto;
  }

  .skin-stage-card__viewport {
    height: 190px;
  }

  .skin-browser__top {
    flex-wrap: wrap;
    align-items: center;
    gap: 8px;
  }

  .skin-browser__controls {
    flex: 1 1 100%;
    flex-wrap: wrap;
  }

  .skin-search-row {
    flex-wrap: wrap;
    gap: 8px;
  }

  .skin-results {
    overflow: visible;
  }
}

@media (max-width: 820px) and (max-height: 620px) {
  .skin-stage-card__viewport {
    height: 140px;
  }
}

.skin-sort-tabs {
  display: inline-flex;
  align-items: center;
  gap: 2px;
  margin-left: auto;
  padding: 2px;
  border-radius: 9px;
  background: var(--surface-2);
}

.skin-sort-tabs button {
  height: 26px;
  padding: 0 10px;
  border-radius: 7px;
  color: var(--text-2);
  font-size: 11px;
  font-weight: 620;
}

.skin-sort-tabs button.is-active {
  background: var(--surface);
  color: var(--text);
  box-shadow: 0 2px 6px -4px var(--shadow);
}

.skin-library-pager {
  display: flex;
  justify-content: center;
  flex: 0 0 auto;
  padding: 6px 0 2px;
}

.cape-requirement {
  margin: 8px 2px 0;
  color: var(--text-3);
  font-size: 11px;
  line-height: 1.45;
}

.mine-official-lookup {
  display: flex;
  align-items: center;
  gap: 8px;
  margin: 0 8px 12px 2px;
  padding: 8px 10px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface);
}

.mine-official-lookup input {
  flex: 1;
  min-width: 0;
  height: 32px;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface-inset);
  color: var(--text);
  font-size: 12px;
  outline: none;
}

.mine-official-lookup input:focus {
  border-color: var(--accent);
}

.mine-official-lookup button {
  height: 32px;
  padding: 0 12px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface-2);
  color: var(--text);
  font-size: 11.5px;
  font-weight: 650;
  white-space: nowrap;
}

.mine-official-lookup button:disabled {
  opacity: 0.5;
  cursor: default;
}

.mine-official-lookup__error {
  margin: -6px 8px 10px 4px;
}

.skin-sort-select.is-auto {
  flex: 0 0 auto;
}

.skin-model-filters :deep(.skin-sort-select .acl-select__trigger),
.cape-browser-bar :deep(.skin-sort-select .acl-select__trigger) {
  height: 27px;
  min-width: 176px;
  padding: 0 8px 0 9px;
  border-radius: 8px;
  font-size: 11px;
}

.cape-browser-bar :deep(.skin-sort-select .acl-select__trigger) {
  height: 36px;
  border-radius: 9px;
  font-size: 11.5px;
}

.skin-load-more-button {
  height: 32px;
  padding: 0 18px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 640;
  transition: background 120ms ease, border-color 120ms ease, color 120ms ease;
}

.skin-load-more-button:hover:not(:disabled) {
  border-color: var(--border-strong);
  background: var(--surface-2);
  color: var(--text);
}

.skin-load-more-button:disabled {
  opacity: 0.56;
  cursor: default;
}
</style>
