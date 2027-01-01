<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, reactive, ref, watch } from 'vue'
import AclIcon from './AclIcon.vue'
import AclSelect from './AclSelect.vue'
import {
  inferFriendVersionProfile,
  loaderDisplayName,
  normalizeFriendLoader,
  type FriendLoader,
} from '../friends'
import { useAclClient, type Edition, type LobbyCategory, type LobbyRoom, type LobbyServer, type TerracottaStatus } from '../composables/useAclClient'
import {
  TerracottaAbortError,
  normalizeTerracottaRoomCode,
  terracottaDifficultyLabels,
  terracottaIsActive,
  terracottaPhase as readTerracottaPhase,
  terracottaRoomCode,
  waitForTerracottaGuestReady,
  waitForTerracottaReady,
} from '../terracotta'

const client = useAclClient()
const overview = client.lobbyOverview
const lobbyLoading = computed(() => client.lobbyLoading.value)
const lobbyRefreshing = ref(false)
const lobbyLoaded = computed(() => client.lobbyLoaded.value)
const view = ref<'rooms' | 'servers'>('rooms')
const serverScope = ref<'all' | 'mine'>('all')
const query = ref('')
const category = ref<'all' | LobbyCategory>('all')
const edition = ref<'all' | Edition>('all')
const error = ref('')
const notice = ref('')
const busy = ref<'' | 'create' | 'join' | 'leave' | 'server'>('')
const stage = ref('')
const joinCode = ref('')
const hostAutoLan = ref(false)
const joinedRoomName = ref('')
const serverBusyId = ref('')
const serverRemovingId = ref('')
const bedrockRoom = ref<{ name: string; code: string; host: boolean; localPort?: number } | null>(null)
let noticeTimer: number | undefined
let createAbort: AbortController | null = null
const joinCancelling = ref(false)
let joinAbort: AbortController | null = null
let joinCancelRequested = false

const createOpen = ref(false)
const createForm = reactive({
  edition: 'java' as Edition,
  versionId: '',
  maxPlayers: 8,
  isPublic: true,
  name: '',
  description: '',
  hasResourcePack: false,
  premiumOnly: false,
})
const createPublicTouched = ref(false)
const createNameTouched = ref(false)
const createCancelling = ref(false)
let createCancelRequested = false
let createLaunchedPid = 0

const serverOpen = ref(false)
const serverError = ref('')
const serverForm = reactive({
  id: '',
  name: '',
  address: '',
  versionId: '',
  edition: 'java' as Edition,
  maxPlayers: 20,
  category: 'vanilla' as LobbyCategory,
  description: '',
})

const editionTabs: { id: 'all' | Edition; label: string }[] = [
  { id: 'all', label: '全部' },
  { id: 'java', label: 'Java' },
  { id: 'bedrock', label: '基岩版' },
]

const categoryTabs: { id: 'all' | LobbyCategory; label: string }[] = [
  { id: 'all', label: '全部' },
  { id: 'vanilla', label: '原版' },
  { id: 'modded', label: '模组游戏' },
]

const categoryLabels: Record<LobbyCategory, string> = {
  vanilla: '原版',
  modded: '模组游戏',
  resourcepack: '模组游戏',
}

const serverCategories: { id: LobbyCategory; label: string }[] = [
  { id: 'vanilla', label: '原版' },
  { id: 'modded', label: '模组游戏' },
]

function lobbyCategoryGroup(value: LobbyCategory): LobbyCategory {
  return value === 'resourcepack' ? 'modded' : value
}

const installedVersions = computed(() => client.versions.value.java)
const createVersions = computed(() => createForm.edition === 'bedrock' ? client.versions.value.bedrock : client.versions.value.java)
const createVersionOptions = computed(() => {
  if (createVersions.value.length === 0) {
    return [{ value: '', label: createForm.edition === 'bedrock' ? '暂无已安装基岩版' : '暂无已安装版本' }]
  }
  if (createForm.edition === 'bedrock') {
    return createVersions.value.map((entry) => ({ value: entry.id, label: entry.id }))
  }
  return createVersions.value.map((entry) => {
    const profile = inferFriendVersionProfile(entry, installedVersions.value)
    const loaderLabel = loaderDisplayName(normalizeFriendLoader(profile.loader))
    return { value: entry.id, label: profile.loader === 'vanilla' ? entry.id : `${entry.id} ${loaderLabel}` }
  })
})
const createPlayerError = computed(() => {
  const raw = createForm.maxPlayers as unknown
  if (raw === '' || raw === null || raw === undefined) return ''
  const value = Number(raw)
  if (!Number.isFinite(value)) return '请选择 2 到 8 之间的玩家数'
  if (value > 8) return '最多支持 8 人'
  if (value < 2) return '最少支持 2 人'
  if (!Number.isInteger(value)) return '请选择 2 到 8 之间的玩家数'
  return ''
})
const playerCountOptions = Array.from({ length: 7 }, (_, index) => {
  const count = index + 2
  return { value: String(count), label: `${count} 人` }
})
function setCreateMaxPlayers(value: string): void {
  const count = Number(value)
  if (Number.isInteger(count) && count >= 2 && count <= 8) {
    createForm.maxPlayers = count
  }
}
const serverEditionOptions = [
  { value: 'java', label: 'Java' },
  { value: 'bedrock', label: '基岩版' },
]
const serverCategoryOptions = serverCategories.map((item) => ({ value: item.id, label: item.label }))

function setServerEdition(value: string): void {
  serverForm.edition = value === 'bedrock' ? 'bedrock' : 'java'
}

function setServerCategory(value: string): void {
  serverForm.category = value === 'modded' ? 'modded' : 'vanilla'
}
function setCreateEdition(value: Edition): void {
  if (busy.value || createForm.edition === value) return
  createForm.edition = value === 'bedrock' ? 'bedrock' : 'java'
  createForm.hasResourcePack = false
  if (createForm.edition === 'bedrock') {
    createForm.versionId = client.config.value.selectedBedrockVersion || client.versions.value.bedrock[0]?.id || ''
  } else {
    createForm.versionId = client.config.value.selectedJavaVersion || installedVersions.value[0]?.id || ''
  }
}

const microsoftPremium = computed(() => {
  const microsoft = client.accounts.value?.microsoft
  return Boolean(microsoft?.linked && microsoft?.account?.name)
})

const terracottaPhase = computed(() => readTerracottaPhase(client.terracotta.value))
const terracottaProgress = computed(() => client.terracottaInstallProgress.value)
const terracottaProgressText = computed(() => {
  const progress = terracottaProgress.value
  if (!progress) return ''
  return progress.label || '正在准备陶瓦联机组件'
})
function terracottaProgressPercent(): number {
  return Math.max(0, Math.min(100, Number(terracottaProgress.value?.percent ?? 0)))
}
function terracottaProgressDetail(): string {
  const progress = terracottaProgress.value
  if (!progress) return ''
  const parts: string[] = []
  if (progress.totalBytes > 0) {
    parts.push(`${client.formatDownloadBytes(progress.downloadedBytes)} / ${client.formatDownloadBytes(progress.totalBytes)}`)
  } else if (progress.downloadedBytes > 0) {
    parts.push(client.formatDownloadBytes(progress.downloadedBytes))
  }
  const speed = client.formatDownloadSpeed(progress.speedBytesPerSecond)
  if (speed) parts.push(speed)
  return parts.join(' · ')
}
const ROOM_EXPIRE_SECONDS = 150
const lobbyNow = ref(Math.floor(Date.now() / 1000))
let lobbyAutoRefreshTimer: number | undefined
let lobbyClockTimer: number | undefined

function roomExpired(room: LobbyRoom): boolean {
  const updated = Number(room.updatedAt || 0)
  if (!updated) return false
  return lobbyNow.value - updated > ROOM_EXPIRE_SECONDS
}

function markRoomExpired(room: LobbyRoom): void {
  notify('该房间已失效', true)
  client.showAppToast('该房间已失效', 3200)
  void refreshLobby(false)
}

function handleRoomCardClick(room: LobbyRoom): void {
  if (busy.value || roomJoined(room) || isOwnRoom(room)) return
  if (roomExpired(room)) {
    markRoomExpired(room)
    return
  }
  void joinRoom(room)
}

const activeRoomCode = computed(() => terracottaRoomCode(client.terracotta.value) || bedrockRoom.value?.code || '')

const roomActive = computed(() => terracottaIsActive(client.terracotta.value) || Boolean(bedrockRoom.value))
const isHosting = computed(
  () => ['waiting', 'host-scanning', 'host-ok'].includes(terracottaPhase.value) || Boolean(bedrockRoom.value?.host),
)
const createWaitingLan = computed(
  () => busy.value === 'create' && stage.value === '请在游戏内对局域网开放',
)
const publishedRoomCode = ref('')
const policyRoomCode = ref('')
const myPublishedRoom = computed(() => {
  const id = client.hostedLobbyRoomId.value
  return id ? overview.value.rooms.find((room) => room.id === id) ?? null : null
})
const isRoomPubliclyListed = computed(
  () => Boolean(myPublishedRoom.value) || (publishedRoomCode.value !== '' && publishedRoomCode.value === activeRoomCode.value),
)
const myServers = computed(() => {
  const me = overview.value.account?.aclId || ''
  return overview.value.servers.filter(
    (server) => !server.id.startsWith('net-') && !server.official && (!me ? !server.hostAclId : (server.hostAclId === me || !server.hostAclId)),
  )
})
const playerName = computed(
  () => overview.value.account?.username || client.config.value.offlineUsername || 'Player',
)

const selectedVersionEntry = computed(
  () => createVersions.value.find((entry) => entry.id === createForm.versionId) ?? createVersions.value[0] ?? null,
)
const selectedVersionProfile = computed(() => {
  const entry = selectedVersionEntry.value
  if (!entry || createForm.edition === 'bedrock') return null
  return inferFriendVersionProfile(entry, installedVersions.value)
})
const selectedCategory = computed<LobbyCategory>(() => {
  if (createForm.edition === 'bedrock') return 'vanilla'
  const profile = selectedVersionProfile.value
  if (createForm.hasResourcePack) return 'modded'
  if (profile && (profile.loader !== 'vanilla' || profile.modCount > 0)) return 'modded'
  return 'vanilla'
})

function editionOf(item: { edition?: Edition }): Edition {
  return item.edition === 'bedrock' ? 'bedrock' : 'java'
}

function editionLabel(item: { edition?: Edition }): string {
  return editionOf(item) === 'bedrock' ? '基岩版' : 'Java'
}

const filteredRooms = computed(() => {
  const q = query.value.trim().toLowerCase()
  return overview.value.rooms.filter((room) => {
    if (edition.value !== 'all' && editionOf(room) !== edition.value) return false
    if (category.value !== 'all' && lobbyCategoryGroup(room.category) !== category.value) return false
    if (!q) return true
    return (
      room.name.toLowerCase().includes(q) ||
      room.description.toLowerCase().includes(q) ||
      room.host.toLowerCase().includes(q) ||
      room.versionId.toLowerCase().includes(q)
    )
  })
})

const filteredServers = computed(() => {
  const q = query.value.trim().toLowerCase()
  return overview.value.servers.filter((server) => {
    if (edition.value !== 'all' && editionOf(server) !== edition.value) return false
    if (category.value !== 'all' && lobbyCategoryGroup(server.category) !== category.value) return false
    if (!q) return true
    return (
      server.name.toLowerCase().includes(q) ||
      server.description.toLowerCase().includes(q) ||
      server.address.toLowerCase().includes(q) ||
      server.versionId.toLowerCase().includes(q)
    )
  })
})

const visibleServers = computed(() => {
  const list = serverScope.value === 'mine' ? myServers.value : filteredServers.value
  if (serverScope.value !== 'mine') return list
  const q = query.value.trim().toLowerCase()
  if (!q) return list
  return list.filter(
    (server) =>
      server.name.toLowerCase().includes(q) ||
      server.description.toLowerCase().includes(q) ||
      server.address.toLowerCase().includes(q) ||
      server.versionId.toLowerCase().includes(q),
  )
})

const serverEmptyTitle = computed(() => {
  if (serverScope.value === 'mine') {
    if (!overview.value.loggedIn) return '登录后查看我的服务器'
    return myServers.value.length === 0 ? '还没有发布服务器' : '没有匹配的服务器'
  }
  return '暂无服务器'
})

const searchPlaceholder = computed(() => {
  if (view.value === 'rooms') return '搜索房间'
  return serverScope.value === 'mine' ? '搜索我的服务器' : '搜索服务器'
})

function errorText(cause: unknown): string {
  return cause instanceof Error ? cause.message : String(cause)
}

function notify(message: string, isError = false): void {
  if (isError) {
    error.value = message
    notice.value = ''
  } else {
    notice.value = message
    error.value = ''
  }
  if (noticeTimer) window.clearTimeout(noticeTimer)
  noticeTimer = window.setTimeout(() => {
    notice.value = ''
    error.value = ''
  }, 3000)
}

