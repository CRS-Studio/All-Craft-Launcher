<script setup lang="ts">
import { computed, onMounted, onUnmounted, reactive, ref, watch } from 'vue'
import AclIcon from '../components/AclIcon.vue'
import FriendsPage from './FriendsPage.vue'
import LobbyPanel from '../components/LobbyPanel.vue'
import OnlineAgreementDialog from '../components/OnlineAgreementDialog.vue'
import DedicatedServerPanel from '../components/DedicatedServerPanel.vue'
import { useAclClient } from '../composables/useAclClient'
import type { FriendInvite, FriendJoinRequest, FriendRequest } from '../friends'
import { loaderDisplayName } from '../friends'
import {
  deleteAllMessages,
  deleteMessages,
  markAllMessagesRead,
  markMessageRead,
  syncOnlineMessages,
  useOnlineMessages,
  type OnlineMessageRecord,
} from '../onlineMessages'
import { approveJoinRequest, guestEnterApprovedRequest, joinFlowState, rejectJoinRequestAction } from '../onlineJoin'
import { hasAcceptedOnlineAgreement } from '../onlineAgreement'
import { isDocumentVisible, onDocumentVisibility } from '../utils/visibility'

type OnlineTab = 'lobby' | 'server' | 'friends'
type MiniKind = 'success' | 'friend' | 'join' | 'invite' | 'approved_error' | 'rejected'

interface MiniItem {
  id: string
  kind: MiniKind
  title: string
  name: string
  desc: string
  initial: string
  badge: string
  room?: string
  error?: string
  friendRequest?: FriendRequest
  joinRequest?: FriendJoinRequest
  invite?: FriendInvite
}

const client = useAclClient()
const tab = ref<OnlineTab>('lobby')
const mountedPanels = reactive<Record<OnlineTab, boolean>>({ lobby: true, server: false, friends: false })

const tabs: { id: OnlineTab; label: string; icon: string }[] = [
  { id: 'lobby', label: '联机大厅', icon: 'globe_20_regular' },
  { id: 'server', label: '开服', icon: 'server_20_regular' },
  { id: 'friends', label: '好友', icon: 'people_24_regular' },
]

const { messages, unreadCount } = useOnlineMessages()

const agreementOpen = ref(false)
const messageOpen = ref(false)
const selectMode = ref(false)
const selectedIds = ref<string[]>([])
const contextMenu = ref<{ x: number; y: number; id: string } | null>(null)

const dismissed = reactive<Record<string, boolean>>({})
const miniErrors = reactive<Record<string, string>>({})
const miniBusy = ref('')
const autoAttempted = new Set<string>()
const autoErrors = reactive<Record<string, string>>({})
const successMini = ref<{ id: string; title: string; text: string } | null>(null)
let successTimer = 0
let pollTimer = 0
let pollBusy = false
let documentVisible = isDocumentVisible()
let removeVisibilityListener: (() => void) | null = null

const agreementAccountId = computed(() => 'local')

function syncAgreementGate(): void {
  if (client.activeNav.value !== 'online') {
    agreementOpen.value = false
    return
  }
  agreementOpen.value = !hasAcceptedOnlineAgreement(agreementAccountId.value)
}

function handleAgreementAccepted(): void {
  agreementOpen.value = false
}

const friendAttention = () =>
  client.friendsOverview.value.incomingRequests.length +
  client.friendsOverview.value.incomingInvites.length +
  client.friendsOverview.value.incomingJoinRequests.length

function errorText(cause: unknown): string {
  return cause instanceof Error ? cause.message : String(cause)
}

function initialOf(name: string): string {
  return name.trim().slice(0, 1).toUpperCase() || '?'
}

function editionLabel(edition?: string): string {
  return edition === 'bedrock' ? '基岩版' : 'Java'
}

function showSuccess(text: string, title = '已进入房间'): void {
  successMini.value = { id: `success:${Date.now()}`, title, text }
  window.clearTimeout(successTimer)
  successTimer = window.setTimeout(() => {
    successMini.value = null
  }, 4200)
}

function syncMessages(): void {
  syncOnlineMessages(client.friendsOverview.value)
}

function selectTab(next: OnlineTab): void {
  tab.value = next
}

