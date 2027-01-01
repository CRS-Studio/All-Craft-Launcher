<script setup lang="ts">
import { computed, nextTick, onMounted, onUnmounted, reactive, ref, watch } from 'vue'
import AclIcon from '../components/AclIcon.vue'
import {
  activitySessions,
  compatibleInviteLoaders,
  emptyFriendActivity,
  emptyFriendsOverview,
  formatAclIdInput,
  inferFriendVersionProfile,
  loaderDisplayName,
  normalizeFriendLoader,
  type AclFriend,
  type FriendActivitySession,
  type FriendInvite,
  type FriendJoinRequest,
  type FriendLoader,
} from '../friends'
import { isDocumentVisible, onDocumentVisibility } from '../utils/visibility'
import { playStaggerReveal } from '../utils/reveal'
import {
  useAclClient,
  type TerracottaStatus,
} from '../composables/useAclClient'
import {
  approveJoinRequest,
  bedrockAddressProblem,
  bedrockConnectUri,
  guestEnterApprovedRequest,
  joinFlowState,
  rejectJoinRequestAction,
} from '../onlineJoin'
import {
  TerracottaAbortError,
  terracottaDifficultyLabels,
  terracottaPhase,
  terracottaRoomCode,
  waitForTerracottaGuestReady,
  waitForTerracottaReady,
} from '../terracotta'

const props = withDefaults(defineProps<{ visible?: boolean }>(), { visible: true })
const client = useAclClient()
const overview = client.friendsOverview
const loading = client.friendsLoading

const authBusy = ref(false)
const authError = ref('')

const renameOpen = ref(false)
const renameDraft = ref('')
const renameBusy = ref(false)

const addDraft = ref('')
const addBusy = ref(false)
const addError = ref('')

const searchQuery = ref('')
const filterMode = ref<'all' | 'online' | 'favorite'>('all')
const friendList = ref<HTMLElement | null>(null)
const busyFriendId = ref('')
const pendingDeleteId = ref('')
const noteEditId = ref('')
const noteDraft = ref('')
const inviteBusyId = ref('')
const hostStage = ref('')
const actionBusyId = ref('')

const statusMessage = ref('')
const statusError = ref(false)
let statusTimer: number | undefined
let pollTimer: number | undefined
let clockTimer: number | undefined
let pollBusy = false
let documentVisible = isDocumentVisible()
let removeVisibilityListener: (() => void) | null = null
const nowSeconds = ref(Math.floor(Date.now() / 1000))

const joinInvite = ref<FriendInvite | null>(null)
const joinLoader = ref<FriendLoader>('vanilla')
const joinBusy = ref(false)
const joinCancelling = ref(false)
let joinCancelRequested = false
let joinAbort: AbortController | null = null
const joinStage = ref('')
const joinError = ref('')
const joinAcceptedId = ref('')

interface BedrockDialogState {
  mode: 'invite' | 'approve'
  title: string
  hint: string
  address: string
  busy: boolean
  error: string
  friend: AclFriend | null
  request: FriendJoinRequest | null
}
const bedrockDialog = ref<BedrockDialogState | null>(null)

async function defaultBedrockAddress(): Promise<string> {
  try {
    const local = await client.getLocalNetworkAddress()
    if (local.address) {
      return `${local.address}:${local.port || 19132}`
    }
  } catch {
    // 忽略本地地址检测失败，允许手动填写
  }
  return ''
}

function closeBedrockDialog(): void {
  if (bedrockDialog.value?.busy) {
    return
  }
  bedrockDialog.value = null
}

async function openBedrockInviteDialog(friend: AclFriend): Promise<void> {
  bedrockDialog.value = {
    mode: 'invite',
    title: `邀请 ${friend.username} 加入基岩版房间`,
    hint: '先在基岩版世界中开启「多人游戏」或启动基岩版服务器，再填写好友可连接的地址：同一局域网填本机内网 IP:端口，公网联机填公网 IP:端口或服务器地址。',
    address: await defaultBedrockAddress(),
    busy: false,
    error: '',
    friend,
    request: null,
  }
}

async function openBedrockApproveDialog(request: FriendJoinRequest): Promise<void> {
  bedrockDialog.value = {
    mode: 'approve',
    title: `同意 ${request.from.username} 加入基岩版房间`,
    hint: '确认你的基岩版世界已开启多人游戏或服务器已运行，再填写好友可连接的地址。对方收到后会自动把「ACL 好友房间」加入服务器列表并启动基岩版。',
    address: await defaultBedrockAddress(),
    busy: false,
    error: '',
    friend: null,
    request,
  }
}

async function submitBedrockDialog(): Promise<void> {
  const dialog = bedrockDialog.value
  if (!dialog || dialog.busy) {
    return
  }
  const address = dialog.address.trim()
  const addressProblem = bedrockAddressProblem(address)
  if (addressProblem) {
    dialog.error = addressProblem
    return
  }
  dialog.busy = true
  dialog.error = ''
  try {
    if (dialog.mode === 'invite') {
      if (!dialog.friend) {
        throw new Error('好友信息已失效')
      }
      const result = await client.createFriendInvite(dialog.friend.aclId, address)
      notify(result.message || `已邀请 ${dialog.friend.username}`)
      bedrockDialog.value = null
      return
    }
    if (!dialog.request) {
      throw new Error('加入申请已失效')
    }
    const result = await approveJoinRequest(dialog.request, address)
    notify(result.message, !result.ok)
    if (result.ok) {
      bedrockDialog.value = null
    } else {
      dialog.error = result.message
    }
  } catch (cause) {
    dialog.error = errorText(cause)
    notify(dialog.error, true)
  } finally {
    if (bedrockDialog.value === dialog) {
      dialog.busy = false
    }
  }
}

const pickerFriend = ref<AclFriend | null>(null)
const pickerSessions = ref<FriendActivitySession[]>([])
const pickerIndex = ref(0)
const pickerBusy = ref(false)
const pickerError = ref('')
const waitingRequestId = ref('')

const account = computed(() => overview.value.account)
const myActivity = computed(() => overview.value.activity ?? emptyFriendActivity())
const mySessions = computed(() => activitySessions(myActivity.value))
const myActivitySummary = computed(() => {
  if (mySessions.value.length === 0) return ''
  return mySessions.value
    .map((session) => `${session.edition === 'bedrock' ? '基岩版 ' : ''}${session.versionId}，${loaderDisplayName(session.loader)}`)
    .join('、')
})
const activeHostStage = computed(() => joinFlowState.hostStage || hostStage.value)
const waitingJoinRequest = computed<FriendJoinRequest | null>(() => {
  if (!waitingRequestId.value) return null
  return overview.value.outgoingJoinRequests.find((item) => item.id === waitingRequestId.value) ?? null
})
const joinedNotice = ref('')

const stats = computed(() => ({
  total: overview.value.friends.length,
  online: overview.value.friends.filter((item) => item.online || item.status === 'playing').length,
}))

const filteredFriends = computed(() => {
  const query = searchQuery.value.trim().toLowerCase()
  return overview.value.friends.filter((friend) => {
    if (filterMode.value === 'online' && !friend.online && friend.status !== 'playing') {
      return false
    }
    if (filterMode.value === 'favorite' && !friend.favorite) {
      return false
    }
    if (!query) {
      return true
    }
    return (
      friend.username.toLowerCase().includes(query) ||
      friend.aclId.toLowerCase().includes(query) ||
      friend.note.toLowerCase().includes(query)
    )
  })
})

const joinOptions = computed<FriendLoader[]>(() => {
  const invite = joinInvite.value
  return invite ? compatibleInviteLoaders(invite) : []
})

const joinLoaderInstalled = computed(() => {
  const invite = joinInvite.value
  if (!invite) {
    return null
  }
  if (joinLoader.value === invite.loader && invite.loaderFlexible) {
    if (invite.loader === 'vanilla') {
      return installedFor(invite.mcVersion, 'vanilla')
    }
  }
  return installedFor(invite.mcVersion, joinLoader.value)
})

const joinFlexible = computed(() => Boolean(joinInvite.value?.loaderFlexible))

function errorText(cause: unknown): string {
  return cause instanceof Error ? cause.message : String(cause)
}

function notify(message: string, isError = false): void {
  statusMessage.value = message
  statusError.value = isError
  if (statusTimer) {
    window.clearTimeout(statusTimer)
  }
  statusTimer = window.setTimeout(() => {
    statusMessage.value = ''
    statusTimer = undefined
  }, 3600)
}

const officialFaces = ['alex', 'ari', 'efe', 'kai', 'makena', 'noor', 'steve', 'sunny', 'zuri'] as const

function avatarFor(aclId: string): string {
  let hash = 0
  for (const char of aclId) {
    hash = (hash * 33 + char.charCodeAt(0)) % officialFaces.length
  }
  return `/skins/${officialFaces[hash]}-face.png`
}

const avatarTick = ref(0)
function accountAvatarFor(aclId: string): string {
  void avatarTick.value
  const overview = client.friendsOverview.value
  const own = overview.account
  if (own && own.aclId === aclId) {
    return own.avatar || '/skins/steve-face.png'
  }
  const friend = overview.friends.find((item) => item.aclId === aclId)
  if (friend?.avatar) return friend.avatar
  const request = [...overview.incomingRequests, ...overview.outgoingRequests].find((item) => item.aclId === aclId)
  if (request?.avatar) return request.avatar
  const invite = overview.incomingInvites.find((item) => item.from.aclId === aclId)
  if (invite?.from.avatar) return invite.from.avatar
  return avatarFor(aclId)
}
function handleAccountAvatarChanged(): void {
  avatarTick.value += 1
}

function inviteExpiryLabel(invite: FriendInvite): string {
  const remaining = invite.expiresAt - nowSeconds.value
  if (remaining <= 0) {
    return '邀请已过期'
  }
  if (remaining >= 60) {
    return `${Math.ceil(remaining / 60)} 分钟内有效`
  }
  return `${remaining} 秒内有效`
}

function inviteExpired(invite: FriendInvite): boolean {
  return invite.expiresAt > 0 && invite.expiresAt <= nowSeconds.value
}

function handleAclInput(event: Event): string {
  return formatAclIdInput((event.target as HTMLInputElement).value)
}

function friendSessions(friend: AclFriend): FriendActivitySession[] {
  return activitySessions(friend.activity)
}

function statusLabel(friend: AclFriend): string {
  if (friend.status === 'playing') {
    const sessions = friendSessions(friend)
    if (sessions.length === 0) {
      return '游戏中'
    }
    const editions = new Set(sessions.map((session) => session.edition))
    if (editions.size > 1) {
      return '正在玩 Java + 基岩版'
    }
    if (sessions.length > 1) {
      return sessions[0].edition === 'bedrock' ? `正在玩 ${sessions.length} 个基岩版` : `正在玩 ${sessions.length} 个 Java 版本`
    }
    const session = sessions[0]
    const prefix = session.edition === 'bedrock' ? '基岩版 ' : ''
    const version = session.versionId || session.mcVersion
    const loader = normalizeFriendLoader(session.loader)
    return loader === 'vanilla' ? `正在玩 ${prefix}${version}` : `正在玩 ${prefix}${version}（${loaderDisplayName(loader)}）`
  }
  return friend.status === 'online' ? '在线' : '离线'
}

function statusDotClass(friend: AclFriend): string {
  return friend.status === 'playing' ? 'is-playing' : friend.status === 'online' ? 'is-online' : 'is-offline'
}

function timeLabel(seconds: number): string {
  if (!seconds) {
    return ''
  }
  const date = new Date(seconds * 1000)
  const month = String(date.getMonth() + 1).padStart(2, '0')
  const day = String(date.getDate()).padStart(2, '0')
  const hour = String(date.getHours()).padStart(2, '0')
  const minute = String(date.getMinutes()).padStart(2, '0')
  return `${month}-${day} ${hour}:${minute}`
}

function profileOfEntry(entry: { id: string; loader?: string; loaderVersion?: string; mcVersion?: string; modCount?: number }) {
  return inferFriendVersionProfile(entry, client.versions.value.java)
}