const natState = computed(() => {
  if (bedrockRoom.value) return bedrockRoom.value.host ? '基岩版 P2P 房间' : '基岩版 P2P 已连接'
  if (!roomActive.value) return ''
  if (terracottaPhase.value === 'host-ok') return '房间已开放'
  if (terracottaPhase.value === 'host-scanning' || terracottaPhase.value === 'waiting') return '等待游戏开放'
  if (terracottaPhase.value === 'guest-ok') return '已连接'
  if (terracottaPhase.value === 'guest-starting') {
    const difficulty = client.terracotta.value?.difficulty || ''
    const label = terracottaDifficultyLabels[difficulty]
    return label ? `正在连接 ${label}` : '正在连接'
  }
  if (terracottaPhase.value === 'guest-connecting') return '正在查找房主'
  return ''
})

const bannedTerms = [
  '色情', '裸聊', '裸照', '约炮', '招嫖', '卖淫', '嫖娼', '黄片', '看黄', '成人视频', '成人电影', '黄色网站',
  '赌博', '赌场', '博彩', '下注', '赌球', '六合彩', '时时彩', '百家乐', '老虎机',
  '吸毒', '贩毒', '冰毒', '海洛因', '大麻', '摇头丸', '可卡因', '毒品', '制毒',
]
const bannedWords = new Set([
  'porn', 'porno', 'nsfw', 'sex', 'sexy', 'nude', 'nudes', 'escort', 'onlyfans', 'adult',
  'casino', 'gambling', 'gamble', 'betting', 'sportsbook',
  'drug', 'drugs', 'cocaine', 'heroin', 'meth', 'weed', 'marijuana', 'cannabis',
])

function containsBanned(text: string): boolean {
  const lower = text.toLowerCase()
  if (bannedTerms.some((term) => lower.includes(term))) return true
  return lower.split(/[^a-z0-9]+/).filter(Boolean).some((token) => bannedWords.has(token))
}

onBeforeUnmount(() => {
  if (noticeTimer) {
    window.clearTimeout(noticeTimer)
  }
})

watch(
  () => overview.value.loggedIn,
  (loggedIn) => {
    if (!createOpen.value || !loggedIn) {
      return
    }
    if (!createPublicTouched.value) {
      createForm.isPublic = true
    }
    if (!createNameTouched.value && overview.value.account) {
      createForm.name = `${overview.value.account.username}的房间`
    }
  },
)

function openCreate(): void {
  if (busy.value || (!lobbyLoaded.value && lobbyLoading.value)) {
    return
  }
  if (roomActive.value) {
    notify('先离开当前房间', true)
    return
  }
  if (!lobbyLoaded.value) {
    void client.loadLobbyOverview().catch(() => undefined)
  }
  createForm.edition = 'java'
  createForm.versionId = client.config.value.selectedJavaVersion || installedVersions.value[0]?.id || ''
  createForm.maxPlayers = 8
  createForm.isPublic = overview.value.loggedIn
  createForm.name = overview.value.account ? `${overview.value.account.username}的房间` : '我的房间'
  createForm.description = ''
  createForm.hasResourcePack = false
  createForm.premiumOnly = false
  createPublicTouched.value = false
  createNameTouched.value = false
  error.value = ''
  createOpen.value = true
}

async function closeCreateLaunchedGame(): Promise<void> {
  const pid = createLaunchedPid
  createLaunchedPid = 0
  if (pid > 0) {
    await client.cancelLaunch(pid).catch(() => undefined)
  }
}

async function cancelCreate(): Promise<void> {
  if (busy.value === 'create') {
    if (createCancelling.value) return
    createCancelRequested = true
    createCancelling.value = true
    stage.value = '正在取消创建房间'
    createAbort?.abort()
    await closeCreateLaunchedGame()
    await client.cancelTerracottaInstall().catch(() => undefined)
    await client.stopTerracotta().catch(() => undefined)
    return
  }
  if (createCancelling.value) return
  createOpen.value = false
  error.value = ''
}

function isOwnRoom(room: LobbyRoom): boolean {
  return Boolean(
    overview.value.account &&
      !room.id.startsWith('net-') &&
      room.hostAclId === overview.value.account.aclId,
  )
}

function isOwnServer(server: LobbyServer): boolean {
  if (server.id.startsWith('net-') || server.official) return false
  const me = overview.value.account?.aclId || ''
  return me ? server.hostAclId === me || !server.hostAclId : !server.hostAclId
}

function uniqueServerName(baseName: string): string {
  const names = new Set(myServers.value.map((item) => item.name))
  if (!names.has(baseName)) return baseName
  let index = 2
  while (names.has(`${baseName} ${index}`)) index += 1
  return `${baseName} ${index}`
}

function setView(next: 'rooms' | 'servers'): void {
  if (view.value === next) return
  view.value = next
  query.value = ''
}

function setServerScope(next: 'all' | 'mine'): void {
  if (serverScope.value === next) return
  serverScope.value = next
  query.value = ''
}

function openServerForm(server?: LobbyServer): void {
  if (busy.value || (!lobbyLoaded.value && lobbyLoading.value)) {
    return
  }
  if (!lobbyLoaded.value) {
    void client.loadLobbyOverview().catch(() => undefined)
  }
  const editing = server ?? null
  const baseName = overview.value.account ? `${overview.value.account.username}的服务器` : '我的服务器'
  const defaultName = uniqueServerName(baseName)
  serverForm.id = editing?.id ?? ''
  serverForm.name = editing?.name || defaultName
  serverForm.address = editing ? (editing.port === 25565 ? editing.address : `${editing.address}:${editing.port}`) : ''
  serverForm.versionId = editing?.versionId || ''
  serverForm.edition = editionOf({ edition: editing?.edition })
  serverForm.maxPlayers = editing?.maxPlayers || 20
  serverForm.category = lobbyCategoryGroup(editing?.category || (category.value !== 'all' ? category.value : 'vanilla'))
  serverForm.description = editing?.description || ''
  serverError.value = ''
  serverOpen.value = true
}

function closeServerForm(): void {
  if (busy.value === 'server') return
  serverOpen.value = false
}

function parseServerAddress(raw: string): { address: string; port: number } | null {
  const text = raw.trim()
  if (!text || text.length > 255) return null
  let host = text
  let port = 25565
  const matched = /^([^:]+):(\d{1,5})$/.exec(text)
  if (matched) {
    host = matched[1]
    port = Number(matched[2])
  } else if (text.includes(':')) {
    return null
  }
  if (!host || host.length > 253 || !/[0-9A-Za-z]/.test(host) || !/^[0-9A-Za-z._-]+$/.test(host)) return null
  if (!Number.isInteger(port) || port < 1 || port > 65535) return null
  return { address: host, port }
}

async function submitServer(): Promise<void> {
  if (busy.value) return
  serverError.value = ''
  const name = serverForm.name.trim()
  const description = serverForm.description.trim()
  if (!name) {
    serverError.value = '请填写服务器名称'
    return
  }
  if (containsBanned(name) || containsBanned(description)) {
    serverError.value = '服务器名称或描述包含违规内容'
    return
  }
  const parsed = parseServerAddress(serverForm.address)
  if (!parsed) {
    serverError.value = '请输入服务器地址'
    return
  }
  const maxPlayers = Number(serverForm.maxPlayers)
  if (!Number.isInteger(maxPlayers) || maxPlayers < 1 || maxPlayers > 100000) {
    serverError.value = '最大玩家数需在 1 到 100000 之间'
    return
  }
  const editing = Boolean(serverForm.id)
  busy.value = 'server'
  try {
    const result = await client.publishLobbyServer({
      id: serverForm.id || undefined,
      name,
      description,
      address: parsed.address,
      port: parsed.port,
      versionId: serverForm.versionId.trim(),
      edition: serverForm.edition,
      maxPlayers,
      category: serverForm.category,
    })
    serverOpen.value = false
    view.value = 'servers'
    serverScope.value = 'mine'
    query.value = ''
    notify(result.shared ? (editing ? '服务器信息已更新' : '服务器已发布到联机大厅') : '服务器已保存到本机')
  } catch (cause) {
    serverError.value = errorText(cause)
  } finally {
    busy.value = ''
  }
}

async function removeServer(server: LobbyServer): Promise<void> {
  if (busy.value) return
  busy.value = 'server'
  serverRemovingId.value = server.id
  error.value = ''
  try {
    await client.removeLobbyServer(server.id)
    notify('服务器已下架')
  } catch (cause) {
    error.value = errorText(cause)
  } finally {
    serverRemovingId.value = ''
    busy.value = ''
  }
}

async function copyText(text: string, label = '已复制'): Promise<void> {
  if (!text) return
  const copied = await client.copyText(text)
  notify(copied ? label : '复制失败', !copied)
}

async function waitForHostRoom(initial: TerracottaStatus): Promise<string> {
  const ready = await waitForTerracottaReady({
    guest: false,
    timeoutMs: 180000,
    timeoutMessage: '房间创建超时 请在游戏内进入或创建世界 按 Esc 选择对局域网开放后重试',
    initial,
    refresh: () => client.refreshTerracotta(),
    signal: createAbort?.signal,
    onStatus: (_status, phase) => {
      if (phase === 'host-scanning' || phase === 'waiting') {
        stage.value = hostAutoLan.value
          ? '正在等待游戏进入世界并自动开放局域网'
          : '请在游戏内进入或创建世界，按 Esc → 对局域网开放'
      }
    },
  })
  return ready.roomCode
}

async function waitForGuestRoom(initial: TerracottaStatus, roomCode: string): Promise<string> {
  const ready = await waitForTerracottaGuestReady({
    guest: true,
    timeoutMs: 120000,
    timeoutMessage: '加入房间超时',
    initial,
    refresh: () => client.refreshTerracotta(),
    reset: () => client.resetTerracotta(),
    rejoin: () => client.joinTerracotta(playerName.value, roomCode),
    signal: joinAbort?.signal,
    onRetry: (attempt) => {
      stage.value = `连接较慢，正在重新查找房主（第 ${attempt} 次）`
    },
    onStatus: (status, phase) => {
      if (phase === 'guest-connecting') {
        stage.value = '正在查找房主'
      } else if (phase === 'guest-starting') {
        const label = terracottaDifficultyLabels[status.difficulty || '']
        stage.value = label ? `正在连接 ${label}` : '正在连接'
      }
    },
  })
  return ready.url
}

function parseBedrockAddress(code: string): { host: string; port: number } | null {
  const value = code.trim().replace(/^minecraft:\/\/connect\?/i, '')
  if (!value || /\s/.test(value)) return null
  const match = value.match(/^(?:serverUrl=)?([A-Za-z0-9._-]+)(?:[&,]?serverPort=|:)(\d{2,5})$/)
  if (match) {
    const port = Number(match[2])
    if (port >= 1 && port <= 65535) return { host: match[1], port }
  }
  if (/^[A-Za-z0-9.-]+\.[A-Za-z]{2,}$/.test(value)) return { host: value, port: 19132 }
  return null
}

function bedrockConnectUri(address: string): string | null {
  const parsed = parseBedrockAddress(address)
  if (!parsed) return null
  return `minecraft://connect?serverUrl=${encodeURIComponent(parsed.host)}&serverPort=${parsed.port}`
}

function generateRoomCode(): string {
  const alphabet = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789'
  let code = ''
  for (let index = 0; index < 6; index += 1) {
    code += alphabet[Math.floor(Math.random() * alphabet.length)]
  }
  return `ACL-${code}`
}

async function publishRoom(payload: Parameters<typeof client.publishLobbyRoom>[0]): Promise<boolean> {
  try {
    const published = await client.publishLobbyRoom(payload)
    if (published.shared) {
      publishedRoomCode.value = payload.roomCode
    }
    return Boolean(published.shared)
  } catch {
    return false
  }
}

function goLoginFromCreate(): void {
  createOpen.value = false
  client.navigate('account')
}

function normalizeBedrockRoomCode(raw: string): string | null {
  let compact = raw.trim().toUpperCase().replace(/\s+/g, '')
  if (/^[A-HJ-NP-Z2-9]{4}(-[A-HJ-NP-Z2-9]{4}){3}$/.test(compact)) {
    compact = `B/${compact}`
  }
  if (!/^B\/[A-HJ-NP-Z2-9]{4}(-[A-HJ-NP-Z2-9]{4}){3}$/.test(compact)) return null
  return compact
}

function generateBedrockRoomCode(): string {
  const alphabet = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789'
  let body = ''
  for (let index = 0; index < 16; index += 1) {
    body += alphabet[Math.floor(Math.random() * alphabet.length)]
  }
  return `B/${body.slice(0, 4)}-${body.slice(4, 8)}-${body.slice(8, 12)}-${body.slice(12, 16)}`
}