const miniItems = computed<MiniItem[]>(() => {
  const overview = client.friendsOverview.value
  const items: MiniItem[] = []
  if (successMini.value) {
    items.push({
      id: successMini.value.id,
      kind: 'success',
      title: successMini.value.title,
      name: '',
      desc: successMini.value.text,
      initial: '',
      badge: '',
    })
  }
  for (const request of overview.incomingJoinRequests) {
    const key = `join:${request.id}`
    if (dismissed[key]) continue
    items.push({
      id: key,
      kind: 'join',
      title: '加入申请',
      name: request.from.username,
      desc: `${editionLabel(request.edition)}，${request.mcVersion}，${loaderDisplayName(request.loader)}`,
      initial: initialOf(request.from.username),
      badge: editionLabel(request.edition),
      joinRequest: request,
    })
  }
  for (const request of overview.incomingRequests) {
    const key = `friend:${request.id}`
    if (dismissed[key]) continue
    items.push({
      id: key,
      kind: 'friend',
      title: '好友申请',
      name: request.username,
      desc: '请求添加你为好友',
      initial: initialOf(request.username),
      badge: '',
      friendRequest: request,
    })
  }
  for (const invite of overview.incomingInvites) {
    const key = `invite:${invite.id}`
    if (dismissed[key]) continue
    items.push({
      id: key,
      kind: 'invite',
      title: '房间邀请',
      name: invite.from.username,
      desc: `${editionLabel(invite.edition)}，${invite.mcVersion}，${loaderDisplayName(invite.loader)}`,
      initial: initialOf(invite.from.username),
      badge: editionLabel(invite.edition),
      room: invite.room,
      invite,
    })
  }
  for (const request of overview.outgoingJoinRequests) {
    const key = `joinerr:${request.id}`
    if (request.status === 'approved' && autoErrors[request.id] && !dismissed[key]) {
      items.push({
        id: key,
        kind: 'approved_error',
        title: '进入房间失败',
        name: request.to.username,
        desc: `${editionLabel(request.edition)}，${request.versionId}`,
        initial: initialOf(request.to.username),
        badge: editionLabel(request.edition),
        error: autoErrors[request.id],
        joinRequest: request,
      })
    }
    if (request.status === 'rejected' && !dismissed[`rejected:${request.id}`]) {
      items.push({
        id: `rejected:${request.id}`,
        kind: 'rejected',
        title: '加入申请被拒绝',
        name: request.to.username,
        desc: `${editionLabel(request.edition)}，${request.versionId}`,
        initial: initialOf(request.to.username),
        badge: editionLabel(request.edition),
      })
    }
  }
  return items.slice(0, 3)
})

const allSelected = computed(() => messages.value.length > 0 && messages.value.every((item) => selectedIds.value.includes(item.id)))

function toggleMessagePanel(): void {
  messageOpen.value = !messageOpen.value
  if (!messageOpen.value) {
    selectMode.value = false
    selectedIds.value = []
  }
  contextMenu.value = null
}

function closeMessagePanel(): void {
  messageOpen.value = false
  selectMode.value = false
  selectedIds.value = []
  contextMenu.value = null
}

function toggleSelectMode(): void {
  if (selectMode.value) {
    selectMode.value = false
    selectedIds.value = []
    return
  }
  selectMode.value = true
  selectedIds.value = messages.value.map((item) => item.id)
}

function toggleSelected(id: string): void {
  if (selectedIds.value.includes(id)) {
    selectedIds.value = selectedIds.value.filter((item) => item !== id)
  } else {
    selectedIds.value = [...selectedIds.value, id]
  }
}

function deleteSelected(): void {
  deleteMessages([...selectedIds.value])
  selectedIds.value = []
  if (messages.value.length === 0) selectMode.value = false
  contextMenu.value = null
}

function deleteAll(): void {
  deleteAllMessages()
  selectedIds.value = []
  selectMode.value = false
  contextMenu.value = null
}

function markAllRead(): void {
  markAllMessagesRead()
}

function handleMessageClick(message: OnlineMessageRecord): void {
  if (selectMode.value) {
    toggleSelected(message.id)
    return
  }
  if (!message.read) markMessageRead(message.id)
}

function openContextMenu(event: MouseEvent, message: OnlineMessageRecord): void {
  event.preventDefault()
  const width = 148
  const height = 48
  const x = Math.max(8, Math.min(event.clientX, window.innerWidth - width - 8))
  const y = Math.max(8, Math.min(event.clientY, window.innerHeight - height - 8))
  contextMenu.value = { x, y, id: message.id }
}

function deleteContextMessage(): void {
  const menu = contextMenu.value
  if (!menu) return
  deleteMessages([menu.id])
  selectedIds.value = selectedIds.value.filter((id) => id !== menu.id)
  contextMenu.value = null
}

function messageTitle(message: OnlineMessageRecord): string {
  switch (message.kind) {
    case 'friend_request':
      return '好友申请'
    case 'friend_sent':
      return '好友申请'
    case 'friend_added':
      return '新好友'
    case 'friend_ignored':
      return '好友申请'
    case 'friend_accepted':
      return '好友申请已通过'
    case 'friend_rejected':
      return '好友申请被拒绝'
    case 'join_request':
      return '加入申请'
    case 'join_sent':
      return '加入申请'
    case 'join_approved':
      return '加入申请已通过'
    case 'join_rejected':
      return '加入申请被拒绝'
    case 'join_host_approved':
      return '已同意加入'
    case 'join_host_rejected':
      return '已拒绝加入'
    case 'join_completed':
      return '已进入房间'
    case 'room_invite':
      return '房间邀请'
    case 'room_invite_ended':
      return '房间邀请已结束'
  }
}

function messageText(message: OnlineMessageRecord): string {
  const edition = message.edition === 'bedrock' ? '基岩版' : 'Java'
  const version = message.versionId || message.mcVersion || ''
  switch (message.kind) {
    case 'friend_request':
      return `${message.actorName} 请求添加你为好友`
    case 'friend_sent':
      return `已向 ${message.actorName} 发送好友申请`
    case 'friend_added':
      return `${message.actorName} 已成为好友`
    case 'friend_ignored':
      return `已忽略 ${message.actorName} 的好友申请`
    case 'friend_accepted':
      return `${message.actorName} 通过了你的好友申请`
    case 'friend_rejected':
      return `${message.actorName} 拒绝了你的好友申请`
    case 'join_request':
      return `${message.actorName} 想加入你的房间 ${edition} ${version}`
    case 'join_sent':
      return `已向 ${message.actorName} 发送加入申请 ${edition} ${version}`
    case 'join_approved':
      return `${message.actorName} 同意你加入房间 ${edition} ${version}`
    case 'join_rejected':
      return `${message.actorName} 拒绝了你的加入申请 ${edition} ${version}`
    case 'join_host_approved':
      return `已同意 ${message.actorName} 加入房间 ${edition} ${version}`
    case 'join_host_rejected':
      return `已拒绝 ${message.actorName} 的加入申请 ${edition} ${version}`
    case 'join_completed':
      return `已进入 ${message.actorName} 的房间`
    case 'room_invite':
      return `${message.actorName} 邀请你加入房间 ${edition} ${version}`
    case 'room_invite_ended':
      return `${message.actorName} 的房间邀请已结束`
  }
}