function installedFor(mcVersion: string, loader: FriendLoader) {
  return (
    client.versions.value.java.find((entry) => {
      const profile = profileOfEntry(entry)
      return profile.mcVersion === mcVersion && profile.loader === loader
    }) ?? null
  )
}

function loaderInstalledForOption(option: FriendLoader): boolean {
  const invite = joinInvite.value
  return invite ? Boolean(installedFor(invite.mcVersion, option)) : false
}

function displayAclId(value: string | undefined | null): string {
  return formatAclIdInput(value ?? '') || '—'
}

async function copyAccountId(rawId = account.value?.aclId ?? ''): Promise<void> {
  const aclId = displayAclId(rawId)
  if (aclId === '—') {
    return
  }
  const copied = await client.copyText(aclId)
  notify(copied ? 'ACL ID 已复制' : '复制失败', !copied)
}

async function logout(): Promise<void> {
  if (authBusy.value) {
    return
  }
  authBusy.value = true
  authError.value = ''
  try {
    await client.logoutFriendAccount()
    renameOpen.value = false
    pendingDeleteId.value = ''
    joinInvite.value = null
  } catch (cause) {
    notify(errorText(cause), true)
  } finally {
    authBusy.value = false
  }
}

function openRename(): void {
  renameDraft.value = account.value?.username ?? ''
  renameOpen.value = true
}

async function saveRename(): Promise<void> {
  if (renameBusy.value) {
    return
  }
  const username = renameDraft.value.trim()
  if (!/^[A-Za-z0-9_\u3400-\u4dbf\u4e00-\u9fff]{3,16}$/.test(username)) {
    notify('ACL 用户名需为 3 至 16 位，支持中文、字母、数字和下划线', true)
    return
  }
  renameBusy.value = true
  try {
    await client.renameFriendAccount(username)
    renameOpen.value = false
    notify('用户名已更新')
  } catch (cause) {
    notify(errorText(cause), true)
  } finally {
    renameBusy.value = false
  }
}

async function submitAddFriend(): Promise<void> {
  if (addBusy.value) {
    return
  }
  addError.value = ''
  const target = addDraft.value.trim()
  if (!/^[1-9][0-9]{4,9}$/.test(target)) {
    addError.value = '请输入 5 至 10 位 ACL ID'
    return
  }
  addBusy.value = true
  try {
    const result = await client.addFriendByAclId(target)
    addDraft.value = ''
    notify(result.message || '好友申请已发送')
  } catch (cause) {
    addError.value = errorText(cause)
  } finally {
    addBusy.value = false
  }
}

async function cancelRequest(requestId: string): Promise<void> {
  if (actionBusyId.value) {
    return
  }
  actionBusyId.value = requestId
  try {
    const result = await client.cancelFriendRequest(requestId)
    notify(result.message || '已取消好友申请')
  } catch (cause) {
    notify(errorText(cause), true)
  } finally {
    actionBusyId.value = ''
  }
}

async function respondRequest(requestId: string, accept: boolean): Promise<void> {
  if (actionBusyId.value) {
    return
  }
  actionBusyId.value = requestId
  try {
    const result = await client.respondFriendRequest(requestId, accept)
    notify(result.message || (accept ? '已同意好友申请' : '已忽略好友申请'))
  } catch (cause) {
    notify(errorText(cause), true)
  } finally {
    actionBusyId.value = ''
  }
}

async function toggleFavorite(friend: AclFriend): Promise<void> {
  if (busyFriendId.value) {
    return
  }
  busyFriendId.value = friend.aclId
  try {
    await client.updateFriendMeta(friend.aclId, { favorite: !friend.favorite })
  } catch (cause) {
    notify(errorText(cause), true)
  } finally {
    busyFriendId.value = ''
  }
}

function startNoteEdit(friend: AclFriend): void {
  noteEditId.value = friend.aclId
  noteDraft.value = friend.note
}

async function saveNote(friend: AclFriend): Promise<void> {
  if (busyFriendId.value) {
    return
  }
  busyFriendId.value = friend.aclId
  try {
    await client.updateFriendMeta(friend.aclId, { note: noteDraft.value.trim() })
    noteEditId.value = ''
  } catch (cause) {
    notify(errorText(cause), true)
  } finally {
    busyFriendId.value = ''
  }
}

async function confirmRemove(friend: AclFriend): Promise<void> {
  if (busyFriendId.value) {
    return
  }
  if (pendingDeleteId.value !== friend.aclId) {
    pendingDeleteId.value = friend.aclId
    return
  }
  busyFriendId.value = friend.aclId
  try {
    const result = await client.removeFriend(friend.aclId)
    pendingDeleteId.value = ''
    notify(result.message || '已删除好友')
  } catch (cause) {
    notify(errorText(cause), true)
  } finally {
    busyFriendId.value = ''
  }
}

async function ensureHostRoom(hostName: string): Promise<string> {
  let status = await client.refreshTerracotta()
  if (!status.installed) {
    status = await client.installTerracotta()
  }
  if (status.running && terracottaPhase(status) === 'host-ok' && terracottaRoomCode(status)) {
    return terracottaRoomCode(status)
  }
  try {
    status = await client.startTerracotta(hostName, '')
    if (terracottaPhase(status) === 'host-ok' && terracottaRoomCode(status)) {
      return terracottaRoomCode(status)
    }
    const ready = await waitForTerracottaReady({
      guest: false,
      timeoutMs: 180000,
      timeoutMessage: '请先在游戏内对局域网开放',
      initial: status,
      refresh: () => client.refreshTerracotta(),
      onStatus: (_status, phase) => {
        if (phase === 'host-scanning' || phase === 'waiting') {
          hostStage.value = '请在游戏内对局域网开放'
        }
      },
    })
    return ready.roomCode
  } catch (cause) {
    await client.stopTerracotta().catch(() => undefined)
    throw cause
  }
}

async function inviteFriend(friend: AclFriend): Promise<void> {
  if (inviteBusyId.value) {
    return
  }
  if (!myActivity.value.running) {
    notify('先启动游戏', true)
    return
  }
  if (myActivity.value.edition === 'bedrock') {
    if (!(account.value?.microsoftLinked && account.value?.microsoftActive)) {
      notify('基岩版邀请需要微软账号', true)
      return
    }
    await openBedrockInviteDialog(friend)
    return
  }
  inviteBusyId.value = friend.aclId
  hostStage.value = '正在检测局域网世界'
  try {
    const hostName = account.value?.username || '玩家'
    const room = await ensureHostRoom(hostName)
    const result = await client.createFriendInvite(friend.aclId, room)
    notify(result.message || `已邀请 ${friend.username}`)
  } catch (cause) {
    notify(errorText(cause), true)
  } finally {
    inviteBusyId.value = ''
    hostStage.value = ''
  }
}

async function ignoreInvite(invite: FriendInvite): Promise<void> {
  if (actionBusyId.value) {
    return
  }
  actionBusyId.value = invite.id
  try {
    const result = await client.respondFriendInvite(invite.id, false)
    notify(result.overview.message || '已忽略邀请')
    if (joinInvite.value?.id === invite.id) {
      joinInvite.value = null
    }
  } catch (cause) {
    notify(errorText(cause), true)
  } finally {
    actionBusyId.value = ''
  }
}

async function cancelInvite(invite: FriendInvite): Promise<void> {
  if (actionBusyId.value) {
    return
  }
  actionBusyId.value = invite.id
  try {
    const result = await client.cancelFriendInvite(invite.id)
    notify(result.message || '已取消邀请')
  } catch (cause) {
    notify(errorText(cause), true)
  } finally {
    actionBusyId.value = ''
  }
}

async function respondJoinRequest(request: FriendJoinRequest, accept: boolean): Promise<void> {
  if (actionBusyId.value) {
    return
  }
  if (accept && request.edition === 'bedrock') {
    await openBedrockApproveDialog(request)
    return
  }
  actionBusyId.value = request.id
  try {
    const result = accept ? await approveJoinRequest(request) : await rejectJoinRequestAction(request)
    notify(result.message, !result.ok)
  } catch (cause) {
    notify(errorText(cause), true)
  } finally {
    actionBusyId.value = ''
  }
}

async function cancelOutgoingJoin(request: FriendJoinRequest): Promise<void> {
  if (actionBusyId.value) {
    return
  }
  actionBusyId.value = request.id
  try {
    await client.cancelFriendJoinRequest(request.id)
    if (waitingRequestId.value === request.id) {
      waitingRequestId.value = ''
      pickerError.value = ''
    }
  } catch (cause) {
    notify(errorText(cause), true)
  } finally {
    actionBusyId.value = ''
  }
}

function openPlayingPicker(friend: AclFriend): void {
  if (joinFlowState.enteringRequestId) {
    notify('正在进入房间', true)
    return
  }
  const sessions = friendSessions(friend)
  if (sessions.length === 0) {
    notify(`${friend.username} 当前没有在玩游戏`, true)
    return
  }
  pickerFriend.value = friend
  pickerSessions.value = sessions
  pickerIndex.value = 0
  pickerBusy.value = false
  pickerError.value = ''
  waitingRequestId.value = ''
}

async function closePlayingPicker(): Promise<void> {
  if (joinFlowState.enteringRequestId) {
    return
  }
  const pendingId = waitingRequestId.value
  const waiting = waitingJoinRequest.value
  if (pendingId && waiting && waiting.status === 'pending') {
    await client.cancelFriendJoinRequest(pendingId).catch(() => undefined)
  }
  pickerFriend.value = null
  pickerSessions.value = []
  pickerIndex.value = 0
  pickerBusy.value = false
  pickerError.value = ''
  waitingRequestId.value = ''
}

async function sendJoinRequest(): Promise<void> {
  const friend = pickerFriend.value
  const session = pickerSessions.value[pickerIndex.value]
  if (!friend || !session || pickerBusy.value) {
    return
  }
  pickerBusy.value = true
  pickerError.value = ''
  try {
    const result = await client.createFriendJoinRequest({
      aclId: friend.aclId,
      edition: session.edition === 'bedrock' ? 'bedrock' : 'java',
      versionId: session.versionId,
      mcVersion: session.mcVersion,
      loader: session.loader,
      loaderVersion: session.loaderVersion,
      modCount: session.modCount,
      targetPid: session.pid && session.pid > 0 ? session.pid : undefined,
    })
    const sent = result.joinRequest ?? result.outgoingJoinRequests[result.outgoingJoinRequests.length - 1]
    if (!sent) {
      throw new Error('加入申请发送失败')
    }
    waitingRequestId.value = sent.id
    pickerError.value = ''
  } catch (cause) {
    pickerError.value = errorText(cause)
  } finally {
    pickerBusy.value = false
  }
}

async function retryApprovedJoin(): Promise<void> {
  const request = waitingJoinRequest.value
  if (!request || pickerBusy.value) {
    return
  }
  pickerBusy.value = true
  pickerError.value = ''
  try {
    const result = await guestEnterApprovedRequest(request)
    if (!result.ok) {
      pickerError.value = result.message
      return
    }
    joinedNotice.value = result.message
    notify(result.message)
    pickerFriend.value = null
    waitingRequestId.value = ''
  } finally {
    pickerBusy.value = false
  }
}

watch(
  () => joinFlowState.completedRequestId,
  (completedId) => {
    if (!completedId || completedId !== waitingRequestId.value) {
      return
    }
    const message = joinFlowState.notice || '已进入好友的房间'
    joinedNotice.value = message
    notify(message)
    pickerFriend.value = null
    pickerSessions.value = []
    pickerIndex.value = 0
    waitingRequestId.value = ''
    pickerError.value = ''
  },
)

watch(
  () => joinFlowState.error,
  (message) => {
    if (message && waitingRequestId.value) {
      pickerError.value = message
    }
  },
)

