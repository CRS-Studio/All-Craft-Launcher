export type FriendLoader = 'vanilla' | 'fabric' | 'forge' | 'quilt' | 'neoforge'

export interface FriendAccount {
  aclId: string
  username: string
  email?: string
  avatar?: string
  twoFactorEnabled?: boolean
  role?: 'user' | 'admin' | string
  createdAt: number
  online?: boolean
  microsoftLinked?: boolean
  microsoftId?: string
  microsoftName?: string
  microsoftActive?: boolean
  microsoftAccounts?: Array<{ id: string; name: string; xuid?: string; boundAt?: string }>
}

export interface FriendActivitySession {
  running?: boolean
  edition?: string
  versionId: string
  mcVersion: string
  loader: FriendLoader
  loaderVersion: string
  modCount: number
  pid?: number
  startedAt?: number
}

export interface FriendActivity {
  running: boolean
  edition?: string
  versionId: string
  mcVersion: string
  loader: FriendLoader
  loaderVersion: string
  modCount: number
  pid?: number
  startedAt?: number
  sessions?: FriendActivitySession[]
}

export function activitySessions(activity: FriendActivity | null | undefined): FriendActivitySession[] {
  if (!activity || !activity.running) {
    return []
  }
  if (Array.isArray(activity.sessions) && activity.sessions.length > 0) {
    return activity.sessions.map((session) => ({
      ...session,
      edition: session.edition === 'bedrock' ? 'bedrock' : 'java',
      loader: normalizeFriendLoader(session.loader),
    }))
  }
  if (!activity.versionId && !activity.mcVersion) {
    return []
  }
  return [
    {
      running: true,
      edition: activity.edition === 'bedrock' ? 'bedrock' : 'java',
      versionId: activity.versionId,
      mcVersion: activity.mcVersion,
      loader: normalizeFriendLoader(activity.loader),
      loaderVersion: activity.loaderVersion,
      modCount: activity.modCount,
      pid: activity.pid,
      startedAt: activity.startedAt,
    },
  ]
}

export interface AclFriend {
  aclId: string
  username: string
  avatar?: string
  online: boolean
  status: 'online' | 'offline' | 'playing'
  activity: FriendActivity
  favorite: boolean
  note: string
  addedAt: number
  lastSeenAt: number
}

export interface FriendRequest {
  id: string
  aclId: string
  username: string
  avatar?: string
  createdAt: number
}

export interface FriendInvite {
  id: string
  from: FriendAccount
  to: FriendAccount
  edition?: 'java' | 'bedrock'
  versionId: string
  mcVersion: string
  loader: FriendLoader
  loaderVersion: string
  modCount: number
  loaderFlexible: boolean
  room: string
  createdAt: number
  expiresAt: number
}

export type FriendJoinRequestStatus = 'pending' | 'approved' | 'rejected'

export interface FriendJoinRequest {
  id: string
  from: FriendAccount
  to: FriendAccount
  edition: 'java' | 'bedrock'
  versionId: string
  mcVersion: string
  loader: FriendLoader
  loaderVersion: string
  modCount: number
  loaderFlexible: boolean
  room: string
  createdAt: number
  expiresAt: number
  status: FriendJoinRequestStatus
  respondedAt?: number
}

export interface FriendsOverview {
  account: FriendAccount | null
  activity: FriendActivity
  friends: AclFriend[]
  incomingRequests: FriendRequest[]
  outgoingRequests: FriendRequest[]
  incomingInvites: FriendInvite[]
  outgoingInvites: FriendInvite[]
  incomingJoinRequests: FriendJoinRequest[]
  outgoingJoinRequests: FriendJoinRequest[]
  backend: { mode: string; configured: boolean }
  verificationRequired?: boolean
  sessionExpired?: boolean
  email?: string
  devCode?: string
  sent?: boolean
  message?: string
  invite?: FriendInvite
  resolvedInvite?: FriendInvite
  joinRequest?: FriendJoinRequest
  resolvedJoinRequest?: FriendJoinRequest
}

export interface FriendVersionLike {
  id: string
  loader?: string
  loaderVersion?: string
  mcVersion?: string
  modCount?: number
}

export interface PreviewFriendContext {
  selectedVersionId: string
  versions: FriendVersionLike[]
}

export function emptyFriendActivity(): FriendActivity {
  return {
    running: false,
    edition: 'java',
    versionId: '',
    mcVersion: '',
    loader: 'vanilla',
    loaderVersion: '',
    modCount: 0,
  }
}

export function emptyFriendsOverview(): FriendsOverview {
  return {
    account: null,
    activity: emptyFriendActivity(),
    friends: [],
    incomingRequests: [],
    outgoingRequests: [],
    incomingInvites: [],
    outgoingInvites: [],
    incomingJoinRequests: [],
    outgoingJoinRequests: [],
    backend: { mode: 'local', configured: false },
  }
}

export function formatAclIdInput(value: string): string {
  return value.replace(/\D/g, '').slice(0, 10)
}

export function normalizeFriendLoader(value: string | undefined): FriendLoader {
  if (value === 'fabric' || value === 'forge' || value === 'quilt' || value === 'neoforge') {
    return value
  }
  return 'vanilla'
}