function messageTime(seconds: number): string {
  if (!seconds) return ''
  const date = new Date(seconds * 1000)
  const now = new Date()
  const pad = (value: number) => String(value).padStart(2, '0')
  const clock = `${pad(date.getHours())}:${pad(date.getMinutes())}`
  if (date.toDateString() === now.toDateString()) return clock
  return `${date.getMonth() + 1}/${date.getDate()} ${clock}`
}

function messageTone(message: OnlineMessageRecord): string {
  if (message.kind === 'join_request' || message.kind === 'join_approved' || message.kind === 'join_host_approved' || message.kind === 'join_completed') {
    return 'join'
  }
  if (message.kind === 'friend_request' || message.kind === 'friend_accepted' || message.kind === 'friend_added') {
    return 'friend'
  }
  if (message.kind === 'room_invite') return 'invite'
  if (message.kind === 'join_rejected' || message.kind === 'join_host_rejected' || message.kind === 'friend_rejected' || message.kind === 'friend_ignored') {
    return 'muted'
  }
  return 'plain'
}

function pendingFriendFor(message: OnlineMessageRecord): FriendRequest | undefined {
  if (message.kind !== 'friend_request' || !message.requestId) return undefined
  return client.friendsOverview.value.incomingRequests.find((item) => item.id === message.requestId)
}

function pendingJoinFor(message: OnlineMessageRecord): FriendJoinRequest | undefined {
  if (message.kind !== 'join_request' || !message.requestId) return undefined
  return client.friendsOverview.value.incomingJoinRequests.find((item) => item.id === message.requestId)
}

async function refreshAfterAction(): Promise<void> {
  await client.refreshFriendsOverview(true).catch(() => undefined)
  syncMessages()
}

async function handleFriendRequest(request: FriendRequest, accept: boolean, key: string): Promise<void> {
  if (miniBusy.value) return
  miniBusy.value = key
  delete miniErrors[key]
  try {
    await client.respondFriendRequest(request.id, accept)
    dismissed[key] = true
    await refreshAfterAction()
  } catch (cause) {
    miniErrors[key] = errorText(cause)
  } finally {
    miniBusy.value = ''
  }
}

async function handleJoinRequest(request: FriendJoinRequest, accept: boolean, key: string): Promise<void> {
  if (miniBusy.value) return
  miniBusy.value = key
  delete miniErrors[key]
  try {
    const result = accept ? await approveJoinRequest(request) : await rejectJoinRequestAction(request)
    if (!result.ok) {
      miniErrors[key] = result.message
      return
    }
    dismissed[key] = true
    await refreshAfterAction()
    if (accept) showSuccess(`已同意 ${request.from.username} 加入房间`, '已同意加入')
  } catch (cause) {
    miniErrors[key] = errorText(cause)
  } finally {
    miniBusy.value = ''
  }
}

function miniRespond(item: MiniItem, accept: boolean): void {
  if (item.kind === 'friend' && item.friendRequest) {
    void handleFriendRequest(item.friendRequest, accept, item.id)
    return
  }
  if (item.kind === 'join' && item.joinRequest) {
    void handleJoinRequest(item.joinRequest, accept, item.id)
  }
}

function miniInviteAction(item: MiniItem, action: 'view' | 'ignore'): void {
  if (!item.invite) return
  if (action === 'view') {
    dismissed[item.id] = true
    tab.value = 'friends'
    return
  }
  void (async () => {
    if (miniBusy.value) return
    miniBusy.value = item.id
    delete miniErrors[item.id]
    try {
      await client.respondFriendInvite(item.invite!.id, false)
      dismissed[item.id] = true
      await refreshAfterAction()
    } catch (cause) {
      miniErrors[item.id] = errorText(cause)
    } finally {
      miniBusy.value = ''
    }
  })()
}

async function miniRetry(item: MiniItem): Promise<void> {
  if (!item.joinRequest || miniBusy.value) return
  const request = item.joinRequest
  miniBusy.value = item.id
  delete miniErrors[item.id]
  delete autoErrors[request.id]
  const result = await guestEnterApprovedRequest(request)
  if (!result.ok) {
    autoErrors[request.id] = result.message
  } else {
    delete dismissed[`joinerr:${request.id}`]
    showSuccess(result.message)
  }
  await refreshAfterAction()
  miniBusy.value = ''
}

function dismissMini(item: MiniItem): void {
  if (item.kind === 'success') {
    successMini.value = null
    return
  }
  dismissed[item.id] = true
  delete miniErrors[item.id]
  if (item.kind === 'approved_error' && item.joinRequest) {
    delete autoErrors[item.joinRequest.id]
  }
}