function openJoinDialog(invite: FriendInvite): void {
  if (inviteExpired(invite)) {
    notify('邀请已过期', true)
    return
  }
  joinInvite.value = invite
  joinError.value = ''
  joinStage.value = ''
  joinAcceptedId.value = ''
  joinBusy.value = false
  if ((invite.edition ?? 'java') === 'bedrock') {
    joinLoader.value = 'vanilla'
    return
  }
  const options = compatibleInviteLoaders(invite)
  const installedOption = options.find((option) => Boolean(installedFor(invite.mcVersion, option)))
  if (invite.loaderFlexible) {
    joinLoader.value = installedOption ?? 'vanilla'
  } else {
    joinLoader.value = normalizeFriendLoader(invite.loader)
  }
}

async function cancelJoinDialog(): Promise<void> {
  if (joinBusy.value) {
    if (joinCancelling.value) return
    joinCancelRequested = true
    joinCancelling.value = true
    joinStage.value = '正在取消并清理已下载文件'
    joinAbort?.abort()
    await client.cancelTerracottaInstall().catch(() => undefined)
    await client.stopTerracotta().catch(() => undefined)
    return
  }
  if (joinCancelling.value) return
  joinInvite.value = null
  joinError.value = ''
  joinStage.value = ''
  joinAcceptedId.value = ''
}

function closeJoinDialog(): void {
  if (joinBusy.value) {
    void cancelJoinDialog()
    return
  }
  joinInvite.value = null
  joinError.value = ''
  joinStage.value = ''
  joinAcceptedId.value = ''
}

function chooseJoinLoader(loader: FriendLoader): void {
  if (joinBusy.value || !joinFlexible.value) {
    return
  }
  joinLoader.value = loader
  joinError.value = ''
}

async function waitForGuestRoom(initial: TerracottaStatus | null, roomCode: string): Promise<string> {
  const ready = await waitForTerracottaGuestReady({
    guest: true,
    timeoutMs: 120000,
    timeoutMessage: '加入房间超时',
    initial,
    refresh: () => client.refreshTerracotta(),
    reset: () => client.resetTerracotta(),
    rejoin: () => client.joinTerracotta(account.value?.username || 'Player', roomCode),
    signal: joinAbort?.signal,
    onRetry: () => {
      joinStage.value = '连接较慢，正在重新查找房主'
    },
    onStatus: (status, phase) => {
      if (phase === 'guest-connecting') {
        joinStage.value = '正在查找房主'
      } else if (phase === 'guest-starting') {
        const label = terracottaDifficultyLabels[status.difficulty || '']
        joinStage.value = label ? `正在连接 ${label}` : '正在连接'
      }
    },
  })
  return ready.url
}

async function performJoin(): Promise<void> {
  const invite = joinInvite.value
  if (!invite || joinBusy.value || !account.value) {
    return
  }
  joinBusy.value = true
  joinCancelRequested = false
  joinCancelling.value = false
  joinAbort = new AbortController()
  joinError.value = ''
  const chosenLoader = normalizeFriendLoader(joinLoader.value)
  try {
    if (joinAcceptedId.value !== invite.id) {
      const currentOverview = await client.refreshFriendsOverview(true)
      if (!currentOverview.incomingInvites.some((item) => item.id === invite.id)) {
        throw new Error('邀请已失效或已被处理')
      }
      await client.respondFriendInvite(invite.id, true)
      joinAcceptedId.value = invite.id
    }
    if ((invite.edition ?? 'java') === 'bedrock') {
      if (!(account.value.microsoftLinked && account.value.microsoftActive)) {
        throw new Error('基岩版需要微软账号')
      }
      const wanted = invite.mcVersion || invite.versionId
      let installed =
        client.versions.value.bedrock.find((entry) => entry.id === invite.versionId || entry.id === wanted || entry.mcVersion === wanted) ??
        client.versions.value.bedrock.find((entry) => entry.id === client.config.value.selectedBedrockVersion) ??
        client.versions.value.bedrock[0]
      if (!installed) {
        await client.installBedrockGame(wanted)
        await client.refreshVersions('bedrock')
        installed =
          client.versions.value.bedrock.find((entry) => entry.id === invite.versionId || entry.id === wanted || entry.mcVersion === wanted) ??
          client.versions.value.bedrock[0]
      }
      if (!installed) throw new Error('没有找到可启动的基岩版版本')
      await client.selectVersion('bedrock', installed.id)
      const room = (invite.room || '').trim()
      if (!room) throw new Error('邀请缺少基岩版房间地址，请让房主重新邀请')
      joinStage.value = '正在启动基岩版'
      const prepared = await client.prepareLaunch('bedrock')
      if (!prepared.ok) throw new Error(prepared.message || '启动准备失败')
      const launched = await client.launchBedrock(bedrockConnectUri(room))
      if (!launched.ok) throw new Error(launched.message || '游戏启动失败')
      joinedNotice.value = launched.joinMode === 'server_list'
        ? '已启动基岩版，请在「多人游戏 → 服务器」中进入「ACL 好友房间」'
        : `已加入 ${invite.from.username} 的房间`
      notify(joinedNotice.value)
      joinBusy.value = false
      joinStage.value = ''
      joinInvite.value = null
      joinAcceptedId.value = ''
      await client.refreshFriendsOverview(true)
      return
    }
    let installed = installedFor(invite.mcVersion, chosenLoader)
    if (!installed) {
      joinStage.value = `正在安装 ${invite.mcVersion}，${loaderDisplayName(chosenLoader)}`
      let loaderVersion = ''
      if (chosenLoader !== 'vanilla') {
        if (!invite.loaderFlexible && invite.loaderVersion) {
          loaderVersion = invite.loaderVersion
        } else {
          const versions = await client.loadJavaLoaderVersions(chosenLoader, invite.mcVersion)
          loaderVersion = versions.find((item) => item.stable)?.version ?? versions[0]?.version ?? ''
        }
      }
      const summary = await client.installJavaVersion(invite.mcVersion, {
        loader: chosenLoader,
        loaderVersion: loaderVersion || undefined,
      })
      await client.refreshVersions('java')
      const installedId = summary.id || invite.mcVersion
      installed =
        client.versions.value.java.find((item) => item.id === installedId) ??
        installedFor(invite.mcVersion, chosenLoader)
      if (!installed) {
        throw new Error('未找到可启动的版本')
      }
    }
    if (client.config.value.selectedJavaVersion !== installed.id || client.config.value.edition !== 'java') {
      await client.selectVersion('java', installed.id)
    }
    joinStage.value = '正在启动联机组件'
    let terracotta = await client.refreshTerracotta()
    if (!terracotta.installed) {
      joinStage.value = '正在准备陶瓦联机组件'
      terracotta = await client.installTerracotta()
    }
    if (joinAbort?.signal.aborted || joinCancelRequested) {
      throw new TerracottaAbortError()
    }
    joinStage.value = '正在加入房间'
    const joined = await client.joinTerracotta(account.value.username, invite.room)
    const quickPlayAddress = await waitForGuestRoom(joined, invite.room)
    joinStage.value = '正在准备游戏'
    const prepared = await client.prepareLaunch('java')
    if (!prepared.ok) {
      throw new Error(prepared.message || '启动准备失败')
    }
    joinStage.value = '正在进入世界'
    const launched = await client.launchJava(account.value.username, { quickPlayMultiplayer: quickPlayAddress })
    if (!launched.ok) {
      throw new Error(launched.message || '游戏启动失败')
    }
    joinedNotice.value = `已加入 ${invite.from.username} 的房间`
    notify(joinedNotice.value)
    joinBusy.value = false
    joinStage.value = ''
    joinInvite.value = null
    joinAcceptedId.value = ''
    await client.refreshFriendsOverview(true)
  } catch (cause) {
    const causeText = errorText(cause)
    const cancelled =
      joinCancelRequested ||
      Boolean(joinAbort?.signal.aborted) ||
      cause instanceof TerracottaAbortError ||
      /CANCELLED|已取消/.test(causeText)
    if (cancelled) {
      await client.cancelTerracottaInstall().catch(() => undefined)
    }
    await client.stopTerracotta().catch(() => undefined)
    if (cancelled) {
      joinInvite.value = null
      joinError.value = ''
      joinStage.value = ''
      joinAcceptedId.value = ''
      notify('已取消加入房间，已清理下载文件')
    } else {
      joinError.value = causeText
    }
  } finally {
    joinAbort = null
    joinCancelRequested = false
    joinCancelling.value = false
    joinBusy.value = false
    joinStage.value = ''
  }
}

async function loadOverview(showSpinner = true): Promise<void> {
  if (pollBusy) {
    return
  }
  pollBusy = true
  try {
    await client.refreshFriendsOverview(!showSpinner)
    const waitingId = waitingRequestId.value
    if (waitingId && joinFlowState.enteringRequestId !== waitingId) {
      const request = client.friendsOverview.value.outgoingJoinRequests.find((item) => item.id === waitingId)
      if (!request) {
        if (joinFlowState.completedRequestId !== waitingId) {
          pickerError.value = '加入申请已失效'
          waitingRequestId.value = ''
        }
      } else if (request.status === 'rejected') {
        pickerError.value = '对方拒绝了加入申请'
        waitingRequestId.value = ''
        void client.cancelFriendJoinRequest(request.id).catch(() => undefined)
      }
    }
  } catch {
    return
  } finally {
    pollBusy = false
  }
}

function onKeydown(event: KeyboardEvent): void {
  if (!documentVisible || !pageVisible || client.activeNav.value !== 'online' || event.key !== 'Escape') {
    return
  }
  if (pickerFriend.value && !joinFlowState.enteringRequestId) {
    void closePlayingPicker()
    return
  }
  if (joinInvite.value && !joinBusy.value) {
    closeJoinDialog()
    return
  }
  if (renameOpen.value && !renameBusy.value) {
    renameOpen.value = false
  }
}

let pageVisible = true

async function refreshAccountAndOverview(): Promise<void> {
  await client.refreshFriendSession().catch(() => undefined)
  await loadOverview(false)
}

function handleFriendsFocus(): void {
  if (documentVisible && pageVisible && client.activeNav.value === 'online') {
    void refreshAccountAndOverview()
  }
}

function startTimers(): void {
  if (!pollTimer) {
    pollTimer = window.setInterval(() => {
      if (documentVisible && pageVisible && client.activeNav.value === 'online') void loadOverview(false)
    }, 2500)
  }
  if (!clockTimer) {
    clockTimer = window.setInterval(() => {
      if (documentVisible && client.activeNav.value === 'online') nowSeconds.value = Math.floor(Date.now() / 1000)
    }, 10000)
  }
}

function stopTimers(): void {
  if (pollTimer) {
    window.clearInterval(pollTimer)
    pollTimer = undefined
  }
  if (clockTimer) {
    window.clearInterval(clockTimer)
    clockTimer = undefined
  }
}

function syncTimers(): void {
  if (documentVisible && pageVisible && client.activeNav.value === 'online') {
    startTimers()
  } else {
    stopTimers()
  }
}

onMounted(() => {
  pageVisible = props.visible
  documentVisible = isDocumentVisible()
  if (documentVisible) {
    void loadOverview(true)
  }
  syncTimers()
  removeVisibilityListener = onDocumentVisibility((visible) => {
    if (documentVisible === visible) return
    documentVisible = visible
    if (visible && pageVisible && client.activeNav.value === 'online') {
      nowSeconds.value = Math.floor(Date.now() / 1000)
      void refreshAccountAndOverview()
    }
    syncTimers()
  })
  window.addEventListener('keydown', onKeydown)
  window.addEventListener('focus', handleFriendsFocus)
  window.addEventListener('acl:account-avatar-changed', handleAccountAvatarChanged)
})

function revealFriendRows(): void {
  void nextTick(() => {
    if (typeof window === 'undefined') {
      return
    }
    window.requestAnimationFrame(() => {
      if (!props.visible || client.activeNav.value !== 'online' || !friendList.value) {
        return
      }
      playStaggerReveal(Array.from(friendList.value.children), {
        fromAbove: true,
        offsetY: -14,
        durationMs: 300,
        staggerMs: 22,
        maxStaggerIndex: 12,
        startScale: 0.985,
      })
    })
  })
}

watch(
  [filteredFriends, filterMode],
  () => {
    revealFriendRows()
  },
  { flush: 'post' },
)