async function submitBedrockCreate(): Promise<void> {
  const entry = selectedVersionEntry.value
  if (!entry) {
    error.value = '请先安装一个基岩版版本'
    return
  }
  if (!microsoftPremium.value) {
    error.value = '创建基岩版房间需要登录微软正版账号'
    return
  }
  if (createForm.isPublic) {
    if (!overview.value.loggedIn) {
      error.value = '公开房间需要登录 ACL 账户'
      return
    }
    const name = createForm.name.trim()
    const description = createForm.description.trim()
    if (!name) {
      error.value = '请填写房间名称'
      return
    }
    if (containsBanned(name) || containsBanned(description)) {
      error.value = '房间名称或描述包含违规内容'
      return
    }
  }
  createCancelRequested = false
  createCancelling.value = false
  createLaunchedPid = 0
  error.value = ''
  const roomCode = generateBedrockRoomCode()
  let tunnelStarted = false
  try {
    stage.value = '正在建立基岩版 P2P 联机通道'
    const tunnel = await client.startBedrockTunnel('host', roomCode)
    tunnelStarted = true
    if (!tunnel.running) throw new Error('基岩版 P2P 联机通道启动失败')
    if (createAbort?.signal.aborted || createCancelRequested) throw new TerracottaAbortError()
    stage.value = '正在启动基岩版'
    const currentActivity = await client.refreshFriendsOverview(true).catch(() => client.friendsOverview.value)
    const sameSession = Boolean(currentActivity.activity?.running && currentActivity.activity?.edition === 'bedrock' && currentActivity.activity?.versionId === entry.id)
    if (client.config.value.selectedBedrockVersion !== entry.id || client.config.value.edition !== 'bedrock') {
      await client.selectVersion('bedrock', entry.id)
    }
    if (!sameSession) {
      const prepared = await client.prepareLaunch('bedrock')
      if (!prepared.ok) throw new Error(prepared.message || '启动准备失败')
      const launched = await client.launchBedrock()
      if (!launched.ok) throw new Error(launched.message || '游戏启动失败')
      if (launched.pid) createLaunchedPid = launched.pid
      await new Promise((resolve) => window.setTimeout(resolve, 800))
    }
    if (createAbort?.signal.aborted || createCancelRequested) throw new TerracottaAbortError()
    stage.value = '正在发布房间'
    const roomName = createForm.name.trim() || `${playerName.value}的基岩版房间`
    bedrockRoom.value = { name: roomName, code: roomCode, host: true }
    if (createForm.isPublic) {
      const published = await publishRoom({
        name: createForm.name.trim(),
        description: createForm.description.trim(),
        roomCode,
        versionId: entry.id,
        mcVersion: entry.mcVersion || entry.id,
        edition: 'bedrock',
        loader: 'vanilla',
        modCount: 0,
        hasResourcePack: false,
        maxPlayers: createForm.maxPlayers,
        category: 'vanilla',
        premiumOnly: createForm.premiumOnly,
      })
      if (createForm.premiumOnly) {
        const synced = await client.setLobbyRoomPolicy(roomCode, true).catch(() => null)
        if (synced?.shared) policyRoomCode.value = roomCode
      }
      view.value = 'rooms'
      notify(published ? '基岩版 P2P 房间已公开，请在游戏内开启多人游戏（UDP 19132）' : '基岩版 P2P 房间已创建，未同步到大厅')
    } else {
      if (createForm.premiumOnly) {
        const synced = await client.setLobbyRoomPolicy(roomCode, true).catch(() => null)
        if (synced?.shared) policyRoomCode.value = roomCode
      }
      notify('基岩版 P2P 房间已创建，请在游戏内开启多人游戏（UDP 19132）')
    }
    createLaunchedPid = 0
    createOpen.value = false
  } catch (cause) {
    if (tunnelStarted) {
      await client.stopBedrockTunnel().catch(() => undefined)
    }
    bedrockRoom.value = null
    throw cause
  }
}

async function startBedrockGuestJoin(
  roomCode: string,
  roomName: string,
  wantedVersion?: string,
  roomVersionId?: string,
): Promise<void> {
  let installed = client.versions.value.bedrock.find(
    (entry) => entry.id === roomVersionId || entry.id === wantedVersion || entry.mcVersion === wantedVersion,
  )
  if (!installed && wantedVersion) {
    stage.value = `正在安装基岩版 ${wantedVersion}`
    await client.installBedrockGame(wantedVersion)
    await client.refreshVersions('bedrock')
    installed = client.versions.value.bedrock.find(
      (entry) => entry.id === roomVersionId || entry.id === wantedVersion || entry.mcVersion === wantedVersion,
    ) ?? client.versions.value.bedrock.find((entry) => entry.id === client.config.value.selectedBedrockVersion) ?? client.versions.value.bedrock[0]
  }
  if (!installed) {
    installed = client.versions.value.bedrock.find((entry) => entry.id === client.config.value.selectedBedrockVersion) ?? client.versions.value.bedrock[0]
  }
  if (!installed) throw new Error('没有找到可启动的基岩版版本')
  await client.selectVersion('bedrock', installed.id)
  if (joinAbort?.signal.aborted || joinCancelRequested) throw new TerracottaAbortError()
  stage.value = '正在建立基岩版 P2P 联机通道'
  const tunnel = await client.startBedrockTunnel('guest', roomCode)
  if (!tunnel.running || !tunnel.localPort) {
    throw new Error('基岩版 P2P 联机通道启动失败，请让房主检查防火墙 UDP 19132 或路由器端口转发设置')
  }
  if (joinAbort?.signal.aborted || joinCancelRequested) {
    await client.stopBedrockTunnel().catch(() => undefined)
    throw new TerracottaAbortError()
  }
  stage.value = '正在启动基岩版'
  const prepared = await client.prepareLaunch('bedrock')
  if (!prepared.ok) throw new Error(prepared.message || '启动准备失败')
  const connectUri = `minecraft://connect?serverUrl=127.0.0.1&serverPort=${tunnel.localPort}`
  const launched = await client.launchBedrock(connectUri)
  if (!launched.ok) throw new Error(launched.message || '游戏启动失败')
  bedrockRoom.value = { name: roomName, code: roomCode, host: false, localPort: tunnel.localPort }
  joinedRoomName.value = roomName
  notify(`已通过 P2P 通道连接 ${roomCode}，正在进入世界`)
}

async function submitCreate(): Promise<void> {
  if (busy.value) return
  const entry = selectedVersionEntry.value
  if (!entry) {
    error.value = createForm.edition === 'bedrock' ? '请先安装一个基岩版版本' : '请先安装一个 Java 版本'
    return
  }
  if (createPlayerError.value) {
    error.value = createPlayerError.value
    return
  }
  if (createForm.premiumOnly && !microsoftPremium.value) {
    error.value = '开启正版验证需要先登录微软正版账号'
    return
  }
  if (createForm.premiumOnly && !overview.value.loggedIn) {
    error.value = '开启正版验证需要登录 ACL 账户以同步房间设置'
    return
  }
  if (createForm.isPublic) {
    if (!overview.value.loggedIn) {
      error.value = '公开房间需要登录 ACL 账户'
      return
    }
    const name = createForm.name.trim()
    const description = createForm.description.trim()
    if (!name) {
      error.value = '请填写房间名称'
      return
    }
    if (containsBanned(name) || containsBanned(description)) {
      error.value = '房间名称或描述包含违规内容'
      return
    }
  }
  busy.value = 'create'
  publishedRoomCode.value = ''
  createCancelRequested = false
  createCancelling.value = false
  createLaunchedPid = 0
  createAbort = new AbortController()
  error.value = ''
  stage.value = '正在准备游戏'
  if (createForm.edition === 'bedrock') {
    try {
      await submitBedrockCreate()
    } catch (cause) {
      const causeText = errorText(cause)
      const cancelled = createCancelRequested || Boolean(createAbort?.signal.aborted) || cause instanceof TerracottaAbortError || /CANCELLED|已取消/.test(causeText)
      await client.stopBedrockTunnel().catch(() => undefined)
      await closeCreateLaunchedGame()
      bedrockRoom.value = null
      if (cancelled) {
        error.value = ''
        createOpen.value = false
        notify('已取消创建房间')
      } else {
        error.value = causeText
      }
    } finally {
      createLaunchedPid = 0
      createAbort = null
      createCancelRequested = false
      createCancelling.value = false
      busy.value = ''
      stage.value = ''
    }
    return
  }
  try {
    if (createForm.isPublic && !overview.value.loggedIn) {
      await client.loadLobbyOverview().catch(() => undefined)
    }
    if (createForm.isPublic && !overview.value.loggedIn) {
      throw new Error('公开房间需要登录 ACL 账户')
    }
    const currentActivity = await client.refreshFriendsOverview(true).catch(() => client.friendsOverview.value)
    stage.value = '正在检查联机组件'
    let status = await client.refreshTerracotta()
    if (!status.installed) {
      stage.value = '正在准备陶瓦联机组件'
      status = await client.installTerracotta()
    }
    if (createAbort?.signal.aborted || createCancelRequested) {
      throw new TerracottaAbortError()
    }
    if (client.config.value.selectedJavaVersion !== entry.id || client.config.value.edition !== 'java') {
      await client.selectVersion('java', entry.id)
    }
    const createProfile = inferFriendVersionProfile(entry, installedVersions.value)
    const createMcVersion = createProfile.mcVersion || entry.mcVersion || entry.id
    hostAutoLan.value = false
    if (!currentActivity.activity?.running) {
      if (createAbort?.signal.aborted || createCancelRequested) throw new TerracottaAbortError()
      const prepared = await client.prepareLaunch('java')
      if (!prepared.ok) throw new Error(prepared.message || '启动准备失败')
      if (createAbort?.signal.aborted || createCancelRequested) throw new TerracottaAbortError()
      stage.value = '正在进入世界并自动开放局域网'
      let launched = await client.launchJava(playerName.value, {
        quickPlaySingleplayer: '__latest__',
        autoLanHost: true,
      })
      if (!launched.ok) {
        const autoUnavailable =
          launched.code === 'AUTO_LAN_UNSUPPORTED' ||
          launched.code === 'AUTO_LAN_HELPER_MISSING' ||
          launched.code === 'NO_SINGLEPLAYER_SAVE' ||
          /自动开放局域网|单人存档|AUTO_LAN|NO_SINGLEPLAYER_SAVE/.test(launched.message || '')
        if (!autoUnavailable) throw new Error(launched.message || '游戏启动失败')
        hostAutoLan.value = false
        stage.value =
          launched.code === 'NO_SINGLEPLAYER_SAVE'
            ? '未找到单人存档，正在普通启动，请在游戏内进入世界后按 Esc → 对局域网开放'
            : '当前版本无法自动开放局域网，正在普通启动，请在游戏内按 Esc → 对局域网开放'
        launched = await client.launchJava(playerName.value)
      } else {
        hostAutoLan.value = true
      }
      if (!launched.ok) throw new Error(launched.message || '游戏启动失败')
      if (launched.pid) createLaunchedPid = launched.pid
      if (createAbort?.signal.aborted || createCancelRequested) throw new TerracottaAbortError()
      await new Promise((resolve) => window.setTimeout(resolve, 800))
    }
    stage.value = '正在启动联机组件'
    const started = await client.startTerracotta(playerName.value, '')
    stage.value = hostAutoLan.value
      ? '正在等待游戏进入世界并自动开放局域网'
      : '请在游戏内进入或创建世界，按 Esc → 对局域网开放'
    const finalCode = await waitForHostRoom(started)
    if (createAbort?.signal.aborted) {
      throw new TerracottaAbortError()
    }
    if (createForm.isPublic) {
      stage.value = '正在发布房间'
      const loader = normalizeFriendLoader(createProfile.loader)
      const published = await publishRoom({
        name: createForm.name.trim(),
        description: createForm.description.trim(),
        roomCode: finalCode,
        versionId: entry.id,
        mcVersion: createMcVersion,
        edition: 'java',
        loader,
        modCount: createProfile.modCount ?? entry.modCount ?? 0,
        hasResourcePack: createForm.hasResourcePack,
        maxPlayers: createForm.maxPlayers,
        category: selectedCategory.value,
        premiumOnly: createForm.premiumOnly,
      })
      if (createForm.premiumOnly) {
        const synced = await client.setLobbyRoomPolicy(finalCode, true).catch(() => null)
        if (synced?.shared) {
          policyRoomCode.value = finalCode
        } else {
          notify('房间已创建，但正版验证设置未同步到云端，请检查网络后重试', true)
        }
      }
      view.value = 'rooms'
      notify(published ? '房间已公开到联机大厅' : '房间已创建 未同步到大厅')
    } else {
      if (createForm.premiumOnly) {
        const synced = await client.setLobbyRoomPolicy(finalCode, true).catch(() => null)
        if (synced?.shared) {
          policyRoomCode.value = finalCode
        } else {
          notify('房间已创建，但正版验证设置未同步到云端，请检查网络后重试', true)
          createLaunchedPid = 0
          createOpen.value = false
          return
        }
      }
      notify('房间已创建')
    }
    createLaunchedPid = 0
    createOpen.value = false
  } catch (cause) {
    const causeText = errorText(cause)
    const cancelled =
      createCancelRequested ||
      Boolean(createAbort?.signal.aborted) ||
      cause instanceof TerracottaAbortError ||
      /CANCELLED|已取消/.test(causeText)
    if (cancelled) {
      await client.cancelTerracottaInstall().catch(() => undefined)
    }
    await client.stopTerracotta().catch(() => undefined)
    await closeCreateLaunchedGame()
    if (cancelled) {
      error.value = ''
      createOpen.value = false
      notify('已取消创建房间')
    } else {
      error.value = causeText
    }
  } finally {
    createLaunchedPid = 0
    createAbort = null
    createCancelRequested = false
    createCancelling.value = false
    hostAutoLan.value = false
    busy.value = ''
    stage.value = ''
  }
}

