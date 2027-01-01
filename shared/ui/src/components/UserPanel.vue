<script setup lang="ts">
import { computed, nextTick, onBeforeUnmount, onMounted, ref, watch } from 'vue'
import { useAclClient, type SkinInfo } from '../composables/useAclClient'
import AclIcon from './AclIcon.vue'
import SkinFace from './SkinFace.vue'
import MicrosoftDeviceDialog from './MicrosoftDeviceDialog.vue'
import { useMicrosoftDeviceLogin } from '../composables/useMicrosoftDeviceLogin'

const client = useAclClient()
const group = client.accountGroup
const panelOpen = client.accountPanelOpen
const noticeVisible = ref(false)
const noticeText = ref('')
const noticeError = ref(false)
const microsoftDevice = useMicrosoftDeviceLogin()
const authBusy = computed(() => microsoftDevice.starting.value)
const signOutBusy = ref(false)
const signOutOpen = ref(false)
const signOutCancelButton = ref<HTMLButtonElement | null>(null)
const accountActionId = ref('')
let signOutPreviousFocus: HTMLElement | null = null
const offlineDraft = ref(client.config.value.offlineUsername || 'Player')
const offlineError = ref('')
const offlineBusy = ref(false)

const microsoft = computed(() => client.accounts.value.microsoft)
const linked = computed(() => microsoft.value.linked)
const bedrockActive = computed(() => client.currentEdition.value === 'bedrock')
let restoreOfflineGroup = false
watch(
  [bedrockActive, group],
  ([isBedrock, currentGroup]) => {
    if (isBedrock) {
      if (currentGroup === 'offline') {
        restoreOfflineGroup = true
        group.value = 'official'
      }
    } else if (restoreOfflineGroup) {
      restoreOfflineGroup = false
      group.value = 'offline'
    }
  },
  { immediate: true },
)
function selectOfflineGroup(): void {
  if (bedrockActive.value) {
    return
  }
  group.value = 'offline'
}
const accountName = computed(() => microsoft.value.account.name ?? '微软账号')
type SavedProfile = { id: string; name: string; active: boolean; bedrockOwned?: boolean; skinFace?: string }
const savedProfiles = computed<SavedProfile[]>(() => microsoft.value.profiles ?? [])
const sortedProfiles = computed(() => {
  const activeProfiles: SavedProfile[] = []
  const otherProfiles: SavedProfile[] = []
  for (const profile of savedProfiles.value) {
    if (profile.active) {
      activeProfiles.push(profile)
    } else {
      otherProfiles.push(profile)
    }
  }
  return [...activeProfiles, ...otherProfiles]
})
const heading = computed(() => {
  if (group.value === 'offline') {
    return client.config.value.offlineUsername || 'Player'
  }
  return linked.value ? accountName.value : '尚未登录'
})
const subline = computed(() => {
  if (group.value === 'offline') {
    return '离线模式'
  }
  return linked.value ? '微软账号' : '未登录正版账号'
})
const panelTitle = computed(() => (group.value === 'official' ? '正版账号' : '离线账号'))
const emptyTitle = '未登录正版账号'

function profileSkin(profile: SavedProfile): SkinInfo | null {
  const face = profile.skinFace || (profile.active && client.currentSkin.value.source === 'microsoft' ? client.currentSkin.value.texture : '')
  if (!face) {
    return null
  }
  return {
    id: `microsoft-${profile.id}`,
    name: profile.name,
    model: 'wide',
    face,
    texture: face,
    source: 'microsoft',
    sourceLabel: '微软账号',
    editable: false,
  }
}

const profileRows = computed(() =>
  sortedProfiles.value.map((profile) => ({
    profile,
    skin: profileSkin(profile),
  })),
)

async function switchAccount(profile: SavedProfile): Promise<void> {
  if (accountActionId.value || profile.active) {
    return
  }
  accountActionId.value = profile.id
  try {
    const result = await client.switchMicrosoftAccount(profile.id)
    showNotice(result.message, !result.ok)
    if (result.ok) {
      group.value = 'official'
    }
  } finally {
    accountActionId.value = ''
  }
}

async function removeAccount(profile: SavedProfile): Promise<void> {
  if (accountActionId.value) {
    return
  }
  accountActionId.value = profile.id
  try {
    const result = await client.removeMicrosoftAccount(profile.id)
    showNotice(result.message, !result.ok)
  } finally {
    accountActionId.value = ''
  }
}

function requestRemove(profile: SavedProfile): void {
  if (signOutBusy.value || accountActionId.value) {
    return
  }
  if (profile.active) {
    signOutOpen.value = true
    return
  }
  void removeAccount(profile)
}