watch(
  () => props.visible,
  (visible) => {
    pageVisible = visible
    if (!visible) {
      stopTimers()
      return
    }
    if (client.activeNav.value !== 'online') {
      return
    }
    if (documentVisible) {
      nowSeconds.value = Math.floor(Date.now() / 1000)
      void loadOverview(false)
    }
    syncTimers()
    revealFriendRows()
  },
)

watch(
  () => client.activeNav.value,
  (next, previous) => {
    if (next !== 'online' || previous === 'online') {
      syncTimers()
      return
    }
    if (pageVisible && documentVisible) {
      nowSeconds.value = Math.floor(Date.now() / 1000)
      void loadOverview(false)
    }
    syncTimers()
  },
)

onUnmounted(() => {
  stopTimers()
  removeVisibilityListener?.()
  removeVisibilityListener = null
  if (statusTimer) {
    window.clearTimeout(statusTimer)
    statusTimer = undefined
  }
  window.removeEventListener('keydown', onKeydown)
  window.removeEventListener('focus', handleFriendsFocus)
  window.removeEventListener('acl:account-avatar-changed', handleAccountAvatarChanged)
})
</script>

<template>
  <section class="friends-page" aria-label="好友">
    <Transition name="friends-banner">
      <div v-if="statusMessage" class="friends-banner" :class="{ 'is-error': statusError }" role="status">
        <AclIcon :name="statusError ? 'info_16_regular' : 'checkmark_16_regular'" :size="13" />
        <span>{{ statusMessage }}</span>
      </div>
    </Transition>

    <div v-if="!account && !loading" class="friends-gate">
      <span class="friends-gate__icon"><AclIcon name="people_24_regular" :size="24" /></span>
      <strong>未登录 ACL 账户</strong>
      <button class="friends-gate__button" type="button" data-friends-login @click="client.navigate('account')">前往登录</button>
    </div>

    <div v-else-if="loading && !account" class="friends-shell friends-shell--skeleton" aria-busy="true" aria-label="正在读取账户">
      <aside class="friends-side">
        <div class="friends-skeleton-card">
          <div class="friends-skeleton__row">
            <span class="acl-skeleton friends-skeleton__face" />
            <div class="friends-skeleton__lines">
              <span class="acl-skeleton friends-skeleton__name" />
              <span class="acl-skeleton friends-skeleton__meta" />
            </div>
          </div>
          <span class="acl-skeleton friends-skeleton__bar" />
        </div>
        <div class="friends-skeleton-card">
          <span class="acl-skeleton friends-skeleton__label" />
          <span class="acl-skeleton friends-skeleton__bar" />
        </div>
      </aside>
      <div class="friends-main friends-skeleton-main">
        <div class="friends-skeleton__head">
          <span class="acl-skeleton friends-skeleton__title" />
          <span class="acl-skeleton friends-skeleton__action" />
        </div>
        <div class="friends-skeleton__list">
          <div v-for="index in 4" :key="index" class="friends-skeleton-row">
            <span class="acl-skeleton friends-skeleton__avatar" />
            <div class="friends-skeleton__lines">
              <span class="acl-skeleton friends-skeleton__name" />
              <span class="acl-skeleton friends-skeleton__meta" />
            </div>
            <span class="acl-skeleton friends-skeleton__pill" />
          </div>
        </div>
      </div>
    </div>

    <div v-else-if="account" class="friends-shell acl-fade-in">
      <aside class="friends-side">
        <section class="account-card">
          <div class="account-card__top">
            <img class="account-card__face" :src="accountAvatarFor(account.aclId)" alt="" draggable="false" />
            <div class="account-card__name">
              <strong>{{ account.username }}</strong>
              <span class="account-card__mode">ACL 账户</span>
            </div>
          </div>
          <div class="account-card__id">
            <span class="account-card__id-label">ACL ID</span>
            <code>{{ displayAclId(account.aclId) }}</code>
            <button class="copy-id" type="button" aria-label="复制 ACL ID" @click="copyAccountId()">复制</button>
          </div>
        </section>

        <section class="add-card">
          <h2>添加好友</h2>
          <form class="add-form" @submit.prevent="submitAddFriend">
            <input
              :value="addDraft"
              data-friend-add-input
              type="text"
              maxlength="10"
              placeholder="5 至 10 位数字"
              spellcheck="false"
              aria-label="好友 ACL ID"
              @input="addDraft = handleAclInput($event)"
            />
            <button type="submit" :disabled="addBusy" aria-label="发送好友申请">
              <AclIcon name="add_20_regular" :size="15" />
            </button>
          </form>
          <p v-if="addError" class="add-error" role="alert">{{ addError }}</p>
        </section>

        <section class="game-card" :class="{ 'is-running': myActivity.running }">
          <div class="game-card__head">
            <span class="game-card__dot" aria-hidden="true" />
            <strong>{{ myActivity.running ? '游戏中' : '未启动游戏' }}</strong>
          </div>
          <p v-if="activeHostStage" class="game-card__version">{{ activeHostStage }}</p>
          <p v-else-if="mySessions.length" class="game-card__version">
            {{ myActivitySummary }}
          </p>
        </section>
      </aside>

      <div class="friends-main">
        <header class="friends-head">
          <div class="friends-head__title">
            <h1>好友</h1>
            <span>{{ stats.online }} 在线 {{ stats.total }} 位好友</span>
          </div>
          <div class="friends-filters">
            <div class="filter-pills" role="tablist" aria-label="好友筛选">
              <button
                v-for="item in [{ id: 'all', label: '全部' }, { id: 'online', label: '在线' }, { id: 'favorite', label: '收藏' }]"
                :key="item.id"
                class="filter-pill"
                :class="{ 'is-active': filterMode === item.id }"
                type="button"
                role="tab"
                :aria-selected="filterMode === item.id"
                @click="filterMode = item.id as 'all' | 'online' | 'favorite'"
              >
                {{ item.label }}
              </button>
            </div>
            <input
              v-model="searchQuery"
              class="friends-search"
              type="search"
              placeholder="搜索好友"
              aria-label="搜索好友"
            />
          </div>
        </header>

        <div class="friends-scroll">
          <div v-if="joinedNotice" class="joined-banner" role="status">
            <AclIcon name="checkmark_16_regular" :size="13" />
            <span>{{ joinedNotice }}</span>
          </div>

          <section v-if="overview.incomingRequests.length > 0" class="pending-block">
            <header class="block-head">
              <h2>好友申请</h2>
              <span>{{ overview.incomingRequests.length }}</span>
            </header>
            <div class="request-list">
              <article v-for="request in overview.incomingRequests" :key="request.id" class="request-row" data-friend-request>
                <img :src="accountAvatarFor(request.aclId)" alt="" draggable="false" />
                <div class="request-copy">
                  <strong>{{ request.username }}</strong>
                  <code>{{ displayAclId(request.aclId) }}</code>
                </div>
                <button
                  class="mini-button mini-button--primary"
                  type="button"
                  :disabled="actionBusyId === request.id"
                  @click="respondRequest(request.id, true)"
                >
                  同意
                </button>
                <button
                  class="mini-button"
                  type="button"
                  :disabled="actionBusyId === request.id"
                  @click="respondRequest(request.id, false)"
                >
                  忽略
                </button>
              </article>
            </div>
          </section>

          <section v-if="overview.incomingJoinRequests.length > 0" class="pending-block pending-block--join">
            <header class="block-head">
              <h2>加入申请</h2>
              <span>{{ overview.incomingJoinRequests.length }}</span>
            </header>
            <div class="request-list">
              <article
                v-for="request in overview.incomingJoinRequests"
                :key="request.id"
                class="request-row"
                data-friend-join-request
              >
                <img :src="accountAvatarFor(request.from.aclId)" alt="" draggable="false" />
                <div class="request-copy request-copy--stack">
                  <strong>{{ request.from.username }} 想加入你的房间</strong>
                  <span>{{ request.edition === 'bedrock' ? '基岩版' : 'Java' }} {{ request.mcVersion }} {{ loaderDisplayName(request.loader) }}</span>
                </div>
                <button
                  class="mini-button mini-button--primary"
                  type="button"
                  :disabled="actionBusyId === request.id"
                  @click="respondJoinRequest(request, true)"
                >
                  同意
                </button>
                <button
                  class="mini-button"
                  type="button"
                  :disabled="actionBusyId === request.id"
                  @click="respondJoinRequest(request, false)"
                >
                  拒绝
                </button>
              </article>
            </div>
          </section>

          <section v-if="overview.incomingInvites.length > 0" class="pending-block pending-block--invite">
            <header class="block-head">
              <h2>房间邀请</h2>
              <span>{{ overview.incomingInvites.length }}</span>
            </header>
            <div class="invite-list">
              <article
                v-for="invite in overview.incomingInvites"
                :key="invite.id"
                class="invite-row"
                :class="{ 'is-expired': inviteExpired(invite) }"
                data-friend-invite
              >
                <img :src="accountAvatarFor(invite.from.aclId)" alt="" draggable="false" />
                <div class="invite-copy">
                  <strong>{{ invite.from.username }} 邀请你加入房间</strong>
                  <span>{{ invite.edition === 'bedrock' ? '基岩版 ' : '' }}{{ invite.mcVersion }} {{ loaderDisplayName(invite.loader) }} {{ invite.room }} {{ inviteExpiryLabel(invite) }}</span>
                </div>
                <button
                  class="mini-button mini-button--primary"
                  type="button"
                  data-invite-join
                  :disabled="inviteExpired(invite)"
                  @click="openJoinDialog(invite)"
                >
                  加入
                </button>
                <button
                  class="mini-button"
                  type="button"
                  :disabled="actionBusyId === invite.id"
                  @click="ignoreInvite(invite)"
                >
                  忽略
                </button>
              </article>
            </div>
          </section>

          <section class="friends-list-block">
            <div v-if="filteredFriends.length === 0" class="friends-empty">
              <span class="friends-empty__icon"><AclIcon name="people_24_regular" :size="22" /></span>
              <template v-if="overview.friends.length === 0">
                <strong>还没有好友</strong>
              </template>
              <template v-else>
                <strong>没有符合条件的好友</strong>
              </template>
            </div>

            <div v-else ref="friendList" class="friend-list">
              <article
                v-for="friend in filteredFriends"
                :key="friend.aclId"
                class="friend-row"
                :class="{ 'is-online': friend.online || friend.status === 'playing' }"
                data-friend-row
              >
                <img class="friend-row__face" :src="accountAvatarFor(friend.aclId)" alt="" draggable="false" />
                <div class="friend-row__identity">
                  <div class="friend-row__name-line">
                    <strong>{{ friend.username }}</strong>
                    <span v-if="friend.favorite" class="favorite-tag">收藏</span>
                    <span class="friend-status" :class="statusDotClass(friend)">
                      <i aria-hidden="true" />
                      {{ statusLabel(friend) }}
                    </span>
                  </div>
                  <div class="friend-row__meta">
                    <code>{{ displayAclId(friend.aclId) }}</code>
                    <template v-if="noteEditId !== friend.aclId">
                      <span v-if="friend.note" class="friend-note">{{ friend.note }}</span>
                      <span v-else-if="!friend.online && friend.lastSeenAt" class="friend-last-seen">
                        上次在线 {{ timeLabel(friend.lastSeenAt) }}
                      </span>
                    </template>
                    <form v-else class="note-form" @submit.prevent="saveNote(friend)">
                      <input v-model="noteDraft" type="text" maxlength="40" placeholder="备注" aria-label="好友备注" />
                      <button type="submit" aria-label="保存备注"><AclIcon name="checkmark_16_regular" :size="11" /></button>
                      <button type="button" aria-label="取消备注" @click="noteEditId = ''"><AclIcon name="dismiss_16_regular" :size="11" /></button>
                    </form>
                  </div>
                </div>

                <div class="friend-row__actions">
                  <template v-if="pendingDeleteId === friend.aclId">
                    <button class="row-action row-action--danger" type="button" :disabled="busyFriendId === friend.aclId" @click="confirmRemove(friend)">
                      确认删除
                    </button>
                    <button class="row-action" type="button" @click="pendingDeleteId = ''">取消</button>
                  </template>
                  <template v-else>
                    <button
                      v-if="friendSessions(friend).length > 0"
                      class="row-action row-action--invite"
                      type="button"
                      data-friend-join
                      :disabled="Boolean(joinFlowState.enteringRequestId)"
                      title="选择对方正在玩的版本并申请加入"
                      @click="openPlayingPicker(friend)"
                    >
                      <AclIcon name="play_24_regular" :size="11" />
                      加入
                    </button>
                    <button
                      v-if="friendSessions(friend).length === 0 || myActivity.running"
                      class="row-action row-action--invite"
                      :class="{ 'row-action--compact': friendSessions(friend).length > 0 }"
                      type="button"
                      :disabled="inviteBusyId === friend.aclId || !myActivity.running"
                      :title="myActivity.running ? '邀请加入你的房间' : '先启动游戏再邀请'"
                      @click="inviteFriend(friend)"
                    >
                      <AclIcon v-if="friendSessions(friend).length === 0" name="play_24_regular" :size="11" />
                      {{ inviteBusyId === friend.aclId ? '准备中' : '邀请' }}
                    </button>
                    <button class="row-action" type="button" :disabled="busyFriendId === friend.aclId" @click="toggleFavorite(friend)">
                      {{ friend.favorite ? '取消收藏' : '收藏' }}
                    </button>
                    <button class="row-action" type="button" @click="startNoteEdit(friend)">备注</button>
                    <button class="row-action row-action--quiet" type="button" @click="confirmRemove(friend)">删除</button>
                  </template>
                </div>
              </article>
            </div>
          </section>

          <section v-if="overview.outgoingRequests.length > 0 || overview.outgoingInvites.length > 0 || overview.outgoingJoinRequests.length > 0" class="outgoing-block">
            <header class="block-head">
              <h2>已发送</h2>
            </header>
            <div class="outgoing-list">
              <div v-for="item in overview.outgoingRequests" :key="item.id" class="outgoing-row">
                <span>等待 <strong>{{ item.username }}</strong> 同意好友申请</span>
                <code>{{ displayAclId(item.aclId) }}</code>
                <button
                  class="text-action"
                  type="button"
                  data-request-cancel
                  :disabled="actionBusyId === item.id"
                  @click="cancelRequest(item.id)"
                >
                  取消申请
                </button>
              </div>
              <div v-for="request in overview.outgoingJoinRequests" :key="request.id" class="outgoing-row">
                <span v-if="request.status === 'pending'">等待 <strong>{{ request.to.username }}</strong> 同意加入 {{ request.versionId }}</span>
                <span v-else-if="request.status === 'approved'"><strong>{{ request.to.username }}</strong> 已同意加入 {{ request.versionId }}</span>
                <span v-else><strong>{{ request.to.username }}</strong> 拒绝了加入申请</span>
                <button class="text-action" type="button" :disabled="actionBusyId === request.id || joinFlowState.enteringRequestId === request.id" @click="cancelOutgoingJoin(request)">
                  {{ request.status === 'pending' ? '取消申请' : '清除' }}
                </button>
              </div>
              <div v-for="invite in overview.outgoingInvites" :key="invite.id" class="outgoing-row">
                <span>已邀请 <strong>{{ invite.to.username }}</strong> 加入 {{ invite.versionId }}</span>
                <span class="invite-expiry">{{ inviteExpiryLabel(invite) }}</span>
                <button class="text-action" type="button" :disabled="actionBusyId === invite.id" @click="cancelInvite(invite)">取消邀请</button>
              </div>
            </div>
          </section>
        </div>
      </div>
    </div>

    <div v-if="joinInvite" class="join-overlay" @click.self="closeJoinDialog">
      <div class="join-dialog" role="dialog" aria-modal="true" aria-label="加入好友房间">
        <header class="join-dialog__head">
          <div>
            <span class="join-dialog__eyebrow">房间邀请 {{ inviteExpiryLabel(joinInvite) }}</span>
            <h2>{{ joinInvite.from.username }} 的房间</h2>
          </div>
          <button class="join-close" type="button" :disabled="joinCancelling" aria-label="关闭" @click="cancelJoinDialog">
            <AclIcon name="dismiss_16_regular" :size="14" />
          </button>
        </header>

        <div class="join-room-info">
          <div>
            <span>游戏版本</span>
            <strong>{{ joinInvite.mcVersion }}</strong>
          </div>
          <div>
            <span>联机房间</span>
            <strong>{{ joinInvite.room }}</strong>
          </div>
          <div>
            <span>加载器</span>
            <strong>{{ joinInvite.edition === 'bedrock' ? '基岩版' : loaderDisplayName(joinInvite.loader) }}</strong>
          </div>
        </div>

        
        <div v-if="joinFlexible && joinInvite.edition !== 'bedrock'" class="join-loaders" role="radiogroup" aria-label="选择加载器">
          <button
            v-for="option in joinOptions"
            :key="option"
            class="loader-option"
            :class="{ 'is-selected': joinLoader === option }"
            type="button"
            role="radio"
            :aria-checked="joinLoader === option"
            :data-join-loader="option"
            :disabled="joinBusy"
            @click="chooseJoinLoader(option)"
          >
            <span>{{ loaderDisplayName(option) }}</span>
            <small>{{ loaderInstalledForOption(option) ? '已安装' : '需安装' }}</small>
          </button>
        </div>
        <div v-else class="join-locked">
          <span>{{ joinInvite.edition === 'bedrock' ? '基岩版房间' : '邀请者配置' }}</span>
          <strong>{{ joinInvite.versionId }} {{ joinInvite.edition === 'bedrock' ? '微软账号' : loaderDisplayName(joinInvite.loader) }}</strong>
        </div>

        <div v-if="!joinLoaderInstalled && !joinBusy" class="join-install-hint" role="status">
          <AclIcon name="info_16_regular" :size="14" />
          <span>当前没有安装此版本</span>
        </div>
        <div v-if="joinStage" class="join-progress" role="status">
          <AclIcon name="arrow_clockwise_20_regular" :size="14" />
          <span>{{ joinStage }}</span>
        </div>
        <p v-if="joinError" class="join-error" role="alert">{{ joinError }}</p>

        <footer class="join-dialog__foot">
          <button class="join-button join-button--quiet" type="button" :disabled="joinCancelling" @click="cancelJoinDialog">{{ joinCancelling ? '正在取消' : joinBusy ? '取消加入' : '暂不加入' }}</button>
          <button class="join-button join-button--primary" type="button" :disabled="joinBusy" data-join-confirm @click="performJoin">
            {{ joinBusy ? joinStage || '正在加入' : joinLoaderInstalled ? '启动并加入' : '安装并加入' }}
          </button>
        </footer>
      </div>
    </div>

    <div v-if="pickerFriend" class="join-overlay" @click.self="closePlayingPicker">
      <div class="join-dialog playing-dialog" role="dialog" aria-modal="true" aria-label="加入好友房间">
        <header class="join-dialog__head">
          <div class="playing-dialog__who">
            <img :src="accountAvatarFor(pickerFriend.aclId)" alt="" draggable="false" />
            <div>
              <span class="join-dialog__eyebrow">对方正在玩</span>
              <h2>{{ pickerFriend.username }}</h2>
            </div>
          </div>
          <button class="join-close" type="button" :disabled="Boolean(joinFlowState.enteringRequestId)" aria-label="关闭" @click="closePlayingPicker">
            <AclIcon name="dismiss_16_regular" :size="14" />
          </button>
        </header>

        <template v-if="!waitingRequestId">
          <p v-if="pickerError" class="join-error playing-dialog__error" role="alert">{{ pickerError }}</p>
          <div class="playing-sessions" role="radiogroup" aria-label="选择对方正在玩的版本">
            <button
              v-for="(session, index) in pickerSessions"
              :key="`${session.edition}-${session.versionId}-${session.pid ?? index}`"
              class="playing-session"
              :class="{ 'is-selected': pickerIndex === index }"
              type="button"
              role="radio"
              :aria-checked="pickerIndex === index"
              data-playing-session
              @click="pickerIndex = index"
            >
              <span class="playing-session__edition" :class="session.edition === 'bedrock' ? 'is-bedrock' : 'is-java'">
                {{ session.edition === 'bedrock' ? '基岩版' : 'Java' }}
              </span>
              <div class="playing-session__copy">
                <strong>{{ session.versionId || session.mcVersion }}</strong>
                <small>
                  {{ session.mcVersion }} {{ loaderDisplayName(session.loader) }}<template v-if="session.modCount > 0"> {{ session.modCount }} 个模组</template>
                </small>
              </div>
              <span class="playing-session__radio" aria-hidden="true"><i /></span>
            </button>
          </div>
                    <footer class="join-dialog__foot">
            <button class="join-button join-button--quiet" type="button" @click="closePlayingPicker">取消</button>
            <button
              class="join-button join-button--primary"
              type="button"
              data-join-request-send
              :disabled="pickerBusy || pickerSessions.length === 0"
              @click="sendJoinRequest"
            >
              {{ pickerBusy ? '发送中' : '发送申请' }}
            </button>
          </footer>
        </template>

        <template v-else>
          <div class="playing-waiting">
            <span class="playing-waiting__pulse" aria-hidden="true" />
            <strong v-if="waitingJoinRequest?.status === 'approved'">对方已同意 正在进入房间</strong>
            <strong v-else>等待 {{ pickerFriend.username }} 同意</strong>
            <span v-if="waitingJoinRequest?.status === 'approved'">{{ joinFlowState.stage || '正在准备游戏' }}</span>
            <span v-else>{{ waitingJoinRequest?.versionId || pickerSessions[pickerIndex]?.versionId || '' }} {{ waitingJoinRequest?.edition === 'bedrock' ? '基岩版' : 'Java' }}</span>
          </div>
          <p
            v-if="pickerError || (joinFlowState.error && waitingJoinRequest?.status === 'approved')"
            class="join-error playing-dialog__error"
            role="alert"
          >
            {{ pickerError || joinFlowState.error }}
          </p>
          <footer class="join-dialog__foot">
            <button
              class="join-button join-button--quiet"
              type="button"
              :disabled="Boolean(joinFlowState.enteringRequestId)"
              @click="closePlayingPicker"
            >
              {{ waitingJoinRequest?.status === 'approved' ? '关闭' : '取消申请' }}
            </button>
            <button
              v-if="waitingJoinRequest?.status === 'approved'"
              class="join-button join-button--primary"
              type="button"
              :disabled="pickerBusy || Boolean(joinFlowState.enteringRequestId)"
              @click="retryApprovedJoin"
            >
              {{ joinFlowState.enteringRequestId ? '正在进入' : '重新加入' }}
            </button>
                      </footer>
        </template>
      </div>
    </div>

    <div v-if="bedrockDialog" class="join-overlay" @click.self="closeBedrockDialog">
      <div class="join-dialog bedrock-dialog" role="dialog" aria-modal="true" :aria-label="bedrockDialog.title">
        <header class="join-dialog__head">
          <div>
            <span class="join-dialog__eyebrow">基岩版好友联机</span>
            <h2>{{ bedrockDialog.title }}</h2>
          </div>
          <button class="join-close" type="button" :disabled="bedrockDialog.busy" aria-label="关闭" @click="closeBedrockDialog">
            <AclIcon name="dismiss_16_regular" :size="14" />
          </button>
        </header>
        <p class="join-dialog__hint">{{ bedrockDialog.hint }}</p>
        <label class="bedrock-address-field">
          <span>房间地址</span>
          <input
            v-model="bedrockDialog.address"
            type="text"
            maxlength="128"
            placeholder="例如 192.168.1.10:19132 或 server.example.com:19132"
            autocomplete="off"
            spellcheck="false"
            data-bedrock-address
            :disabled="bedrockDialog.busy"
            @keydown.enter.prevent="submitBedrockDialog"
          />
        </label>
        <p v-if="bedrockDialog.error" class="join-error" role="alert">{{ bedrockDialog.error }}</p>
        <footer class="join-dialog__foot">
          <button class="join-button join-button--quiet" type="button" :disabled="bedrockDialog.busy" @click="closeBedrockDialog">取消</button>
          <button class="join-button join-button--primary" type="button" :disabled="bedrockDialog.busy" data-bedrock-confirm @click="submitBedrockDialog">
            {{ bedrockDialog.busy ? '处理中' : bedrockDialog.mode === 'invite' ? '发送邀请' : '同意并发送地址' }}
          </button>
        </footer>
      </div>
    </div>
  </section>