async function cancelJoinFlow(): Promise<void> {
  if (busy.value !== 'join') return
  if (joinCancelling.value) return
  joinCancelRequested = true
  joinCancelling.value = true
  stage.value = '正在取消并清理已下载文件'
  joinAbort?.abort()
  await client.cancelTerracottaInstall().catch(() => undefined)
  await client.stopTerracotta().catch(() => undefined)
  await client.stopBedrockTunnel().catch(() => undefined)
}

async function leaveRoom(): Promise<void> {
  if (busy.value === 'create') {
    await cancelCreate()
    return
  }
  if (busy.value === 'join') {
    await cancelJoinFlow()
    return
  }
  if (busy.value) return
  busy.value = 'leave'
  error.value = ''
  try {
    const publishedId = client.hostedLobbyRoomId.value
    if (publishedId) {
      await client.removeLobbyRoom(publishedId).catch(() => undefined)
    }
    if (policyRoomCode.value) {
      await client.setLobbyRoomPolicy(policyRoomCode.value, false).catch(() => undefined)
      policyRoomCode.value = ''
    }
    await client.stopTerracotta().catch(() => undefined)
    await client.stopBedrockTunnel().catch(() => undefined)
    bedrockRoom.value = null
    joinedRoomName.value = ''
    notify('已离开房间')
  } finally {
    busy.value = ''
  }
}

function findInstalledRoomVersion(room: LobbyRoom) {
  const mcVersion = room.mcVersion || room.versionId
  const loader = normalizeFriendLoader(room.loader)
  return (
    installedVersions.value.find((entry) => {
      const profile = inferFriendVersionProfile(entry, installedVersions.value)
      const entryMc = profile.mcVersion || entry.mcVersion || ''
      const entryLoader = normalizeFriendLoader(profile.loader || entry.loader || 'vanilla')
      if (entryLoader === loader && entryMc === mcVersion) return true
      return entry.id === room.versionId
    }) ?? null
  )
}

async function joinRoom(room: LobbyRoom): Promise<void> {
  if (busy.value) return
  if (roomActive.value) {
    notify(isHosting.value ? '请先关闭当前房间' : '请先离开当前房间', true)
    return
  }
  if (!overview.value.loggedIn) {
    notify('加入公开房间需要登录 ACL 账户', true)
    return
  }
  if (isOwnRoom(room)) {
    notify('这是你创建的房间')
    return
  }
  if (roomExpired(room)) {
    markRoomExpired(room)
    return
  }
  if (room.premiumOnly && !microsoftPremium.value) {
    notify('该房间开启了正版验证，需要登录微软正版账号才能加入', true)
    return
  }
  if (editionOf(room) === 'bedrock' && !microsoftPremium.value) {
    notify('需要登录微软账号', true)
    return
  }
  busy.value = 'join'
  joinCancelRequested = false
  joinCancelling.value = false
  joinAbort = new AbortController()
  error.value = ''
  stage.value = '正在准备版本'
  try {
    const latest = await client.loadLobbyOverview().catch(() => null)
    if (latest && !latest.rooms.some((item) => item.id === room.id)) {
      throw new Error('该房间已失效')
    }
    lobbyNow.value = Math.floor(Date.now() / 1000)
    if (roomExpired(room)) {
      throw new Error('该房间已失效')
    }
    if (editionOf(room) === 'bedrock') {
      const wanted = room.mcVersion || room.versionId
      const p2pCode = normalizeBedrockRoomCode(room.roomCode)
      if (p2pCode) {
        await startBedrockGuestJoin(p2pCode, room.name, wanted, room.versionId)
        return
      }
      const installed = client.versions.value.bedrock.find(
        (entry) => entry.id === room.versionId || entry.id === wanted || entry.mcVersion === wanted,
      ) ?? client.versions.value.bedrock.find((entry) => entry.id === client.config.value.selectedBedrockVersion) ?? client.versions.value.bedrock[0]
      if (!installed) throw new Error('没有找到可启动的基岩版版本')
      await client.selectVersion('bedrock', installed.id)
      const connectUri = bedrockConnectUri(room.roomCode)
      if (!connectUri) throw new Error('该房间不是新版 P2P 房间，请让房主更新 ACL 后重新创建')
      stage.value = `正在连接 ${room.roomCode}`
      const prepared = await client.prepareLaunch('bedrock')
      if (!prepared.ok) throw new Error(prepared.message || '启动准备失败')
      const launched = await client.launchBedrock(connectUri)
      if (!launched.ok) throw new Error(launched.message || '游戏启动失败')
      joinedRoomName.value = room.name
      notify(launched.joinMode === 'server_list' ? '已启动基岩版，请在「多人游戏 → 服务器」中进入「ACL 好友房间」' : `正在连接 ${room.roomCode}`)
      return
    }
    const mcVersion = room.mcVersion || room.versionId
    if (!mcVersion) throw new Error('房间版本信息不完整')
    const loader = normalizeFriendLoader(room.loader) as FriendLoader
    let installed = findInstalledRoomVersion(room)
    if (!installed) {
      stage.value = `正在安装 ${mcVersion}，${loaderDisplayName(loader)}`
      let loaderVersion = ''
      if (loader !== 'vanilla') {
        const versions = await client.loadJavaLoaderVersions(loader, mcVersion)
        loaderVersion = versions.find((item) => item.stable)?.version ?? versions[0]?.version ?? ''
      }
      const summary = await client.installJavaVersion(mcVersion, {
        loader,
        loaderVersion: loaderVersion || undefined,
      })
      await client.refreshVersions('java')
      installed =
        installedVersions.value.find((entry) => entry.id === (summary.id || mcVersion)) ??
        findInstalledRoomVersion(room)
      if (!installed) throw new Error('未找到可启动的版本')
    }
    if (client.config.value.selectedJavaVersion !== installed.id || client.config.value.edition !== 'java') {
      await client.selectVersion('java', installed.id)
    }
    stage.value = '正在加入房间'
    let terracotta = await client.refreshTerracotta()
    if (!terracotta.installed) {
      stage.value = '正在准备陶瓦联机组件'
      terracotta = await client.installTerracotta()
    }
    if (joinAbort?.signal.aborted || joinCancelRequested) throw new TerracottaAbortError()
    const normalizedRoom = normalizeTerracottaRoomCode(room.roomCode)
    const roomCode = normalizedRoom.valid ? normalizedRoom.code : room.roomCode
    const joined = await client.joinTerracotta(playerName.value, roomCode)
    const quickPlayAddress = await waitForGuestRoom(joined, roomCode)
    stage.value = '正在准备游戏'
    const prepared = await client.prepareLaunch('java')
    if (!prepared.ok) throw new Error(prepared.message || '启动准备失败')
    stage.value = '正在进入世界'
    const launched = await client.launchJava(playerName.value, { quickPlayMultiplayer: quickPlayAddress })
    if (!launched.ok) throw new Error(launched.message || '游戏启动失败')
    joinedRoomName.value = room.name
    notify(`已加入 ${room.name}`)
    await client.loadLobbyOverview().catch(() => undefined)
  } catch (cause) {
    const causeText = errorText(cause)
    const cancelled =
      joinCancelRequested ||
      Boolean(joinAbort?.signal.aborted) ||
      cause instanceof TerracottaAbortError ||
      /CANCELLED|已取消/.test(causeText)
    if (cancelled) {
      await client.cancelTerracottaInstall().catch(() => undefined)
      error.value = ''
      notify('已取消加入房间，已清理下载文件')
    } else {
      error.value = causeText
      if (causeText === '该房间已失效') {
        client.showAppToast('该房间已失效', 3200)
        void client.loadLobbyOverview().catch(() => undefined)
      }
    }
    if (editionOf(room) === 'bedrock') {
      await client.stopBedrockTunnel().catch(() => undefined)
      bedrockRoom.value = null
    }
    await client.resetTerracotta().catch(() => undefined)
  } finally {
    joinAbort = null
    joinCancelRequested = false
    joinCancelling.value = false
    busy.value = ''
    stage.value = ''
  }
}

async function joinByRoomCode(): Promise<void> {
  const code = joinCode.value.trim()
  if (!code || busy.value) return
  if (roomActive.value) {
    notify(isHosting.value ? '请先关闭当前房间' : '请先离开当前房间', true)
    return
  }
  const normalizedInput = normalizeTerracottaRoomCode(code)
  const matchedCode = normalizedInput.valid ? normalizedInput.code : code
  const matched = overview.value.rooms.find((room) => {
    const roomCanonical = normalizeTerracottaRoomCode(room.roomCode)
    const roomKey = roomCanonical.valid ? roomCanonical.code : room.roomCode
    return roomKey.toUpperCase() === matchedCode.toUpperCase() || room.id.toUpperCase() === code.toUpperCase()
  })
  if (matched) {
    await joinRoom(matched)
    return
  }
  const p2pCode = normalizeBedrockRoomCode(code)
  if (p2pCode) {
    if (!microsoftPremium.value) {
      notify('联机加入基岩版需要先登录微软账号', true)
      return
    }
    const matchedBedrock = overview.value.rooms.find(
      (room) => editionOf(room) === 'bedrock' && normalizeBedrockRoomCode(room.roomCode) === p2pCode,
    )
    if (matchedBedrock) {
      await joinRoom(matchedBedrock)
      return
    }
    busy.value = 'join'
    joinCancelRequested = false
    joinCancelling.value = false
    joinAbort = new AbortController()
    error.value = ''
    stage.value = '正在查找基岩版房间'
    try {
      const policy = await client.getLobbyRoomPolicy(p2pCode).catch(() => null)
      if (policy?.premiumOnly && !microsoftPremium.value) {
        throw new Error('该房间开启了正版验证，需要登录微软正版账号才能加入')
      }
      await startBedrockGuestJoin(p2pCode, `基岩版房间 ${p2pCode}`)
      joinCode.value = ''
    } catch (cause) {
      const causeText = errorText(cause)
      const cancelled = joinCancelRequested || Boolean(joinAbort?.signal.aborted) || cause instanceof TerracottaAbortError || /CANCELLED|已取消/.test(causeText)
      await client.stopBedrockTunnel().catch(() => undefined)
      bedrockRoom.value = null
      if (cancelled) {
        error.value = ''
        notify('已取消加入房间')
      } else {
        error.value = causeText
        notify(causeText, true)
      }
    } finally {
      joinAbort = null
      joinCancelRequested = false
      joinCancelling.value = false
      busy.value = ''
      stage.value = ''
    }
    return
  }
  const bedrockUri = bedrockConnectUri(code)
  if (bedrockUri) {
    if (!microsoftPremium.value) {
      notify('联机加入基岩版需要先登录微软账号', true)
      return
    }
    notify('这是旧版基岩房间地址，请让房主更新 ACL 后使用 B/ 开头房间 ID', true)
    return
  }
  const normalizedRoom = normalizeTerracottaRoomCode(code)
  if (!normalizedRoom.valid) {
    error.value = '房间 ID 格式不正确，应为 U/XXXX-XXXX-XXXX-XXXX 或 B/XXXX-XXXX-XXXX-XXXX（可只填 XXXX-XXXX-XXXX-XXXX）'
    notify(error.value, true)
    return
  }
  const roomCode = normalizedRoom.code
  try {
    const policy = await client.getLobbyRoomPolicy(roomCode)
    if (policy.premiumOnly && !microsoftPremium.value) {
      error.value = '该房间开启了正版验证，需要登录微软正版账号才能加入'
      notify(error.value, true)
      return
    }
  } catch {
    // A missing policy lookup must not block joining; public rooms carry the flag in the overview.
  }
  joinCode.value = roomCode
  busy.value = 'join'
  joinCancelRequested = false
  joinCancelling.value = false
  joinAbort = new AbortController()
  error.value = ''
  stage.value = '正在加入房间'
  try {
    let terracotta = await client.refreshTerracotta()
    if (!terracotta.installed) {
      stage.value = '正在准备陶瓦联机组件'
      terracotta = await client.installTerracotta()
    }
    if (joinAbort?.signal.aborted || joinCancelRequested) throw new TerracottaAbortError()
    const joined = await client.joinTerracotta(playerName.value, roomCode)
    const quickPlayAddress = await waitForGuestRoom(joined, roomCode)
    stage.value = '正在准备游戏'
    const prepared = await client.prepareLaunch('java')
    if (!prepared.ok) throw new Error(prepared.message || '启动准备失败')
    stage.value = '正在进入世界'
    const launched = await client.launchJava(playerName.value, { quickPlayMultiplayer: quickPlayAddress })
    if (!launched.ok) throw new Error(launched.message || '游戏启动失败')
    joinedRoomName.value = `房间 ${roomCode}`
    joinCode.value = ''
    notify('已加入房间')
  } catch (cause) {
    const causeText = errorText(cause)
    const cancelled =
      joinCancelRequested ||
      Boolean(joinAbort?.signal.aborted) ||
      cause instanceof TerracottaAbortError ||
      /CANCELLED|已取消/.test(causeText)
    if (cancelled) {
      await client.cancelTerracottaInstall().catch(() => undefined)
      error.value = ''
      notify('已取消加入房间，已清理下载文件')
    } else {
      error.value = causeText
    }
    await client.stopBedrockTunnel().catch(() => undefined)
    await client.resetTerracotta().catch(() => undefined)
  } finally {
    joinAbort = null
    joinCancelRequested = false
    joinCancelling.value = false
    busy.value = ''
    stage.value = ''
  }
}