function cancelSignOut(): void {
  if (signOutBusy.value) {
    return
  }
  signOutOpen.value = false
}

function handleSignOutKeydown(event: KeyboardEvent): void {
  if (event.key === 'Escape' && signOutOpen.value) {
    cancelSignOut()
  }
}

function showNotice(message: string, isError = false): void {
  noticeText.value = message
  noticeError.value = isError
  noticeVisible.value = message.length > 0
}

async function startLogin(): Promise<void> {
  if (authBusy.value || microsoftDevice.open.value) {
    return
  }
  if (group.value !== 'official') {
    return
  }
  if (!client.isOnline.value) {
    showNotice('当前无网络', true)
    return
  }
  showNotice('')
  await microsoftDevice.start(() => {
    if (group.value === 'official') {
      group.value = 'official'
    }
    showNotice('已登录微软账号')
  })
  if (microsoftDevice.error.value && !microsoftDevice.open.value) {
    showNotice(microsoftDevice.error.value, true)
  }
}

async function handleAdd(): Promise<void> {
  if (group.value !== 'official') {
    return
  }
  if (savedProfiles.value.length >= 10) {
    showNotice('最多支持10个账户管理', true)
    return
  }
  await startLogin()
}

async function saveOfflineName(): Promise<void> {
  offlineError.value = ''
  const value = offlineDraft.value.trim()
  if (!/^[A-Za-z0-9_\u3400-\u4dbf\u4e00-\u9fff]{3,16}$/.test(value)) {
    offlineError.value = '3 至 16 位中文、字母、数字或下划线'
    return
  }
  offlineBusy.value = true
  try {
    await client.updateConfig({ offlineUsername: value })
    showNotice('已保存')
  } catch (cause) {
    offlineError.value = cause instanceof Error ? cause.message : String(cause)
  } finally {
    offlineBusy.value = false
  }
}

watch(
  () => client.config.value.offlineUsername,
  (value) => {
    if (value) {
      offlineDraft.value = value
    }
  },
)

async function confirmSignOut(): Promise<void> {
  if (signOutBusy.value) {
    return
  }
  signOutBusy.value = true
  try {
    const result = await client.signOutMicrosoft()
    signOutOpen.value = false
    showNotice(result.message, !result.ok)
  } catch (cause) {
    signOutOpen.value = false
    showNotice(cause instanceof Error ? cause.message : '退出失败', true)
  } finally {
    signOutBusy.value = false
  }
}

watch(
  signOutOpen,
  async (open) => {
    if (open) {
      signOutPreviousFocus = document.activeElement instanceof HTMLElement ? document.activeElement : null
      await nextTick()
      signOutCancelButton.value?.focus()
    } else if (signOutPreviousFocus) {
      signOutPreviousFocus.focus()
      signOutPreviousFocus = null
    }
  },
)

watch(group, () => {
  signOutOpen.value = false
  showNotice('')
  if (group.value !== 'official' && microsoftDevice.open.value) {
    microsoftDevice.cancel()
  }
})

onMounted(() => {
  window.addEventListener('keydown', handleSignOutKeydown)
})

onBeforeUnmount(() => {
  window.removeEventListener('keydown', handleSignOutKeydown)
  if (microsoftDevice.open.value) {
    microsoftDevice.cancel()
  }
})
</script>