async function processApprovedJoins(): Promise<void> {
  const overview = client.friendsOverview.value
  for (const request of overview.outgoingJoinRequests) {
    if (request.status !== 'approved') continue
    if (joinFlowState.completedRequestId === request.id) continue
    if (autoAttempted.has(request.id)) continue
    if (joinFlowState.enteringRequestId) break
    if (!overview.account) break
    autoAttempted.add(request.id)
    const result = await guestEnterApprovedRequest(request)
    if (!result.ok) {
      autoErrors[request.id] = result.message
      delete dismissed[`joinerr:${request.id}`]
    } else {
      delete autoErrors[request.id]
      delete dismissed[`joinerr:${request.id}`]
      showSuccess(result.message)
    }
    break
  }
  for (const id of Object.keys(autoErrors)) {
    if (!overview.outgoingJoinRequests.some((item) => item.id === id && item.status === 'approved')) {
      delete autoErrors[id]
      delete dismissed[`joinerr:${id}`]
    }
  }
}

async function pollFriends(): Promise<void> {
  if (pollBusy) return
  pollBusy = true
  try {
    if (tab.value !== 'friends') {
      await client.refreshFriendsOverview(true)
    }
    syncMessages()
    await processApprovedJoins()
  } catch {
    void 0
  } finally {
    pollBusy = false
  }
}

function handleDocumentClick(): void {
  contextMenu.value = null
  if (messageOpen.value) closeMessagePanel()
}

function handleDocumentContextMenu(event: MouseEvent): void {
  if (!contextMenu.value) return
  const target = event.target instanceof HTMLElement ? event.target : null
  if (target?.closest('[data-message-context]') || target?.closest('[data-message-row]')) return
  contextMenu.value = null
}

function handleKeydown(event: KeyboardEvent): void {
  if (client.activeNav.value !== 'online') return
  if (event.key !== 'Escape') return
  if (contextMenu.value) {
    contextMenu.value = null
    return
  }
  if (messageOpen.value) closeMessagePanel()
}

watch(
  () => client.friendsOverview.value,
  () => {
    syncMessages()
  },
  { deep: true },
)

watch(
  [() => client.activeNav.value, agreementAccountId],
  syncAgreementGate,
  { immediate: true },
)

watch(tab, (value) => {
  mountedPanels[value] = true
  if (!documentVisible) return
  if (value === 'lobby' || value === 'server') {
    void client.loadLobbyOverview().catch(() => undefined)
  }
  if (value === 'friends' || value === 'server') {
    void pollFriends()
  }
})

function startPolling(): void {
  if (pollTimer) return
  pollTimer = window.setInterval(() => {
    void pollFriends()
  }, 2000)
}

function stopPolling(): void {
  if (!pollTimer) return
  window.clearInterval(pollTimer)
  pollTimer = 0
}

function syncPolling(): void {
  if (client.activeNav.value === 'online' && documentVisible) {
    startPolling()
    return
  }
  stopPolling()
}

function refreshOnlineData(): void {
  if (tab.value === 'lobby' || tab.value === 'server') {
    void client.loadLobbyOverview().catch(() => undefined)
  }
  if (tab.value === 'friends' || tab.value === 'server') {
    void pollFriends()
  }
}

onMounted(() => {
  documentVisible = isDocumentVisible()
  syncMessages()
  if (client.activeNav.value === 'online' && documentVisible) {
    refreshOnlineData()
  }
  syncPolling()
  removeVisibilityListener = onDocumentVisibility((visible) => {
    if (documentVisible === visible) return
    documentVisible = visible
    if (visible && client.activeNav.value === 'online') {
      refreshOnlineData()
    }
    syncPolling()
  })
  document.addEventListener('click', handleDocumentClick)
  document.addEventListener('contextmenu', handleDocumentContextMenu)
  window.addEventListener('keydown', handleKeydown)
})

watch(
  () => client.activeNav.value,
  (next, previous) => {
    if (next === 'online' && previous !== 'online') {
      if (documentVisible) {
        refreshOnlineData()
      }
      syncPolling()
      return
    }
    if (next !== 'online') {
      syncPolling()
      contextMenu.value = null
      if (messageOpen.value) closeMessagePanel()
    }
  },
)

onUnmounted(() => {
  stopPolling()
  removeVisibilityListener?.()
  removeVisibilityListener = null
  window.clearTimeout(successTimer)
  document.removeEventListener('click', handleDocumentClick)
  document.removeEventListener('contextmenu', handleDocumentContextMenu)
  window.removeEventListener('keydown', handleKeydown)
})
</script>

