import { reactive } from 'vue'
import { useAclClient } from './composables/useAclClient'
import {
  activitySessions,
  inferFriendVersionProfile,
  loaderDisplayName,
  normalizeFriendLoader,
  type FriendJoinRequest,
} from './friends'
import { terracottaDifficultyLabels, terracottaPhase, terracottaRoomCode, waitForTerracottaGuestReady, waitForTerracottaReady } from './terracotta'
import { recordJoinCompleted, recordJoinHostResponse } from './onlineMessages'

export const joinFlowState = reactive({
  stage: '',
  hostStage: '',
  enteringRequestId: '',
  completedRequestId: '',
  notice: '',
  error: '',
})

function errorText(cause: unknown): string {
  return cause instanceof Error ? cause.message : String(cause)
}

export function bedrockConnectUri(room: string): string {
  const trimmed = room.trim()
  if (trimmed.startsWith('minecraft://')) {
    return trimmed
  }
  let host = trimmed
  let port = '19132'
  if (trimmed.startsWith('[')) {
    const close = trimmed.indexOf(']')
    if (close > 1) {
      host = trimmed.slice(1, close)
      if (trimmed[close + 1] === ':' && trimmed.slice(close + 2)) {
        port = trimmed.slice(close + 2)
      }
    }
  } else {
    const colon = trimmed.lastIndexOf(':')
    if (colon > 0 && trimmed.indexOf(':') === colon) {
      const maybePort = trimmed.slice(colon + 1)
      if (/^\d{1,5}$/.test(maybePort)) {
        host = trimmed.slice(0, colon)
        port = maybePort
      }
    }
  }
  return `minecraft://connect?serverUrl=${encodeURIComponent(host)}&serverPort=${port}`
}

export function bedrockAddressProblem(room: string): string {
  const value = room.trim()
  if (!value) return '请填写基岩版房间地址（IP:端口 或服务器地址）'
  if (value.length > 128) return '房间地址过长'
  if (/[\r\n\t]/.test(value)) return '房间地址包含无效字符'
  let host = value
  let port = '19132'
  if (value.startsWith('minecraft://')) {
    const queryIndex = value.indexOf('?')
    if (queryIndex < 0) return '基岩版房间链接无效'
    const params = new URLSearchParams(value.slice(queryIndex + 1))
    host = (params.get('serverUrl') || params.get('server') || '').trim()
    const parsedPort = (params.get('serverPort') || '').trim()
    if (parsedPort) port = parsedPort
  } else if (value.startsWith('[')) {
    const close = value.indexOf(']')
    if (close < 2) return 'IPv6 地址格式不正确'
    host = value.slice(1, close)
    if (value[close + 1] === ':') port = value.slice(close + 2)
  } else {
    const colon = value.lastIndexOf(':')
    if (colon > 0 && value.indexOf(':') === colon) {
      host = value.slice(0, colon)
      port = value.slice(colon + 1)
    }
  }
  if (!host || host.length > 100 || /[\s/\\?]/.test(host)) return '房间地址格式不正确，请填写如 192.168.1.10:19132'
  if (!/^\d{1,5}$/.test(port)) return '端口应为 1-65535 的数字'
  const portNumber = Number(port)
  if (portNumber < 1 || portNumber > 65535) return '端口应为 1-65535 的数字'
  return ''
}

function installedJavaFor(mcVersion: string, loader: string): { id: string } | null {
  const client = useAclClient()
  const normalized = normalizeFriendLoader(loader)
  return (
    client.versions.value.java.find((entry) => {
      const profile = inferFriendVersionProfile(entry, client.versions.value.java)
      return profile.mcVersion === mcVersion && normalizeFriendLoader(profile.loader) === normalized
    }) ?? null
  )
}

async function waitForHostRoom(initial: Parameters<typeof waitForTerracottaReady>[0]['initial']): Promise<string> {
  const client = useAclClient()
  const ready = await waitForTerracottaReady({
    guest: false,
    timeoutMs: 180000,
    timeoutMessage: '请先在游戏内开放局域网',
    initial,
    refresh: () => client.refreshTerracotta(),
    onStatus: (_status, phase) => {
      if (phase === 'host-scanning' || phase === 'waiting') {
        joinFlowState.hostStage = '请先在游戏内对局域网开放'
      }
    },
  })
  return ready.roomCode
}