<template>
  <section class="user-panel" aria-label="用户与账号">
    <div class="auth-switch" :class="{ 'is-bedrock': bedrockActive }" role="group" aria-label="账号类型" data-account-switch>
      <button
        class="auth-switch__option"
        :class="{ 'is-active': group === 'official' }"
        type="button"
        :aria-pressed="group === 'official'"
        @click="group = 'official'"
      >
        微软
      </button>
      <span class="auth-switch__slot">
        <button
          class="auth-switch__option"
          :class="{ 'is-active': group === 'offline' && !bedrockActive, 'is-disabled': bedrockActive }"
          type="button"
          :aria-pressed="group === 'offline' && !bedrockActive"
          :disabled="bedrockActive"
          :aria-disabled="bedrockActive"
          :title="bedrockActive ? '基岩版仅支持微软正版账号' : undefined"
          data-offline-account-option
          @click="selectOfflineGroup"
        >
          离线
        </button>
      </span>
    </div>

    <div class="user-row">
      <button class="user-row__avatar" type="button" aria-label="打开皮肤库" @click="client.navigate('skins')">
        <SkinFace class="user-row__avatar-image" :skin="client.currentSkin.value" />
        <span class="user-row__avatar-hover" aria-hidden="true">
          <AclIcon name="person_24_regular" :size="19" />
        </span>
      </button>
      <div class="user-row__copy">
        <p class="user-row__name">{{ heading }}</p>
        <p class="user-row__meta">{{ subline }}</p>
      </div>
    </div>

    <button
      class="chevron-button"
      type="button"
      :aria-expanded="panelOpen"
      aria-controls="account-panel"
      :aria-label="panelOpen ? '收起账号面板' : '展开账号面板'"
      @click="panelOpen = !panelOpen"
    >
      <AclIcon name="chevron_down_20_regular" :size="13" />
    </button>

    <Transition name="account-panel">
      <div v-if="panelOpen" id="account-panel" class="account-panel">
        <div class="account-panel__head">
          <div>
            <p class="account-panel__title">账号管理</p>
            <p class="account-panel__subtitle">{{ panelTitle }}</p>
          </div>
          <button v-if="group !== 'offline'" class="account-panel__add" type="button" aria-label="添加账号" :disabled="authBusy || microsoftDevice.open.value" @click="handleAdd">
            <AclIcon name="add_20_regular" :size="18" />
          </button>
        </div>

        <TransitionGroup
          v-if="group === 'official' && profileRows.length > 0"
          name="account-profile"
          tag="div"
          class="account-profiles"
          :class="{ 'is-scroll': profileRows.length > 5 }"
        >
          <div
            v-for="row in profileRows"
            :key="row.profile.id"
            class="account-profile"
            :class="{ 'is-active': row.profile.active }"
          >
            <span class="account-profile__avatar">
              <SkinFace v-if="row.skin" :skin="row.skin" />
              <span v-else class="account-profile__mark">{{ row.profile.name.slice(0, 1).toUpperCase() }}</span>
            </span>
            <div class="account-profile__copy">
              <strong>{{ row.profile.name }}</strong>
            </div>
            <span v-if="row.profile.active" class="account-profile__current">当前账户</span>
            <button
              v-else
              class="account-profile__switch"
              type="button"
              :disabled="accountActionId === row.profile.id"
              @click="switchAccount(row.profile)"
            >
              {{ accountActionId === row.profile.id ? '切换中' : '切换' }}
            </button>
            <button
              class="account-profile__remove"
              type="button"
              :disabled="accountActionId === row.profile.id || (row.profile.active && signOutBusy)"
              :aria-label="row.profile.active ? '退出微软账号' : '移除账号'"
              @click="requestRemove(row.profile)"
            >
              <AclIcon name="dismiss_16_regular" :size="13" />
            </button>
          </div>
        </TransitionGroup>

        <div v-else-if="group === 'official'" class="account-panel__empty">
          <span class="account-panel__empty-mark">
            <AclIcon name="person_24_regular" :size="20" />
          </span>
          <p class="account-panel__empty-title">{{ emptyTitle }}</p>
          <button class="account-panel__primary" type="button" :disabled="authBusy" @click="startLogin">
            <AclIcon name="person_24_regular" :size="14" />
            <span>{{ authBusy ? '正在打开登录页' : '使用浏览器登录微软账号' }}</span>
          </button>
        </div>

        <form v-else class="offline-panel-form" @submit.prevent="saveOfflineName">
          <label class="offline-panel-field">
            <span>离线用户名</span>
            <input
              v-model="offlineDraft"
              data-offline-username
              type="text"
              maxlength="16"
              spellcheck="false"
              placeholder="3 至 16 位中文、字母、数字或下划线"
            />
          </label>
          <p v-if="offlineError" class="offline-panel-error" role="alert">{{ offlineError }}</p>
          <button class="account-panel__primary" type="submit" :disabled="offlineBusy">
            <span>{{ offlineBusy ? '保存中' : '保存离线用户名' }}</span>
          </button>
        </form>

        <Transition name="account-notice">
          <div v-if="noticeVisible" class="account-panel__notice" :class="{ 'is-error': noticeError }" role="status">
            <AclIcon name="info_16_regular" :size="15" />
            <span>{{ noticeText }}</span>
          </div>
        </Transition>
      </div>
    </Transition>

    <Teleport to="body">
      <Transition name="signout-confirm">
        <div
          v-if="signOutOpen"
          class="signout-confirm"
          :class="{ 'is-static': client.config.value.animationsEnabled === false }"
          @mousedown.self="cancelSignOut"
        >
          <div
            class="signout-confirm__panel"
            role="alertdialog"
            aria-modal="true"
            aria-labelledby="signout-confirm-title"
            aria-describedby="signout-confirm-message"
          >
            <span class="signout-confirm__icon" aria-hidden="true">
              <AclIcon name="dismiss_16_regular" :size="17" />
            </span>
            <p id="signout-confirm-title" class="signout-confirm__title">退出微软账号</p>
            <p id="signout-confirm-message" class="signout-confirm__message">此操作将会退出您的微软账号，是否继续？</p>
            <div class="signout-confirm__actions">
              <button ref="signOutCancelButton" class="signout-confirm__cancel" type="button" :disabled="signOutBusy" @click="cancelSignOut">
                取消
              </button>
              <button class="signout-confirm__confirm" type="button" :disabled="signOutBusy" @click="confirmSignOut">
                {{ signOutBusy ? '退出中' : '退出' }}
              </button>
            </div>
          </div>
        </div>
      </Transition>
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
.account-profiles {
  position: relative;
  display: flex;
  flex-direction: column;
  gap: 6px;
  margin-top: 12px;
}