<template>
  <section class="online-page" aria-label="联机">
    <header class="online-head">
      <nav class="online-tabs" role="tablist" aria-label="联机功能">
        <button
          v-for="item in tabs"
          :key="item.id"
          class="online-tab"
          :class="{ 'is-active': tab === item.id }"
          type="button"
          role="tab"
          :aria-selected="tab === item.id"
          :data-online-tab="item.id"
          @click="selectTab(item.id)"
        >
          <AclIcon :name="item.icon" :size="15" />
          <span>{{ item.label }}</span>
          <span v-if="item.id === 'friends' && friendAttention() > 0" class="online-tab__badge">{{ friendAttention() }}</span>
        </button>
      </nav>

      <div class="online-tools">
        <button
          class="message-bell"
          :class="{ 'is-active': messageOpen }"
          type="button"
          aria-label="消息"
          data-online-message-bell
          @click.stop="toggleMessagePanel"
        >
          <svg viewBox="0 0 24 24" width="17" height="17" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
            <path d="M12 3a6 6 0 0 0-6 6v3.2c0 .9-.3 1.7-.9 2.4L4 16h16l-1.1-1.4a3.7 3.7 0 0 1-.9-2.4V9a6 6 0 0 0-6-6Z" />
            <path d="M9.5 19a2.5 2.5 0 0 0 5 0" />
          </svg>
          <span v-if="unreadCount > 0" class="message-bell__count">{{ unreadCount > 99 ? '99+' : unreadCount }}</span>
        </button>

        <Transition name="message-pop">
          <div v-if="messageOpen" class="message-panel" data-message-panel @click.stop>
          <header class="message-panel__head">
            <strong>联机消息</strong>
            <div class="message-panel__actions">
              <button type="button" :class="{ 'is-active': selectMode }" @click="toggleSelectMode">{{ selectMode ? '取消全选' : '全选' }}</button>
              <button type="button" :disabled="messages.length === 0 || unreadCount === 0" @click="markAllRead">全部已读</button>
              <button type="button" class="is-danger" :disabled="messages.length === 0" @click="deleteAll">全部删除</button>
            </div>
          </header>

          <div v-if="messages.length === 0" class="message-panel__empty">暂无消息</div>
          <div v-else class="message-list">
            <article
              v-for="message in messages"
              :key="message.id"
              class="message-row"
              :class="{ 'is-unread': !message.read, 'is-selected': selectMode && selectedIds.includes(message.id) }"
              data-message-row
              @click="handleMessageClick(message)"
              @contextmenu="openContextMenu($event, message)"
            >
              <span v-if="selectMode" class="message-check" :class="{ 'is-checked': selectedIds.includes(message.id) }" aria-hidden="true">
                <svg viewBox="0 0 16 16" width="11" height="11" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round">
                  <path d="M3.2 8.4 6.4 11.4 12.8 4.8" />
                </svg>
              </span>
              <span class="message-dot" :class="`is-${messageTone(message)}`" aria-hidden="true" />
              <div class="message-copy">
                <div class="message-copy__top">
                  <span class="message-kind">{{ messageTitle(message) }}</span>
                  <span class="message-time">{{ messageTime(message.at) }}</span>
                </div>
                <p>{{ messageText(message) }}</p>
                <div v-if="pendingJoinFor(message) || pendingFriendFor(message)" class="message-inline-actions">
                  <button
                    v-if="pendingFriendFor(message)"
                    type="button"
                    class="message-mini-button"
                    @click.stop="handleFriendRequest(pendingFriendFor(message)!, false, `friend:${pendingFriendFor(message)!.id}`)"
                  >
                    拒绝
                  </button>
                  <button
                    v-if="pendingFriendFor(message)"
                    type="button"
                    class="message-mini-button is-primary"
                    @click.stop="handleFriendRequest(pendingFriendFor(message)!, true, `friend:${pendingFriendFor(message)!.id}`)"
                  >
                    同意
                  </button>
                  <button
                    v-if="pendingJoinFor(message)"
                    type="button"
                    class="message-mini-button"
                    @click.stop="handleJoinRequest(pendingJoinFor(message)!, false, `join:${pendingJoinFor(message)!.id}`)"
                  >
                    拒绝
                  </button>
                  <button
                    v-if="pendingJoinFor(message)"
                    type="button"
                    class="message-mini-button is-primary"
                    @click.stop="handleJoinRequest(pendingJoinFor(message)!, true, `join:${pendingJoinFor(message)!.id}`)"
                  >
                    同意
                  </button>
                </div>
              </div>
              <span v-if="!message.read" class="message-unread-dot" aria-hidden="true" />
            </article>
          </div>

          <footer v-if="selectMode" class="message-panel__foot">
            <button type="button" class="message-delete-selected" :disabled="selectedIds.length === 0" @click="deleteSelected">
              删除所选{{ selectedIds.length > 0 ? ` (${selectedIds.length})` : '' }}
            </button>
          </footer>
          </div>
        </Transition>
      </div>
    </header>

    <div class="online-body" :class="{ 'is-friends': tab === 'friends' }">
      <LobbyPanel v-if="mountedPanels.lobby" v-show="tab === 'lobby'" class="online-panel" :class="{ 'is-active': tab === 'lobby' }" />
      <div v-if="mountedPanels.server" v-show="tab === 'server'" class="online-panel online-server-modes" :class="{ 'is-active': tab === 'server' }">
        <DedicatedServerPanel :visible="tab === 'server'" />
      </div>
      <FriendsPage v-if="mountedPanels.friends" v-show="tab === 'friends'" class="online-panel" :class="{ 'is-active': tab === 'friends' }" :visible="tab === 'friends'" />
    </div>

    <div v-if="miniItems.length > 0" class="mini-stack">
      <article
        v-for="item in miniItems"
        :key="item.id"
        class="mini-card"
        :class="`is-${item.kind}`"
        data-online-mini
      >
        <button class="mini-card__close" type="button" aria-label="关闭" @click="dismissMini(item)">
          <AclIcon name="dismiss_16_regular" :size="12" />
        </button>
        <header class="mini-card__head">
          <span class="mini-card__title">{{ item.title }}</span>
          <span v-if="item.badge" class="mini-card__badge">{{ item.badge }}</span>
        </header>
        <div class="mini-card__body">
          <span v-if="item.kind === 'success'" class="mini-card__avatar is-success" aria-hidden="true">
            <svg viewBox="0 0 20 20" width="15" height="15" fill="none" stroke="currentColor" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round">
              <path d="M4.4 10.4 8.2 14 15.6 6.2" />
            </svg>
          </span>
          <span v-else class="mini-card__avatar" aria-hidden="true">{{ item.initial }}</span>
          <div class="mini-card__copy">
            <strong v-if="item.name">{{ item.name }}</strong>
            <span>{{ item.desc }}</span>
            <span v-if="item.room" class="mini-card__room">房间 {{ item.room }}</span>
          </div>
        </div>
        <p v-if="item.error || miniErrors[item.id]" class="mini-card__error" role="alert">{{ miniErrors[item.id] || item.error }}</p>

        <footer class="mini-card__foot">
          <template v-if="item.kind === 'friend' || item.kind === 'join'">
            <button type="button" class="mini-button" :disabled="miniBusy === item.id" @click="miniRespond(item, false)">拒绝</button>
            <button type="button" class="mini-button is-primary" :disabled="miniBusy === item.id" data-mini-accept @click="miniRespond(item, true)">
              {{ miniBusy === item.id ? '处理中' : '同意' }}
            </button>
          </template>
          <template v-else-if="item.kind === 'invite'">
            <button type="button" class="mini-button" :disabled="miniBusy === item.id" @click="miniInviteAction(item, 'ignore')">忽略</button>
            <button type="button" class="mini-button is-primary" @click="miniInviteAction(item, 'view')">查看</button>
          </template>
          <template v-else-if="item.kind === 'approved_error'">
            <button type="button" class="mini-button" :disabled="miniBusy === item.id" @click="dismissMini(item)">关闭</button>
            <button type="button" class="mini-button is-primary" :disabled="miniBusy === item.id" @click="miniRetry(item)">
              {{ miniBusy === item.id ? '正在进入' : '重新进入' }}
            </button>
          </template>
          <template v-else>
            <button type="button" class="mini-button is-primary" @click="dismissMini(item)">好的</button>
          </template>
        </footer>
      </article>
    </div>

    <OnlineAgreementDialog :open="agreementOpen" :account-id="agreementAccountId" @accepted="handleAgreementAccepted" />

    <div
      v-if="contextMenu"
      class="message-context"
      :style="{ left: `${contextMenu.x}px`, top: `${contextMenu.y}px` }"
      data-message-context
      @click.stop
      @contextmenu.prevent
    >
      <button type="button" @click="deleteContextMessage">删除此消息</button>
    </div>
  </section>
