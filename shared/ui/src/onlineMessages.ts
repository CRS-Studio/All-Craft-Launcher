import { computed, ref } from 'vue'
import type { FriendsOverview } from './friends'

export type OnlineMessageKind =
  | 'friend_request'
  | 'friend_sent'
  | 'friend_added'
  | 'friend_ignored'
  | 'friend_accepted'
  | 'friend_rejected'
  | 'join_request'
  | 'join_sent'
  | 'join_approved'
  | 'join_rejected'
  | 'join_host_approved'
  | 'join_host_rejected'
  | 'join_completed'
  | 'room_invite'
  | 'room_invite_ended'

export interface OnlineMessageRecord {
  id: string
  kind: OnlineMessageKind
  at: number
  read: boolean
  actorId: string
  actorName: string
  requestId?: string
  edition?: 'java' | 'bedrock'
  versionId?: string
  mcVersion?: string
  loader?: string
  room?: string
  settled?: boolean
}

interface StoredOnlineMessages {
  messages: OnlineMessageRecord[]
  suppressed: string[]
}

const STORAGE_PREFIX = 'acl.online.messages.v1.'
const messages = ref<OnlineMessageRecord[]>([])
const suppressed = ref<string[]>([])
let loadedAccount = ''
let observedIncomingRequests = new Set<string>()
let observedOutgoingRequests = new Set<string>()
let observedOutgoingJoinIds = new Set<string>()
let observedIncomingJoinIds = new Set<string>()
let observedInviteIds = new Set<string>()
let dirty = false

function hasStorage(): boolean {
  try {
    return typeof window !== 'undefined' && Boolean(window.localStorage)
  } catch {
    return false
  }
}

function persist(): void {
  if (!loadedAccount || !hasStorage() || !dirty) return
  try {
    const data: StoredOnlineMessages = { messages: messages.value, suppressed: suppressed.value }
    window.localStorage.setItem(STORAGE_PREFIX + loadedAccount, JSON.stringify(data))
    dirty = false
  } catch {
    void 0
  }
}

function loadAccount(accountId: string): void {
  if (accountId === loadedAccount) return
  loadedAccount = accountId
  observedIncomingRequests = new Set()
  observedOutgoingRequests = new Set()
  observedOutgoingJoinIds = new Set()
  observedIncomingJoinIds = new Set()
  observedInviteIds = new Set()
  messages.value = []
  suppressed.value = []
  dirty = false
  if (!accountId || !hasStorage()) return
  try {
    const raw = window.localStorage.getItem(STORAGE_PREFIX + accountId)
    if (!raw) return
    const parsed = JSON.parse(raw) as Partial<StoredOnlineMessages>
    messages.value = Array.isArray(parsed.messages)
      ? parsed.messages.filter((item) => item && typeof item.id === 'string' && typeof item.kind === 'string')
      : []
    suppressed.value = Array.isArray(parsed.suppressed) ? parsed.suppressed.filter((item) => typeof item === 'string') : []
  } catch {
    messages.value = []
    suppressed.value = []
  }
}

export function isSuppressed(id: string): boolean {
  return suppressed.value.includes(id)
}

function sameRecord(left: OnlineMessageRecord, right: OnlineMessageRecord): boolean {
  return JSON.stringify(left) === JSON.stringify(right)
}

function upsertMessage(record: OnlineMessageRecord): void {
  if (suppressed.value.includes(record.id)) return
  const index = messages.value.findIndex((item) => item.id === record.id)
  if (index >= 0) {
    const existing = messages.value[index]
    const read = existing.kind === record.kind ? existing.read || record.read : record.read
    const next = { ...existing, ...record, read }
    if (sameRecord(existing, next)) return
    messages.value[index] = next
    dirty = true
    return
  }
  messages.value.unshift(record)
  dirty = true
}

function updateMessage(id: string, patch: Partial<OnlineMessageRecord>): void {
  const index = messages.value.findIndex((item) => item.id === id)
  if (index < 0) return
  const next = { ...messages.value[index], ...patch }
  if (sameRecord(messages.value[index], next)) return
  messages.value[index] = next
  dirty = true
}