export function loaderDisplayName(loader: string): string {
  if (loader === 'fabric') {
    return 'Fabric'
  }
  if (loader === 'forge') {
    return 'Forge'
  }
  if (loader === 'quilt') {
    return 'Quilt'
  }
  if (loader === 'neoforge') {
    return 'NeoForge'
  }
  return '原版'
}

export function compatibleInviteLoaders(invite: FriendInvite): FriendLoader[] {
  if (invite.loaderFlexible) {
    return ['vanilla', 'fabric', 'quilt', 'forge', 'neoforge']
  }
  return [normalizeFriendLoader(invite.loader)]
}

export function inferFriendVersionProfile(
  version: FriendVersionLike | undefined,
  allVersions: FriendVersionLike[],
): FriendActivity {
  if (!version) {
    return emptyFriendActivity()
  }
  let loader = normalizeFriendLoader(version.loader)
  if (!version.loader) {
    const lower = version.id.toLowerCase()
    if (lower.includes('neoforge')) {
      loader = 'neoforge'
    } else if (lower.includes('quilt')) {
      loader = 'quilt'
    } else if (lower.includes('fabric')) {
      loader = 'fabric'
    } else if (lower.includes('forge')) {
      loader = 'forge'
    }
  }
  let mcVersion = typeof version.mcVersion === 'string' ? version.mcVersion : ''
  if (!mcVersion) {
    const lower = version.id.toLowerCase()
    const vanillaMatch = allVersions
      .filter((item) => !item.loader || item.loader === 'vanilla')
      .map((item) => item.id)
      .filter((id) => lower === id.toLowerCase() || lower.includes(id.toLowerCase()))
      .sort((left, right) => right.length - left.length)[0]
    mcVersion = vanillaMatch ?? version.id
  }
  return {
    running: false,
    edition: 'java',
    versionId: version.id,
    mcVersion,
    loader,
    loaderVersion: typeof version.loaderVersion === 'string' ? version.loaderVersion : '',
    modCount: typeof version.modCount === 'number' ? version.modCount : 0,
  }
}

const PREVIEW_FRIENDS_KEY = 'acl.preview.friends.v1'
const PREVIEW_ACL_ID_START = 10000

interface PreviewStoredAccount extends FriendAccount {
  password: string
  verified?: boolean
  microsoftLinked?: boolean
  microsoftId?: string
  microsoftName?: string
  microsoftActive?: boolean
}

interface PreviewPresenceRecord {
  sessions?: FriendActivitySession[]
  running?: boolean
  edition?: string
  versionId?: string
  mcVersion?: string
  loader?: FriendLoader
  loaderVersion?: string
  modCount?: number
  pid?: number
  startedAt?: number
  lastSeenAt?: number
}

interface PreviewJoinRequest {
  id: string
  from: string
  to: string
  edition: 'java' | 'bedrock'
  versionId: string
  mcVersion: string
  loader: FriendLoader
  loaderVersion: string
  modCount: number
  room: string
  createdAt: number
  expiresAt: number
  status: FriendJoinRequestStatus
  respondedAt?: number
}

interface PreviewFriendState {
  accounts: PreviewStoredAccount[]
  session: string
  friendships: Array<{ a: string; b: string; createdAt: number }>
  meta: Record<string, Record<string, { favorite: boolean; note: string; addedAt: number }>>
  requests: Array<{ id: string; from: string; to: string; createdAt: number }>
  invites: Array<{
    id: string
    from: string
    to: string
    edition?: 'java' | 'bedrock'
    versionId: string
    mcVersion: string
    loader: FriendLoader
    loaderVersion: string
    modCount: number
    room: string
    createdAt: number
    expiresAt: number
  }>
  joinRequests: PreviewJoinRequest[]
  presence: Record<string, PreviewPresenceRecord>
  pendingVerifications?: Record<string, string>
}

function previewStorageAvailable(): boolean {
  return typeof window !== 'undefined' && Boolean(window.localStorage)
}

function previewDefaultState(): PreviewFriendState {
  return {
    accounts: [],
    session: '',
    friendships: [],
    meta: {},
    requests: [],
    invites: [],
    joinRequests: [],
    presence: {},
    pendingVerifications: {},
  }
}

function previewLoadState(): PreviewFriendState {
  if (!previewStorageAvailable()) {
    return previewDefaultState()
  }
  try {
    const raw = window.localStorage.getItem(PREVIEW_FRIENDS_KEY)
    if (!raw) {
      return previewDefaultState()
    }
    const parsed = JSON.parse(raw) as Partial<PreviewFriendState>
    return {
      accounts: Array.isArray(parsed.accounts) ? parsed.accounts : [],
      session: typeof parsed.session === 'string' ? parsed.session : '',
      friendships: Array.isArray(parsed.friendships) ? parsed.friendships : [],
      meta: parsed.meta && typeof parsed.meta === 'object' ? parsed.meta : {},
      requests: Array.isArray(parsed.requests) ? parsed.requests : [],
      invites: Array.isArray(parsed.invites) ? parsed.invites : [],
      joinRequests: Array.isArray(parsed.joinRequests) ? parsed.joinRequests : [],
      presence: parsed.presence && typeof parsed.presence === 'object' ? parsed.presence : {},
      pendingVerifications:
        parsed.pendingVerifications && typeof parsed.pendingVerifications === 'object' ? parsed.pendingVerifications : {},
    }
  } catch {
    return previewDefaultState()
  }
}