</template>

<style scoped>
.online-page {
  display: flex;
  flex-direction: column;
  height: 100%;
  padding: 8px clamp(22px, 3vw, 40px) 0;
  overflow: hidden;
}

.online-head {
  position: relative;
  display: flex;
  flex: 0 0 auto;
  align-items: center;
  justify-content: space-between;
  padding-bottom: 10px;
}

.online-tabs {
  display: inline-flex;
  gap: 3px;
  padding: 3px;
  border: 1px solid var(--border);
  border-radius: 11px;
  background: var(--surface-2);
}

.online-tab {
  position: relative;
  display: inline-flex;
  align-items: center;
  gap: 6px;
  height: 31px;
  padding: 0 14px;
  border: 0;
  border-radius: 8px;
  background: none;
  color: var(--text-2);
  font: inherit;
  font-size: 12.5px;
  font-weight: 650;
  cursor: pointer;
  transition:
    transform 150ms var(--ease-out),
    background 150ms ease,
    color 150ms ease,
    box-shadow 170ms ease;
}

.online-tab:hover:not(.is-active) {
  color: var(--text);
}

.online-tab.is-active {
  background: var(--surface);
  color: var(--text);
  box-shadow: 0 1px 4px -2px var(--shadow);
}

.online-tab__badge {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  min-width: 15px;
  height: 15px;
  padding: 0 4px;
  border-radius: 999px;
  background: #d14332;
  color: #fff;
  font-size: 9px;
  font-weight: 700;
  line-height: 1;
}

.online-tools {
  position: relative;
  display: flex;
  align-items: center;
}

.message-bell {
  position: relative;
  display: inline-flex;
  width: 34px;
  height: 34px;
  align-items: center;
  justify-content: center;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  color: var(--text-2);
  cursor: pointer;
  transition: background 140ms ease, color 140ms ease, border-color 140ms ease;
}

.message-bell:hover,
.message-bell.is-active {
  border-color: var(--border-strong);
  background: var(--surface-2);
  color: var(--text);
}

.message-bell__count {
  position: absolute;
  top: -6px;
  right: -6px;
  display: inline-flex;
  min-width: 15px;
  height: 15px;
  align-items: center;
  justify-content: center;
  padding: 0 3px;
  border: 1.5px solid var(--surface);
  border-radius: 999px;
  background: #d14332;
  color: #fff;
  font-size: 8.5px;
  font-weight: 750;
  line-height: 1;
  box-sizing: content-box;
}

.message-panel {
  position: absolute;
  top: 42px;
  right: 0;
  z-index: 140;
  display: flex;
  width: 372px;
  max-height: min(490px, calc(100vh - 120px));
  flex-direction: column;
  border: 1px solid var(--border-strong);
  border-radius: 16px;
  background: var(--surface-overlay);
  box-shadow:
    0 26px 60px -28px rgba(8, 20, 12, 0.46),
    0 6px 16px -12px var(--shadow);
  overflow: hidden;
}