async function waitForGuestRoom(initial: Parameters<typeof waitForTerracottaReady>[0]['initial'], roomCode: string, player: string): Promise<string> {
  const client = useAclClient()
  const ready = await waitForTerracottaGuestReady({
    guest: true,
    timeoutMs: 120000,
    timeoutMessage: '加入房间超时',
    initial,
    refresh: () => client.refreshTerracotta(),
    reset: () => client.resetTerracotta(),
    rejoin: () => client.joinTerracotta(player, roomCode),
    onRetry: () => {
      joinFlowState.stage = '连接较慢，正在重新查找房主'
    },
    onStatus: (status, phase) => {
      if (phase === 'guest-connecting') {
        joinFlowState.stage = '正在查找房主'
      } else if (phase === 'guest-starting') {
        const label = terracottaDifficultyLabels[status.difficulty || '']
        joinFlowState.stage = label ? `正在连接 ${label}` : '正在连接'
      }
    },
  })
  return ready.url
}

export async function hostEnsureTerracottaRoom(hostName: string): Promise<string> {
  const client = useAclClient()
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
    return await waitForHostRoom(status)
  } catch (cause) {
    await client.stopTerracotta().catch(() => undefined)
    throw cause
  }
}

export async function approveJoinRequest(request: FriendJoinRequest, bedrockAddress = ''): Promise<{ ok: boolean; message: string }> {
  const client = useAclClient()
  joinFlowState.error = ''
  joinFlowState.hostStage = '正在准备房间'
  try {
    if (request.edition === 'bedrock') {
      const account = client.friendsOverview.value.account
      if (!(account?.microsoftLinked && account?.microsoftActive)) {
        throw new Error('基岩版加入需要微软账号')
      }
      const overview = await client.refreshFriendsOverview(true).catch(() => client.friendsOverview.value)
      const sessions = activitySessions(overview.activity)
      const live = sessions.some((session) => session.edition === 'bedrock' && session.versionId === request.versionId)
      if (!live) {
        throw new Error('你当前没有在运行该基岩版版本')
      }
      const room = bedrockAddress.trim()
      const problem = bedrockAddressProblem(room)
      if (problem) throw new Error(problem)
      await client.respondFriendJoinRequest(request.id, true, room)
      recordJoinHostResponse(request, true)
      return { ok: true, message: `已同意 ${request.from.username} 的加入申请，房间地址已发送` }
    }
    const overview = await client.refreshFriendsOverview(true).catch(() => client.friendsOverview.value)
    const sessions = activitySessions(overview.activity)
    const live = sessions.some((session) => session.edition === 'java' && session.versionId === request.versionId)
    if (!live) {
      throw new Error('你当前没有在运行该版本')
    }
    const room = await hostEnsureTerracottaRoom(overview.account?.username || '玩家')
    await client.respondFriendJoinRequest(request.id, true, room)
    recordJoinHostResponse(request, true)
    return { ok: true, message: `已同意 ${request.from.username} 的加入申请` }
  } catch (cause) {
    return { ok: false, message: errorText(cause) }
  } finally {
    joinFlowState.hostStage = ''
  }
}

export async function rejectJoinRequestAction(request: FriendJoinRequest): Promise<{ ok: boolean; message: string }> {
  const client = useAclClient()
  try {
    await client.respondFriendJoinRequest(request.id, false)
    recordJoinHostResponse(request, false)
    return { ok: true, message: `已拒绝 ${request.from.username} 的加入申请` }
  } catch (cause) {
    return { ok: false, message: errorText(cause) }
  }
}