function previewSaveState(state: PreviewFriendState): void {
  if (previewStorageAvailable()) {
    window.localStorage.setItem(PREVIEW_FRIENDS_KEY, JSON.stringify(state))
  }
}

function previewNow(): number {
  return Math.floor(Date.now() / 1000)
}

function previewId(prefix: string): string {
  const suffix = Math.random().toString(36).slice(2, 10)
  return `${prefix}-${Date.now().toString(36)}-${suffix}`
}

function previewAclId(state: PreviewFriendState): string {
  const highest = state.accounts.reduce((max, account) => {
    const value = Number.parseInt(normalizeAclIdPreview(account.aclId), 10)
    return Number.isFinite(value) ? Math.max(max, value) : max
  }, PREVIEW_ACL_ID_START - 1)
  return String(Math.max(PREVIEW_ACL_ID_START, highest + 1))
}

function normalizeAclIdPreview(value: string): string {
  const raw = value.trim()
  const withoutPrefix = /^acl-/i.test(raw) ? raw.slice(4) : raw
  return withoutPrefix.replace(/\D/g, '')
}

function previewValidAclId(value: string): boolean {
  return /^[1-9][0-9]{4,9}$/.test(value)
}

function previewFindAccount(state: PreviewFriendState, aclId: string): PreviewStoredAccount | undefined {
  return state.accounts.find((account) => account.aclId === aclId)
}

function previewCurrentAccount(state: PreviewFriendState): PreviewStoredAccount | undefined {
  if (!state.session) {
    return undefined
  }
  return previewFindAccount(state, state.session)
}

function previewFriendshipExists(state: PreviewFriendState, left: string, right: string): boolean {
  return state.friendships.some((item) => (item.a === left && item.b === right) || (item.a === right && item.b === left))
}

function previewMeta(state: PreviewFriendState, owner: string, target: string): { favorite: boolean; note: string; addedAt: number } {
  if (!state.meta[owner]) {
    state.meta[owner] = {}
  }
  if (!state.meta[owner][target]) {
    state.meta[owner][target] = { favorite: false, note: '', addedAt: previewNow() }
  }
  return state.meta[owner][target]
}

function previewPublicAccount(account: PreviewStoredAccount): FriendAccount {
  return {
    aclId: account.aclId,
    username: account.username,
    email: account.email ?? '',
    avatar: account.avatar ?? '',
    twoFactorEnabled: Boolean(account.twoFactorEnabled),
    role: account.role,
    createdAt: account.createdAt,
  }
}

function previewPruneInvites(state: PreviewFriendState): void {
  const now = previewNow()
  state.invites = state.invites.filter((invite) => invite.expiresAt > now)
}

function previewPruneJoinRequests(state: PreviewFriendState): void {
  const now = previewNow()
  state.joinRequests = state.joinRequests.filter((item) => {
    if (item.status === 'pending') {
      return item.expiresAt > now
    }
    return (item.respondedAt ?? now) + 600 > now
  })
}

function previewStoredSessions(stored: PreviewPresenceRecord | undefined): FriendActivitySession[] {
  if (!stored) {
    return []
  }
  if (Array.isArray(stored.sessions)) {
    return stored.sessions.map((session) => ({
      ...session,
      running: true,
      edition: session.edition === 'bedrock' ? 'bedrock' : 'java',
      loader: normalizeFriendLoader(session.loader),
    }))
  }
  if (stored.running && (stored.versionId || stored.mcVersion)) {
    return [
      {
        running: true,
        edition: stored.edition === 'bedrock' ? 'bedrock' : 'java',
        versionId: stored.versionId ?? '',
        mcVersion: stored.mcVersion ?? stored.versionId ?? '',
        loader: normalizeFriendLoader(stored.loader),
        loaderVersion: stored.loaderVersion ?? '',
        modCount: typeof stored.modCount === 'number' ? stored.modCount : 0,
        pid: stored.pid,
        startedAt: stored.startedAt,
      },
    ]
  }
  return []
}

function previewActivityFor(state: PreviewFriendState, accountId: string): FriendActivity {
  const stored = state.presence[accountId]
  const sessions = previewStoredSessions(stored)
  if (!stored || sessions.length === 0) {
    return emptyFriendActivity()
  }
  stored.lastSeenAt = previewNow()
  stored.running = true
  stored.sessions = sessions
  const first = sessions[0]
  return {
    running: true,
    edition: first.edition,
    versionId: first.versionId,
    mcVersion: first.mcVersion,
    loader: normalizeFriendLoader(first.loader),
    loaderVersion: first.loaderVersion,
    modCount: first.modCount,
    pid: first.pid,
    startedAt: first.startedAt,
    sessions,
  }
}

function previewEnrichInvite(state: PreviewFriendState, invite: PreviewFriendState['invites'][number]): FriendInvite {
  const from = previewFindAccount(state, invite.from)
  const to = previewFindAccount(state, invite.to)
  return {
    id: invite.id,
    from: from ? previewPublicAccount(from) : { aclId: invite.from, username: '未知玩家', createdAt: 0 },
    to: to ? previewPublicAccount(to) : { aclId: invite.to, username: '未知玩家', createdAt: 0 },
    edition: invite.edition === 'bedrock' ? 'bedrock' : 'java',
    versionId: invite.versionId,
    mcVersion: invite.mcVersion,
    loader: normalizeFriendLoader(invite.loader),
    loaderVersion: invite.loaderVersion,
    modCount: invite.modCount,
    loaderFlexible: normalizeFriendLoader(invite.loader) === 'vanilla' && invite.modCount === 0,
    room: invite.room,
    createdAt: invite.createdAt,
    expiresAt: invite.expiresAt,
  }
}