.message-panel__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  padding: 12px 12px 10px 14px;
  border-bottom: 1px solid var(--border);
}

.message-panel__head strong {
  color: var(--text);
  font-size: 13px;
  font-weight: 720;
  white-space: nowrap;
}

.message-panel__actions {
  display: flex;
  align-items: center;
  gap: 2px;
}

.message-panel__actions button {
  height: 24px;
  padding: 0 6px;
  border: 0;
  border-radius: 6px;
  background: none;
  color: var(--text-2);
  font: inherit;
  font-size: 10.5px;
  font-weight: 620;
  white-space: nowrap;
  cursor: pointer;
}

.message-panel__actions button:hover:not(:disabled),
.message-panel__actions button.is-active {
  background: var(--surface-2);
  color: var(--text);
}

.message-panel__actions button.is-active {
  color: var(--accent-strong);
}

.message-panel__actions button.is-danger:hover:not(:disabled) {
  background: var(--danger-soft);
  color: var(--danger);
}

.message-panel__actions button:disabled {
  opacity: 0.38;
  cursor: default;
}

.message-panel__empty {
  padding: 42px 16px;
  color: var(--text-3);
  font-size: 12px;
  text-align: center;
}

.message-list {
  flex: 1;
  min-height: 0;
  overflow: auto;
  padding: 5px;
}

.message-row {
  position: relative;
  display: flex;
  align-items: flex-start;
  gap: 9px;
  padding: 9px 9px 9px 8px;
  border-radius: 10px;
  cursor: default;
  transition: background 120ms ease;
}

.message-row:hover {
  background: var(--surface-2);
}

.message-row.is-selected {
  background: var(--accent-soft);
}

.message-check {
  display: inline-flex;
  width: 16px;
  height: 16px;
  align-items: center;
  justify-content: center;
  margin-top: 1px;
  border: 1.5px solid var(--border-strong);
  border-radius: 5px;
  background: var(--surface);
  color: transparent;
  transition: background 120ms ease, border-color 120ms ease, color 120ms ease;
}

.message-check.is-checked {
  border-color: var(--accent);
  background: var(--accent);
  color: var(--accent-contrast);
}

.message-dot {
  width: 8px;
  height: 8px;
  margin-top: 5px;
  border-radius: 50%;
  background: var(--text-3);
}

.message-dot.is-join {
  background: var(--accent);
}

.message-dot.is-friend {
  background: #4b8fd6;
}

.message-dot.is-invite {
  background: #d09a3b;
}

.message-dot.is-muted {
  background: #b58a86;
}

.message-copy {
  flex: 1;
  min-width: 0;
}

.message-copy__top {
  display: flex;
  align-items: baseline;
  justify-content: space-between;
  gap: 8px;
}

.message-kind {
  color: var(--text);
  font-size: 11.5px;
  font-weight: 700;
}

.message-time {
  flex: 0 0 auto;
  color: var(--text-3);
  font-size: 9.5px;
}

.message-copy p {
  margin: 3px 0 0;
  color: var(--text-2);
  font-size: 11.5px;
  line-height: 1.45;
}

.message-row.is-unread .message-copy p {
  color: var(--text);
}

.message-unread-dot {
  width: 6px;
  height: 6px;
  margin-top: 5px;
  border-radius: 50%;
  background: #d14332;
}

.message-inline-actions {
  display: flex;
  gap: 5px;
  margin-top: 7px;
}

.message-mini-button {
  height: 24px;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: 7px;
  background: var(--surface);
  color: var(--text-2);
  font: inherit;
  font-size: 10.5px;
  font-weight: 650;
  cursor: pointer;
}

.message-mini-button.is-primary {
  border-color: var(--accent);
  background: var(--accent);
  color: var(--accent-contrast);
}

.message-panel__foot {
  display: flex;
  justify-content: flex-end;
  padding: 9px 12px 11px;
  border-top: 1px solid var(--border);
}

.message-delete-selected {
  height: 29px;
  padding: 0 14px;
  border: 0;
  border-radius: 8px;
  background: var(--danger);
  color: #fff;
  font: inherit;
  font-size: 11px;
  font-weight: 680;
  cursor: pointer;
}

.message-delete-selected:disabled {
  opacity: 0.4;
  cursor: default;
}

.message-context {
  position: fixed;
  z-index: 220;
  padding: 4px;
  border: 1px solid var(--border-strong);
  border-radius: 9px;
  background: var(--surface-overlay);
  box-shadow: 0 14px 32px -16px rgba(8, 20, 12, 0.5);
}

.message-context button {
  display: block;
  width: 100%;
  height: 30px;
  padding: 0 12px;
  border: 0;
  border-radius: 6px;
  background: none;
  color: var(--danger);
  font: inherit;
  font-size: 11.5px;
  font-weight: 650;
  text-align: left;
  white-space: nowrap;
  cursor: pointer;
}

.message-context button:hover {
  background: var(--danger-soft);
}

.mini-stack {
  position: fixed;
  right: 18px;
  bottom: 86px;
  z-index: 90;
  display: flex;
  width: 304px;
  flex-direction: column;
  gap: 8px;
  pointer-events: none;
}