.account-profiles.is-scroll {
  max-height: 316px;
  padding-right: 2px;
  overflow-x: hidden;
  overflow-y: auto;
  scrollbar-gutter: stable;
}

.account-profile {
  display: flex;
  align-items: center;
  gap: 10px;
  min-height: 52px;
  padding: 7px 8px 7px 9px;
  border: 1px solid var(--border);
  border-radius: 11px;
  background: var(--surface-2);
  transition:
    border-color 220ms ease,
    background 220ms ease,
    box-shadow 220ms ease;
  will-change: transform;
}

.account-profile.is-active {
  border-color: color-mix(in srgb, var(--accent) 44%, var(--border));
  background: color-mix(in srgb, var(--accent-soft) 72%, var(--surface));
  box-shadow: inset 0 0 0 1px color-mix(in srgb, var(--accent) 10%, transparent);
}

.account-profile__avatar {
  display: inline-flex;
  flex: 0 0 36px;
  align-items: center;
  justify-content: center;
  width: 36px;
  height: 36px;
  overflow: hidden;
  border: 1px solid var(--border-strong);
  border-radius: 8px;
  background: var(--surface);
}

.account-profile.is-active .account-profile__avatar {
  border-color: color-mix(in srgb, var(--accent) 32%, var(--border-strong));
}

.account-profile__avatar :deep(.skin-face) {
  width: 100%;
  height: 100%;
}

.account-profile__mark {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 100%;
  height: 100%;
  background: var(--surface);
  color: var(--accent-strong);
  font-size: 13px;
  font-weight: 760;
}

.account-profile__copy {
  flex: 1;
  min-width: 0;
}