async function joinServer(server: LobbyServer): Promise<void> {
  if (serverBusyId.value) return
  if (roomActive.value) {
    notify(isHosting.value ? '请先关闭当前房间' : '请先离开当前房间', true)
    return
  }
  error.value = ''
  if (!microsoftPremium.value) {
    notify('加入服务器需要先登录微软正版账号', true)
    return
  }
  if (editionOf(server) === 'bedrock') {
    serverBusyId.value = server.id
    try {
      const installed =
        client.versions.value.bedrock.find((entry) => server.versionId && entry.id === server.versionId) ??
        client.versions.value.bedrock.find((entry) => entry.id === client.config.value.selectedBedrockVersion) ??
        client.versions.value.bedrock[0]
      if (!installed) throw new Error('请先安装一个基岩版版本')
      await client.selectVersion('bedrock', installed.id)
      const prepared = await client.prepareLaunch('bedrock')
      if (!prepared.ok) throw new Error(prepared.message || '启动准备失败')
      const connectUri = `minecraft://connect?serverUrl=${encodeURIComponent(server.address)}&serverPort=${server.port || 19132}`
      const launched = await client.launchBedrock(connectUri)
      if (!launched.ok) throw new Error(launched.message || '游戏启动失败')
      const address = server.port === 19132 ? server.address : `${server.address}:${server.port}`
      notify(launched.joinMode === 'server_list' ? '已启动基岩版，请在「多人游戏 → 服务器」中进入「ACL 好友房间」' : '正在连接 ' + address)
    } catch (cause) {
      error.value = errorText(cause)
    } finally {
      serverBusyId.value = ''
    }
    return
  }
  const installed =
    installedVersions.value.find((entry) => server.versionId && entry.id === server.versionId) ??
    installedVersions.value.find((entry) => entry.id === client.config.value.selectedJavaVersion) ??
    installedVersions.value[0]
  if (!installed) {
    error.value = '请先安装一个 Java 版本'
    return
  }
  serverBusyId.value = server.id
  try {
    if (client.config.value.selectedJavaVersion !== installed.id || client.config.value.edition !== 'java') {
      await client.selectVersion('java', installed.id)
    }
    const prepared = await client.prepareLaunch('java')
    if (!prepared.ok) throw new Error(prepared.message || '启动准备失败')
    const address = server.port === 25565 ? server.address : `${server.address}:${server.port}`
    const launched = await client.launchJava(undefined, { quickPlayMultiplayer: address })
    if (!launched.ok) throw new Error(launched.message || '游戏启动失败')
    notify(`正在进入 ${server.name}`)
  } catch (cause) {
    error.value = errorText(cause)
  } finally {
    serverBusyId.value = ''
  }
}

function roomJoined(room: LobbyRoom): boolean {
  return roomActive.value && !isHosting.value && activeRoomCode.value === room.roomCode
}

function formatCount(value: number): string {
  return value >= 10000 ? `${(value / 10000).toFixed(1)} 万` : String(value)
}

async function refreshLobby(announce = true): Promise<void> {
  if (lobbyRefreshing.value) {
    return
  }
  lobbyRefreshing.value = true
  if (announce) {
    error.value = ''
    notice.value = ''
    if (noticeTimer) window.clearTimeout(noticeTimer)
  }
  try {
    await client.loadLobbyOverview()
    lobbyNow.value = Math.floor(Date.now() / 1000)
    if (announce) notify('大厅已刷新')
  } catch (cause) {
    if (announce) notify(errorText(cause), true)
  } finally {
    lobbyRefreshing.value = false
  }
}

onMounted(() => {
  void client.loadLobbyOverview().catch((cause) => {
    error.value = errorText(cause)
  })
  lobbyClockTimer = window.setInterval(() => {
    lobbyNow.value = Math.floor(Date.now() / 1000)
  }, 5000)
  lobbyAutoRefreshTimer = window.setInterval(() => {
    if (document.visibilityState === 'hidden' || busy.value || lobbyRefreshing.value || lobbyLoading.value) return
    if (view.value !== 'rooms') return
    void refreshLobby(false)
  }, 10000)
})

onBeforeUnmount(() => {
  if (lobbyClockTimer) window.clearInterval(lobbyClockTimer)
  if (lobbyAutoRefreshTimer) window.clearInterval(lobbyAutoRefreshTimer)
})
</script>