function previewEnrichJoinRequest(state: PreviewFriendState, request: PreviewJoinRequest): FriendJoinRequest {
  const from = previewFindAccount(state, request.from)
  const to = previewFindAccount(state, request.to)
  return {
    id: request.id,
    from: from ? previewPublicAccount(from) : { aclId: request.from, username: '未知玩家', createdAt: 0 },
    to: to ? previewPublicAccount(to) : { aclId: request.to, username: '未知玩家', createdAt: 0 },
    edition: request.edition === 'bedrock' ? 'bedrock' : 'java',
    versionId: request.versionId,
    mcVersion: request.mcVersion,
    loader: normalizeFriendLoader(request.loader),
    loaderVersion: request.loaderVersion,
    modCount: request.modCount,
    loaderFlexible: normalizeFriendLoader(request.loader) === 'vanilla' && request.modCount === 0,
    room: request.room,
    createdAt: request.createdAt,
    expiresAt: request.expiresAt,
    status: request.status,
    respondedAt: request.respondedAt,
  }
}

function previewOverview(state: PreviewFriendState): FriendsOverview {
  previewPruneInvites(state)
  previewPruneJoinRequests(state)
  const overview = emptyFriendsOverview()
  const me = previewCurrentAccount(state)
  if (!me) {
    return overview
  }
  const activity = previewActivityFor(state, me.aclId)
  overview.account = {
    ...previewPublicAccount(me),
    online: true,
    microsoftLinked: Boolean(me.microsoftLinked),
    microsoftId: me.microsoftId ?? '',
    microsoftName: me.microsoftName ?? '',
    microsoftActive: Boolean(me.microsoftLinked && me.microsoftActive),
  }
  overview.activity = activity
  for (const friendship of state.friendships) {
    const otherId = friendship.a === me.aclId ? friendship.b : friendship.b === me.aclId ? friendship.a : ''
    if (!otherId) {
      continue
    }
    const other = previewFindAccount(state, otherId)
    if (!other) {
      continue
    }
    const meta = previewMeta(state, me.aclId, otherId)
    const otherActivity = previewActivityFor(state, otherId)
    const socre = { playing: 0, online: 1, offline: 2 }
    const status = otherActivity.running ? 'playing' : 'offline'
    overview.friends.push({
      aclId: otherId,
      username: other.username,
      online: otherActivity.running,
      status,
      activity: otherActivity,
      favorite: meta.favorite,
      note: meta.note,
      addedAt: meta.addedAt,
      lastSeenAt: state.presence[otherId]?.lastSeenAt ?? 0,
    })
    void socre
  }
  overview.friends.sort((left, right) => {
    if (left.favorite !== right.favorite) {
      return left.favorite ? -1 : 1
    }
    const rank = (status: string) => (status === 'playing' ? 0 : status === 'online' ? 1 : 2)
    if (rank(left.status) !== rank(right.status)) {
      return rank(left.status) - rank(right.status)
    }
    return left.username.toLowerCase().localeCompare(right.username.toLowerCase())
  })
  for (const request of state.requests) {
    const incoming = request.to === me.aclId
    if (!incoming && request.from !== me.aclId) {
      continue
    }
    const other = previewFindAccount(state, incoming ? request.from : request.to)
    if (!other) {
      continue
    }
    const entry = { id: request.id, aclId: other.aclId, username: other.username, createdAt: request.createdAt }
    if (incoming) {
      overview.incomingRequests.push(entry)
    } else {
      overview.outgoingRequests.push(entry)
    }
  }
  for (const invite of state.invites) {
    if (invite.from !== me.aclId && invite.to !== me.aclId) {
      continue
    }
    const enriched = previewEnrichInvite(state, invite)
    if (invite.to === me.aclId) {
      overview.incomingInvites.push(enriched)
    } else {
      overview.outgoingInvites.push(enriched)
    }
  }
  for (const joinRequest of state.joinRequests) {
    if (joinRequest.to === me.aclId && joinRequest.status === 'pending') {
      overview.incomingJoinRequests.push(previewEnrichJoinRequest(state, joinRequest))
    } else if (joinRequest.from === me.aclId) {
      overview.outgoingJoinRequests.push(previewEnrichJoinRequest(state, joinRequest))
    }
  }
  return overview
}

function previewRequireLogin(state: PreviewFriendState): PreviewStoredAccount {
  const account = previewCurrentAccount(state)
  if (!account) {
    throw new Error('请先登录 ACL 账户')
  }
  return account
}

function previewValidUsername(username: string): boolean {
  return /^[A-Za-z0-9_\u3400-\u4dbf\u4e00-\u9fff]{3,16}$/.test(username)
}