.account-profile__copy strong {
  display: block;
  overflow: hidden;
  color: var(--text);
  font-size: 13px;
  font-weight: 680;
  letter-spacing: -0.01em;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.account-profile__current {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  justify-content: center;
  height: 26px;
  padding: 0 9px;
  border-radius: 7px;
  background: color-mix(in srgb, var(--accent) 12%, var(--surface));
  color: var(--accent-strong);
  font-size: 10.5px;
  font-weight: 680;
  letter-spacing: 0.01em;
  white-space: nowrap;
}

.account-profile__switch {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  justify-content: center;
  min-width: 50px;
  height: 26px;
  padding: 0 9px;
  border: 1px solid var(--border);
  border-radius: 7px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 11px;
  font-weight: 640;
  transition:
    background 150ms ease,
    color 150ms ease,
    border-color 150ms ease,
    transform 120ms ease;
}

.account-profile__switch:hover:not(:disabled) {
  border-color: color-mix(in srgb, var(--accent) 38%, var(--border));
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.account-profile__switch:active:not(:disabled) {
  transform: scale(0.96);
}

.account-profile__switch:disabled {
  opacity: 0.55;
}

.account-profile__remove {
  display: inline-flex;
  flex: 0 0 26px;
  align-items: center;
  justify-content: center;
  width: 26px;
  height: 26px;
  border-radius: 7px;
  color: var(--text-3);
  transition:
    background 150ms ease,
    color 150ms ease,
    transform 120ms ease;
}

.account-profile__remove:hover:not(:disabled) {
  background: var(--danger-soft);
  color: var(--danger);
}

.account-profile__remove:active:not(:disabled) {
  transform: scale(0.92);
}

.account-profile__remove:disabled {
  opacity: 0.45;
}

.account-profile-move,
.account-profile-enter-active,
.account-profile-leave-active {
  transition:
    transform 300ms cubic-bezier(0.22, 0.8, 0.24, 1),
    opacity 200ms ease;
}

.account-profile-enter-from,
.account-profile-leave-to {
  opacity: 0;
  transform: translateY(-6px) scale(0.98);
}

.account-profile-leave-active {
  position: absolute;
  right: 0;
  left: 0;
  pointer-events: none;
}

.account-notice-enter-active,
.account-notice-leave-active {
  transition:
    opacity 160ms ease,
    transform 190ms cubic-bezier(0.22, 0.8, 0.24, 1);
}

.account-notice-enter-from,
.account-notice-leave-to {
  opacity: 0;
  transform: translateY(-4px);
}

.signout-confirm {
  position: fixed;
  inset: 0;
  z-index: 120;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 24px;
  background: color-mix(in srgb, #0b130d 36%, transparent);
}

.signout-confirm__panel {
  display: flex;
  flex-direction: column;
  align-items: center;
  width: 296px;
  max-width: 100%;
  padding: 18px 18px 16px;
  border: 1px solid var(--border-strong);
  border-radius: 14px;
  background: var(--surface-overlay);
  box-shadow:
    0 26px 58px -26px rgba(5, 12, 7, 0.5),
    0 6px 16px -10px rgba(5, 12, 7, 0.2);
  text-align: center;
}

.signout-confirm__icon {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 38px;
  height: 38px;
  border-radius: 50%;
  background: var(--danger-soft);
  color: var(--danger);
}

.signout-confirm__title {
  margin-top: 11px;
  color: var(--text);
  font-size: 14px;
  font-weight: 700;
  letter-spacing: -0.01em;
}

.signout-confirm__message {
  margin-top: 6px;
  color: color-mix(in srgb, var(--danger) 88%, var(--text));
  font-size: 12.5px;
  font-weight: 560;
  line-height: 1.65;
}

.signout-confirm__actions {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 8px;
  width: 100%;
  margin-top: 16px;
}

.signout-confirm__cancel,
.signout-confirm__confirm {
  height: 34px;
  border-radius: 9px;
  font-size: 12px;
  font-weight: 660;
  transition:
    background 150ms ease,
    border-color 150ms ease,
    color 150ms ease,
    transform 120ms ease;
}

.signout-confirm__cancel {
  border: 1px solid var(--border);
  background: var(--surface);
  color: var(--text-2);
}

.signout-confirm__cancel:hover:not(:disabled) {
  background: var(--surface-2);
  color: var(--text);
}

.signout-confirm__confirm {
  border: 1px solid color-mix(in srgb, var(--danger) 24%, transparent);
  background: color-mix(in srgb, var(--danger) 11%, var(--surface));
  color: var(--danger);
}

.signout-confirm__confirm:hover:not(:disabled) {
  border-color: color-mix(in srgb, var(--danger) 34%, transparent);
  background: color-mix(in srgb, var(--danger) 17%, var(--surface));
}

.signout-confirm__cancel:active:not(:disabled),
.signout-confirm__confirm:active:not(:disabled) {
  transform: scale(0.97);
}

.signout-confirm__cancel:disabled,
.signout-confirm__confirm:disabled {
  opacity: 0.55;
}

.signout-confirm-enter-active,
.signout-confirm-leave-active {
  transition: opacity 170ms ease;
}

.signout-confirm-enter-active .signout-confirm__panel {
  transition: transform 240ms cubic-bezier(0.22, 0.8, 0.24, 1);
}

.signout-confirm-leave-active .signout-confirm__panel {
  transition: transform 140ms ease;
}

.signout-confirm-enter-from,
.signout-confirm-leave-to {
  opacity: 0;
}

.signout-confirm-enter-from .signout-confirm__panel {
  transform: translateY(8px) scale(0.96);
}

.signout-confirm-leave-to .signout-confirm__panel {
  transform: scale(0.985);
}

.signout-confirm.is-static,
.signout-confirm.is-static .signout-confirm__panel {
  transition: none !important;
}

@media (prefers-reduced-motion: reduce) {
  .signout-confirm-enter-active,
  .signout-confirm-leave-active,
  .signout-confirm-enter-active .signout-confirm__panel,
  .signout-confirm-leave-active .signout-confirm__panel {
    transition: none;
  }
}

.user-panel {
  position: relative;
  z-index: 20;
  width: 100%;
  max-width: 320px;
  justify-self: start;
}

.auth-switch {
  position: relative;
  display: inline-flex;
  align-items: stretch;
  width: auto;
  height: 32px;
  padding: 3px;
  margin-bottom: 15px;
  border-radius: 11px;
  background: var(--segmented-bg);
  box-shadow: inset 0 0 0 1px var(--border);
  overflow: hidden;
  transition: box-shadow 220ms ease;
}

.auth-switch__slot {
  position: relative;
  display: inline-flex;
  flex: 0 0 auto;
  max-width: 84px;
  overflow: hidden;
  opacity: 1;
  transform: translateX(0) scaleX(1);
  transform-origin: left center;
  transition: max-width 360ms cubic-bezier(0.32, 0.72, 0, 1), opacity 220ms ease,
    transform 360ms cubic-bezier(0.32, 0.72, 0, 1), margin-left 360ms cubic-bezier(0.32, 0.72, 0, 1);
}

.auth-switch__slot.is-collapsed {
  max-width: 0;
  margin-left: -3px;
  opacity: 0;
  pointer-events: none;
  transform: translateX(-16px) scaleX(0.72);
}

.auth-switch__slot .auth-switch__option {
  flex: 0 0 84px;
  width: 84px;
}

.auth-switch__option {
  position: relative;
  z-index: 1;
  flex: 0 0 84px;
  width: 84px;
  height: 26px;
  border-radius: 8px;
  background: transparent;
  color: var(--text-2);
  font-size: 12.5px;
  font-weight: 600;
  transform: scale(1);
  transition: color 160ms ease, background-color 160ms ease, box-shadow 160ms ease, transform 160ms ease;
}

.auth-switch__option.is-active {
  background: var(--segmented-thumb);
  box-shadow: 0 3px 8px -3px var(--shadow);
  color: var(--accent-strong);
  font-weight: 700;
  transform: scale(1.02);
}

.auth-switch__option.is-disabled,
.auth-switch__option:disabled {
  background: transparent;
  box-shadow: none;
  color: var(--text-3);
  cursor: not-allowed;
  opacity: 0.45;
  transform: none;
}

.auth-switch__option.is-disabled:active,
.auth-switch__option:disabled:active {
  transform: none;
}

.auth-switch__option:active {
  transform: scale(0.98);
}

.user-row {
  display: flex;
  align-items: center;
  gap: 13px;
  min-width: 0;
}

.user-row__avatar {
  position: relative;
  flex: 0 0 40px;
  width: 40px;
  height: 40px;
  padding: 0;
  overflow: hidden;
  border: 0;
  border-radius: 9px;
  background: var(--surface);
  box-shadow:
    inset 0 0 0 1px var(--border-strong),
    0 6px 14px -8px var(--shadow);
  cursor: pointer;
  transition: transform 180ms cubic-bezier(0.22, 0.8, 0.24, 1), box-shadow 180ms ease;
}

.user-row__avatar:hover {
  transform: translateY(-1px) scale(1.04);
  box-shadow:
    inset 0 0 0 1px var(--border-strong),
    0 9px 18px -8px var(--shadow);
}

.user-row__avatar-hover {
  position: absolute;
  inset: 0;
  display: flex;
  align-items: center;
  justify-content: center;
  background: rgba(14, 20, 16, 0.56);
  color: #fff;
  opacity: 0;
  transition: opacity 150ms ease;
}

.user-row__avatar:hover .user-row__avatar-hover,
.user-row__avatar:focus-visible .user-row__avatar-hover {
  opacity: 1;
}

.user-row__avatar-image {
  width: 100%;
  height: 100%;
  pointer-events: none;
}

.user-row__copy {
  min-width: 0;
}

.user-row__name {
  overflow: hidden;
  font-family: var(--font-display);
  font-size: 21px;
  font-weight: 760;
  line-height: 1.2;
  letter-spacing: -0.028em;
  color: var(--text);
  text-overflow: ellipsis;
  white-space: nowrap;
}

.user-row__meta {
  margin-top: 4px;
  color: var(--text-3);
  font-size: 11.5px;
  font-weight: 500;
  letter-spacing: 0.01em;
}

.chevron-button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 40px;
  height: 22px;
  margin-top: 7px;
  border-radius: 8px;
  color: var(--text-3);
  transition:
    transform 140ms ease,
    background 140ms ease;
}

.chevron-button .acl-icon {
  transition: transform 190ms cubic-bezier(0.22, 0.8, 0.24, 1);
}

.chevron-button[aria-expanded="true"] .acl-icon {
  transform: rotate(180deg);
}

.chevron-button:hover {
  background: var(--surface);
  color: var(--text);
}

.chevron-button:active {
  transform: scale(0.94);
}

.account-panel {
  position: absolute;
  top: calc(100% + 10px);
  left: 0;
  width: 330px;
  padding: 16px;
  border: 1px solid var(--border);
  border-radius: 17px;
  background: var(--surface);
  box-shadow:
    0 26px 55px -24px var(--shadow),
    0 6px 16px -10px var(--shadow-soft);
  transform-origin: top left;
}

.account-panel-enter-active,
.account-panel-leave-active {
  transition:
    opacity 180ms ease,
    transform 180ms cubic-bezier(0.22, 0.8, 0.24, 1);
}

.account-panel-enter-from,
.account-panel-leave-to {
  opacity: 0;
  transform: translateY(-7px) scale(0.975);
}

.account-panel__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
}

.account-panel__title {
  color: var(--text);
  font-size: 14px;
  font-weight: 700;
}

.account-panel__subtitle {
  margin-top: 2px;
  color: var(--text-3);
  font-size: 11px;
}

.account-panel__add {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 30px;
  height: 30px;
  border-radius: 10px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  transition:
    transform 140ms ease,
    opacity 140ms ease;
}

.account-panel__add:hover:not(:disabled) {
  transform: translateY(-1px) scale(1.03);
}

.account-panel__add:active:not(:disabled) {
  transform: scale(0.95);
}

.account-panel__add:disabled {
  opacity: 0.45;
}

.account-panel__empty {
  display: flex;
  flex-direction: column;
  align-items: center;
  margin-top: 13px;
  padding: 18px 16px 16px;
  border: 1px dashed var(--border-strong);
  border-radius: 13px;
  background: var(--surface-inset);
  text-align: center;
}

.account-panel__empty-mark {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 38px;
  height: 38px;
  border-radius: 12px;
  background: var(--surface-3);
  color: var(--text-2);
}

.account-panel__empty-title {
  margin-top: 10px;
  color: var(--text);
  font-size: 13px;
  font-weight: 650;
}

.account-panel__empty-copy {
  max-width: 244px;
  margin-top: 5px;
  color: var(--text-3);
  font-size: 11.5px;
  line-height: 1.65;
}

.account-panel__primary {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  height: 32px;
  margin-top: 13px;
  padding: 0 13px;
  border-radius: 9px;
  background: var(--accent);
  color: var(--accent-contrast);
  font-size: 11.8px;
  font-weight: 650;
  box-shadow: 0 8px 16px -12px var(--shadow);
  transition:
    transform 120ms ease,
    background 140ms ease;
}

.account-panel__primary:hover:not(:disabled) {
  background: var(--accent-strong);
  transform: translateY(-1px);
}

.account-panel__primary:disabled {
  opacity: 0.6;
}

.account-panel__notice {
  display: flex;
  align-items: flex-start;
  gap: 7px;
  margin-top: 11px;
  padding: 9px 10px;
  border-radius: 10px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 11.5px;
  line-height: 1.5;
  overflow-wrap: anywhere;
}

.account-panel__notice.is-error {
  background: var(--danger-soft);
  color: var(--danger);
}

.account-panel__notice .acl-icon {
  margin-top: 2px;
  flex: 0 0 auto;
}

.account-panel__notice-link {
  margin-left: auto;
  flex: 0 0 auto;
  color: inherit;
  font-size: 11px;
  font-weight: 700;
  text-decoration: underline;
  text-underline-offset: 2px;
}

.browser-card {
  margin-top: 13px;
  padding: 13px;
  border: 1px solid var(--border);
  border-radius: 13px;
  background: var(--surface-inset);
}

.browser-card__head {
  display: flex;
  align-items: flex-start;
  gap: 9px;
}

.browser-card__mark {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  flex: 0 0 32px;
  width: 32px;
  height: 32px;
  border-radius: 10px;
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.browser-card__head > div {
  flex: 1;
  min-width: 0;
}

.browser-card__title {
  color: var(--text);
  font-size: 12.5px;
  font-weight: 680;
}

.browser-card__copy {
  margin-top: 3px;
  color: var(--text-3);
  font-size: 11px;
  line-height: 1.55;
}

.browser-card__steps {
  display: grid;
  gap: 7px;
  margin-top: 12px;
  padding: 10px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface);
  list-style: none;
}

.browser-card__steps li {
  display: flex;
  align-items: center;
  gap: 8px;
}

.browser-card__steps li span {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  flex: 0 0 18px;
  width: 18px;
  height: 18px;
  border-radius: 50%;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-family: var(--font-display);
  font-size: 10px;
  font-weight: 750;
}

.browser-card__steps li p {
  color: var(--text-2);
  font-size: 11px;
  line-height: 1.45;
}

.browser-card__waiting {
  display: flex;
  align-items: center;
  gap: 6px;
  margin-top: 11px;
  color: var(--text-2);
  font-size: 11px;
  font-weight: 600;
}

.browser-card__spinner {
  width: 11px;
  height: 11px;
  border: 1.5px solid var(--accent-soft-2);
  border-top-color: var(--accent);
  border-radius: 50%;
  animation: browser-spin 0.9s linear infinite;
}

@keyframes browser-spin {
  to {
    transform: rotate(360deg);
  }
}

.browser-card__cancel {
  margin-left: auto;
  color: var(--text-3);
  font-size: 10.8px;
  font-weight: 600;
  text-decoration: underline;
  text-underline-offset: 2px;
}

.browser-card__cancel:hover {
  color: var(--danger);
}

.browser-card__actions {
  display: flex;
  align-items: center;
  gap: 8px;
  margin-top: 10px;
  color: var(--text-3);
  font-size: 10px;
  line-height: 1.45;
}

.browser-card__reopen {
  display: inline-flex;
  align-items: center;
  gap: 4px;
  flex: 0 0 auto;
  height: 26px;
  padding: 0 8px;
  border-radius: 7px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 10.5px;
  font-weight: 650;
}

.browser-card__reopen:hover {
  background: var(--accent-soft-2);
}

.auth-switch {
  height: 30px;
  margin-bottom: 14px;
  border-radius: 8px;
  box-shadow: none;
}

.auth-switch__slot {
  max-width: 62px;
}

.auth-switch__slot.is-collapsed {
  margin-left: -2px;
}

.auth-switch__slot .auth-switch__option {
  flex-basis: 62px;
  width: 62px;
}

.auth-switch__option {
  flex-basis: 62px;
  width: 62px;
  height: 24px;
  border-radius: 6px;
  font-size: 12px;
  font-weight: 600;
}

.auth-switch__option.is-active {
  box-shadow: 0 1px 2px rgba(14, 30, 18, 0.12);
}

.user-row {
  gap: 12px;
}

.user-row__avatar {
  border-radius: 8px;
  box-shadow: none;
}

.user-row__name {
  font-size: 20px;
  font-weight: 750;
  letter-spacing: -0.025em;
}

.user-row__meta {
  margin-top: 3px;
  font-size: 11px;
}

.chevron-button {
  width: 28px;
  height: 20px;
  margin-top: 6px;
  margin-left: 52px;
  border-radius: 6px;
  color: var(--text-2);
}

.chevron-button:hover {
  background: var(--surface-2);
  color: var(--text);
}

.account-panel {
  top: calc(100% + 8px);
  width: 326px;
  padding: 14px;
  border-color: var(--border-strong);
  border-radius: 12px;
  background: var(--surface-overlay);
  box-shadow: 0 24px 48px -28px var(--shadow);
}

.account-panel__title {
  font-size: 13.5px;
  font-weight: 700;
}

.account-panel__add {
  width: 28px;
  height: 28px;
  border-radius: 7px;
}

.account-panel__add:hover:not(:disabled) {
  transform: none;
  background: var(--accent-soft-2);
}

.account-panel__empty {
  margin-top: 12px;
  padding: 20px 14px 16px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-2);
}