<template>
  <section class="lobby" aria-label="联机大厅">
    <div v-if="notice || error" class="lobby-banner" :class="{ 'is-error': error }" role="status">
      <AclIcon :name="error ? 'info_16_regular' : 'checkmark_16_regular'" :size="13" />
      <span>{{ error || notice }}</span>
      <button v-if="error && !overview.loggedIn && error.includes('ACL')" class="lobby-banner__link" type="button" @click="client.navigate('account')">前往登录</button>
    </div>

    <header class="lobby-top">
      <div class="lobby-switch" role="tablist" aria-label="大厅类型">
        <button type="button" role="tab" :aria-selected="view === 'rooms'" :class="{ 'is-active': view === 'rooms' }" @click="setView('rooms')">房间</button>
        <button type="button" role="tab" :aria-selected="view === 'servers'" :class="{ 'is-active': view === 'servers' }" @click="setView('servers')">服务器</button>
      </div>
      <div class="lobby-search">
        <AclIcon name="search_24_regular" :size="15" />
        <input v-model="query" type="search" :placeholder="searchPlaceholder" :aria-label="searchPlaceholder" />
      </div>
      <div class="lobby-account">
        <template v-if="lobbyLoading && !lobbyLoaded">
          <span>加载中</span>
        </template>
        <template v-else-if="overview.loggedIn">
          <span class="lobby-account__name">{{ overview.account?.username }}</span>
        </template>
        <template v-else>
          <span>未登录</span>
          <button type="button" @click="client.navigate('account')">登录 ACL 账号</button>
        </template>
      </div>
      <button
        class="lobby-refresh"
        type="button"
        aria-label="刷新联机大厅"
        :disabled="lobbyRefreshing"
        data-lobby-refresh
        @click="refreshLobby()"
      >
        <AclIcon name="arrow_clockwise_20_regular" :size="15" :class="{ 'is-spinning': lobbyRefreshing }" />
        <span>{{ lobbyRefreshing ? '刷新中' : '刷新' }}</span>
      </button>
      <button
        v-if="view === 'rooms'"
        class="lobby-primary"
        type="button"
        data-lobby-create
        :disabled="(lobbyLoading && !lobbyLoaded) || Boolean(busy)"
        @click="openCreate"
      >
        <AclIcon name="add_20_regular" :size="15" />
        <span>创建房间</span>
      </button>
      <button
        v-else
        class="lobby-primary"
        type="button"
        data-lobby-server-create
        :disabled="(lobbyLoading && !lobbyLoaded) || Boolean(busy)"
        @click="openServerForm()"
      >
        <AclIcon name="add_20_regular" :size="15" />
        <span>添加服务器</span>
      </button>
    </header>

    <div class="lobby-filters" aria-label="筛选">
      <template v-if="view === 'rooms' || serverScope === 'all'">
        <div class="lobby-edition" role="tablist" aria-label="游戏版本">
          <button
            v-for="item in editionTabs"
            :key="item.id"
            type="button"
            role="tab"
            :aria-selected="edition === item.id"
            :class="{ 'is-active': edition === item.id }"
            @click="edition = item.id"
          >{{ item.label }}</button>
        </div>
        <span class="lobby-filters__divider" aria-hidden="true"></span>
        <button
          v-for="item in categoryTabs"
          :key="item.id"
          type="button"
          role="tab"
          :aria-selected="category === item.id"
          :class="{ 'is-active': category === item.id }"
          @click="category = item.id"
        >{{ item.label }}</button>
      </template>
      <div v-else class="lobby-mine-summary">
        <AclIcon name="server_20_regular" :size="13" />
        <span>已发布服务器</span>
        <strong>{{ myServers.length }}</strong>
      </div>
      <div v-if="view === 'rooms'" class="lobby-code">
        <input v-model="joinCode" type="text" maxlength="64" placeholder="输入房间 ID（U/ 或 B/ 开头）" aria-label="输入房间 ID（U/ 或 B/ 开头）" @keydown.enter.prevent="joinByRoomCode" />
        <button type="button" :disabled="!joinCode.trim() || Boolean(busy)" @click="joinByRoomCode">加入</button>
      </div>
      <div v-else class="lobby-scope" role="tablist" aria-label="服务器列表">
        <button type="button" role="tab" :aria-selected="serverScope === 'all'" :class="{ 'is-active': serverScope === 'all' }" @click="setServerScope('all')">全部服务器</button>
        <button type="button" role="tab" :aria-selected="serverScope === 'mine'" :class="{ 'is-active': serverScope === 'mine' }" @click="setServerScope('mine')">
          <span>我的服务器</span>
          <span v-if="myServers.length > 0" class="lobby-scope__count">{{ myServers.length }}</span>
        </button>
      </div>
    </div>

    <div class="lobby-scroll">
      <section v-if="roomActive || stage" class="active-room" :class="{ 'is-guest': !isHosting && roomActive }">
        <div class="active-room__icon"><AclIcon :name="isHosting ? 'server_20_regular' : 'globe_20_regular'" :size="18" /></div>
        <div class="active-room__copy">
          <strong>{{ isHosting || busy === 'create' ? '我的房间' : joinedRoomName ? `已加入 ${joinedRoomName}` : '正在加入房间' }}</strong>
          <span v-if="stage">{{ stage }}</span>
          <div v-if="terracottaProgress" class="terracotta-progress" role="status" data-terracotta-progress>
            <div class="terracotta-progress__head">
              <span>{{ terracottaProgressText }}</span>
              <strong>{{ terracottaProgressPercent().toFixed(0) }}%</strong>
            </div>
            <div class="terracotta-progress__track"><span :style="{ width: `${terracottaProgressPercent()}%` }" /></div>
            <div class="terracotta-progress__meta">{{ terracottaProgressDetail() }}</div>
          </div>
          <span v-else-if="isHosting && isRoomPubliclyListed">已公开</span>
          <span v-else-if="busy === 'create' && createForm.isPublic">正在公开房间</span>
          <span v-else-if="isHosting">仅凭房间 ID 加入</span>
          <span v-else>联机进行中</span>
          <div v-if="bedrockRoom" class="active-room__bedrock-hint" data-bedrock-tunnel-hint>
            <template v-if="bedrockRoom.host">自动 P2P 通道已开启：请在游戏内开启多人游戏并放行防火墙 UDP 19132；严格 NAT 下需在路由器把 UDP 19132 端口转发到本机，好友无需端口映射。</template>
            <template v-else>已通过 P2P 隧道转发到本机 127.0.0.1:{{ bedrockRoom.localPort }}，无需端口映射；若一直连不上，请房主放行 UDP 19132 或设置路由器端口转发。</template>
          </div>
        </div>
        <span v-if="natState" class="active-room__nat">
          <AclIcon name="plug_connected_20_regular" :size="12" />
          {{ natState }}
        </span>
        <div v-if="activeRoomCode" class="active-room__code">
          <code>{{ activeRoomCode }}</code>
          <button type="button" @click="copyText(activeRoomCode, '房间 ID 已复制')">复制</button>
        </div>
        <button v-if="roomActive || busy === 'leave' || busy === 'create' || busy === 'join'" class="active-room__leave" type="button" :disabled="busy === 'leave' || createCancelling || joinCancelling" @click="busy === 'create' ? cancelCreate() : busy === 'join' ? cancelJoinFlow() : leaveRoom()">
          {{ createCancelling || joinCancelling ? '正在取消并清理' : busy === 'create' ? '取消创建' : busy === 'join' ? '取消加入' : busy === 'leave' ? '正在离开' : '离开房间' }}
        </button>
      </section>

      <template v-if="view === 'rooms'">
        <div v-if="lobbyLoading && !lobbyLoaded" class="lobby-grid" aria-busy="true" aria-label="正在加载联机大厅">
          <article v-for="index in 6" :key="index" class="lobby-card lobby-card--skeleton" aria-hidden="true">
            <div class="lobby-skeleton__head">
              <span class="acl-skeleton lobby-skeleton__title" />
              <span class="acl-skeleton lobby-skeleton__tag" />
            </div>
            <span class="acl-skeleton lobby-skeleton__sub" />
            <span class="acl-skeleton lobby-skeleton__line" />
            <span class="acl-skeleton lobby-skeleton__line is-short" />
            <div class="lobby-skeleton__foot">
              <span class="acl-skeleton lobby-skeleton__code" />
              <span class="acl-skeleton lobby-skeleton__button" />
            </div>
          </article>
        </div>
        <div v-else-if="filteredRooms.length === 0" class="lobby-empty">
          <AclIcon name="globe_20_regular" :size="22" />
          <strong>暂无房间</strong>
        </div>
        <div v-else class="lobby-grid acl-fade-in">
          <article
            v-for="room in filteredRooms"
            :key="room.id"
            class="lobby-card is-clickable"
            :class="{ 'is-expired': roomExpired(room) }"
            data-lobby-room
            role="button"
            tabindex="0"
            :aria-label="`加入房间 ${room.name}`"
            :aria-disabled="Boolean(busy) || roomJoined(room) || isOwnRoom(room) || roomExpired(room)"
            @click="handleRoomCardClick(room)"
            @keydown.enter.prevent="handleRoomCardClick(room)"
            @keydown.space.prevent="handleRoomCardClick(room)"
          >
            <header class="lobby-card__head">
              <div>
                <h3>{{ room.name }}</h3>
                <span class="lobby-card__host">{{ room.host }} {{ room.versionId || room.mcVersion }} {{ editionLabel(room) }}</span>
              </div>
              <span class="lobby-tag" :class="`is-${room.category}`">{{ categoryLabels[room.category] }}</span>
            </header>
            <p class="lobby-card__desc">{{ room.description || '没有房间描述' }}</p>
            <div class="lobby-card__meta">
              <span><AclIcon name="people_24_regular" :size="13" />{{ room.players }}/{{ room.maxPlayers }}</span>
              <span v-if="editionOf(room) === 'bedrock'"><AclIcon name="person_24_regular" :size="13" />微软账号</span>
              <span v-if="editionOf(room) === 'java' && room.loader !== 'vanilla'">{{ loaderDisplayName(normalizeFriendLoader(room.loader)) }}</span>
              <span v-if="room.modCount > 0">{{ room.modCount }} 个模组</span>
              <span v-if="room.premiumOnly" class="lobby-premium-tag">正版验证</span>
            </div>
            <footer class="lobby-card__foot">
              <code class="lobby-card__code">{{ room.roomCode }}</code>
              <span v-if="!isOwnRoom(room) && roomExpired(room)" class="lobby-card__expired">该房间已失效</span>
              <button
                v-else-if="!isOwnRoom(room)"
                class="lobby-card__join"
                type="button"
                :disabled="Boolean(busy) || roomJoined(room) || roomExpired(room)"
                @click.stop="joinRoom(room)"
              >{{ roomJoined(room) ? '已加入' : busy === 'join' ? '加入中' : '加入' }}</button>
              <span v-else class="lobby-card__mine">我的房间</span>
            </footer>
          </article>
        </div>
      </template>

      <template v-else>
        <div v-if="lobbyLoading && !lobbyLoaded" class="lobby-grid" aria-busy="true" aria-label="正在加载服务器列表">
          <article v-for="index in 4" :key="index" class="lobby-card lobby-card--skeleton" aria-hidden="true">
            <div class="lobby-skeleton__head">
              <span class="acl-skeleton lobby-skeleton__title" />
              <span class="acl-skeleton lobby-skeleton__tag" />
            </div>
            <span class="acl-skeleton lobby-skeleton__sub" />
            <span class="acl-skeleton lobby-skeleton__line" />
            <span class="acl-skeleton lobby-skeleton__line is-short" />
            <div class="lobby-skeleton__foot">
              <span class="acl-skeleton lobby-skeleton__code" />
              <span class="acl-skeleton lobby-skeleton__button" />
            </div>
          </article>
        </div>
        <div v-else-if="visibleServers.length === 0" class="lobby-empty">
          <AclIcon name="server_20_regular" :size="22" />
          <strong>{{ serverEmptyTitle }}</strong>
          <template v-if="serverScope === 'mine' && myServers.length === 0">
                        <button class="lobby-empty__action" type="button" :disabled="Boolean(busy)" @click="openServerForm()">添加服务器</button>
          </template>
        </div>
        <div v-else class="lobby-grid acl-fade-in" :class="{ 'is-mine': serverScope === 'mine' }">
          <article
            v-for="server in visibleServers"
            :key="server.id"
            class="lobby-card"
            data-lobby-server
            :data-lobby-scope="serverScope === 'mine' ? 'mine' : 'all'"
          >
            <header class="lobby-card__head">
              <div>
                <h3>{{ server.name }}</h3>
                <span class="lobby-card__host">{{ server.host }} 发布 {{ server.versionId || '全版本' }} {{ editionLabel(server) }}</span>
              </div>
              <span class="lobby-tag" :class="`is-${server.category}`">{{ categoryLabels[server.category] }}</span>
            </header>
            <p class="lobby-card__desc">{{ server.description || '没有描述' }}</p>
            <div class="lobby-card__meta">
              <span><AclIcon name="people_24_regular" :size="13" />{{ formatCount(server.maxPlayers) }} 人上限</span>
              <span>{{ server.official ? '官方服务器' : '玩家服务器' }}</span>
              <span v-if="editionOf(server) === 'bedrock'"><AclIcon name="person_24_regular" :size="13" />微软账号</span>
            </div>
            <footer class="lobby-card__foot">
              <code class="lobby-card__code">{{ server.address }}:{{ server.port }}</code>
              <div v-if="serverScope === 'mine'" class="lobby-card__actions">
                <button class="lobby-card__ghost" data-server-edit type="button" :disabled="Boolean(busy)" @click="openServerForm(server)">编辑</button>
                <button class="lobby-card__ghost is-danger" data-server-remove type="button" :disabled="Boolean(busy)" @click="removeServer(server)">
                  {{ serverRemovingId === server.id ? '下架中' : '下架' }}
                </button>
              </div>
              <button v-else class="lobby-card__join" type="button" :disabled="Boolean(serverBusyId)" @click="joinServer(server)">
                {{ serverBusyId === server.id ? '进入中' : '加入' }}
              </button>
            </footer>
          </article>
        </div>
      </template>
    </div>

    <div v-if="createOpen" class="lobby-modal" role="dialog" aria-modal="true" aria-label="创建房间" @click.self="cancelCreate">
      <form class="lobby-dialog" @submit.prevent="submitCreate">
        <header class="lobby-dialog__head">
          <h2>创建房间</h2>
          <button type="button" aria-label="关闭" :disabled="createCancelling" @click="cancelCreate"><AclIcon name="dismiss_16_regular" :size="15" /></button>
        </header>
        <div class="lobby-dialog__body">
          <p v-if="error" class="lobby-dialog__error" role="alert">{{ error }}</p>
          <fieldset class="lobby-dialog__fields" :disabled="busy === 'create'">
            <div class="lobby-field">
              <span>版本类型</span>
              <div class="lobby-edition-pick" role="tablist" aria-label="创建房间版本类型">
                <button type="button" role="tab" :aria-selected="createForm.edition === 'java'" :class="{ 'is-active': createForm.edition === 'java' }" @click="setCreateEdition('java')">Java</button>
                <button type="button" role="tab" :aria-selected="createForm.edition === 'bedrock'" :class="{ 'is-active': createForm.edition === 'bedrock' }" @click="setCreateEdition('bedrock')">基岩版</button>
              </div>
            </div>
            <div class="lobby-field">
              <span>{{ createForm.edition === 'bedrock' ? '基岩版版本' : '游戏版本' }}</span>
              <AclSelect
                :model-value="createForm.versionId"
                :options="createVersionOptions"
                :label="createForm.edition === 'bedrock' ? '基岩版版本' : '游戏版本'"
                :disabled="createVersions.length === 0"
                @update:model-value="createForm.versionId = $event"
              />
            </div>
            <div v-if="createForm.edition === 'bedrock'" class="lobby-bedrock-p2p" data-lobby-bedrock-p2p>
              <strong><AclIcon name="globe_20_regular" :size="14" />自动 P2P 联机通道</strong>
              <span>创建后自动生成 <code>B/XXXX-XXXX-XXXX-XXXX</code> 房间 ID，不再填写内网地址，外网好友也能通过房间 ID 加入。</span>
              <span><b>端口要求：</b>房主需在防火墙放行 <b>UDP 19132</b>，并在基岩版世界开启「多人游戏」；若好友连接超时或双方处于严格 NAT，请在房主路由器将 <b>UDP 19132</b> 端口转发到房主电脑。访客无需映射端口。</span>
            </div>
            <div class="lobby-field-row">
              <div class="lobby-field">
                <span>最大玩家数</span>
                <AclSelect
                  class="lobby-player-select"
                  :model-value="String(createForm.maxPlayers)"
                  :options="playerCountOptions"
                  label="最大玩家数"
                  data-lobby-max-players
                  @update:model-value="setCreateMaxPlayers"
                />
                <em v-if="createPlayerError" class="lobby-field-error" role="alert">{{ createPlayerError }}</em>
              </div>
              <label v-if="createForm.edition !== 'bedrock'" class="lobby-check">
                <input v-model="createForm.hasResourcePack" type="checkbox" />
                <span>使用资源包</span>
              </label>
            </div>
            <label class="lobby-check lobby-check--public lobby-check--premium" :class="{ 'is-disabled': !microsoftPremium }">
              <input v-model="createForm.premiumOnly" type="checkbox" :disabled="!microsoftPremium" data-lobby-premium-only />
              <span>正版验证</span>
              <small>{{ microsoftPremium ? '仅允许正版玩家加入（默认关闭）' : '需先登录微软正版账号' }}</small>
            </label>
            <div class="lobby-public-block">
              <label class="lobby-check lobby-check--public">
                <input v-model="createForm.isPublic" type="checkbox" @change="createPublicTouched = true" />
                <span>公开房间</span>
              </label>
              <div v-if="createForm.isPublic && !overview.loggedIn" class="lobby-login-hint">
                <span>公开房间需要登录 ACL 账号</span>
                <button type="button" @click="goLoginFromCreate">前往登录</button>
              </div>
            </div>
            <div v-if="createForm.isPublic" class="lobby-publish">
              <label class="lobby-field">
                <span>房间名称</span>
                <input v-model="createForm.name" type="text" maxlength="24" placeholder="房间名称" @input="createNameTouched = true" />
              </label>
              <label class="lobby-field">
                <span>房间描述</span>
                <textarea v-model="createForm.description" rows="2" maxlength="80" placeholder="房间描述" />
              </label>
              <div class="lobby-publish__settings">
                <span>{{ createForm.edition === 'bedrock' ? '基岩版' : 'Java' }}</span>
                <span>{{ categoryLabels[selectedCategory] }}</span>
                <span>{{ createForm.edition === 'bedrock' ? (selectedVersionEntry?.id || '未选择版本') : (selectedVersionProfile?.mcVersion || selectedVersionEntry?.id || '未选择版本') }}</span>
                <span>{{ createForm.maxPlayers }} 人</span>
                <span>{{ createForm.edition === 'bedrock' ? '自动 P2P 联机' : '房主主机' }}</span>
              </div>
            </div>
                      </fieldset>
          <p v-if="busy === 'create' && stage" class="lobby-dialog__stage" role="status">{{ stage }}</p>
          <div v-if="terracottaProgress" class="terracotta-progress" role="status" data-terracotta-progress>
            <div class="terracotta-progress__head">
              <span>{{ terracottaProgressText }}</span>
              <strong>{{ terracottaProgressPercent().toFixed(0) }}%</strong>
            </div>
            <div class="terracotta-progress__track"><span :style="{ width: `${terracottaProgressPercent()}%` }" /></div>
            <div class="terracotta-progress__meta">{{ terracottaProgressDetail() }}</div>
          </div>
        </div>
        <footer class="lobby-dialog__foot">
          <button class="lobby-button" type="button" :disabled="createCancelling" @click="cancelCreate">
            {{ createCancelling ? '正在取消' : busy === 'create' ? '取消创建' : '取消' }}
          </button>
          <button class="lobby-primary" type="submit" :disabled="Boolean(busy) || createCancelling || !selectedVersionEntry || Boolean(createPlayerError)">
            {{ createCancelling ? '正在取消' : busy === 'create' ? '创建中' : '创建房间' }}
          </button>
        </footer>
      </form>
    </div>

    <div v-if="serverOpen" class="lobby-modal" role="dialog" aria-modal="true" aria-label="服务器" @click.self="closeServerForm">
      <form class="lobby-dialog" @submit.prevent="submitServer">
        <header class="lobby-dialog__head">
          <h2>{{ serverForm.id ? '编辑服务器' : '添加服务器' }}</h2>
          <button type="button" aria-label="关闭" :disabled="busy === 'server'" @click="closeServerForm"><AclIcon name="dismiss_16_regular" :size="15" /></button>
        </header>
        <div class="lobby-dialog__body">
          <p v-if="serverError" class="lobby-dialog__error" role="alert">{{ serverError }}</p>
          <p v-else-if="!overview.loggedIn" class="lobby-dialog__hint">服务器会先保存在本机，登录 ACL 账号后自动发布到联机大厅。</p>
          <fieldset class="lobby-dialog__fields" :disabled="busy === 'server'">
            <label class="lobby-field">
              <span>服务器名称</span>
              <input v-model="serverForm.name" type="text" maxlength="24" placeholder="服务器名称" />
            </label>
            <label class="lobby-field">
              <span>服务器地址</span>
              <input v-model="serverForm.address" type="text" maxlength="120" placeholder="mc.example.com 或 IP:端口" />
            </label>
            <div class="lobby-field">
              <span>游戏版本</span>
              <AclSelect
                :model-value="serverForm.edition"
                :options="serverEditionOptions"
                label="游戏版本"
                @update:model-value="setServerEdition"
              />
            </div>
            <div class="lobby-field-row">
              <label class="lobby-field">
                <span>支持版本</span>
                <input v-model="serverForm.versionId" type="text" maxlength="32" :placeholder="serverForm.edition === 'bedrock' ? '如 26.70 或全版本' : '如 1.21.4 或全版本'" />
              </label>
              <label class="lobby-field">
                <span>最大玩家数</span>
                <input v-model.number="serverForm.maxPlayers" type="number" min="1" max="100000" />
              </label>
            </div>
            <div class="lobby-field">
              <span>类型</span>
              <AclSelect
                :model-value="serverForm.category"
                :options="serverCategoryOptions"
                label="类型"
                @update:model-value="setServerCategory"
              />
            </div>
            <label class="lobby-field">
              <span>服务器介绍</span>
              <textarea v-model="serverForm.description" rows="2" maxlength="80" placeholder="服务器介绍" />
            </label>
                      </fieldset>
        </div>
        <footer class="lobby-dialog__foot">
          <button class="lobby-button" type="button" :disabled="busy === 'server'" @click="closeServerForm">取消</button>
          <button class="lobby-primary" type="submit" :disabled="Boolean(busy)">
            {{ busy === 'server' ? '保存中' : serverForm.id ? '保存修改' : overview.loggedIn ? '发布服务器' : '添加服务器' }}
          </button>
        </footer>
      </form>
    </div>
  </section>