export async function guestEnterApprovedRequest(request: FriendJoinRequest): Promise<{ ok: boolean; message: string }> {
  const client = useAclClient()
  if (joinFlowState.enteringRequestId) {
    return { ok: false, message: '正在进入其他房间' }
  }
  const account = client.friendsOverview.value.account
  if (!account) {
    return { ok: false, message: '请先登录 ACL 账户' }
  }
  joinFlowState.enteringRequestId = request.id
  joinFlowState.error = ''
  joinFlowState.stage = '正在准备版本'
  try {
    let launchedMessage = `已进入 ${request.to.username} 的房间`
    if (request.edition === 'bedrock') {
      if (!(account.microsoftLinked && account.microsoftActive)) {
        throw new Error('基岩版加入需要微软账号')
      }
      const room = (request.room || '').trim()
      if (!room) {
        throw new Error('房主尚未提供房间地址，请让房主重新同意申请')
      }
      let installed =
        client.versions.value.bedrock.find((entry) => entry.id === request.versionId || entry.mcVersion === request.mcVersion) ??
        client.versions.value.bedrock.find((entry) => entry.id === client.config.value.selectedBedrockVersion) ??
        client.versions.value.bedrock[0]
      if (!installed) {
        throw new Error('请先安装一个基岩版版本')
      }
      await client.selectVersion('bedrock', installed.id)
      joinFlowState.stage = '正在启动基岩版'
      const prepared = await client.prepareLaunch('bedrock')
      if (!prepared.ok) throw new Error(prepared.message || '启动准备失败')
      const launched = await client.launchBedrock(bedrockConnectUri(room))
      if (!launched.ok) throw new Error(launched.message || '游戏启动失败')
      if (launched.joinMode === 'server_list') {
        launchedMessage = `已启动基岩版，请在「多人游戏 → 服务器」中进入「ACL 好友房间」`
      }
      joinFlowState.notice = launchedMessage
      joinFlowState.completedRequestId = request.id
      recordJoinCompleted(request.to.username, request.to.aclId, request.id)
      await client.cancelFriendJoinRequest(request.id).catch(() => undefined)
      await client.refreshFriendsOverview(true).catch(() => undefined)
      return { ok: true, message: launchedMessage }
    } else {
      const loader = normalizeFriendLoader(request.loader)
      let installed = installedJavaFor(request.mcVersion, loader)
      if (!installed) {
        joinFlowState.stage = `正在安装 ${request.mcVersion}，${loaderDisplayName(loader)}`
        let loaderVersion = request.loaderVersion || ''
        if (loader !== 'vanilla' && !request.loaderFlexible && !loaderVersion) {
          const versions = await client.loadJavaLoaderVersions(loader, request.mcVersion)
          loaderVersion = versions.find((item) => item.stable)?.version ?? versions[0]?.version ?? ''
        }
        const summary = await client.installJavaVersion(request.mcVersion, {
          loader,
          loaderVersion: loader !== 'vanilla' && loaderVersion ? loaderVersion : undefined,
        })
        await client.refreshVersions('java')
        installed =
          client.versions.value.java.find((entry) => entry.id === (summary.id || request.mcVersion)) ??
          installedJavaFor(request.mcVersion, loader)
        if (!installed) {
          throw new Error('未找到可启动的版本')
        }
      }
      if (client.config.value.selectedJavaVersion !== installed.id || client.config.value.edition !== 'java') {
        await client.selectVersion('java', installed.id)
      }
      joinFlowState.stage = '正在启动联机组件'
      let terracotta = await client.refreshTerracotta()
      if (!terracotta.installed) {
        terracotta = await client.installTerracotta()
      }
      joinFlowState.stage = '正在加入房间'
      const joined = await client.joinTerracotta(account.username, request.room)
      const quickPlayAddress = await waitForGuestRoom(joined, request.room, account.username)
      joinFlowState.stage = '正在准备游戏'
      const prepared = await client.prepareLaunch('java')
      if (!prepared.ok) throw new Error(prepared.message || '启动准备失败')
      joinFlowState.stage = '正在进入世界'
      const launched = await client.launchJava(account.username, { quickPlayMultiplayer: quickPlayAddress })
      if (!launched.ok) throw new Error(launched.message || '游戏启动失败')
    }
    joinFlowState.notice = launchedMessage
    joinFlowState.completedRequestId = request.id
    recordJoinCompleted(request.to.username, request.to.aclId, request.id)
    await client.cancelFriendJoinRequest(request.id).catch(() => undefined)
    await client.refreshFriendsOverview(true).catch(() => undefined)
    return { ok: true, message: launchedMessage }
  } catch (cause) {
    await client.stopTerracotta().catch(() => undefined)
    joinFlowState.error = errorText(cause)
    return { ok: false, message: joinFlowState.error }
  } finally {
    joinFlowState.enteringRequestId = ''
    joinFlowState.stage = ''
  }
}