</template>

<style scoped>
.friends-page {
  position: relative;
  width: 100%;
  height: 100%;
  padding: 10px clamp(22px, 3vw, 40px) 0;
  overflow: hidden;
}

.friends-banner {
  position: absolute;
  top: 4px;
  left: 50%;
  z-index: 30;
  display: inline-flex;
  align-items: center;
  gap: 6px;
  max-width: 520px;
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

.friends-banner.is-error {
  border-color: color-mix(in srgb, var(--danger) 28%, var(--border));
  color: var(--danger);
}

.friends-banner-enter-active,
.friends-banner-leave-active {
  transition: opacity 160ms ease, transform 160ms ease;
}

.friends-banner-enter-from,
.friends-banner-leave-to {
  opacity: 0;
  transform: translate(-50%, -6px);
}

.friends-loading {
  display: flex;
  height: 100%;
  align-items: center;
  justify-content: center;
  gap: 8px;
  color: var(--text-3);
  font-size: 12px;
}

.friends-auth {
  display: grid;
  grid-template-columns: minmax(0, 1fr) 340px;
  width: min(780px, 100%);
  min-height: 380px;
  margin: 44px auto 0;
  overflow: hidden;
  border: 1px solid var(--border);
  border-radius: 22px;
  background: var(--surface);
  box-shadow:
    0 28px 60px -42px var(--shadow),
    0 8px 20px -16px var(--shadow-soft);
}

.friends-auth__intro {
  display: flex;
  flex-direction: column;
  justify-content: center;
  padding: 36px 36px 32px;
  background:
    radial-gradient(circle at 20% 20%, color-mix(in srgb, var(--lime) 30%, transparent), transparent 48%),
    linear-gradient(150deg, color-mix(in srgb, var(--accent) 10%, var(--surface-2)), var(--surface-2));
}

.friends-auth__brand {
  display: inline-flex;
  align-items: center;
  gap: 9px;
  color: var(--accent-strong);
  font-family: var(--font-display);
  font-size: 15px;
  font-weight: 750;
  letter-spacing: -0.01em;
}

.friends-auth__mark {
  display: inline-flex;
  width: 38px;
  height: 38px;
  align-items: center;
  justify-content: center;
  border-radius: 12px;
  background: var(--accent);
  color: var(--accent-contrast);
  box-shadow: 0 12px 20px -14px color-mix(in srgb, var(--accent) 70%, transparent);
}

.friends-auth__intro h1 {
  max-width: 360px;
  margin: 20px 0 22px;
  color: var(--text);
  font-family: var(--font-display);
  font-size: clamp(22px, 2.5vw, 29px);
  font-weight: 760;
  line-height: 1.2;
  letter-spacing: -0.035em;
}

.friends-auth__points {
  display: flex;
  flex-direction: column;
  gap: 12px;
  padding: 0;
  list-style: none;
}

.friends-auth__points li {
  display: flex;
  align-items: center;
  gap: 9px;
  color: var(--text-2);
  font-size: 12px;
  font-weight: 550;
}

.friends-auth__points .acl-icon {
  color: var(--accent-strong);
}

.friends-auth__form {
  display: flex;
  flex-direction: column;
  justify-content: center;
  gap: 13px;
  padding: 32px 30px;
}

.auth-tabs {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 4px;
  padding: 4px;
  border-radius: 11px;
  background: var(--segmented-bg);
}

.auth-tab {
  height: 32px;
  border-radius: 8px;
  color: var(--text-2);
  font-size: 12px;
  font-weight: 650;
}

.auth-tab.is-active {
  background: var(--segmented-thumb);
  color: var(--text);
  box-shadow: 0 3px 10px -6px var(--shadow);
}

.auth-field {
  display: flex;
  flex-direction: column;
  gap: 6px;
}

.auth-field span {
  color: var(--text-2);
  font-size: 11px;
  font-weight: 650;
}

.auth-field input,
.add-form input,
.rename-form input,
.note-form input,
.friends-search {
  width: 100%;
  height: 36px;
  padding: 0 11px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface-inset);
  color: var(--text);
  font-size: 12px;
  outline: none;
  transition: border-color 140ms ease, box-shadow 140ms ease, background 140ms ease;
}