.mini-card {
  position: relative;
  padding: 11px 12px 11px;
  border: 1px solid var(--border-strong);
  border-radius: 14px;
  background: var(--surface-overlay);
  box-shadow:
    0 18px 38px -20px rgba(8, 20, 12, 0.42),
    0 4px 12px -8px var(--shadow);
  pointer-events: auto;
  animation: mini-in 200ms cubic-bezier(0.22, 1, 0.36, 1);
}

.mini-card__close {
  position: absolute;
  top: 8px;
  right: 8px;
  display: inline-flex;
  width: 22px;
  height: 22px;
  align-items: center;
  justify-content: center;
  border: 0;
  border-radius: 6px;
  background: none;
  color: var(--text-3);
  cursor: pointer;
}

.mini-card__close:hover {
  background: var(--surface-2);
  color: var(--text);
}

.mini-card__head {
  display: flex;
  align-items: center;
  gap: 6px;
  padding-right: 24px;
}

.mini-card__title {
  color: var(--text);
  font-size: 12px;
  font-weight: 720;
}

.mini-card__badge {
  display: inline-flex;
  height: 17px;
  align-items: center;
  padding: 0 5px;
  border-radius: 5px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 9px;
  font-weight: 700;
}

.mini-card__body {
  display: flex;
  align-items: center;
  gap: 9px;
  margin-top: 8px;
}

.mini-card__avatar {
  display: inline-flex;
  width: 34px;
  height: 34px;
  flex: 0 0 auto;
  align-items: center;
  justify-content: center;
  border-radius: 50%;
  background: linear-gradient(145deg, #dce9e0, #c7dacd);
  color: #385343;
  font-size: 13px;
  font-weight: 760;
}

.mini-card__avatar.is-success {
  background: var(--accent);
  color: var(--accent-contrast);
}

.mini-card__copy {
  display: flex;
  min-width: 0;
  flex-direction: column;
  gap: 1px;
}

.mini-card__copy strong {
  overflow: hidden;
  color: var(--text);
  font-size: 12.5px;
  font-weight: 700;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.mini-card__copy span {
  overflow: hidden;
  color: var(--text-2);
  font-size: 10.5px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.mini-card__copy .mini-card__room {
  color: var(--text-3);
  font-size: 9.5px;
}

.mini-card__error {
  margin: 8px 0 0;
  padding: 6px 8px;
  border-radius: 7px;
  background: var(--danger-soft);
  color: var(--danger);
  font-size: 10px;
  line-height: 1.4;
}

.mini-card__foot {
  display: flex;
  justify-content: flex-end;
  gap: 6px;
  margin-top: 10px;
}

.mini-button {
  height: 28px;
  min-width: 54px;
  padding: 0 12px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  color: var(--text-2);
  font: inherit;
  font-size: 11px;
  font-weight: 660;
  cursor: pointer;
}

.mini-button:hover:not(:disabled) {
  background: var(--surface-2);
  color: var(--text);
}

.mini-button.is-primary {
  border-color: var(--accent);
  background: var(--accent);
  color: var(--accent-contrast);
}

.mini-button.is-primary:hover:not(:disabled) {
  background: var(--accent-strong);
  color: var(--accent-contrast);
}

.mini-button:disabled {
  opacity: 0.55;
  cursor: default;
}

@keyframes mini-in {
  from {
    opacity: 0;
    transform: translateY(10px) scale(0.98);
  }

  to {
    opacity: 1;
    transform: translateY(0) scale(1);
  }
}

.online-body {
  flex: 1;
  min-height: 0;
}

.online-panel.is-active {
  animation: online-panel-in 280ms var(--ease-out);
}

@keyframes online-panel-in {
  from {
    opacity: 0;
    transform: translate3d(0, -14px, 0) scale(0.992);
  }
  to {
    opacity: 1;
    transform: translate3d(0, 0, 0) scale(1);
  }
}

.online-server-modes {
  display: flex;
  flex-direction: column;
  height: 100%;
  min-height: 0;
}
.online-server-switch {
  display: inline-flex;
  align-self: flex-start;
  gap: 4px;
  margin: 0 0 8px;
  padding: 3px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  flex: 0 0 auto;
}
.online-server-switch button {
  height: 28px;
  padding: 0 12px;
  border: 0;
  border-radius: 8px;
  background: transparent;
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 650;
  cursor: pointer;
}
.online-server-switch button.is-active {
  background: var(--accent-soft);
  color: var(--accent-strong);
}
.online-server-modes > :deep(.dedicated-panel),
.online-server-modes > :deep(.server-panel) {
  flex: 1 1 auto;
  min-height: 0;
}

.online-body > :deep(.lobby),
.online-body > :deep(.server-panel) {
  margin: 0 calc(clamp(22px, 3vw, 40px) * -1);
}

.online-body.is-friends {
  height: 100%;
  overflow: hidden;
}

.online-body.is-friends :deep(.friends-page) {
  padding: 0;
}

.online-body.is-friends :deep(.friends-head__title h1) {
  display: none;
}

.online-body.is-friends :deep(.friends-head) {
  align-items: center;
}

.message-pop-enter-active {
  transition:
    opacity 140ms ease,
    transform 160ms var(--ease-out);
}

.message-pop-leave-active {
  transition:
    opacity 100ms ease,
    transform 100ms ease;
}

.message-pop-enter-from,
.message-pop-leave-to {
  opacity: 0;
  transform: translate3d(0, -5px, 0) scale(0.985);
}

@media (max-width: 900px) {
  .message-panel {
    width: min(346px, calc(100vw - 56px));
  }
}
</style>