function suppressIds(ids: string[]): void {
  const merged = new Set(suppressed.value)
  const before = merged.size
  for (const id of ids) merged.add(id)
  if (merged.size === before) return
  suppressed.value = Array.from(merged)
  dirty = true
}

export function syncOnlineMessages(overview: FriendsOverview): void {
  const accountId = overview.account?.aclId ?? ''
  if (!accountId) {
    loadAccount('')
    if (messages.value.length > 0) messages.value = []
    if (suppressed.value.length > 0) suppressed.value = []
    return
  }
  loadAccount(accountId)
  const now = Math.floor(Date.now() / 1000)

  const incomingRequestIds = new Set(overview.incomingRequests.map((item) => item.id))
  for (const request of overview.incomingRequests) {
    observedIncomingRequests.add(request.id)
    upsertMessage({
      id: `friend_request:${request.id}`,
      kind: 'friend_request',
      at: request.createdAt || now,
      read: false,
      actorId: request.aclId,
      actorName: request.username,
      requestId: request.id,
    })
  }
  for (const id of Array.from(observedIncomingRequests)) {
    if (incomingRequestIds.has(id)) continue
    const messageId = `friend_request:${id}`
    const existing = messages.value.find((item) => item.id === messageId)
    if (existing && !existing.settled) {
      const becameFriend = overview.friends.some((friend) => friend.aclId === existing.actorId)
      updateMessage(messageId, {
        kind: becameFriend ? 'friend_added' : 'friend_ignored',
        settled: true,
        read: false,
        at: now,
      })
    }
    observedIncomingRequests.delete(id)
  }

  const outgoingRequestMap = new Map(overview.outgoingRequests.map((item) => [item.id, item]))
  for (const request of overview.outgoingRequests) {
    observedOutgoingRequests.add(request.id)
    upsertMessage({
      id: `friend_sent:${request.id}`,
      kind: 'friend_sent',
      at: request.createdAt || now,
      read: true,
      actorId: request.aclId,
      actorName: request.username,
      requestId: request.id,
    })
  }
  for (const id of Array.from(observedOutgoingRequests)) {
    const request = outgoingRequestMap.get(id)
    if (request) continue
    const messageId = `friend_sent:${id}`
    const existing = messages.value.find((item) => item.id === messageId)
    if (existing && !existing.settled) {
      const accepted = overview.friends.some((friend) => friend.aclId === existing.actorId)
      updateMessage(messageId, {
        kind: accepted ? 'friend_accepted' : 'friend_rejected',
        settled: true,
        read: false,
        at: now,
      })
    }
    observedOutgoingRequests.delete(id)
  }

  const incomingInviteIds = new Set(overview.incomingInvites.map((item) => item.id))
  for (const invite of overview.incomingInvites) {
    observedInviteIds.add(invite.id)
    upsertMessage({
      id: `room_invite:${invite.id}`,
      kind: 'room_invite',
      at: invite.createdAt || now,
      read: false,
      actorId: invite.from.aclId,
      actorName: invite.from.username,
      requestId: invite.id,
      edition: invite.edition === 'bedrock' ? 'bedrock' : 'java',
      versionId: invite.versionId,
      mcVersion: invite.mcVersion,
      loader: invite.loader,
      room: invite.room,
    })
  }
  for (const id of Array.from(observedInviteIds)) {
    if (incomingInviteIds.has(id)) continue
    const messageId = `room_invite:${id}`
    const existing = messages.value.find((item) => item.id === messageId)
    if (existing && !existing.settled) {
      updateMessage(messageId, { kind: 'room_invite_ended', settled: true })
    }
    observedInviteIds.delete(id)
  }

  const incomingJoinMap = new Map(overview.incomingJoinRequests.map((item) => [item.id, item]))
  for (const request of overview.incomingJoinRequests) {
    observedIncomingJoinIds.add(request.id)
    upsertMessage({
      id: `join_request:${request.id}`,
      kind: 'join_request',
      at: request.createdAt || now,
      read: false,
      actorId: request.from.aclId,
      actorName: request.from.username,
      requestId: request.id,
      edition: request.edition,
      versionId: request.versionId,
      mcVersion: request.mcVersion,
      loader: request.loader,
      room: request.room,
    })
  }
  for (const id of Array.from(observedIncomingJoinIds)) {
    if (incomingJoinMap.has(id)) continue
    const messageId = `join_request:${id}`
    const existing = messages.value.find((item) => item.id === messageId)
    if (existing && !existing.settled) {
      updateMessage(messageId, { settled: true })
    }
    observedIncomingJoinIds.delete(id)
  }

  const outgoingJoinMap = new Map(overview.outgoingJoinRequests.map((item) => [item.id, item]))
  for (const request of overview.outgoingJoinRequests) {
    observedOutgoingJoinIds.add(request.id)
    const base = {
      actorId: request.to.aclId,
      actorName: request.to.username,
      requestId: request.id,
      edition: request.edition,
      versionId: request.versionId,
      mcVersion: request.mcVersion,
      loader: request.loader,
      room: request.room,
    }
    if (request.status === 'approved') {
      upsertMessage({
        id: `join_sent:${request.id}`,
        kind: 'join_approved',
        at: request.respondedAt || request.createdAt || now,
        read: false,
        settled: true,
        ...base,
      })
    } else if (request.status === 'rejected') {
      upsertMessage({
        id: `join_sent:${request.id}`,
        kind: 'join_rejected',
        at: request.respondedAt || request.createdAt || now,
        read: false,
        settled: true,
        ...base,
      })
    } else {
      const existing = messages.value.find((item) => item.id === `join_sent:${request.id}`)
      if (!existing) {
        upsertMessage({
          id: `join_sent:${request.id}`,
          kind: 'join_sent',
          at: request.createdAt || now,
          read: true,
          settled: false,
          ...base,
        })
      }
    }
  }
  for (const id of Array.from(observedOutgoingJoinIds)) {
    if (outgoingJoinMap.has(id)) continue
    observedOutgoingJoinIds.delete(id)
  }
  persist()
}