.auth-field input:focus,
.add-form input:focus,
.rename-form input:focus,
.note-form input:focus,
.friends-search:focus {
  border-color: color-mix(in srgb, var(--accent) 55%, var(--border));
  background: var(--surface);
  box-shadow: 0 0 0 3px color-mix(in srgb, var(--accent) 12%, transparent);
}

.auth-field input[data-auth-field='aclId'],
.account-card__id code,
.request-copy code,
.friend-row__meta code,
.outgoing-row code {
  font-family: var(--font-mono);
  letter-spacing: 0.02em;
}

.auth-error,
.add-error,
.join-error {
  color: var(--danger);
  font-size: 11px;
  font-weight: 600;
}

.auth-submit {
  height: 38px;
  margin-top: 2px;
  border-radius: 10px;
  background: var(--accent);
  color: var(--accent-contrast);
  font-size: 12.5px;
  font-weight: 720;
  transition: background 140ms ease, opacity 140ms ease;
}

.auth-submit:hover {
  background: var(--accent-strong);
}

.auth-submit:disabled {
  opacity: 0.62;
}

.auth-hint {
  color: var(--text-3);
  font-size: 10.5px;
  text-align: center;
}

.friends-shell {
  display: grid;
  grid-template-columns: 244px minmax(0, 1fr);
  gap: clamp(14px, 2vw, 22px);
  height: 100%;
  min-height: 0;
}

.friends-side {
  display: flex;
  min-height: 0;
  flex-direction: column;
  gap: 10px;
  padding-top: 4px;
}

.account-card,
.add-card,
.game-card,
.friends-main {
  border: 1px solid var(--border);
  border-radius: 17px;
  background: var(--surface);
  box-shadow:
    0 20px 42px -34px var(--shadow),
    0 4px 12px -10px var(--shadow-soft);
}

.account-card {
  position: relative;
  padding: 14px 14px 12px;
}

.account-card__top {
  display: flex;
  align-items: center;
  gap: 10px;
}

.account-card__face,
.request-row img,
.invite-row img,
.friend-row__face {
  display: block;
  flex: 0 0 auto;
  border-radius: 9px;
  background: var(--surface-2);
  image-rendering: pixelated;
  object-fit: cover;
}

.account-card__face {
  width: 40px;
  height: 40px;
}

.account-card__name {
  display: flex;
  min-width: 0;
  flex: 1;
  flex-direction: column;
  align-items: flex-start;
  gap: 2px;
}