</template>

<style scoped>
.lobby {
  position: relative;
  display: flex;
  flex-direction: column;
  height: 100%;
  padding: 4px clamp(22px, 3vw, 40px) 0;
  overflow: hidden;
  border-radius: 20px 20px 0 0;
  background: var(--surface);
}

.lobby-banner {
  position: absolute;
  top: 0;
  left: 50%;
  z-index: 30;
  display: inline-flex;
  align-items: center;
  gap: 6px;
  max-width: 560px;
  padding: 7px 13px;
  border: 1px solid color-mix(in srgb, var(--accent) 22%, var(--border));
  border-radius: 999px;
  background: var(--surface);
  color: var(--accent-strong);
  font-size: 11.5px;
  font-weight: 650;
  box-shadow: 0 12px 28px -18px var(--shadow);
  transform: translateX(-50%);
}

.lobby-banner.is-error {
  border-color: color-mix(in srgb, var(--danger) 28%, var(--border));
  color: var(--danger);
}

.lobby-banner__link {
  border: 0;
  background: none;
  color: #2563eb;
  font: inherit;
  text-decoration: underline;
  cursor: pointer;
}

.lobby-top {
  display: flex;
  flex: 0 0 auto;
  align-items: center;
  gap: 10px;
  min-height: 42px;
}

.lobby-switch,
.lobby-filters > button,
.lobby-switch button {
  border: 0;
  background: none;
  font: inherit;
  cursor: pointer;
}

.lobby-switch {
  display: inline-flex;
  padding: 3px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-2);
}

.lobby-switch button {
  height: 30px;
  padding: 0 16px;
  border-radius: 7px;
  color: var(--text-2);
  font-size: 12.5px;
  font-weight: 650;
}

.lobby-switch button.is-active {
  background: var(--surface);
  color: var(--text);
  box-shadow: 0 1px 4px -2px var(--shadow);
}

.lobby-search {
  display: flex;
  flex: 1 1 auto;
  align-items: center;
  gap: 7px;
  max-width: 320px;
  height: 34px;
  padding: 0 11px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  color: var(--text-3);
}

.lobby-search input {
  flex: 1;
  min-width: 0;
  border: 0;
  background: none;
  color: var(--text);
  font: inherit;
  font-size: 12.5px;
  outline: none;
}

.lobby-account {
  display: inline-flex;
  align-items: center;
  gap: 8px;
  margin-left: auto;
  color: var(--text-3);
  font-size: 12px;
}

.lobby-account__name {
  max-width: 140px;
  overflow: hidden;
  color: var(--text-2);
  font-weight: 650;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.lobby-account button {
  height: 30px;
  padding: 0 11px;
  border: 1px solid color-mix(in srgb, var(--accent) 28%, var(--border));
  border-radius: 8px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font: inherit;
  font-size: 12px;
  font-weight: 650;
  cursor: pointer;
}

.lobby-primary {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  height: 34px;
  padding: 0 15px;
  border: 0;
  border-radius: 10px;
  background: var(--accent);
  color: #fff;
  font: inherit;
  font-size: 12.5px;
  font-weight: 700;
  cursor: pointer;
}

.lobby-primary:disabled {
  cursor: not-allowed;
  opacity: 0.55;
}

.lobby-refresh {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  gap: 5px;
  height: 34px;
  padding: 0 12px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  color: var(--text-2);
  font: inherit;
  font-size: 12px;
  font-weight: 650;
  cursor: pointer;
  transition:
    background 150ms ease,
    border-color 150ms ease,
    color 150ms ease,
    transform 160ms var(--ease-out);
}

.lobby-refresh:hover:not(:disabled) {
  border-color: var(--border-strong);
  background: var(--surface-2);
  color: var(--text);
  transform: translateY(-1px);
}

.lobby-refresh:active:not(:disabled) {
  transform: scale(0.97);
}

.lobby-refresh:disabled {
  cursor: default;
  opacity: 0.7;
}

.lobby-refresh .is-spinning {
  animation: lobby-refresh-spin 780ms linear infinite;
}

@keyframes lobby-refresh-spin {
  to { transform: rotate(360deg); }
}

.lobby-filters {
  display: flex;
  flex: 0 0 auto;
  align-items: center;
  gap: 6px;
  padding: 10px 0 8px;
}

.lobby-filters > button {
  height: 28px;
  padding: 0 12px;
  border-radius: 999px;
  color: var(--text-2);
  font-size: 12px;
  font-weight: 600;
}

.lobby-filters > button.is-active {
  background: color-mix(in srgb, var(--accent) 12%, var(--surface));
  color: var(--accent-strong);
}

.lobby-edition {
  display: inline-flex;
  align-items: center;
  gap: 2px;
  padding: 2px;
  border: 1px solid var(--border);
  border-radius: 999px;
  background: var(--surface-2);
}

.lobby-edition button {
  height: 24px;
  padding: 0 10px;
  border: 0;
  border-radius: 999px;
  background: none;
  color: var(--text-2);
  font: inherit;
  font-size: 11.5px;
  font-weight: 650;
  cursor: pointer;
}

.lobby-edition button.is-active {
  background: var(--surface);
  color: var(--accent-strong);
  box-shadow: 0 1px 4px -2px var(--shadow);
}

.lobby-filters__divider {
  width: 1px;
  height: 16px;
  margin: 0 3px;
  background: var(--border);
}

.lobby-edition-pick {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 4px;
  padding: 3px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-2);
}

.lobby-edition-pick button {
  height: 30px;
  border: 0;
  border-radius: 7px;
  background: none;
  color: var(--text-2);
  font: inherit;
  font-size: 12px;
  font-weight: 650;
  cursor: pointer;
}

.lobby-edition-pick button.is-active {
  background: var(--surface);
  color: var(--accent-strong);
  box-shadow: 0 1px 4px -2px var(--shadow);
}

.lobby-premium-note {
  margin: -2px 0 0;
  color: var(--danger);
  font-size: 11px;
  font-weight: 600;
}

.lobby-code {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  margin-left: auto;
}

.lobby-code input {
  width: 224px;
  font-family: 'Cascadia Mono', 'SFMono-Regular', Consolas, 'Liberation Mono', monospace;
  letter-spacing: 0.1px;
  height: 28px;
  padding: 0 9px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text);
  font: inherit;
  font-size: 12px;
  outline: none;
}

.lobby-code button {
  height: 28px;
  padding: 0 11px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text);
  font: inherit;
  font-size: 12px;
  font-weight: 650;
  cursor: pointer;
}

.lobby-code button:disabled {
  opacity: 0.5;
  cursor: not-allowed;
}

.lobby-mine-summary {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  color: var(--text-3);
  font-size: 12px;
  font-weight: 600;
}

.lobby-mine-summary strong {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  min-width: 18px;
  height: 18px;
  padding: 0 5px;
  border-radius: 999px;
  background: var(--surface-2);
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 700;
}

.lobby-scope {
  display: inline-flex;
  align-items: center;
  gap: 2px;
  margin-left: auto;
  padding: 2px;
  border: 1px solid var(--border);
  border-radius: 999px;
  background: var(--surface-2);
}

.lobby-scope button {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  height: 24px;
  padding: 0 11px;
  border: 0;
  border-radius: 999px;
  background: none;
  color: var(--text-2);
  font: inherit;
  font-size: 11.5px;
  font-weight: 650;
  cursor: pointer;
}

.lobby-scope button.is-active {
  background: var(--surface);
  color: var(--accent-strong);
  box-shadow: 0 1px 4px -2px var(--shadow);
}

.lobby-scope__count {
  min-width: 15px;
  height: 15px;
  padding: 0 4px;
  border-radius: 999px;
  background: color-mix(in srgb, var(--accent) 14%, var(--surface));
  color: var(--accent-strong);
  font-size: 10px;
  font-weight: 700;
  line-height: 15px;
  text-align: center;
}

.lobby-scroll {
  flex: 1;
  min-height: 0;
  padding: 2px 2px 14px;
  overflow-y: auto;
}

.active-room {
  display: flex;
  align-items: center;
  gap: 12px;
  margin-bottom: 10px;
  padding: 11px 14px;
  border: 1px solid color-mix(in srgb, var(--accent) 24%, var(--border));
  border-radius: 13px;
  background: color-mix(in srgb, var(--accent) 6%, var(--surface));
}

.active-room.is-guest {
  border-color: color-mix(in srgb, #2563eb 22%, var(--border));
  background: color-mix(in srgb, #2563eb 5%, var(--surface));
}

.active-room__icon {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 34px;
  height: 34px;
  border-radius: 10px;
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.active-room__copy {
  display: flex;
  flex-direction: column;
  gap: 2px;
  min-width: 0;
}

.active-room__copy strong {
  font-size: 13px;
}

.active-room__copy span {
  color: var(--text-3);
  font-size: 11.5px;
}

.active-room__nat {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  gap: 4px;
  padding: 4px 8px;
  border-radius: 999px;
  background: color-mix(in srgb, var(--accent) 11%, var(--surface));
  color: var(--accent-strong);
  font-size: 11px;
  font-weight: 650;
  white-space: nowrap;
}

.active-room.is-guest .active-room__nat {
  background: color-mix(in srgb, #2563eb 10%, var(--surface));
  color: #2563eb;
}

.active-room__code {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  margin-left: auto;
}

.active-room__code code {
  padding: 4px 8px;
  border-radius: 6px;
  background: var(--surface);
  color: var(--text);
  font-family: ui-monospace, SFMono-Regular, Menlo, monospace;
  font-size: 12px;
}

.active-room__code button,
.active-room__leave {
  height: 28px;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text-2);
  font: inherit;
  font-size: 11.5px;
  font-weight: 650;
  cursor: pointer;
}

.active-room__leave:disabled {
  cursor: not-allowed;
  opacity: 0.5;
}

.lobby-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 10px;
}

.lobby-card {
  display: flex;
  flex-direction: column;
  gap: 8px;
  padding: 13px 14px 12px;
  border: 1px solid var(--border);
  border-radius: 13px;
  background: var(--surface);
  box-shadow: 0 8px 20px -18px var(--shadow);
}

.lobby-card--skeleton {
  gap: 9px;
  min-height: 150px;
  pointer-events: none;
}

.lobby-skeleton__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
}

.lobby-skeleton__title {
  width: 44%;
  height: 15px;
}

.lobby-skeleton__tag {
  width: 44px;
  height: 16px;
  border-radius: 999px;
}

.lobby-skeleton__sub {
  width: 62%;
  height: 10px;
}

.lobby-skeleton__line {
  width: 94%;
  height: 10px;
}

.lobby-skeleton__line.is-short {
  width: 58%;
}

.lobby-skeleton__foot {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  margin-top: auto;
  padding-top: 10px;
  border-top: 1px solid color-mix(in srgb, var(--border) 70%, transparent);
}

.lobby-skeleton__code {
  width: 96px;
  height: 14px;
}

.lobby-skeleton__button {
  width: 54px;
  height: 28px;
  border-radius: 8px;
}

.lobby-card__head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 8px;
}