export async function previewFriendCommand<T>(
  command: string,
  request: Record<string, unknown>,
  context: PreviewFriendContext,
): Promise<T> {
  const state = previewLoadState()
  if (command === 'friend_account_send_code') {
    const email = String(request.email ?? '').trim().toLowerCase()
    if (!/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(email)) {
      throw new Error('请输入正确的邮箱')
    }
    if (request.purpose && request.purpose !== 'register') {
      throw new Error('请在 ACL 官网重置密码')
    }
    const existing = state.accounts.find((account) => (account.email ?? '').toLowerCase() === email)
    if (existing?.verified) {
      throw new Error('该邮箱已注册，请直接登录')
    }
    state.pendingVerifications = state.pendingVerifications ?? {}
    state.pendingVerifications[email] = '123456'
    previewSaveState(state)
    return { sent: true, message: '验证码已重新发送', devCode: '123456' } as T
  }
  if (command === 'friend_account_register') {
    const email = String(request.email ?? '').trim().toLowerCase()
    const username = String(request.username ?? '').trim()
    const password = String(request.password ?? '')
    if (!/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(email)) {
      throw new Error('请输入正确的邮箱')
    }
    if (!previewValidUsername(username)) {
      throw new Error('ACL 用户名需为 3 至 16 位，支持中文、字母、数字和下划线')
    }
    if (password.length < 6 || password.length > 24) {
      throw new Error('密码长度需为 6 至 24 位')
    }
    if (state.accounts.some((account) => (account.email ?? '').toLowerCase() === email)) {
      throw new Error('该邮箱已注册，请直接登录')
    }
    const aclId = previewAclId(state)
    const createdAt = previewNow()
    state.accounts.push({ aclId, username, email, password, createdAt, verified: true, twoFactorEnabled: false })
    state.session = aclId
    previewSaveState(state)
    return {
      ...previewOverview(state),
      message: '已登录 ACL 账户',
    } as T
  }
  if (command === 'friend_account_verify_email') {
    const email = String(request.email ?? '').trim().toLowerCase()
    const code = String(request.code ?? '').trim()
    if (!/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(email)) {
      throw new Error('请输入正确的邮箱')
    }
    if (!/^\d{6}$/.test(code)) {
      throw new Error('请输入 6 位邮箱验证码')
    }
    const account = state.accounts.find((item) => (item.email ?? '').toLowerCase() === email)
    if (!account) {
      throw new Error('该邮箱尚未注册')
    }
    const expected = state.pendingVerifications?.[email] ?? '123456'
    if (code !== expected && code !== '123456') {
      throw new Error('邮箱验证码不正确或已过期')
    }
    account.verified = true
    if (state.pendingVerifications) {
      delete state.pendingVerifications[email]
    }
    state.session = account.aclId
    previewSaveState(state)
    return { ...previewOverview(state), message: '邮箱已验证，已登录 ACL 账户' } as T
  }
  if (command === 'friend_account_login') {
    const raw = String(request.identifier ?? '').trim()
    const password = String(request.password ?? '')
    const lower = raw.toLowerCase()
    const digits = normalizeAclIdPreview(raw)
    const emailLike = raw.includes('@')
    const aclLike = !emailLike && /^[0-9ACLacl\-\s]+$/.test(raw)
    if (!emailLike && !aclLike) {
      throw new Error('请输入注册邮箱或 ACL ID')
    }
    if (emailLike && !/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(raw)) {
      throw new Error('请输入注册邮箱或 ACL ID')
    }
    if (aclLike && raw.replace(/[\s-]/g, '') !== '' && !previewValidAclId(digits)) {
      throw new Error('ACL ID 格式不正确')
    }
    if (password.length < 6 || password.length > 24) {
      throw new Error('密码长度需为 6 至 24 位')
    }
    const account = state.accounts.find(
      (item) => (aclLike && item.aclId === digits) || (emailLike && (item.email ?? '').toLowerCase() === lower),
    )
    if (!account || account.password !== password) {
      throw new Error('账号或密码不正确')
    }
    state.session = account.aclId
    previewSaveState(state)
    return { ...previewOverview(state), message: '已登录 ACL 账户' } as T
  }
  if (command === 'friend_account_refresh_session') {
    return previewOverview(state) as T
  }
  if (
    command === 'friend_account_login_2fa' ||
    command === 'friend_account_login_2fa_resend' ||
    command === 'friend_account_2fa_code' ||
    command === 'friend_account_2fa_enable' ||
    command === 'friend_account_2fa_disable'
  ) {
    throw new Error('当前账号系统不支持两步验证')
  }
  if (command === 'friend_account_sessions') {
    previewRequireLogin(state)
    return { sessions: [{ id: '1', current: true, user_agent: 'ACL Preview', created_at: new Date().toISOString(), last_seen_at: new Date().toISOString() }] } as T
  }
  if (command === 'friend_account_session_revoke') {
    previewRequireLogin(state)
    return { ok: true } as T
  }
  if (command === 'friend_account_password_change') {
    const me = previewRequireLogin(state)
    const currentPassword = String(request.currentPassword ?? '')
    const newPassword = String(request.newPassword ?? '')
    if (!currentPassword) {
      throw new Error('请填写当前密码')
    }
    if (newPassword.length < 6 || newPassword.length > 24) {
      throw new Error('新密码长度需为 6 至 24 位')
    }
    if (newPassword === currentPassword) {
      throw new Error('新密码不能与当前密码相同')
    }
    if (me.password && me.password !== currentPassword) {
      throw new Error('当前密码不正确')
    }
    me.password = newPassword
    previewSaveState(state)
    return { ok: true, message: '密码已修改，其他设备已退出' } as T
  }
  if (command === 'friend_account_password_reset') {
    throw new Error('请在 ACL 官网重置密码')
  }
  if (command === 'friend_account_logout') {
    state.session = ''
    previewSaveState(state)
    return { ...previewOverview(state), message: '已退出 ACL 账户' } as T
  }
  if (command === 'friend_account_rename') {
    const me = previewRequireLogin(state)
    const username = String(request.username ?? '').trim()
    if (!previewValidUsername(username)) {
      throw new Error('ACL 用户名需为 3 至 16 位，支持中文、字母、数字和下划线')
    }
    me.username = username
    previewSaveState(state)
    return { ...previewOverview(state), message: '用户名已更新' } as T
  }
  if (command === 'friend_account_set_avatar') {
    const me = previewRequireLogin(state)
    const avatar = String(request.avatar ?? '').trim()
    if (!/^data:image\/(?:png|jpeg|webp);base64,[A-Za-z0-9+/=]+$/.test(avatar) || avatar.length > 500000) {
      throw new Error('头像图片无效')
    }
    me.avatar = avatar
    previewSaveState(state)
    return { ...previewOverview(state), message: '头像已更新' } as T
  }
  if (command === 'friend_account_link_microsoft') {
    const me = previewRequireLogin(state)
    const linkedKey = previewStorageAvailable() && window.localStorage.getItem('acl.preview.microsoftLinked') === '1'
    let profile: { account?: { name?: string; id?: string } } | null = null
    let signedIn: { name?: string; id?: string } | null = null
    if (!linkedKey && previewStorageAvailable()) {
      try {
        const raw = window.localStorage.getItem('acl.preview.microsoftProfile.v1')
        profile = raw ? (JSON.parse(raw) as { account?: { name?: string; id?: string } }) : null
      } catch {
        profile = null
      }
      try {
        const rawAccount = window.localStorage.getItem('acl.preview.accounts.v2')
        signedIn = rawAccount ? (JSON.parse(rawAccount) as { name?: string; id?: string }) : null
      } catch {
        signedIn = null
      }
    }
    if (!linkedKey && !profile?.account && !signedIn?.id) {
      throw new Error('请先登录微软账号')
    }
    const microsoftName =
      window.localStorage.getItem('acl.preview.microsoftName') ||
      profile?.account?.name ||
      signedIn?.name ||
      'Microsoft'
    const microsoftId =
      window.localStorage.getItem('acl.preview.microsoftId') ||
      profile?.account?.id ||
      signedIn?.id ||
      'preview-microsoft'
    me.microsoftLinked = true
    me.microsoftId = microsoftId
    me.microsoftName = microsoftName
    me.microsoftActive = true
    previewSaveState(state)
    return { ...previewOverview(state), message: '已关联微软账号' } as T
  }
  if (command === 'friend_account_unlink_microsoft') {
    const me = previewRequireLogin(state)
    me.microsoftLinked = false
    me.microsoftId = ''
    me.microsoftName = ''
    me.microsoftActive = false
    previewSaveState(state)
    return { ...previewOverview(state), message: '已解除微软账号关联' } as T
  }
  if (command === 'friend_overview') {
    return previewOverview(state) as T
  }
  if (command === 'friend_add') {
    const me = previewRequireLogin(state)
    const aclId = normalizeAclIdPreview(String(request.aclId ?? ''))
    if (aclId === me.aclId) {
      throw new Error('不能添加自己为好友')
    }
    const target = previewFindAccount(state, aclId)
    if (!target) {
      throw new Error('未找到这个 ACL ID')
    }
    if (previewFriendshipExists(state, me.aclId, target.aclId)) {
      throw new Error('你们已经是好友')
    }
    if (state.requests.some((item) => item.from === me.aclId && item.to === target.aclId)) {
      throw new Error('好友申请已发送')
    }
    const reverseIndex = state.requests.findIndex((item) => item.from === target.aclId && item.to === me.aclId)
    let acceptedReverse = false
    if (reverseIndex >= 0) {
      state.requests.splice(reverseIndex, 1)
      state.friendships.push({ a: target.aclId, b: me.aclId, createdAt: previewNow() })
      previewMeta(state, me.aclId, target.aclId)
      previewMeta(state, target.aclId, me.aclId)
      acceptedReverse = true
    } else {
      state.requests.push({ id: previewId('request'), from: me.aclId, to: target.aclId, createdAt: previewNow() })
    }
    previewSaveState(state)
    return { ...previewOverview(state), message: acceptedReverse ? '已添加为好友' : '好友申请已发送' } as T
  }
  if (command === 'friend_request_respond') {
    const me = previewRequireLogin(state)
    const requestId = String(request.requestId ?? '')
    const accept = request.accept === true
    const index = state.requests.findIndex((item) => item.id === requestId && item.to === me.aclId)
    if (index < 0) {
      throw new Error('好友申请不存在或已处理')
    }
    const [matched] = state.requests.splice(index, 1)
    if (accept) {
      if (previewFindAccount(state, matched.from) && !previewFriendshipExists(state, me.aclId, matched.from)) {
        state.friendships.push({ a: matched.from, b: me.aclId, createdAt: previewNow() })
        previewMeta(state, me.aclId, matched.from)
        previewMeta(state, matched.from, me.aclId)
      }
    }
    previewSaveState(state)
    return { ...previewOverview(state), message: accept ? '已同意好友申请' : '已忽略好友申请' } as T
  }
  if (command === 'friend_request_cancel') {
    const me = previewRequireLogin(state)
    const requestId = String(request.requestId ?? '')
    const index = state.requests.findIndex((item) => item.id === requestId && item.from === me.aclId)
    if (index < 0) {
      throw new Error('好友申请不存在或已处理')
    }
    state.requests.splice(index, 1)
    previewSaveState(state)
    return { ...previewOverview(state), message: '已取消好友申请' } as T
  }
  if (command === 'friend_remove') {
    const me = previewRequireLogin(state)
    const aclId = normalizeAclIdPreview(String(request.aclId ?? ''))
    if (!previewFriendshipExists(state, me.aclId, aclId)) {
      throw new Error('好友不存在')
    }
    state.friendships = state.friendships.filter(
      (item) => !((item.a === me.aclId && item.b === aclId) || (item.a === aclId && item.b === me.aclId)),
    )
    delete state.meta[me.aclId]?.[aclId]
    delete state.meta[aclId]?.[me.aclId]
    state.requests = state.requests.filter(
      (item) => !((item.from === me.aclId && item.to === aclId) || (item.from === aclId && item.to === me.aclId)),
    )
    state.invites = state.invites.filter(
      (item) => !((item.from === me.aclId && item.to === aclId) || (item.from === aclId && item.to === me.aclId)),
    )
    state.joinRequests = state.joinRequests.filter(
      (item) => !((item.from === me.aclId && item.to === aclId) || (item.from === aclId && item.to === me.aclId)),
    )
    previewSaveState(state)
    return { ...previewOverview(state), message: '已删除好友' } as T
  }
  if (command === 'friend_update') {
    const me = previewRequireLogin(state)
    const aclId = normalizeAclIdPreview(String(request.aclId ?? ''))
    if (!previewFriendshipExists(state, me.aclId, aclId)) {
      throw new Error('好友不存在')
    }
    const meta = previewMeta(state, me.aclId, aclId)
    if (typeof request.favorite === 'boolean') {
      meta.favorite = request.favorite
    }
    if (typeof request.note === 'string') {
      meta.note = request.note.trim().slice(0, 40)
    }
    previewSaveState(state)
    return previewOverview(state) as T
  }
  if (command === 'friend_invite_create') {
    const me = previewRequireLogin(state)
    const aclId = normalizeAclIdPreview(String(request.aclId ?? ''))
    const room = String(request.room ?? '').trim()
    if (!previewFriendshipExists(state, me.aclId, aclId)) {
      throw new Error('好友不存在')
    }
    if (!room) {
      throw new Error('房间尚未准备好')
    }
    const activity = previewActivityFor(state, me.aclId)
    if (!activity.running) {
      throw new Error('请先启动游戏')
    }
    previewPruneInvites(state)
    state.invites = state.invites.filter((item) => !(item.from === me.aclId && item.to === aclId))
    const now = previewNow()
    const invite = {
      id: previewId('invite'),
      from: me.aclId,
      to: aclId,
      edition: activity.edition === 'bedrock' ? ('bedrock' as const) : ('java' as const),
      versionId: activity.versionId,
      mcVersion: activity.mcVersion,
      loader: activity.loader,
      loaderVersion: activity.loaderVersion,
      modCount: activity.modCount,
      room,
      createdAt: now,
      expiresAt: now + 1800,
    }
    state.invites.push(invite)
    previewSaveState(state)
    const overview = previewOverview(state)
    overview.invite = previewEnrichInvite(state, invite)
    overview.message = '邀请已发送'
    return overview as T
  }
  if (command === 'friend_invite_respond') {
    const me = previewRequireLogin(state)
    const inviteId = String(request.inviteId ?? '')
    const accept = request.accept === true
    previewPruneInvites(state)
    const index = state.invites.findIndex((item) => item.id === inviteId && item.to === me.aclId)
    if (index < 0) {
      throw new Error('邀请已失效或已被处理')
    }
    const [matched] = state.invites.splice(index, 1)
    const resolvedInvite = previewEnrichInvite(state, matched)
    previewSaveState(state)
    const overview = previewOverview(state)
    overview.resolvedInvite = resolvedInvite
    overview.message = accept ? '已接受邀请' : '已忽略邀请'
    return overview as T
  }
  if (command === 'friend_invite_cancel') {
    const me = previewRequireLogin(state)
    const inviteId = String(request.inviteId ?? '')
    const index = state.invites.findIndex((item) => item.id === inviteId && item.from === me.aclId)
    if (index < 0) {
      throw new Error('邀请已失效或已被处理')
    }
    state.invites.splice(index, 1)
    previewSaveState(state)
    return { ...previewOverview(state), message: '已取消邀请' } as T
  }
  if (command === 'friend_join_request_create') {
    const me = previewRequireLogin(state)
    const aclId = normalizeAclIdPreview(String(request.aclId ?? ''))
    const edition = request.edition === 'bedrock' ? 'bedrock' : 'java'
    const versionId = String(request.versionId ?? '').trim()
    const mcVersion = String(request.mcVersion ?? versionId).trim()
    if (!versionId || !mcVersion) {
      throw new Error('请选择对方正在游玩的版本')
    }
    if (!previewFriendshipExists(state, me.aclId, aclId)) {
      throw new Error('好友不存在')
    }
    if (aclId === me.aclId) {
      throw new Error('不能加入自己的房间')
    }
    if (edition === 'bedrock' && !(me.microsoftLinked && me.microsoftActive)) {
      throw new Error('基岩版加入需要微软账号')
    }
    const targetActivity = previewActivityFor(state, aclId)
    const sessions = activitySessions(targetActivity)
    const targetPid = typeof request.targetPid === 'number' ? request.targetPid : -1
    const session = sessions.find(
      (item) => item.edition === edition && item.versionId === versionId && (targetPid <= 0 || item.pid === targetPid),
    )
    if (!session) {
      throw new Error('好友当前没有在玩这个版本')
    }
    previewPruneJoinRequests(state)
    state.joinRequests = state.joinRequests.filter(
      (item) =>
        !(
          item.from === me.aclId &&
          item.to === aclId &&
          item.edition === edition &&
          item.versionId === versionId &&
          item.status === 'pending'
        ),
    )
    const now = previewNow()
    const joinRequest: PreviewJoinRequest = {
      id: previewId('join'),
      from: me.aclId,
      to: aclId,
      edition,
      versionId: session.versionId,
      mcVersion: session.mcVersion,
      loader: normalizeFriendLoader(session.loader),
      loaderVersion: session.loaderVersion ?? '',
      modCount: session.modCount,
      room: '',
      createdAt: now,
      expiresAt: now + 300,
      status: 'pending',
    }
    state.joinRequests.push(joinRequest)
    previewSaveState(state)
    const overview = previewOverview(state)
    overview.joinRequest = previewEnrichJoinRequest(state, joinRequest)
    overview.message = '加入申请已发送'
    return overview as T
  }
  if (command === 'friend_join_request_respond') {
    const me = previewRequireLogin(state)
    const requestId = String(request.requestId ?? '')
    const accept = request.accept === true
    const room = String(request.room ?? '').trim()
    if (accept && !room) {
      throw new Error('房间尚未准备好')
    }
    previewPruneJoinRequests(state)
    const matched = state.joinRequests.find(
      (item) => item.id === requestId && item.to === me.aclId && item.status === 'pending',
    )
    if (!matched) {
      throw new Error('加入申请不存在或已处理')
    }
    matched.status = accept ? 'approved' : 'rejected'
    matched.room = accept ? room : ''
    matched.respondedAt = previewNow()
    previewSaveState(state)
    const overview = previewOverview(state)
    overview.resolvedJoinRequest = previewEnrichJoinRequest(state, matched)
    overview.message = accept ? '已同意加入申请' : '已拒绝加入申请'
    return overview as T
  }
  if (command === 'friend_join_request_cancel') {
    const me = previewRequireLogin(state)
    const requestId = String(request.requestId ?? '')
    const index = state.joinRequests.findIndex((item) => item.id === requestId && item.from === me.aclId)
    if (index < 0) {
      throw new Error('加入申请不存在或已处理')
    }
    state.joinRequests.splice(index, 1)
    previewSaveState(state)
    return { ...previewOverview(state), message: '已取消加入申请' } as T
  }
  void context
  throw new Error('不支持的好友操作')
}