.account-card__name strong {
  max-width: 100%;
  overflow: hidden;
  font-family: var(--font-display);
  font-size: 14px;
  font-weight: 740;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.text-action {
  color: var(--accent-strong);
  font-size: 10.5px;
  font-weight: 650;
}

.text-action:hover {
  text-decoration: underline;
}

.text-action:disabled {
  opacity: 0.5;
}

.rename-form {
  display: flex;
  width: 100%;
  align-items: center;
  gap: 4px;
}

.rename-form input {
  height: 26px;
  padding: 0 7px;
  font-size: 11px;
}

.icon-action {
  display: inline-flex;
  width: 24px;
  height: 24px;
  flex: 0 0 auto;
  align-items: center;
  justify-content: center;
  border-radius: 7px;
  background: var(--surface-2);
  color: var(--text-2);
}

.icon-action[type='submit'] {
  background: var(--accent);
  color: var(--accent-contrast);
}

.account-card__id {
  display: grid;
  grid-template-columns: minmax(0, 1fr) auto;
  align-items: center;
  gap: 3px 6px;
  margin-top: 12px;
  padding: 7px 9px;
  border-radius: 9px;
  background: var(--surface-inset);
}

.account-card__id-label {
  grid-column: 1;
  grid-row: 1;
  color: var(--text-3);
  font-size: 9px;
  font-weight: 700;
  letter-spacing: 0.08em;
}

.account-card__id code {
  grid-column: 1 / 3;
  grid-row: 2;
  min-width: 0;
  overflow: hidden;
  color: var(--text-2);
  font-size: 10.5px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.copy-id {
  grid-column: 2;
  grid-row: 1;
  justify-self: end;
  padding: 2px 5px;
  border-radius: 5px;
  color: var(--accent-strong);
  font-size: 10px;
  font-weight: 700;
}

.copy-id:hover {
  background: var(--accent-soft);
}

.logout-button {
  position: absolute;
  top: 14px;
  right: 12px;
  padding: 3px 6px;
  border-radius: 6px;
  color: var(--text-3);
  font-size: 10px;
  font-weight: 600;
}

.logout-button:hover {
  background: var(--danger-soft);
  color: var(--danger);
}

.account-card__top {
  padding-right: 34px;
}

.add-card {
  padding: 12px 14px 13px;
}

.add-card h2,
.block-head h2 {
  color: var(--text-2);
  font-size: 11px;
  font-weight: 700;
  letter-spacing: 0.02em;
}

.add-form {
  display: flex;
  gap: 6px;
  margin-top: 8px;
}

.add-form input {
  height: 32px;
  padding: 0 9px;
  font-family: var(--font-mono);
  font-size: 10px;
  text-transform: uppercase;
}

.add-form input::placeholder {
  font-family: var(--font-sans);
  text-transform: none;
}

.add-form button {
  display: inline-flex;
  width: 32px;
  height: 32px;
  flex: 0 0 auto;
  align-items: center;
  justify-content: center;
  border-radius: 9px;
  background: var(--accent);
  color: var(--accent-contrast);
}

.add-form button:hover {
  background: var(--accent-strong);
}

.add-form button:disabled {
  opacity: 0.55;
}

.add-error {
  margin-top: 6px;
}

.game-card {
  padding: 11px 14px 12px;
}

.game-card__head {
  display: flex;
  align-items: center;
  gap: 7px;
}

.game-card__dot {
  width: 7px;
  height: 7px;
  border-radius: 50%;
  background: var(--text-3);
  box-shadow: 0 0 0 3px color-mix(in srgb, var(--text-3) 16%, transparent);
}

.game-card.is-running .game-card__dot {
  background: #58a56b;
  box-shadow: 0 0 0 3px color-mix(in srgb, #58a56b 20%, transparent);
}

.game-card__head strong {
  font-size: 11.5px;
  font-weight: 700;
}

.game-card__version {
  margin-top: 5px;
  color: var(--accent-strong);
  font-size: 10.5px;
  font-weight: 650;
  word-break: break-all;
}

.game-card__hint {
  margin-top: 4px;
  color: var(--text-3);
  font-size: 10.5px;
}

.friends-main {
  display: flex;
  min-width: 0;
  min-height: 0;
  flex-direction: column;
  overflow: hidden;
}

.friends-head {
  display: flex;
  flex: 0 0 auto;
  align-items: center;
  justify-content: space-between;
  gap: 14px;
  padding: 14px 18px 12px;
  border-bottom: 1px solid var(--border);
}

.friends-head__title {
  display: flex;
  align-items: baseline;
  gap: 9px;
  min-width: 0;
}

.friends-head__title h1 {
  font-family: var(--font-display);
  font-size: 21px;
  font-weight: 760;
  letter-spacing: -0.035em;
}

.friends-head__title span {
  color: var(--text-3);
  font-size: 10.5px;
  font-weight: 550;
  white-space: nowrap;
}

.friends-filters {
  display: flex;
  min-width: 0;
  align-items: center;
  gap: 8px;
}

.filter-pills {
  display: flex;
  flex: 0 0 auto;
  gap: 2px;
  padding: 3px;
  border-radius: 9px;
  background: var(--segmented-bg);
}

.filter-pill {
  height: 25px;
  padding: 0 9px;
  border-radius: 7px;
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 640;
  transition:
    transform 140ms var(--ease-out),
    background 140ms ease,
    color 140ms ease,
    box-shadow 160ms ease;
}

.filter-pill.is-active {
  background: var(--segmented-thumb);
  color: var(--text);
  box-shadow: 0 2px 7px -5px var(--shadow);
}

.friends-search {
  width: 128px;
  height: 31px;
  padding: 0 9px;
  font-size: 11px;
}

.friends-scroll {
  min-height: 0;
  flex: 1;
  overflow: auto;
  padding: 12px 16px 18px;
}

.joined-banner {
  display: flex;
  align-items: center;
  gap: 7px;
  margin-bottom: 10px;
  padding: 8px 11px;
  border: 1px solid color-mix(in srgb, var(--accent) 24%, var(--border));
  border-radius: 10px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 11px;
  font-weight: 650;
}

.pending-block {
  margin-bottom: 12px;
  padding: 10px 11px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface-2);
}

.pending-block--invite {
  border-color: color-mix(in srgb, var(--accent) 22%, var(--border));
  background: color-mix(in srgb, var(--accent-soft) 55%, var(--surface));
}

.block-head {
  display: flex;
  align-items: center;
  gap: 6px;
  margin-bottom: 7px;
}

.block-head span {
  display: inline-flex;
  min-width: 17px;
  height: 16px;
  align-items: center;
  justify-content: center;
  padding: 0 4px;
  border-radius: 999px;
  background: var(--accent-soft-2);
  color: var(--accent-strong);
  font-size: 9px;
  font-weight: 700;
}

.request-list,
.invite-list,
.outgoing-list {
  display: flex;
  flex-direction: column;
  gap: 6px;
}

.request-row,
.invite-row {
  display: flex;
  align-items: center;
  gap: 9px;
  padding: 7px 8px;
  border-radius: 9px;
  background: var(--surface);
}

.request-row img,
.invite-row img {
  width: 30px;
  height: 30px;
  border-radius: 8px;
}

.request-copy,
.invite-copy {
  display: flex;
  min-width: 0;
  flex: 1;
  flex-direction: column;
  gap: 1px;
}

.request-copy strong,
.invite-copy strong {
  overflow: hidden;
  font-size: 11.5px;
  font-weight: 690;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.request-copy code,
.invite-copy span {
  overflow: hidden;
  color: var(--text-3);
  font-size: 9.5px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.mini-button {
  flex: 0 0 auto;
  height: 25px;
  padding: 0 9px;
  border: 1px solid var(--border);
  border-radius: 7px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 650;
}

.mini-button:hover {
  border-color: var(--border-strong);
  color: var(--text);
}

.mini-button--primary {
  border-color: var(--accent);
  background: var(--accent);
  color: var(--accent-contrast);
}

.mini-button--primary:hover {
  background: var(--accent-strong);
  color: var(--accent-contrast);
}

.mini-button:disabled {
  opacity: 0.55;
}

.friends-empty {
  display: flex;
  min-height: 220px;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 6px;
  text-align: center;
}

.friends-empty__icon {
  display: inline-flex;
  width: 46px;
  height: 46px;
  align-items: center;
  justify-content: center;
  margin-bottom: 4px;
  border-radius: 14px;
  background: var(--surface-2);
  color: var(--text-3);
}

.friends-empty strong {
  font-size: 13px;
  font-weight: 700;
}

.friends-empty p {
  color: var(--text-3);
  font-size: 11px;
}

.friend-list {
  display: flex;
  flex-direction: column;
  gap: 7px;
}

.friend-row {
  display: flex;
  align-items: center;
  gap: 10px;
  min-height: 58px;
  padding: 9px 11px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface);
  transition:
    transform 170ms var(--ease-out),
    border-color 140ms ease,
    background 140ms ease,
    box-shadow 180ms ease;
}

.friend-row:hover {
  border-color: color-mix(in srgb, var(--accent) 24%, var(--border));
  transform: translateY(-1px);
  box-shadow: 0 10px 20px -18px var(--shadow);
}

.friend-row.is-online {
  background: color-mix(in srgb, var(--accent-soft) 22%, var(--surface));
}

.friend-row__face {
  width: 36px;
  height: 36px;
  border-radius: 10px;
}

.friend-row__identity {
  display: flex;
  min-width: 0;
  flex: 1;
  flex-direction: column;
  gap: 3px;
}

.friend-row__name-line {
  display: flex;
  min-width: 0;
  align-items: center;
  gap: 7px;
}

.friend-row__name-line strong {
  overflow: hidden;
  font-size: 12.5px;
  font-weight: 700;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.favorite-tag {
  flex: 0 0 auto;
  padding: 1px 5px;
  border-radius: 5px;
  background: color-mix(in srgb, var(--lime) 35%, var(--surface));
  color: var(--accent-strong);
  font-size: 9px;
  font-weight: 700;
}

.friend-status {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  gap: 4px;
  color: var(--text-3);
  font-size: 10px;
  font-weight: 600;
  white-space: nowrap;
}

.friend-status i {
  width: 6px;
  height: 6px;
  border-radius: 50%;
  background: currentColor;
}

.friend-status.is-online {
  color: #4a9160;
}

.friend-status.is-playing {
  color: var(--accent-strong);
}

.friend-row__meta {
  display: flex;
  min-width: 0;
  align-items: center;
  gap: 7px;
  color: var(--text-3);
  font-size: 10px;
}

.friend-row__meta code {
  flex: 0 0 auto;
  font-size: 9.5px;
}

.friend-note,
.friend-last-seen {
  overflow: hidden;
  color: var(--text-3);
  font-size: 10px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.friend-note {
  padding-left: 7px;
  border-left: 1px solid var(--border);
  color: var(--text-2);
}

.note-form {
  display: flex;
  min-width: 0;
  flex: 1;
  align-items: center;
  gap: 3px;
}

.note-form input {
  height: 22px;
  padding: 0 6px;
  font-size: 10px;
}

.note-form button {
  display: inline-flex;
  width: 21px;
  height: 21px;
  flex: 0 0 auto;
  align-items: center;
  justify-content: center;
  border-radius: 5px;
  background: var(--surface-2);
  color: var(--text-2);
}

.friend-row__actions {
  display: flex;
  flex: 0 0 auto;
  align-items: center;
  gap: 4px;
}

.row-action {
  display: inline-flex;
  height: 25px;
  align-items: center;
  gap: 3px;
  padding: 0 7px;
  border-radius: 7px;
  color: var(--text-2);
  font-size: 10px;
  font-weight: 630;
  white-space: nowrap;
}

.row-action:hover {
  background: var(--surface-2);
  color: var(--text);
}

.row-action--invite {
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-weight: 700;
}

.row-action--invite:hover {
  background: var(--accent-soft-2);
  color: var(--accent-strong);
}

.row-action--quiet {
  color: var(--text-3);
}

.row-action--danger {
  background: var(--danger-soft);
  color: var(--danger);
  font-weight: 700;
}

.row-action:disabled {
  opacity: 0.45;
}

.outgoing-block {
  margin-top: 13px;
  padding-top: 10px;
  border-top: 1px solid var(--border);
}

.outgoing-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  padding: 6px 8px;
  border-radius: 8px;
  background: var(--surface-2);
  color: var(--text-2);
  font-size: 10.5px;
}

.outgoing-row code {
  color: var(--text-3);
  font-size: 9.5px;
}

.outgoing-row strong {
  color: var(--text);
}

.invite-expiry {
  color: var(--text-3);
  font-size: 9.5px;
  white-space: nowrap;
}

.invite-row.is-expired {
  opacity: 0.6;
}

.join-overlay {
  position: fixed;
  inset: 0;
  z-index: 120;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 20px;
  background: color-mix(in srgb, #0f1a13 50%, transparent);
}

.join-dialog {
  width: min(440px, 100%);
  max-height: calc(100vh - 40px);
  overflow: auto;
  padding: 18px 20px 16px;
  border: 1px solid var(--border-strong);
  border-radius: 19px;
  background: var(--surface-overlay);
  box-shadow:
    0 32px 70px -30px rgba(8, 20, 12, 0.5),
    0 8px 20px -14px var(--shadow);
}

.join-dialog__head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 12px;
}

.join-dialog__eyebrow {
  color: var(--text-3);
  font-size: 10px;
  font-weight: 700;
  letter-spacing: 0.05em;
}

.join-dialog__head h2 {
  margin-top: 3px;
  font-family: var(--font-display);
  font-size: 19px;
  font-weight: 760;
  letter-spacing: -0.03em;
}

.join-close {
  display: inline-flex;
  width: 28px;
  height: 28px;
  align-items: center;
  justify-content: center;
  border-radius: 8px;
  background: var(--surface-2);
  color: var(--text-2);
}

.join-room-info {
  display: grid;
  grid-template-columns: 1fr 1.3fr 1fr;
  gap: 7px;
  margin-top: 14px;
}

.join-room-info > div {
  display: flex;
  min-width: 0;
  flex-direction: column;
  gap: 3px;
  padding: 9px 9px;
  border-radius: 10px;
  background: var(--surface-2);
}

.join-room-info span {
  color: var(--text-3);
  font-size: 9.5px;
  font-weight: 600;
}

.join-room-info strong {
  overflow: hidden;
  font-family: var(--font-mono);
  font-size: 10.5px;
  font-weight: 650;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.join-note {
  margin-top: 12px;
  color: var(--text-2);
  font-size: 11px;
  line-height: 1.5;
}

.join-loaders {
  display: grid;
  grid-template-columns: repeat(5, minmax(0, 1fr));
  gap: 5px;
  margin-top: 11px;
}

.loader-option {
  display: flex;
  min-width: 0;
  flex-direction: column;
  align-items: center;
  gap: 2px;
  padding: 7px 3px 6px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface-2);
  color: var(--text-2);
  font-size: 10px;
  font-weight: 650;
}

.loader-option small {
  color: var(--text-3);
  font-size: 8.5px;
  font-weight: 550;
}

.loader-option.is-selected {
  border-color: var(--accent);
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.loader-option.is-selected small {
  color: var(--accent-strong);
}

.join-locked {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  margin-top: 11px;
  padding: 9px 10px;
  border-radius: 10px;
  background: var(--surface-2);
}

.join-locked span {
  color: var(--text-3);
  font-size: 10px;
}

.join-locked strong {
  font-size: 11px;
  font-weight: 700;
}

.join-install-hint,
.join-progress {
  display: flex;
  align-items: center;
  gap: 7px;
  margin-top: 11px;
  padding: 8px 10px;
  border-radius: 9px;
  font-size: 11px;
  font-weight: 620;
}

.join-install-hint {
  background: var(--surface-2);
  color: var(--text-2);
}

.join-progress {
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.join-error {
  margin-top: 9px;
}

.join-dialog__foot {
  display: flex;
  justify-content: flex-end;
  gap: 8px;
  margin-top: 16px;
}

.join-button {
  height: 34px;
  padding: 0 15px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 680;
}

.join-button--primary {
  border-color: var(--accent);
  background: var(--accent);
  color: var(--accent-contrast);
}

.join-button--primary:hover {
  background: var(--accent-strong);
}

.join-button:disabled {
  opacity: 0.6;
}

@media (max-width: 1020px) {
  .friends-page {
    padding: 8px 20px 0;
  }

  .friends-shell {
    grid-template-columns: 224px minmax(0, 1fr);
    gap: 12px;
  }

  .friends-head {
    padding: 12px 14px 10px;
  }

  .friends-search {
    width: 104px;
  }

  .friend-row__actions {
    gap: 2px;
  }

  .row-action {
    padding: 0 5px;
    font-size: 9.5px;
  }

  .friend-row {
    gap: 8px;
    padding: 8px 9px;
  }
}

@media (max-width: 880px) {
  .friends-auth {
    grid-template-columns: 1fr;
    margin-top: 18px;
  }

  .friends-auth__intro {
    padding: 24px;
  }

  .friends-auth__points {
    display: none;
  }

  .friends-shell {
    grid-template-columns: 1fr;
  }

  .friends-side {
    display: none;
  }
}

.friends-gate {
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 10px;
  width: min(360px, calc(100% - 48px));
  margin: max(70px, 16vh) auto 0;
  padding: 30px 24px;
  border: 1px solid var(--border);
  border-radius: 18px;
  background: var(--surface);
  box-shadow: 0 16px 36px -30px var(--shadow);
}

.friends-gate__icon {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 48px;
  height: 48px;
  border-radius: 14px;
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.friends-gate strong {
  color: var(--text);
  font-size: 15px;
}

.friends-gate__button {
  height: 34px;
  padding: 0 18px;
  border-radius: 10px;
  background: var(--accent);
  color: #fff;
  font-size: 12.5px;
  font-weight: 650;
}

@media (max-width: 640px) {
  .friends-gate {
    width: calc(100% - 32px);
    margin: 48px auto 0;
  }
}

.row-action--compact {
  padding: 0 6px;
}

.pending-block--join {
  border-color: color-mix(in srgb, var(--accent) 26%, var(--border));
}

.playing-dialog {
  width: min(420px, 100%);
}

.playing-dialog__who {
  display: flex;
  align-items: center;
  gap: 10px;
  min-width: 0;
}

.playing-dialog__who img {
  width: 38px;
  height: 38px;
  flex: 0 0 auto;
  border-radius: 11px;
  object-fit: cover;
  background: var(--surface-2);
}

.playing-dialog__error {
  margin-top: 10px;
}

.playing-sessions {
  display: flex;
  flex-direction: column;
  gap: 7px;
  margin-top: 14px;
}

.playing-session {
  display: grid;
  grid-template-columns: auto minmax(0, 1fr) auto;
  align-items: center;
  gap: 10px;
  padding: 10px 11px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface);
  text-align: left;
  transition: border-color 0.16s ease, background 0.16s ease, transform 0.16s ease;
}

.playing-session:hover {
  border-color: var(--border-strong);
  transform: translateY(-1px);
}

.playing-session.is-selected {
  border-color: color-mix(in srgb, var(--accent) 52%, var(--border));
  background: var(--accent-soft);
}

.playing-session__edition {
  display: inline-flex;
  height: 22px;
  align-items: center;
  padding: 0 7px;
  border-radius: 6px;
  font-size: 9.5px;
  font-weight: 760;
  letter-spacing: 0.02em;
}

.playing-session__edition.is-java {
  background: color-mix(in srgb, #c98a3f 16%, transparent);
  color: #96601e;
}

.playing-session__edition.is-bedrock {
  background: color-mix(in srgb, #3f8f6a 16%, transparent);
  color: #2f7555;
}

.playing-session__copy {
  display: flex;
  min-width: 0;
  flex-direction: column;
  gap: 2px;
}

.playing-session__copy strong {
  overflow: hidden;
  color: var(--text);
  font-size: 12.5px;
  font-weight: 680;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.playing-session__copy small {
  overflow: hidden;
  color: var(--text-3);
  font-size: 10px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.playing-session__radio {
  display: inline-flex;
  width: 16px;
  height: 16px;
  align-items: center;
  justify-content: center;
  border: 1.5px solid var(--border-strong);
  border-radius: 50%;
  background: var(--surface);
}

.playing-session.is-selected .playing-session__radio {
  border-color: var(--accent);
}

.playing-session.is-selected .playing-session__radio i {
  width: 8px;
  height: 8px;
  border-radius: 50%;
  background: var(--accent);
}

.playing-waiting {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 6px;
  padding: 22px 10px 10px;
  text-align: center;
}

.playing-waiting__pulse {
  position: relative;
  width: 34px;
  height: 34px;
  margin-bottom: 4px;
  border-radius: 50%;
  background: var(--accent-soft);
}

.playing-waiting__pulse::before,
.playing-waiting__pulse::after {
  position: absolute;
  inset: 0;
  border-radius: 50%;
  background: color-mix(in srgb, var(--accent) 28%, transparent);
  content: '';
  animation: playing-pulse 1.8s ease-out infinite;
}

.playing-waiting__pulse::after {
  animation-delay: 0.9s;
}

.playing-waiting strong {
  color: var(--text);
  font-size: 14px;
  font-weight: 720;
}

.playing-waiting span {
  color: var(--text-2);
  font-size: 11.5px;
}

.playing-waiting .playing-waiting__pulse {
  flex: 0 0 auto;
}

.playing-waiting__hint {
  display: inline-flex;
  align-items: center;
  color: var(--text-3);
  font-size: 11px;
}

@keyframes playing-pulse {
  0% {
    opacity: 0.65;
    transform: scale(0.55);
  }

  100% {
    opacity: 0;
    transform: scale(1.7);
  }
}

.friends-shell--skeleton {
  align-items: start;
}

.friends-skeleton-card {
  display: flex;
  flex-direction: column;
  gap: 11px;
  padding: 14px;
  border: 1px solid var(--border);
  border-radius: 17px;
  background: var(--surface);
  box-shadow:
    0 20px 42px -34px var(--shadow),
    0 4px 12px -10px var(--shadow-soft);
}

.friends-skeleton__row {
  display: flex;
  align-items: center;
  gap: 10px;
}

.friends-skeleton__lines {
  display: grid;
  flex: 1;
  gap: 7px;
  min-width: 0;
}

.friends-skeleton__face {
  flex: 0 0 auto;
  width: 42px;
  height: 42px;
  border-radius: 12px;
}

.friends-skeleton__name {
  width: 46%;
  height: 12px;
}

.friends-skeleton__meta {
  width: 66%;
  height: 9px;
}

.friends-skeleton__bar {
  width: 100%;
  height: 32px;
  border-radius: 9px;
}

.friends-skeleton__label {
  width: 36%;
  height: 10px;
}

.friends-skeleton-main {
  min-height: 320px;
}

.friends-skeleton__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  padding: 18px 18px 14px;
  border-bottom: 1px solid var(--border);
}

.friends-skeleton__title {
  width: 32%;
  height: 17px;
}

.friends-skeleton__action {
  width: 74px;
  height: 30px;
  border-radius: 9px;
}

.friends-skeleton__list {
  display: flex;
  flex-direction: column;
  gap: 9px;
  padding: 14px 18px;
}

.friends-skeleton-row {
  display: flex;
  align-items: center;
  gap: 11px;
  padding: 11px 12px;
  border: 1px solid var(--border);
  border-radius: 12px;
}

.friends-skeleton__avatar {
  flex: 0 0 auto;
  width: 38px;
  height: 38px;
  border-radius: 11px;
}

.friends-skeleton__pill {
  flex: 0 0 auto;
  width: 54px;
  height: 27px;
  border-radius: 8px;
}


/* Visual pass: calmer spacing, flat surfaces, fewer pills and shadows. */
.friends-page {
  padding: 6px clamp(20px, 2.6vw, 34px) 0;
}

.friends-shell {
  grid-template-columns: 248px minmax(0, 1fr);
  gap: 18px;
}

.account-card,
.add-card,
.game-card,
.friends-main {
  border-radius: 20px;
  box-shadow:
    0 1px 2px rgba(15, 23, 42, 0.04),
    0 18px 40px -36px rgba(15, 23, 42, 0.25);
}

.account-card {
  padding: 18px 16px 14px;
}

.account-card__top {
  padding-right: 0;
  gap: 12px;
}

.account-card__face {
  width: 48px;
  height: 48px;
  border-radius: 14px;
}

.account-card__name strong {
  font-size: 15px;
}

.account-card__mode {
  display: none;
}

.account-card__id {
  margin-top: 12px;
  padding: 8px 10px;
  border-radius: 10px;
  background: var(--surface-2);
}

.add-card {
  padding: 16px;
}

.add-card h2,
.game-card__head strong {
  font-size: 12.5px;
  font-weight: 680;
}

.add-form input {
  height: 36px;
  border-radius: 10px;
}

.friends-main {
  display: flex;
  min-width: 0;
  flex-direction: column;
  overflow: hidden;
}

.friends-head {
  padding: 20px 22px 16px;
  border-bottom: 1px solid var(--border);
}

.friends-head__title h1 {
  font-size: 24px;
  font-weight: 720;
  letter-spacing: -0.03em;
}

.friends-head__title span {
  color: var(--text-3);
  font-size: 12px;
}

.friends-filters {
  gap: 10px;
}

.filter-pills {
  padding: 3px;
  border-radius: 10px;
  background: var(--surface-2);
}

.filter-pill {
  height: 28px;
  padding: 0 14px;
  border-radius: 8px;
  font-size: 12px;
  font-weight: 600;
}

.filter-pill.is-active {
  background: var(--surface);
  box-shadow: 0 2px 8px -5px rgba(15, 23, 42, 0.28);
}

.friends-search {
  width: 188px;
  height: 34px;
  border-radius: 10px;
}

.friends-scroll {
  padding: 16px 22px 22px;
}

.friend-list {
  gap: 8px;
}

.friend-row {
  padding: 14px 16px;
  border: 1px solid transparent;
  border-radius: 14px;
  background: var(--surface-2);
  box-shadow: none;
  transition: background 140ms ease, border-color 140ms ease;
}

.friend-row:hover {
  border-color: var(--border);
  background: var(--surface);
}

.friend-row__face {
  width: 44px;
  height: 44px;
  border-radius: 12px;
}

.friend-row__name-line strong {
  font-size: 13.5px;
  font-weight: 680;
}

.friend-row__meta {
  gap: 8px;
  font-size: 11px;
}

.favorite-tag {
  padding: 0;
  border-radius: 0;
  background: transparent;
  color: #b7791f;
  font-size: 10.5px;
  font-weight: 650;
}

.row-action {
  height: 28px;
  padding: 0 10px;
  border-radius: 8px;
  background: transparent;
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 600;
}

.row-action:hover:not(:disabled) {
  background: var(--surface-2);
  color: var(--text);
}

.row-action--invite {
  background: var(--accent);
  color: var(--accent-contrast);
}

.row-action--invite:hover:not(:disabled) {
  background: var(--accent-strong);
  color: var(--accent-contrast);
}

.row-action--quiet {
  color: var(--text-3);
}

.row-action--danger {
  background: var(--danger);
  color: #fff;
}

.pending-block,
.friends-list-block,
.outgoing-block {
  padding: 14px 16px;
  border: 1px solid var(--border);
  border-radius: 14px;
  background: var(--surface);
}

.pending-block + .pending-block,
.pending-block + .friends-list-block,
.friends-list-block + .outgoing-block {
  margin-top: 12px;
}

.block-head h2 {
  font-size: 12.5px;
  font-weight: 680;
}

.request-row,
.invite-row {
  padding: 10px 0;
}

.friends-empty {
  padding: 38px 12px;
}

.friends-empty strong {
  font-size: 13px;
  font-weight: 620;
}

@media (max-width: 860px) {
  .friends-shell {
    grid-template-columns: 220px minmax(0, 1fr);
    gap: 12px;
  }
  .friends-head {
    padding: 16px;
  }
  .friends-scroll {
    padding: 12px 16px 18px;
  }
}

.join-dialog__hint {
  margin: 0 0 12px;
  font-size: 12.5px;
  line-height: 1.6;
  color: var(--text-secondary, rgba(128, 128, 128, 0.95));
}

.bedrock-address-field {
  display: flex;
  flex-direction: column;
  gap: 6px;
  margin-bottom: 10px;
  font-size: 12px;
  color: var(--text-secondary, rgba(128, 128, 128, 0.95));
}

.bedrock-address-field input {
  height: 38px;
  padding: 0 12px;
  border-radius: 10px;
  border: 1px solid var(--border-subtle, rgba(128, 128, 128, 0.35));
  background: var(--surface-input, rgba(128, 128, 128, 0.08));
  color: var(--text-primary, inherit);
  font-size: 13px;
  outline: none;
}

.bedrock-address-field input:focus {
  border-color: var(--accent-primary, #4f8cff);
}
</style>