export function recordJoinHostResponse(
  request: { id: string; from: { aclId: string; username: string }; edition: string; versionId: string; mcVersion: string },
  accept: boolean,
): void {
  const messageId = `join_host_result:${request.id}`
  upsertMessage({
    id: messageId,
    kind: accept ? 'join_host_approved' : 'join_host_rejected',
    at: Math.floor(Date.now() / 1000),
    read: true,
    settled: true,
    actorId: request.from.aclId,
    actorName: request.from.username,
    requestId: request.id,
    edition: request.edition === 'bedrock' ? 'bedrock' : 'java',
    versionId: request.versionId,
    mcVersion: request.mcVersion,
  })
  if (loadedAccount) persist()
}

export function recordJoinCompleted(actorName: string, actorId: string, requestId: string): void {
  upsertMessage({
    id: `join_completed:${requestId}`,
    kind: 'join_completed',
    at: Math.floor(Date.now() / 1000),
    read: true,
    settled: true,
    actorId,
    actorName,
    requestId,
  })
  if (loadedAccount) persist()
}

export function markMessageRead(id: string): void {
  updateMessage(id, { read: true })
  persist()
}

export function markAllMessagesRead(): void {
  if (!messages.value.some((item) => !item.read)) return
  messages.value = messages.value.map((item) => ({ ...item, read: true }))
  dirty = true
  persist()
}

export function deleteMessages(ids: string[]): void {
  if (ids.length === 0) return
  const set = new Set(ids)
  messages.value = messages.value.filter((item) => !set.has(item.id))
  suppressIds(ids)
  persist()
}

export function deleteAllMessages(): void {
  suppressIds(messages.value.map((item) => item.id))
  if (messages.value.length > 0) messages.value = []
  persist()
}

export function useOnlineMessages() {
  return {
    messages,
    suppressed,
    unreadCount: computed(() => messages.value.filter((item) => !item.read).length),
    markMessageRead,
    markAllMessagesRead,
    deleteMessages,
    deleteAllMessages,
  }
}