.lobby-card__head h3 {
  margin: 0;
  color: var(--text);
  font-size: 13.5px;
  font-weight: 700;
  line-height: 1.25;
}

.lobby-card__host {
  display: block;
  margin-top: 2px;
  color: var(--text-3);
  font-size: 11px;
}

.lobby-tag {
  flex: 0 0 auto;
  padding: 2px 7px;
  border-radius: 999px;
  font-size: 10.5px;
  font-weight: 650;
}

.lobby-tag.is-vanilla {
  background: color-mix(in srgb, #16a34a 13%, var(--surface));
  color: #15803d;
}

.lobby-tag.is-modded {
  background: color-mix(in srgb, #7c3aed 13%, var(--surface));
  color: #6d28d9;
}

.lobby-tag.is-resourcepack {
  background: color-mix(in srgb, #d97706 14%, var(--surface));
  color: #b45309;
}

.lobby-card__desc {
  min-height: 32px;
  margin: 0;
  color: var(--text-2);
  font-size: 12px;
  line-height: 1.45;
  display: -webkit-box;
  overflow: hidden;
  -webkit-line-clamp: 2;
  -webkit-box-orient: vertical;
}

.lobby-card__meta {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  gap: 10px;
  color: var(--text-3);
  font-size: 11px;
}

.lobby-card__meta span {
  display: inline-flex;
  align-items: center;
  gap: 4px;
}

.lobby-card__foot {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  padding-top: 8px;
  border-top: 1px solid color-mix(in srgb, var(--border) 70%, transparent);
}

.lobby-card__code {
  overflow: hidden;
  color: var(--text-3);
  font-family: ui-monospace, SFMono-Regular, Menlo, monospace;
  font-size: 10.5px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.lobby-card__join {
  flex: 0 0 auto;
  height: 29px;
  padding: 0 14px;
  border: 0;
  border-radius: 8px;
  background: var(--accent);
  color: #fff;
  font: inherit;
  font-size: 12px;
  font-weight: 700;
  cursor: pointer;
}

.lobby-card__join:disabled {
  cursor: not-allowed;
  opacity: 0.55;
}

.lobby-card__mine {
  color: var(--text-3);
  font-size: 11.5px;
  font-weight: 650;
}

.lobby-card__actions {
  display: inline-flex;
  flex: 0 0 auto;
  gap: 6px;
}

.lobby-card__ghost {
  height: 29px;
  padding: 0 11px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text-2);
  font: inherit;
  font-size: 12px;
  font-weight: 650;
  cursor: pointer;
}

.lobby-card__ghost.is-danger {
  border-color: color-mix(in srgb, var(--danger) 28%, var(--border));
  color: var(--danger);
}

.lobby-card__ghost:disabled {
  cursor: not-allowed;
  opacity: 0.55;
}

.lobby-empty {
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 7px;
  height: 100%;
  min-height: 220px;
  color: var(--text-3);
}

.lobby-empty strong {
  color: var(--text-2);
  font-size: 13px;
}

.lobby-empty span {
  font-size: 12px;
}

.lobby-empty__action {
  height: 30px;
  margin-top: 3px;
  padding: 0 13px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text);
  font: inherit;
  font-size: 12px;
  font-weight: 650;
  cursor: pointer;
}

.lobby-empty__action:hover {
  border-color: var(--border-strong);
}

.lobby-empty__action:disabled {
  cursor: not-allowed;
  opacity: 0.55;
}

.lobby-modal {
  position: fixed;
  inset: 0;
  z-index: 80;
  box-sizing: border-box;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 58px 24px 86px;
  background: rgba(15, 23, 42, 0.40);
  overscroll-behavior: contain;
}

.lobby-dialog {
  display: flex;
  flex-direction: column;
  width: min(440px, calc(100vw - 48px));
  max-height: calc(100vh - 144px);
  max-height: calc(100dvh - 144px);
  overflow: hidden;
  border: 1px solid color-mix(in srgb, var(--border) 82%, transparent);
  border-radius: 16px;
  background: var(--surface);
  box-shadow: 0 30px 70px -30px rgba(0, 0, 0, 0.45);
}

.lobby-public-block {
  display: flex;
  flex-direction: column;
  gap: 7px;
}

.lobby-login-hint {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  padding: 8px 10px;
  border: 1px solid color-mix(in srgb, var(--accent) 24%, var(--border));
  border-radius: 9px;
  background: color-mix(in srgb, var(--accent) 7%, var(--surface));
  color: var(--text-2);
  font-size: 12px;
}

.lobby-login-hint button {
  flex: 0 0 auto;
  padding: 4px 9px;
  border: 1px solid var(--border);
  border-radius: 7px;
  background: var(--surface);
  color: var(--accent-strong);
  font-size: 12px;
  font-weight: 650;
  cursor: pointer;
}

.lobby-dialog__head {
  display: flex;
  flex: 0 0 auto;
  align-items: center;
  justify-content: space-between;
  padding: 16px 18px 10px;
  background: transparent;
}

.lobby-dialog__head h2 {
  margin: 0;
  font-size: 15px;
}

.lobby-dialog__head button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 28px;
  height: 28px;
  border: 0;
  border-radius: 8px;
  background: var(--surface-2);
  color: var(--text-2);
  cursor: pointer;
}

.lobby-dialog__head button:disabled {
  opacity: 0.4;
  cursor: default;
}

.lobby-dialog__body {
  display: flex;
  flex: 1 1 auto;
  flex-direction: column;
  gap: 11px;
  min-height: 0;
  padding: 4px 18px 14px;
  overflow-y: auto;
  overscroll-behavior: contain;
}

.lobby-dialog__fields {
  display: flex;
  flex-direction: column;
  gap: 11px;
  min-width: 0;
  margin: 0;
  padding: 0;
  border: 0;
  transition: opacity 0.2s ease;
}

.lobby-dialog__fields:disabled {
  opacity: 0.68;
}

.lobby-dialog__stage {
  display: flex;
  align-items: center;
  gap: 8px;
  margin: 0;
  padding: 9px 11px;
  border-radius: 9px;
  background: color-mix(in srgb, var(--accent) 9%, var(--surface-2));
  color: var(--accent-strong);
  font-size: 12px;
  font-weight: 650;
  line-height: 1.45;
}

.lobby-dialog__stage::before {
  content: "";
  flex: 0 0 auto;
  width: 6px;
  height: 6px;
  border-radius: 50%;
  background: currentColor;
  animation: lobby-stage-pulse 1.2s ease-in-out infinite;
}

@keyframes lobby-stage-pulse {
  0%,
  100% {
    opacity: 0.35;
  }
  50% {
    opacity: 1;
  }
}

.lobby-dialog__error {
  margin: 0;
  padding: 8px 10px;
  border-radius: 8px;
  background: color-mix(in srgb, var(--danger) 10%, var(--surface));
  color: var(--danger);
  font-size: 12px;
}

.lobby-dialog__error--login {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  background: color-mix(in srgb, var(--accent) 9%, var(--surface));
  color: var(--accent-strong);
}

.lobby-field-note {
  margin: 0;
  color: var(--text-3);
  font-size: 11.5px;
  line-height: 1.45;
}

.lobby-field {
  display: flex;
  flex-direction: column;
  gap: 5px;
  font-size: 12px;
  color: var(--text-2);
}

.lobby-field select,
.lobby-field input,
.lobby-field textarea {
  width: 100%;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text);
  font: inherit;
  font-size: 12.5px;
}

.lobby-field select,
.lobby-field input {
  height: 34px;
  padding: 0 10px;
}

.lobby-field textarea {
  padding: 8px 10px;
  resize: vertical;
  outline: none;
}

.lobby-field-row {
  display: grid;
  grid-template-columns: 1fr 1fr;
  align-items: end;
  gap: 12px;
}

.lobby-check {
  display: inline-flex;
  align-items: center;
  gap: 7px;
  color: var(--text-2);
  font-size: 12.5px;
  cursor: pointer;
}

.lobby-check input {
  width: 15px;
  height: 15px;
  accent-color: var(--accent);
}

.lobby-check--public {
  padding: 9px 11px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-2);
}

.lobby-check--public small {
  margin-left: auto;
  color: var(--text-3);
  font-size: 11px;
}

.lobby-check--premium {
  width: 100%;
}

.lobby-check--premium.is-disabled {
  opacity: 0.65;
  cursor: not-allowed;
}

.lobby-premium-tag {
  padding: 1px 7px;
  border-radius: 999px;
  background: color-mix(in srgb, #2563eb 12%, var(--surface));
  color: #1d4ed8;
  font-size: 10.5px;
  font-weight: 650;
}

.lobby-publish {
  display: flex;
  flex-direction: column;
  gap: 10px;
  padding: 12px;
  border: 1px solid color-mix(in srgb, var(--accent) 20%, var(--border));
  border-radius: 11px;
  background: color-mix(in srgb, var(--accent) 4%, var(--surface));
}

.lobby-publish__settings {
  display: flex;
  flex-wrap: wrap;
  gap: 6px;
}

.lobby-publish__settings span {
  padding: 2px 8px;
  border-radius: 999px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 11px;
}

.lobby-private-note {
  margin: 0;
  color: var(--text-3);
  font-size: 12px;
}

.lobby-dialog__foot {
  display: flex;
  flex: 0 0 auto;
  justify-content: flex-end;
  gap: 8px;
  padding: 0 16px 12px;
  border-top: 0;
  background: transparent;
}

.lobby-button {
  height: 34px;
  padding: 0 15px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text-2);
  font: inherit;
  font-size: 12.5px;
  font-weight: 650;
  cursor: pointer;
}

.lobby-button:hover:not(:disabled) {
  border-color: var(--border-strong);
  background: var(--surface-2);
  color: var(--text);
}

.lobby-button:disabled {
  cursor: not-allowed;
  opacity: 0.55;
}

@media (max-width: 700px) {
  .lobby {
    padding-inline: 14px;
  }

  .lobby-top {
    flex-wrap: wrap;
    row-gap: 8px;
  }

  .lobby-search {
    order: 3;
    flex: 1 0 100%;
    max-width: none;
  }

  .lobby-account {
    gap: 6px;
    margin-left: auto;
    white-space: nowrap;
  }

  .lobby-primary {
    flex: 0 0 auto;
    padding-inline: 12px;
    white-space: nowrap;
  }

  .lobby-filters {
    flex-wrap: wrap;
    row-gap: 6px;
  }

  .lobby-code {
    margin-left: 0;
    flex: 1 0 100%;
    justify-content: flex-end;
  }

  .lobby-code input {
    flex: 1;
    width: auto;
    min-width: 0;
  }

  .lobby-code button {
    flex: 0 0 auto;
    white-space: nowrap;
  }

  .lobby-scope {
    margin-left: 0;
  }
}

.lobby-card.is-clickable {
  cursor: pointer;
}

.lobby-card.is-clickable:hover {
  border-color: color-mix(in srgb, var(--accent) 26%, var(--border));
}

.lobby-card.is-clickable:focus-visible {
  outline: 2px solid color-mix(in srgb, var(--accent) 52%, transparent);
  outline-offset: 2px;
}

.lobby-card.is-clickable[aria-disabled='true'] {
  cursor: default;
}

.terracotta-progress {
  margin-top: 10px;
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

.active-room .terracotta-progress {
  width: min(340px, 100%);
  background: var(--surface);
}

.lobby-player-select :deep(.acl-select__trigger) {
  width: 100%;
  height: 36px;
  min-height: 36px;
  padding: 0 20px 0 12px;
  border-radius: 8px;
  font-size: 12.5px;
  box-shadow: none;
}

.lobby-player-select :deep(.acl-select__chevron) {
  margin-right: 4px;
}

.lobby-bedrock-p2p {
  display: flex;
  flex-direction: column;
  gap: 5px;
  padding: 10px 12px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: color-mix(in srgb, var(--surface) 82%, transparent);
  font-size: 11.5px;
  line-height: 1.55;
  color: var(--text-secondary);
}

.lobby-bedrock-p2p strong {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  color: var(--text);
  font-size: 12px;
}

.lobby-bedrock-p2p code {
  padding: 1px 5px;
  border-radius: 5px;
  background: color-mix(in srgb, var(--text) 8%, transparent);
  color: var(--text);
  font-family: ui-monospace, SFMono-Regular, Menlo, monospace;
  font-size: 11px;
}

.lobby-bedrock-p2p b {
  color: var(--text);
  font-weight: 600;
}

.active-room__bedrock-hint {
  width: 100%;
  margin-top: 5px;
  font-size: 11px;
  line-height: 1.5;
  color: var(--text-secondary);
  opacity: 0.9;
}
</style>

.lobby-field-error {
  margin: 2px 0 0;
  color: var(--danger);
  font-size: 11px;
  font-style: normal;
  font-weight: 600;
}

.lobby-player-input {
  width: 100%;
}

.lobby-card.is-expired {
  opacity: 0.72;
}

.lobby-card__expired {
  color: var(--danger);
  font-size: 12px;
  font-weight: 650;
}