.account-panel__empty-mark {
  display: none;
}

.account-panel__empty-title {
  margin-top: 0;
  font-size: 13px;
}

.account-panel__empty-copy {
  margin-top: 5px;
  font-size: 11.5px;
  line-height: 1.6;
}

.account-panel__primary {
  height: 34px;
  margin-top: 13px;
  border-radius: 7px;
  box-shadow: none;
}

.account-panel__primary:hover:not(:disabled) {
  transform: none;
}

.account-panel__notice {
  margin-top: 10px;
  padding: 9px 10px;
  border: 1px solid color-mix(in srgb, var(--accent) 18%, transparent);
  border-radius: 8px;
  font-size: 11px;
}

.account-panel__notice.is-error {
  border-color: color-mix(in srgb, var(--danger) 22%, transparent);
}

.browser-card {
  margin-top: 12px;
  padding: 12px;
  border-radius: 9px;
  background: var(--surface-2);
}

.browser-card__mark {
  display: none;
}

.browser-card__title {
  font-size: 12.5px;
}

.browser-card__steps {
  margin-top: 10px;
  border-radius: 7px;
}

.browser-card__steps li span {
  border-radius: 4px;
  font-family: var(--font-display);
}

.browser-card__reopen {
  border: 1px solid var(--border);
  border-radius: 6px;
  background: var(--surface);
}

.browser-card__reopen:hover {
  background: var(--accent-soft);
}


.offline-panel-form {
  display: flex;
  flex-direction: column;
  gap: 9px;
}

.offline-panel-field {
  display: flex;
  flex-direction: column;
  gap: 5px;
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 600;
}

.offline-panel-field input {
  height: 34px;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: 9px;
  background: var(--surface);
  color: var(--text);
  font-size: 12.5px;
  outline: none;
}

.offline-panel-field input:focus {
  border-color: color-mix(in srgb, var(--accent) 45%, var(--border));
  box-shadow: 0 0 0 3px var(--accent-soft);
}

.offline-panel-error {
  margin: 0;
  color: #c94a38;
  font-size: 11px;
  font-weight: 600;
}
</style>