function previewAppendPresence(
  me: PreviewStoredAccount,
  session: Omit<FriendActivitySession, 'pid' | 'startedAt'>,
): void {
  const state = previewLoadState()
  const now = previewNow()
  const existing = previewStoredSessions(state.presence[me.aclId])
  const pid = existing.length > 0 ? Math.max(...existing.map((item) => item.pid ?? 4242)) + 1 : 4242
  const next: FriendActivitySession = {
    ...session,
    running: true,
    edition: session.edition === 'bedrock' ? 'bedrock' : 'java',
    loader: normalizeFriendLoader(session.loader),
    pid,
    startedAt: now,
  }
  const sessions = [...existing, next]
  const first = sessions[0]
  state.presence[me.aclId] = {
    running: true,
    sessions,
    edition: first.edition,
    versionId: first.versionId,
    mcVersion: first.mcVersion,
    loader: first.loader,
    loaderVersion: first.loaderVersion,
    modCount: first.modCount,
    pid: first.pid,
    startedAt: first.startedAt,
    lastSeenAt: now,
  }
  previewSaveState(state)
}

export function previewRecordJavaLaunch(versionId: string, versions: FriendVersionLike[]): void {
  const state = previewLoadState()
  const me = previewCurrentAccount(state)
  if (!me) {
    return
  }
  const version = versions.find((item) => item.id === versionId) ?? { id: versionId }
  const profile = inferFriendVersionProfile(version, versions)
  previewAppendPresence(me, {
    edition: 'java',
    versionId: profile.versionId,
    mcVersion: profile.mcVersion,
    loader: profile.loader,
    loaderVersion: profile.loaderVersion,
    modCount: profile.modCount,
  })
}

export function previewRecordBedrockLaunch(versionId: string): void {
  const state = previewLoadState()
  const me = previewCurrentAccount(state)
  if (!me) {
    return
  }
  previewAppendPresence(me, {
    edition: 'bedrock',
    versionId,
    mcVersion: versionId,
    loader: 'vanilla',
    loaderVersion: '',
    modCount: 0,
  })
}
