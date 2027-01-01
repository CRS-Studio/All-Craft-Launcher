<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, reactive, ref, watch } from 'vue'
import AclIcon from '../components/AclIcon.vue'
import AccountAvatar from '../components/AccountAvatar.vue'
import SkinFace from '../components/SkinFace.vue'
import MicrosoftDeviceDialog from '../components/MicrosoftDeviceDialog.vue'
import { isLoginChallenge, useAclClient } from '../composables/useAclClient'
import { useMicrosoftDeviceLogin } from '../composables/useMicrosoftDeviceLogin'
import { skinFaceDataUrl } from '../utils/skin'
import { launcherLanguage } from '../i18n'

const client = useAclClient()
const account = computed(() => client.friendsOverview.value.account)
const microsoft = computed(() => client.accounts.value.microsoft)
const mic = computed(() => microsoft.value.account)
const overview = client.friendsOverview
const deleteConfirmWord = computed(() => launcherLanguage.value === 'en_us' ? 'DELETE' : launcherLanguage.value === 'zh_tw' ? '註銷' : '注销')
const deleteConfirmPlaceholder = computed(() => launcherLanguage.value === 'en_us' ? 'Type DELETE' : launcherLanguage.value === 'zh_tw' ? '請輸入「註銷」' : '请输入“注销”')

const authMode = ref<'login' | 'register'>('login')
const authForm = reactive({ identifier: '', email: '', username: '', password: '' })
const authBusy = ref(false)
const authError = ref('')
const loginChallenge = ref<{ token: string; maskedEmail: string; devCode: string; expiresIn: number } | null>(null)
const loginCode = ref('')
const loginCodeBusy = ref(false)
const loginCodeError = ref('')
const loginCodeCooldown = ref(0)
let loginCodeTimer: number | null = null

const twofaBusy = ref(false)
const twofaSending = ref(false)
const twofaOpen = ref(false)
const twofaAction = ref<'enable' | 'disable'>('enable')
const twofaCode = ref('')
const twofaMaskedEmail = ref('')
const twofaDevCode = ref('')
const twofaError = ref('')
const twofaCooldown = ref(0)
let twofaTimer: number | null = null

const deleteOpen = ref(false)
const deletePassword = ref('')
const deleteConfirmation = ref('')
const deleteCode = ref('')
const deleteMaskedEmail = ref('')
const deleteDevCode = ref('')
const deleteCodeSent = ref(false)
const deleteSending = ref(false)
const deleteCooldown = ref(0)
const deleteBusy = ref(false)
const deleteError = ref('')
let deleteCooldownTimer: number | null = null

const renameOpen = ref(false)
const renameDraft = ref('')
const renameBusy = ref(false)
const renameError = ref('')

const logoutConfirm = ref(false)
const logoutBusy = ref(false)
const logoutError = ref('')

const pwdForm = reactive({ current: '', next: '', confirm: '' })
const pwdBusy = ref(false)
const pwdError = ref('')
const pwdNotice = ref('')

interface DeviceSession {
  id: string
  current?: boolean
  user_agent?: string
  created_at?: string
  last_seen_at?: string
}
const accountSessions = ref<DeviceSession[]>([])
const sessionsBusy = ref(false)
const sessionsError = ref('')

const linkBusy = ref(false)
const linkError = ref('')
const notice = ref('')
const microsoftDevice = useMicrosoftDeviceLogin()
const pageReady = ref(false)

const offlineDraft = ref(client.config.value.offlineUsername || 'Player')
const offlineError = ref('')
const offlineBusy = ref(false)
watch(
  () => client.config.value.offlineUsername,
  (value) => {
    if (value) {
      offlineDraft.value = value
    }
  },
)

const offlinePattern = /^[A-Za-z0-9_\u3400-\u4dbf\u4e00-\u9fff]{3,16}$/
const offlineValid = computed(() => offlinePattern.test(offlineDraft.value.trim()))
const microsoftBound = computed(() => Boolean(account.value?.microsoftLinked))
const microsoftActive = computed(() => Boolean(account.value?.microsoftActive))
const boundMicrosoftAccounts = computed(() => account.value?.microsoftAccounts ?? [])
const localMicrosoftAccounts = computed(() => microsoft.value.profiles ?? [])
const boundMicrosoftIds = computed(() => new Set(boundMicrosoftAccounts.value.map((item) => item.id)))
const unboundLocalMicrosoftCount = computed(
  () => localMicrosoftAccounts.value.filter((item) => !boundMicrosoftIds.value.has(item.id)).length,
)
const microsoftLimitReached = computed(() => boundMicrosoftAccounts.value.length >= 10)
const isAdminAccount = computed(() => account.value?.role === 'admin')

function errorText(cause: unknown): string {
  return cause instanceof Error ? cause.message : String(cause)
}

function stopLoginCodeCooldown(): void {
  if (loginCodeTimer !== null) {
    window.clearInterval(loginCodeTimer)
    loginCodeTimer = null
  }
  loginCodeCooldown.value = 0
}

function startLoginCodeCooldown(seconds = 60): void {
  stopLoginCodeCooldown()
  loginCodeCooldown.value = seconds
  loginCodeTimer = window.setInterval(() => {
    loginCodeCooldown.value -= 1
    if (loginCodeCooldown.value <= 0) stopLoginCodeCooldown()
  }, 1000)
}

function stopTwoFactorCooldown(): void {
  if (twofaTimer !== null) {
    window.clearInterval(twofaTimer)
    twofaTimer = null
  }
  twofaCooldown.value = 0
}

function startTwoFactorCooldown(seconds = 60): void {
  stopTwoFactorCooldown()
  twofaCooldown.value = seconds
  twofaTimer = window.setInterval(() => {
    twofaCooldown.value -= 1
    if (twofaCooldown.value <= 0) stopTwoFactorCooldown()
  }, 1000)
}

function stopDeleteCooldown(): void {
  if (deleteCooldownTimer !== null) {
    window.clearInterval(deleteCooldownTimer)
    deleteCooldownTimer = null
  }
  deleteCooldown.value = 0
}

function startDeleteCooldown(seconds = 60): void {
  stopDeleteCooldown()
  deleteCooldown.value = seconds
  deleteCooldownTimer = window.setInterval(() => {
    deleteCooldown.value -= 1
    if (deleteCooldown.value <= 0) stopDeleteCooldown()
  }, 1000)
}

async function requestDeleteCode(): Promise<void> {
  if (deleteSending.value) return
  deleteError.value = ''
  deleteSending.value = true
  try {
    const result = await client.sendDeleteFriendAccountCode()
    deleteMaskedEmail.value = result.maskedEmail || account.value?.email || ''
    deleteDevCode.value = result.devCode || ''
    deleteCodeSent.value = true
    startDeleteCooldown()
  } catch (cause) {
    deleteError.value = errorText(cause)
  } finally {
    deleteSending.value = false
  }
}

function switchAuthMode(mode: 'login' | 'register'): void {
  authMode.value = mode
  authError.value = ''
  authForm.password = ''
  loginChallenge.value = null
  loginCode.value = ''
  loginCodeError.value = ''
  stopLoginCodeCooldown()
}

function cancelLoginChallenge(): void {
  loginChallenge.value = null
  loginCode.value = ''
  loginCodeError.value = ''
  authError.value = ''
  stopLoginCodeCooldown()
}

async function submitLoginCode(): Promise<void> {
  if (!loginChallenge.value || loginCodeBusy.value) return
  loginCodeError.value = ''
  const code = loginCode.value.trim()
  if (!/^[0-9]{6}$/.test(code)) {
    loginCodeError.value = '请输入 6 位邮箱验证码'
    return
  }
  loginCodeBusy.value = true
  try {
    const result = await client.verifyFriendLogin2FA(loginChallenge.value.token, code)
    loginChallenge.value = null
    loginCode.value = ''
    stopLoginCodeCooldown()
    notice.value = result.message || '已登录 ACL 账户'
    await syncInitialAvatar()
  } catch (cause) {
    loginCodeError.value = errorText(cause)
  } finally {
    loginCodeBusy.value = false
  }
}

async function resendLoginCode(): Promise<void> {
  if (!loginChallenge.value || loginCodeBusy.value || loginCodeCooldown.value > 0) return
  loginCodeError.value = ''
  loginCodeBusy.value = true
  try {
    const next = await client.resendFriendLogin2FA(loginChallenge.value.token)
    loginChallenge.value = {
      token: next.challengeToken,
      maskedEmail: next.maskedEmail || loginChallenge.value.maskedEmail,
      devCode: next.devCode || '',
      expiresIn: next.expiresIn || 600,
    }
    loginCode.value = ''
    startLoginCodeCooldown()
  } catch (cause) {
    loginCodeError.value = errorText(cause)
  } finally {
    loginCodeBusy.value = false
  }
}

async function submitAuth(): Promise<void> {
  if (authBusy.value) {
    return
  }
  authError.value = ''
  const username = authForm.username.trim()
  if (authMode.value === 'register') {
    if (!/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(authForm.email.trim())) {
      authError.value = '请输入正确的邮箱'
      return
    }
    if (!/^[A-Za-z0-9_\u3400-\u4dbf\u4e00-\u9fff]{3,16}$/.test(username)) {
      authError.value = 'ACL 用户名需为 3 至 16 位，支持中文、字母、数字和下划线'
      return
    }
    if (authForm.password.length < 6 || authForm.password.length > 24) {
      authError.value = '密码长度需为 6 至 24 位'
      return
    }
  } else {
    const identifier = authForm.identifier.trim()
    if (!identifier) {
      authError.value = '请输入注册邮箱或 ACL ID'
      return
    }
    const emailLike = /^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(identifier)
    const aclIdLike = /^(?:ACL[-\s]?)?\d{5,10}$/i.test(identifier)
    if (!emailLike && !aclIdLike) {
      authError.value = '请输入注册邮箱或 ACL ID'
      return
    }
    if (!authForm.password) {
      authError.value = '请输入您的登录密码'
      return
    }
    if (authForm.password.length < 6 || authForm.password.length > 24) {
      authError.value = '密码长度需为 6 至 24 位'
      return
    }
  }
  authBusy.value = true
  try {
    if (authMode.value === 'register') {
      const email = authForm.email.trim().toLowerCase()
      const result = await client.registerFriendAccount(email, username, authForm.password)
      authForm.password = ''
      notice.value = result.message || '已登录 ACL 账户'
      await syncInitialAvatar()
    } else {
      const identifier = authForm.identifier.trim()
      const result = await client.loginFriendAccount(identifier, authForm.password)
      authForm.password = ''
      if (isLoginChallenge(result)) {
        loginChallenge.value = {
          token: result.challengeToken,
          maskedEmail: result.maskedEmail || '注册邮箱',
          devCode: result.devCode || '',
          expiresIn: result.expiresIn || 600,
        }
        loginCode.value = ''
        loginCodeError.value = ''
        startLoginCodeCooldown()
        notice.value = result.message || '验证码已发送到注册邮箱'
        return
      }
      notice.value = result.message || '已登录 ACL 账户'
      await syncInitialAvatar()
    }
  } catch (cause) {
    authError.value = errorText(cause)
  } finally {
    authBusy.value = false
  }
}

async function syncInitialAvatar(): Promise<void> {
  const current = account.value
  if (!current || current.avatar) {
    return
  }
  let legacy = ''
  try {
    legacy = window.localStorage.getItem(`acl.accountAvatar.v1.${current.aclId}`) || ''
  } catch {
    legacy = ''
  }
  let avatar = legacy
  if (!avatar) {
    try {
      avatar = await skinFaceDataUrl(client.offlineSkin.value)
    } catch {
      return
    }
  }
  try {
    await client.setFriendAccountAvatar(avatar)
    try {
      window.localStorage.removeItem(`acl.accountAvatar.v1.${current.aclId}`)
    } catch {
      // ignore storage failures
    }
  } catch {
    // 网络失败时保留旧头像，下次进入账户页再同步
  }
}

async function refreshAccountFromCloud(): Promise<void> {
  if (!account.value) {
    return
  }
  try {
    await client.refreshFriendSession()
    await syncInitialAvatar()
  } catch {
    // 刷新失败时保留本地显示
  }
}

function handleAccountFocus(): void {
  if (account.value) {
    void refreshAccountFromCloud()
  }
}

function handleAccountVisibility(): void {
  if (!document.hidden && account.value) {
    void refreshAccountFromCloud()
  }
}

async function openForgotPassword(): Promise<void> {
  authError.value = ''
  try {
    const opened = await client.openExternalUrl('https://aclmc.com/forgot-password')
    if (!opened) {
      authError.value = '无法打开浏览器'
    }
  } catch {
    authError.value = '无法打开浏览器'
  }
}

function openRename(): void {
  renameDraft.value = account.value?.username ?? ''
  renameError.value = ''
  renameOpen.value = true
}

async function saveRename(): Promise<void> {
  renameError.value = ''
  const username = renameDraft.value.trim()
  if (!/^[A-Za-z0-9_\u3400-\u4dbf\u4e00-\u9fff]{3,16}$/.test(username)) {
    renameError.value = 'ACL 用户名需为 3 至 16 位，支持中文、字母、数字和下划线'
    return
  }
  if (renameBusy.value) {
    return
  }
  renameBusy.value = true
  try {
    await client.renameFriendAccount(username)
    renameOpen.value = false
    notice.value = '用户名已更新'
  } catch (cause) {
    renameError.value = errorText(cause)
  } finally {
    renameBusy.value = false
  }
}

function deviceLabel(agent?: string): string {
  if (!agent) return '未知设备'
  if (/Edg\//.test(agent)) return 'Microsoft Edge'
  if (/Chrome\//.test(agent) && !/Edg\//.test(agent)) return 'Chrome'
  if (/Firefox\//.test(agent)) return 'Firefox'
  if (/Safari\//.test(agent)) return 'Safari'
  if (/curl|node|undici/i.test(agent)) return '命令行客户端'
  return agent.slice(0, 40)
}

function formatAccountDate(value?: string): string {
  if (!value) return '—'
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value.slice(0, 10)
  return `${date.getFullYear()}-${String(date.getMonth() + 1).padStart(2, '0')}-${String(date.getDate()).padStart(2, '0')}`
}

async function loadAccountSessions(): Promise<void> {
  if (!account.value) {
    accountSessions.value = []
    return
  }
  if (sessionsBusy.value) {
    return
  }
  sessionsBusy.value = true
  sessionsError.value = ''
  try {
    try {
      accountSessions.value = await client.listFriendSessions()
    } catch (cause) {
      const message = errorText(cause)
      if (!/登录|会话|401|unauth/i.test(message)) {
        throw cause
      }
      await client.refreshFriendSession().catch(() => undefined)
      if (!account.value) {
        accountSessions.value = []
        sessionsError.value = '登录状态已失效，请重新登录 ACL 账户'
        return
      }
      accountSessions.value = await client.listFriendSessions()
    }
  } catch (cause) {
    sessionsError.value = errorText(cause)
  } finally {
    sessionsBusy.value = false
  }
}

async function submitPasswordChange(): Promise<void> {
  if (pwdBusy.value) {
    return
  }
  pwdError.value = ''
  pwdNotice.value = ''
  if (!pwdForm.current) {
    pwdError.value = '请填写当前密码'
    return
  }
  if (pwdForm.next.length < 6 || pwdForm.next.length > 24) {
    pwdError.value = '新密码长度需为 6 至 24 位'
    return
  }
  if (pwdForm.next !== pwdForm.confirm) {
    pwdError.value = '两次填写的新密码不一致'
    return
  }
  if (pwdForm.next === pwdForm.current) {
    pwdError.value = '新密码不能与当前密码相同'
    return
  }
  pwdBusy.value = true
  try {
    const message = await client.changeFriendPassword(pwdForm.current, pwdForm.next)
    pwdForm.current = ''
    pwdForm.next = ''
    pwdForm.confirm = ''
    pwdNotice.value = message
    notice.value = message
    await loadAccountSessions()
  } catch (cause) {
    pwdError.value = errorText(cause)
  } finally {
    pwdBusy.value = false
  }
}

async function revokeAccountSession(row: DeviceSession): Promise<void> {
  sessionsError.value = ''
  try {
    if (row.current) {
      await client.logoutFriendAccount()
      accountSessions.value = []
      notice.value = '已退出 ACL 账户'
      return
    }
    await client.revokeFriendSession(row.id)
    notice.value = '已退出该设备'
    await loadAccountSessions()
  } catch (cause) {
    sessionsError.value = errorText(cause)
  }
}

async function copyAclId(): Promise<void> {
  if (!account.value) {
    return
  }
  try {
    await navigator.clipboard.writeText(account.value.aclId)
    notice.value = 'ACL ID 已复制'
  } catch {
    notice.value = account.value.aclId
  }
}

async function confirmLogout(): Promise<void> {
  if (logoutBusy.value) {
    return
  }
  logoutBusy.value = true
  logoutError.value = ''
  try {
    await client.logoutFriendAccount()
    logoutConfirm.value = false
    notice.value = '已退出 ACL 账户'
  } catch (cause) {
    logoutError.value = errorText(cause)
  } finally {
    logoutBusy.value = false
  }
}

async function requestTwoFactorCode(): Promise<void> {
  twofaError.value = ''
  if (twofaSending.value) return
  twofaSending.value = true
  try {
    const result = await client.sendFriend2FACode(twofaAction.value)
    twofaMaskedEmail.value = result.maskedEmail || account.value?.email || ''
    twofaDevCode.value = result.devCode || ''
    startTwoFactorCooldown()
  } catch (cause) {
    twofaError.value = errorText(cause)
  } finally {
    twofaSending.value = false
  }
}

async function openTwoFactor(action: 'enable' | 'disable'): Promise<void> {
  twofaAction.value = action
  twofaCode.value = ''
  twofaError.value = ''
  twofaMaskedEmail.value = account.value?.email || ''
  twofaDevCode.value = ''
  twofaOpen.value = true
  await requestTwoFactorCode()
}

function closeTwoFactor(): void {
  twofaOpen.value = false
  twofaCode.value = ''
  twofaError.value = ''
  twofaDevCode.value = ''
  stopTwoFactorCooldown()
}

async function submitTwoFactor(): Promise<void> {
  if (twofaBusy.value) return
  twofaError.value = ''
  const code = twofaCode.value.trim()
  if (!/^[0-9]{6}$/.test(code)) {
    twofaError.value = '请输入 6 位邮箱验证码'
    return
  }
  twofaBusy.value = true
  try {
    const result = twofaAction.value === 'enable'
      ? await client.enableFriend2FA(code)
      : await client.disableFriend2FA(code)
    closeTwoFactor()
    notice.value = result.message || (twofaAction.value === 'enable' ? '登录两步验证已开启' : '登录两步验证已关闭')
  } catch (cause) {
    twofaError.value = errorText(cause)
  } finally {
    twofaBusy.value = false
  }
}

function openDeleteAccount(): void {
  if (isAdminAccount.value) {
    client.showAppToast('管理员账号不能在启动器内直接注销，请先在管理后台移除管理员身份', 3600)
    return
  }
  logoutConfirm.value = false
  logoutError.value = ''
  deleteOpen.value = true
  deletePassword.value = ''
  deleteConfirmation.value = ''
  deleteCode.value = ''
  deleteMaskedEmail.value = ''
  deleteDevCode.value = ''
  deleteCodeSent.value = false
  deleteError.value = ''
}

function closeDeleteAccount(): void {
  stopDeleteCooldown()
  deleteOpen.value = false
  deletePassword.value = ''
  deleteConfirmation.value = ''
  deleteCode.value = ''
  deleteMaskedEmail.value = ''
  deleteDevCode.value = ''
  deleteCodeSent.value = false
  deleteError.value = ''
}

async function submitDeleteAccount(): Promise<void> {
  if (deleteBusy.value) return
  if (isAdminAccount.value) {
    deleteError.value = '管理员账号不能在启动器内直接注销，请先在管理后台移除管理员身份'
    return
  }
  deleteError.value = ''
  if (!deletePassword.value) {
    deleteError.value = '请输入当前密码'
    return
  }
  const code = deleteCode.value.trim()
  if (!/^[0-9]{6}$/.test(code)) {
    deleteError.value = '请输入 6 位邮箱验证码'
    return
  }
  const confirmation = deleteConfirmation.value.trim()
  if (confirmation !== '注销' && confirmation !== deleteConfirmWord.value) {
    deleteError.value = '请输入“注销”确认注销账户'
    return
  }
  deleteBusy.value = true
  try {
    const result = await client.deleteFriendAccount(deletePassword.value, '注销', code)
    closeDeleteAccount()
    logoutConfirm.value = false
    accountSessions.value = []
    stopTwoFactorCooldown()
    twofaOpen.value = false
    notice.value = result.message || '账户已注销，服务器上的数据已全部删除'
  } catch (cause) {
    deleteError.value = errorText(cause)
  } finally {
    deleteBusy.value = false
  }
}

async function bindMicrosoft(): Promise<void> {
  linkBusy.value = true
  linkError.value = ''
  try {
    await client.refreshAccounts()
    if (!client.accounts.value.microsoft.linked) {
      linkError.value = '登录已失效'
      return
    }
    const result = await client.linkFriendMicrosoft()
    notice.value = result.message || '微软账号已绑定到当前 ACL 账户'
    await client.refreshAccounts().catch(() => undefined)
  } catch (cause) {
    linkError.value = errorText(cause)
  } finally {
    linkBusy.value = false
  }
}

async function linkMicrosoft(): Promise<void> {
  if (linkBusy.value || microsoftDevice.open.value) {
    return
  }
  linkError.value = ''
  notice.value = ''
  if (microsoftLimitReached.value) {
    linkError.value = '最多绑定 10 个微软账号，请先解绑一个'
    return
  }
  if (!client.isOnline.value) {
    linkError.value = '当前无网络'
    return
  }
  await microsoftDevice.start(async () => {
    await bindMicrosoft()
  })
}

async function unlinkMicrosoft(microsoftId?: string): Promise<void> {
  if (linkBusy.value) {
    return
  }
  linkBusy.value = true
  linkError.value = ''
  try {
    const result = await client.unlinkFriendMicrosoft(microsoftId)
    notice.value = result.message || '已解除微软账号绑定'
  } catch (cause) {
    linkError.value = errorText(cause)
  } finally {
    linkBusy.value = false
  }
}

async function saveOfflineName(): Promise<void> {
  offlineError.value = ''
  const value = offlineDraft.value.trim()
  if (!offlinePattern.test(value)) {
    offlineError.value = '离线用户名需为 3 至 16 位中文、字母、数字或下划线'
    return
  }
  offlineBusy.value = true
  try {
    await client.updateConfig({ offlineUsername: value })
    offlineDraft.value = value
    notice.value = '离线用户名已保存'
  } catch (cause) {
    offlineError.value = errorText(cause)
  } finally {
    offlineBusy.value = false
  }
}

watch(
  () => account.value?.aclId,
  (aclId) => {
    if (!pageReady.value) {
      return
    }
    if (aclId) {
      void loadAccountSessions()
    } else {
      accountSessions.value = []
    }
  },
)

watch(
  () => client.activeNav.value,
  (nav) => {
    if (nav === 'account') {
      void refreshAccountFromCloud()
    }
  },
)

onMounted(async () => {
  window.addEventListener('focus', handleAccountFocus)
  document.addEventListener('visibilitychange', handleAccountVisibility)
  if (overview.value.account) {
    await client.refreshFriendSession().catch(() => undefined)
    await syncInitialAvatar()
  }
  pageReady.value = true
  if (account.value) {
    await loadAccountSessions()
  }
})

onBeforeUnmount(() => {
  window.removeEventListener('focus', handleAccountFocus)
  document.removeEventListener('visibilitychange', handleAccountVisibility)
  if (microsoftDevice.open.value) {
    microsoftDevice.cancel()
  }
  stopLoginCodeCooldown()
  stopTwoFactorCooldown()
  stopDeleteCooldown()
})
</script>

<template>
  <section class="account-page" aria-label="账户">
    <header class="account-head">
      <div>
        <h1>账户</h1>
      </div>
    </header>

    <Transition name="account-banner">
      <div v-if="notice" class="account-banner" role="status">
        <AclIcon name="checkmark_16_regular" :size="13" />
        <span>{{ notice }}</span>
        <button type="button" aria-label="关闭提示" @click="notice = ''"><AclIcon name="dismiss_16_regular" :size="11" /></button>
      </div>
    </Transition>

    <div v-if="!account" class="auth-layout">
      <section class="auth-card">
        <div class="auth-tabs" role="tablist" aria-label="ACL 账户">
          <button
            class="auth-tab"
            :class="{ 'is-active': authMode === 'login' }"
            type="button"
            role="tab"
            :aria-selected="authMode === 'login'"
            data-account-tab="login"
            @click="switchAuthMode('login')"
          >
            登录
          </button>
          <button
            class="auth-tab"
            :class="{ 'is-active': authMode === 'register' }"
            type="button"
            role="tab"
            :aria-selected="authMode === 'register'"
            data-account-tab="register"
            @click="switchAuthMode('register')"
          >
            注册
          </button>
        </div>

        <form v-if="!loginChallenge" class="auth-form" @submit.prevent="submitAuth">
          <template v-if="authMode === 'login'">
            <label class="field">
              <span>注册邮箱或 ACL ID</span>
              <input
                v-model="authForm.identifier"
                data-account-field="identifier"
                type="text"
                maxlength="254"
                autocomplete="username"
                placeholder="输入注册邮箱或ACLID"
                spellcheck="false"
              />
            </label>
          </template>
          <template v-else>
            <label class="field">
              <span>邮箱</span>
              <input
                v-model="authForm.email"
                data-account-field="email"
                type="email"
                maxlength="254"
                autocomplete="email"
                placeholder="输入邮箱地址"
                spellcheck="false"
              />
            </label>
            <label class="field">
              <span>用户名</span>
              <input
                v-model="authForm.username"
                data-account-field="username"
                type="text"
                maxlength="16"
                autocomplete="username"
                placeholder="3 至 16 位中文、字母、数字或下划线"
                spellcheck="false"
              />
            </label>
          </template>
          <label class="field">
            <span>密码</span>
            <input
              v-model="authForm.password"
              data-account-field="password"
              type="password"
              maxlength="24"
              :autocomplete="authMode === 'login' ? 'current-password' : 'new-password'"
              :placeholder="authMode === 'login' ? '请输入您的登录密码' : '密码长度为6至24位'"
            />
          </label>
          <p v-if="authError" class="field-error" role="alert">{{ authError }}</p>
          <button class="primary-button" type="submit" data-account-action="submit" :disabled="authBusy">
            {{ authBusy ? '处理中' : authMode === 'login' ? '登录' : '注册' }}
          </button>
          <div v-if="authMode === 'login'" class="challenge-links">
            <span />
            <button class="text-button" type="button" data-account-action="forgot-password" @click="openForgotPassword">忘记密码</button>
          </div>
        </form>
        <form v-else class="auth-form auth-form--challenge" @submit.prevent="submitLoginCode">
          <div class="challenge-head">
            <span class="challenge-mark"><AclIcon name="mail_24_regular" :size="18" /></span>
            <div>
              <strong>输入邮箱验证码</strong>
              <p>验证码已发送到 {{ loginChallenge.maskedEmail }}</p>
            </div>
          </div>
          <label class="field">
            <span>6 位验证码</span>
            <input
              v-model="loginCode"
              data-account-field="login-code"
              type="text"
              inputmode="numeric"
              maxlength="6"
              autocomplete="one-time-code"
              placeholder="请输入 6 位邮箱验证码"
              spellcheck="false"
            />
          </label>
          <p v-if="loginChallenge.devCode" class="field-hint">开发环境验证码：{{ loginChallenge.devCode }}</p>
          <p v-if="loginCodeError" class="field-error" role="alert">{{ loginCodeError }}</p>
          <button class="primary-button" type="submit" data-account-action="verify-login-code" :disabled="loginCodeBusy">
            {{ loginCodeBusy ? '验证中' : '验证并登录' }}
          </button>
          <div class="challenge-links">
            <button class="text-button" type="button" @click="cancelLoginChallenge">返回重新登录</button>
            <button class="text-button" type="button" :disabled="loginCodeBusy || loginCodeCooldown > 0" @click="resendLoginCode">
              {{ loginCodeCooldown > 0 ? `${loginCodeCooldown} 秒后可重发` : '重新发送验证码' }}
            </button>
          </div>
        </form>
      </section>

    </div>

    <div v-else class="account-grid">
      <section class="profile-card">
        <div class="profile-top">
          <AccountAvatar class="profile-face" :account-id="account.aclId" :size="72" editable />
          <div class="profile-info">
            <div class="profile-name">
              <template v-if="!renameOpen">
                <strong>{{ account.username }}</strong>
                <button class="text-button" type="button" @click="openRename">修改用户名</button>
              </template>
              <form v-else class="rename-form" @submit.prevent="saveRename">
                <input v-model="renameDraft" type="text" maxlength="16" aria-label="新用户名" spellcheck="false" />
                <button class="icon-button" type="submit" :disabled="renameBusy" aria-label="保存用户名">
                  <AclIcon name="checkmark_16_regular" :size="12" />
                </button>
                <button class="icon-button" type="button" :disabled="renameBusy" aria-label="取消修改" @click="renameOpen = false">
                  <AclIcon name="dismiss_16_regular" :size="12" />
                </button>
              </form>
              <p v-if="renameOpen && renameError" class="field-error rename-error" role="alert">{{ renameError }}</p>
            </div>
            <div class="profile-details">
              <div class="id-row">
                <span>ACL ID</span>
                <code>{{ account.aclId }}</code>
                <button class="text-button" type="button" @click="copyAclId">复制</button>
              </div>
              <div v-if="account.email" class="id-row">
                <span>邮箱</span>
                <code>{{ account.email }}</code>
              </div>
            </div>
          </div>
        </div>

        <div v-if="!logoutConfirm" class="profile-actions">
          <button class="secondary-button profile-action-btn" type="button" @click="logoutConfirm = true; logoutError = ''">退出登录</button>
          <button
            class="danger-outline-button profile-action-btn"
            :class="{ 'is-restricted': isAdminAccount }"
            type="button"
            data-account-action="open-delete"
            :aria-disabled="isAdminAccount ? 'true' : undefined"
            @click="openDeleteAccount"
          >
            注销账户
          </button>
        </div>
        <p v-if="isAdminAccount && !logoutConfirm" class="profile-admin-hint" role="note">
          管理员账号不能在启动器内直接注销，请先在管理后台移除管理员身份
        </p>

        <div v-else-if="logoutConfirm" class="logout-confirm" role="alertdialog" aria-label="确认退出 ACL 账户">
          <p>确定退出当前 ACL 账户？</p>
          <p v-if="logoutError" class="field-error" role="alert">{{ logoutError }}</p>
          <div class="logout-confirm__actions">
            <button class="danger-button profile-action-btn" type="button" :disabled="logoutBusy" @click="confirmLogout">
              {{ logoutBusy ? '退出中' : '确认退出' }}
            </button>
            <button class="secondary-button profile-action-btn" type="button" :disabled="logoutBusy" @click="logoutConfirm = false; logoutError = ''">取消</button>
          </div>
        </div>
      </section>

      <section class="security-card">
        <header class="card-head">
          <div>
            <h2>账号安全</h2>
          </div>
          <span class="bind-chip">6 至 24 位密码</span>
        </header>
        <div class="security-layout">
          <form class="security-form" @submit.prevent="submitPasswordChange">
            <div class="field">
              <span>当前密码</span>
              <input
                v-model="pwdForm.current"
                data-account-field="current-password"
                type="password"
                maxlength="24"
                autocomplete="current-password"
              />
            </div>
            <div class="field">
              <span>新密码</span>
              <input
                v-model="pwdForm.next"
                data-account-field="new-password"
                type="password"
                maxlength="24"
                autocomplete="new-password"
                placeholder="密码长度为6至24位"
              />
            </div>
            <div class="field">
              <span>确认新密码</span>
              <input
                v-model="pwdForm.confirm"
                data-account-field="confirm-password"
                type="password"
                maxlength="24"
                autocomplete="new-password"
              />
            </div>
            <p v-if="pwdError" class="field-error" role="alert">{{ pwdError }}</p>
            <p v-if="pwdNotice" class="field-success" role="status">{{ pwdNotice }}</p>
            <button class="primary-button" type="submit" data-account-action="change-password" :disabled="pwdBusy">
              {{ pwdBusy ? '处理中' : '修改密码' }}
            </button>
          </form>
          <div class="security-devices">
            <div class="security-devices-head">
              <span>登录设备</span>
              <button class="text-button" type="button" @click="loadAccountSessions">
                {{ sessionsBusy ? '刷新中' : '刷新' }}
              </button>
            </div>
            <p v-if="sessionsError" class="field-error" role="alert">{{ sessionsError }}</p>
            <ul class="device-list">
              <li v-for="row in accountSessions" :key="row.id" class="device-row">
                <div class="device-row__main">
                  <strong>
                    {{ deviceLabel(row.user_agent) }}
                    <em v-if="row.current">当前设备</em>
                  </strong>
                  <span>最近活动 {{ formatAccountDate(row.last_seen_at) }}</span>
                </div>
                <button class="secondary-button device-button" type="button" @click="revokeAccountSession(row)">
                  {{ row.current ? '退出登录' : '注销' }}
                </button>
              </li>
              <li v-if="!accountSessions.length && !sessionsBusy" class="device-empty">没有其他登录设备</li>
            </ul>
          </div>
        </div>
      </section>

      <section class="twofa-card">
        <header class="card-head">
          <div>
            <h2>登录两步验证</h2>
          </div>
          <span class="bind-chip" :class="{ 'is-bound': account.twoFactorEnabled }">
            {{ account.twoFactorEnabled ? '已开启' : '未开启' }}
          </span>
        </header>
        <p class="twofa-desc">
          开启后，在新设备登录 ACL 账号时，除了密码还需要输入发送到注册邮箱的 6 位验证码
        </p>
        <div v-if="!twofaOpen" class="card-actions">
          <button
            class="primary-button"
            type="button"
            data-account-action="toggle-2fa"
            :disabled="twofaBusy"
            @click="openTwoFactor(account.twoFactorEnabled ? 'disable' : 'enable')"
          >
            {{ account.twoFactorEnabled ? '关闭登录两步验证' : '开启登录两步验证' }}
          </button>
        </div>
        <form v-else class="twofa-form" @submit.prevent="submitTwoFactor">
          <p class="twofa-sent">
            验证码已发送到 {{ twofaMaskedEmail || '注册邮箱' }}，用于{{ twofaAction === 'enable' ? '开启' : '关闭' }}登录两步验证
          </p>
          <label class="field">
            <span>6 位邮箱验证码</span>
            <input
              v-model="twofaCode"
              data-account-field="twofa-code"
              type="text"
              inputmode="numeric"
              maxlength="6"
              autocomplete="one-time-code"
              placeholder="输入邮箱收到的验证码"
              spellcheck="false"
            />
          </label>
          <p v-if="twofaDevCode" class="field-hint">开发环境验证码：{{ twofaDevCode }}</p>
          <p v-if="twofaError" class="field-error" role="alert">{{ twofaError }}</p>
          <div class="twofa-actions">
            <button class="primary-button" type="submit" data-account-action="confirm-2fa" :disabled="twofaBusy">
              {{ twofaBusy ? '验证中' : twofaAction === 'enable' ? '验证并开启' : '验证并关闭' }}
            </button>
            <button class="secondary-button" type="button" :disabled="twofaBusy || twofaSending || twofaCooldown > 0" @click="requestTwoFactorCode">
              {{ twofaSending ? '发送中' : twofaCooldown > 0 ? `${twofaCooldown} 秒后可重发` : '重新发送验证码' }}
            </button>
            <button class="secondary-button" type="button" :disabled="twofaBusy" @click="closeTwoFactor">取消</button>
          </div>
        </form>
      </section>

      <section class="microsoft-card">
        <header class="card-head">
          <div>
            <h2>微软账号</h2>
          </div>
          <span class="bind-chip" :class="{ 'is-bound': boundMicrosoftAccounts.length > 0 }">
            {{ boundMicrosoftAccounts.length > 0 ? `已绑定 ${boundMicrosoftAccounts.length}/10` : '未绑定' }}
          </span>
        </header>

        <ul v-if="boundMicrosoftAccounts.length" class="microsoft-account-list">
          <li v-for="item in boundMicrosoftAccounts" :key="item.id" class="microsoft-account-row">
            <div class="microsoft-account-row__copy">
              <strong>{{ item.name }}</strong>
              <span>
                {{ item.id === account?.microsoftId ? '当前使用 · 已同步到官网账号中心' : '已同步到官网账号中心' }}
              </span>
            </div>
            <button
              class="secondary-button device-button"
              type="button"
              :disabled="linkBusy || microsoftDevice.open.value"
              @click="unlinkMicrosoft(item.id)"
            >
              解绑
            </button>
          </li>
        </ul>
        <div v-else class="microsoft-empty">
          <span class="microsoft-empty__mark"><AclIcon name="person_24_regular" :size="18" /></span>
          <p v-if="microsoft.linked">当前本机已登录 {{ mic?.name ?? '微软账号' }}，尚未绑定到云端</p>
          <p v-else>还没有绑定微软账号</p>
        </div>

        <div v-if="microsoftDevice.open.value" class="link-waiting">
          <span class="spinner" aria-hidden="true" />
          <span>等待在浏览器中完成登录</span>
          <button class="text-button" type="button" @click="microsoftDevice.reopen">重新打开登录页</button>
          <button class="text-button" type="button" @click="microsoftDevice.cancel">取消</button>
        </div>

        <p v-if="microsoftLimitReached" class="field-hint">最多绑定 10 个微软账号，解绑后可继续添加。</p>
        <p v-if="linkError" class="field-error" role="alert">{{ linkError }}</p>

        <div class="card-actions">
          <button
            class="primary-button"
            type="button"
            :disabled="linkBusy || microsoftDevice.open.value || microsoftLimitReached"
            @click="linkMicrosoft"
          >
            {{ linkBusy ? '处理中' : boundMicrosoftAccounts.length > 0 ? '添加微软账号' : '登录并绑定微软账号' }}
          </button>
          <button
            v-if="unboundLocalMicrosoftCount > 0"
            class="secondary-button"
            type="button"
            :disabled="linkBusy || microsoftDevice.open.value"
            @click="bindMicrosoft"
          >
            绑定本机已登录账号
          </button>
        </div>
      </section>

      <section class="offline-card">
        <header class="card-head">
          <div>
            <h2>离线账户</h2>
          </div>
          <span class="offline-current">当前 {{ client.config.value.offlineUsername }}</span>
        </header>

        <form class="offline-form" @submit.prevent="saveOfflineName">
          <label class="field">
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
          <p v-if="offlineError" class="field-error" role="alert">{{ offlineError }}</p>
          <div class="offline-actions">
            <button class="primary-button" type="submit" :disabled="offlineBusy || !offlineValid">
              {{ offlineBusy ? '保存中' : '保存' }}
            </button>
          </div>
          <p v-if="!account" class="field-hint">未登录 ACL 账户</p>
        </form>
      </section>
    </div>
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

  <Teleport to="body">
    <div v-if="deleteOpen" class="account-modal-backdrop" @click.self="closeDeleteAccount">
      <form class="account-modal delete-form" role="dialog" aria-modal="true" aria-label="注销账户" @submit.prevent="submitDeleteAccount">
        <div class="account-modal__head">
          <div>
            <strong>注销账户</strong>
            <span>将从服务器永久删除账号、邮箱、绑定信息、云端存档与全部账号数据，无法恢复</span>
          </div>
          <button class="icon-button account-modal__close" type="button" aria-label="关闭" @click="closeDeleteAccount">
            <AclIcon name="dismiss_16_regular" :size="12" />
          </button>
        </div>
        <label class="field">
          <span>当前密码</span>
          <input v-model="deletePassword" data-account-field="delete-password" type="password" maxlength="24" autocomplete="current-password" placeholder="输入当前密码" />
        </label>
        <label class="field">
          <span>确认注销</span>
          <input v-model="deleteConfirmation" data-account-field="delete-confirmation" type="text" maxlength="8" autocomplete="off" :placeholder="deleteConfirmPlaceholder" spellcheck="false" />
        </label>
        <div class="delete-code-row">
          <label class="field">
            <span>邮箱验证码</span>
            <input v-model="deleteCode" data-account-field="delete-code" type="text" inputmode="numeric" maxlength="6" autocomplete="one-time-code" placeholder="输入 6 位验证码" spellcheck="false" />
          </label>
          <button class="secondary-button delete-code-button" type="button" :disabled="deleteBusy || deleteSending || deleteCooldown > 0" @click="requestDeleteCode">
            {{ deleteSending ? '发送中' : deleteCooldown > 0 ? `${deleteCooldown} 秒后重发` : '发送验证码' }}
          </button>
        </div>
        <p v-if="deleteCodeSent" class="field-hint">验证码已发送到 {{ deleteMaskedEmail || account?.email || '注册邮箱' }}</p>
        <p v-if="deleteDevCode" class="field-hint">开发环境验证码：{{ deleteDevCode }}</p>
        <p v-if="deleteError" class="field-error" role="alert">{{ deleteError }}</p>
        <div class="delete-form__actions">
          <button class="danger-button profile-action-btn" type="submit" data-account-action="confirm-delete" :disabled="deleteBusy">
            {{ deleteBusy ? '注销中' : '永久注销账户' }}
          </button>
          <button class="secondary-button profile-action-btn" type="button" :disabled="deleteBusy" @click="closeDeleteAccount">取消</button>
        </div>
      </form>
    </div>
  </Teleport>
</template>

<style scoped>
.account-page {
  position: relative;
  width: min(1080px, calc(100% - 64px));
  height: 100%;
  margin: 0 auto;
  padding: 22px 0 98px;
  overflow-y: auto;
  scrollbar-width: none;
}

.account-page::-webkit-scrollbar {
  display: none;
}

.account-head {
  display: flex;
  align-items: flex-end;
  justify-content: space-between;
  gap: 18px;
  margin-bottom: 18px;
}

.account-head h1 {
  margin: 0;
  color: var(--text);
  font-size: 26px;
  font-weight: 700;
  letter-spacing: -0.03em;
}

.account-head p {
  margin: 4px 0 0;
  color: var(--text-2);
  font-size: 12.5px;
}

.account-banner {
  display: flex;
  align-items: center;
  gap: 8px;
  width: fit-content;
  max-width: 100%;
  margin-bottom: 14px;
  padding: 8px 10px 8px 12px;
  border: 1px solid color-mix(in srgb, var(--accent) 22%, var(--border));
  border-radius: 10px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 12px;
  font-weight: 600;
}

.account-banner button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 20px;
  height: 20px;
  border-radius: 6px;
  color: inherit;
}

.auth-layout {
  display: flex;
  justify-content: center;
  padding-top: 10px;
}

.auth-card {
  width: min(400px, 100%);
}

.auth-card,
.profile-card,
.security-card,
.twofa-card,
.microsoft-card,
.offline-card {
  padding: 18px;
  border: 1px solid var(--border);
  border-radius: 16px;
  background: var(--surface);
  box-shadow: 0 12px 28px -24px var(--shadow);
}

.auth-tabs {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 4px;
  padding: 4px;
  margin-bottom: 16px;
  border-radius: 11px;
  background: var(--segmented-bg);
  box-shadow: inset 0 0 0 1px var(--border);
}

.auth-tab {
  height: 30px;
  border-radius: 8px;
  color: var(--text-2);
  font-size: 12.5px;
  font-weight: 600;
}

.auth-tab.is-active {
  background: var(--segmented-thumb);
  color: var(--text);
  box-shadow: 0 3px 8px -4px var(--shadow);
}

.auth-form,
.offline-form {
  display: flex;
  flex-direction: column;
  gap: 12px;
}

.field {
  display: flex;
  flex-direction: column;
  gap: 5px;
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 600;
}

.field input {
  width: 100%;
  height: 36px;
  padding: 0 11px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--input-bg, var(--surface-2, var(--surface)));
  color: var(--text);
  font-size: 13px;
  font-weight: 500;
  outline: none;
  transition: border-color 140ms ease, box-shadow 140ms ease;
}

.field input:focus {
  border-color: color-mix(in srgb, var(--accent) 48%, var(--border));
  box-shadow: 0 0 0 3px var(--accent-soft);
}

.field-error {
  margin: 0;
  color: #c94a38;
  font-size: 11.5px;
  font-weight: 600;
}

.field-hint {
  margin: 0;
  color: var(--text-3);
  font-size: 11.5px;
}

.primary-button,
.secondary-button,
.danger-button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  min-height: 34px;
  padding: 0 14px;
  border-radius: 10px;
  font-size: 12.5px;
  font-weight: 650;
  transition: transform 120ms ease, opacity 120ms ease, background 140ms ease;
}

.primary-button {
  background: var(--accent);
  color: #fff;
  box-shadow: 0 8px 16px -10px var(--accent);
}

.secondary-button {
  border: 1px solid var(--border);
  background: var(--surface);
  color: var(--text);
}

.secondary-button:hover:not(:disabled) {
  background: var(--surface-2, var(--accent-soft));
}

.danger-button {
  background: #c94a38;
  color: #fff;
}

.primary-button:disabled,
.secondary-button:disabled,
.danger-button:disabled {
  opacity: 0.45;
}

.primary-button:active:not(:disabled),
.secondary-button:active:not(:disabled) {
  transform: scale(0.98);
}

.account-grid {
  display: grid;
  grid-template-columns: minmax(0, 1fr) minmax(0, 1fr);
  gap: 16px;
}

.security-card,
.twofa-card {
  grid-column: 1 / -1;
}

.security-layout {
  display: grid;
  grid-template-columns: minmax(0, 1fr) minmax(0, 1fr);
  gap: 26px;
  margin-top: 2px;
}

.security-form {
  display: flex;
  flex-direction: column;
  gap: 12px;
  max-width: 360px;
}

.security-form .primary-button {
  align-self: flex-start;
}

.field-success {
  margin: 0;
  color: var(--accent-strong);
  font-size: 11.5px;
  font-weight: 600;
}

.security-devices {
  min-width: 0;
  padding-left: 26px;
  border-left: 1px solid var(--border);
}

.security-devices-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  margin-bottom: 8px;
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 600;
}

.device-list {
  display: flex;
  flex-direction: column;
  margin: 0;
  padding: 0;
  list-style: none;
}

.device-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  padding: 10px 0;
  border-top: 1px solid var(--border);
}

.device-row__main {
  display: flex;
  flex-direction: column;
  gap: 2px;
  min-width: 0;
}

.device-row__main strong {
  display: flex;
  align-items: center;
  gap: 6px;
  color: var(--text);
  font-size: 12.5px;
  font-weight: 600;
}

.device-row__main em {
  padding: 1px 6px;
  border-radius: 999px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 10px;
  font-style: normal;
}

.device-row__main span {
  color: var(--text-3);
  font-size: 11px;
}

.device-button {
  flex: none;
  min-height: 28px;
  padding: 0 11px;
  font-size: 11.5px;
}

.device-empty {
  padding: 12px 0;
  border-top: 1px solid var(--border);
  color: var(--text-3);
  font-size: 11.5px;
}

.profile-card {
  grid-column: 1 / -1;
  display: flex;
  flex-direction: column;
  align-items: stretch;
  gap: 16px;
  padding: 20px 22px;
}

.profile-top {
  display: flex;
  align-items: center;
  gap: 14px;
  min-width: 0;
}

.profile-face {
  width: 72px;
  height: 72px;
  flex: 0 0 auto;
  border-radius: 18px;
}

.profile-info {
  display: flex;
  flex-direction: column;
  gap: 10px;
  flex: 1;
  min-width: 0;
}

.profile-name {
  display: flex;
  flex-direction: column;
  gap: 3px;
  min-width: 0;
}

.profile-name strong {
  overflow: hidden;
  color: var(--text);
  font-size: 17px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.text-button {
  width: fit-content;
  padding: 0;
  color: var(--accent-strong);
  font-size: 11.5px;
  font-weight: 600;
}

.text-button:hover {
  text-decoration: underline;
}

.rename-form {
  display: flex;
  align-items: center;
  gap: 5px;
}

.rename-error {
  max-width: 260px;
  line-height: 1.45;
}

.rename-form input {
  width: 136px;
  height: 28px;
  padding: 0 8px;
  border: 1px solid var(--border);
  border-radius: 7px;
  background: var(--surface);
  color: var(--text);
  font-size: 12px;
}

.icon-button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 24px;
  height: 24px;
  border: 1px solid var(--border);
  border-radius: 7px;
  color: var(--text-2);
}

.profile-details {
  display: flex;
  flex-wrap: wrap;
  gap: 8px 22px;
}

.id-row {
  display: flex;
  align-items: center;
  gap: 8px;
  min-width: 0;
}

.id-row span {
  flex: 0 0 auto;
  color: var(--text-3);
  font-size: 11px;
  font-weight: 600;
}

.id-row code {
  overflow: hidden;
  color: var(--text);
  font-family: ui-monospace, SFMono-Regular, Menlo, monospace;
  font-size: 12px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.profile-actions {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 10px;
  width: min(100%, 344px);
  padding-top: 2px;
}

.profile-action-btn {
  width: 100%;
  min-width: 0;
  height: 38px;
  padding: 0 14px;
  border-radius: 10px;
  font-size: 12.5px;
  white-space: nowrap;
}

.profile-admin-hint {
  width: min(100%, 560px);
  margin: -4px 0 0;
  color: var(--text-3);
  font-size: 12px;
  line-height: 1.55;
}

.danger-outline-button.is-restricted {
  opacity: 0.58;
  cursor: not-allowed;
}

.danger-outline-button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  border: 1px solid color-mix(in srgb, var(--danger) 34%, var(--border));
  background: var(--surface);
  color: var(--danger);
  font-weight: 680;
  cursor: pointer;
  transition: background 150ms ease, border-color 150ms ease, transform 150ms ease;
}

.danger-outline-button:hover {
  border-color: var(--danger);
  background: var(--danger-soft);
  transform: translateY(-1px);
}

.logout-confirm {
  display: flex;
  flex-direction: column;
  gap: 10px;
  padding: 13px 14px;
  border: 1px solid color-mix(in srgb, var(--danger) 26%, var(--border));
  border-radius: 12px;
  background: var(--danger-soft);
}

.logout-confirm p {
  margin: 0;
  color: var(--text);
  font-size: 12.5px;
  line-height: 1.5;
}

.logout-confirm__actions {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 10px;
  width: min(100%, 344px);
}

.card-head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 12px;
  margin-bottom: 14px;
}

.card-head h2 {
  margin: 0;
  color: var(--text);
  font-size: 14px;
  font-weight: 700;
}

.card-head p {
  margin: 4px 0 0;
  color: var(--text-2);
  font-size: 11.5px;
  line-height: 1.5;
}

.bind-chip,
.offline-current {
  flex-shrink: 0;
  padding: 4px 8px;
  border-radius: 999px;
  background: var(--surface-2, var(--segmented-bg));
  color: var(--text-2);
  font-size: 10.5px;
  font-weight: 650;
  white-space: nowrap;
}

.bind-chip.is-bound {
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.microsoft-account-list {
  display: grid;
  gap: 8px;
  margin: 0 0 12px;
  padding: 0;
  list-style: none;
}

.microsoft-account-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  padding: 10px 12px;
  border: 1px solid var(--border);
  border-radius: 11px;
  background: var(--surface-2, var(--surface));
}

.microsoft-account-row__copy {
  display: grid;
  gap: 3px;
  min-width: 0;
}

.microsoft-account-row__copy strong {
  overflow: hidden;
  color: var(--text);
  font-size: 13px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.microsoft-account-row__copy span {
  color: var(--text-2);
  font-size: 11.5px;
}

.microsoft-bound {
  display: flex;
  align-items: center;
  gap: 11px;
  padding: 10px;
  border-radius: 12px;
  background: var(--surface-2, var(--segmented-bg));
}

.microsoft-bound__avatar {
  width: 40px;
  height: 40px;
  overflow: hidden;
  border-radius: 10px;
  background: var(--accent-soft);
}

.microsoft-bound__avatar :deep(.skin-face) {
  width: 100%;
  height: 100%;
}

.microsoft-bound__copy {
  display: flex;
  flex-direction: column;
  gap: 2px;
  min-width: 0;
}

.microsoft-bound__copy strong {
  color: var(--text);
  font-size: 13px;
}

.microsoft-bound__copy span {
  color: var(--text-2);
  font-size: 11px;
}

.microsoft-bound__copy span.is-warning {
  color: #b7791f;
}

.microsoft-empty {
  display: flex;
  align-items: center;
  gap: 10px;
  padding: 11px 12px;
  border: 1px dashed var(--border);
  border-radius: 12px;
}

.microsoft-empty__mark {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
  width: 32px;
  height: 32px;
  border-radius: 9px;
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.microsoft-empty p {
  margin: 0;
  color: var(--text-2);
  font-size: 11.5px;
  line-height: 1.5;
}

.link-waiting {
  display: flex;
  align-items: center;
  flex-wrap: wrap;
  gap: 7px;
  margin-top: 10px;
  color: var(--text-2);
  font-size: 11.5px;
}



.spinner {
  width: 12px;
  height: 12px;
  border: 2px solid var(--border);
  border-top-color: var(--accent);
  border-radius: 50%;
  animation: account-spin 800ms linear infinite;
}

@keyframes account-spin {
  to {
    transform: rotate(360deg);
  }
}

.card-actions,
.offline-actions {
  display: flex;
  flex-wrap: wrap;
  gap: 8px;
  margin-top: 14px;
}

.offline-actions {
  margin-top: 2px;
}

@media (max-width: 760px) {
  .account-page {
    width: calc(100% - 32px);
  }

  .account-grid {
    grid-template-columns: 1fr;
  }

  .security-layout {
    grid-template-columns: 1fr;
    gap: 18px;
  }

  .security-devices {
    padding-left: 0;
    padding-top: 16px;
    border-top: 1px solid var(--border);
    border-left: 0;
  }

  .profile-card {
    flex-wrap: wrap;
    gap: 12px;
  }

  .id-row {
    flex-basis: 100%;
    padding-left: 0;
    border-left: 0;
  }
}

.challenge-head {
  display: grid;
  gap: 4px;
  margin-bottom: 2px;
}

.challenge-head strong {
  color: var(--text);
  font-size: 13px;
}

.challenge-head span,
.field-hint {
  color: var(--text-2);
  font-size: 12px;
}

.challenge-links {
  display: flex;
  justify-content: space-between;
  margin-top: 2px;
}

.code-row {
  display: grid;
  grid-template-columns: minmax(0, 1fr) auto;
  gap: 8px;
}

.code-button {
  height: 38px;
  white-space: nowrap;
}

.auth-form--challenge {
  gap: 12px;
}

.challenge-head {
  display: flex;
  align-items: center;
  gap: 10px;
}

.challenge-mark {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 38px;
  height: 38px;
  border-radius: 12px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  flex: none;
}

.challenge-head div {
  min-width: 0;
}

.challenge-head p {
  margin: 2px 0 0;
  color: var(--text-2);
  font-size: 12px;
  overflow-wrap: anywhere;
}

.twofa-desc {
  margin: 0 0 4px;
  color: var(--text-2);
  font-size: 12.5px;
  line-height: 1.65;
}

.twofa-form {
  display: grid;
  gap: 10px;
  max-width: 440px;
}

.twofa-sent {
  margin: 0;
  color: var(--text-2);
  font-size: 12px;
  line-height: 1.6;
}

.twofa-actions {
  display: flex;
  flex-wrap: wrap;
  gap: 8px;
  margin-top: 2px;
}

.delete-form {
  display: grid;
  gap: 12px;
  padding: 14px 15px;
  border: 1px solid color-mix(in srgb, #d14343 26%, var(--border));
  border-radius: 12px;
  background: color-mix(in srgb, #d14343 5%, var(--surface));
}

.delete-form__head {
  display: flex;
  flex-direction: column;
  gap: 3px;
}

.delete-form__head strong {
  color: #b42828;
  font-size: 13px;
}

.delete-form__head span {
  color: var(--text-2);
  font-size: 12px;
  line-height: 1.55;
}

.delete-form__grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 10px;
}

.delete-code-row {
  display: grid;
  grid-template-columns: minmax(0, 1fr) auto;
  align-items: end;
  gap: 10px;
}

.delete-code-button {
  height: 36px;
  min-width: 112px;
}

.delete-form__actions {
  display: flex;
  flex-wrap: wrap;
  gap: 10px;
}

@media (max-width: 720px) {
  .delete-form__grid { grid-template-columns: 1fr; }
  .delete-code-row { grid-template-columns: 1fr; align-items: stretch; }
  .delete-code-button { height: 38px; }
}

/* Delete-account modal: rendered through <Teleport to="body"> so expanding
   the confirmation form can never squeeze or reflow the profile card. */
.account-modal-backdrop {
  position: fixed;
  inset: 0;
  z-index: 320;
  display: grid;
  place-items: center;
  padding: 24px;
  background: rgba(15, 23, 42, 0.34);
  backdrop-filter: blur(6px);
  -webkit-backdrop-filter: blur(6px);
}

.account-modal.delete-form {
  width: min(440px, 100%);
  max-height: min(86vh, 720px);
  overflow-y: auto;
  gap: 13px;
  padding: 20px;
  border: 1px solid var(--border);
  border-radius: 18px;
  background: var(--surface);
  box-shadow: 0 24px 64px rgba(15, 23, 42, 0.22);
}

.account-modal__head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 14px;
}

.account-modal__head > div {
  display: flex;
  flex-direction: column;
  gap: 4px;
  min-width: 0;
}

.account-modal__head strong {
  color: #b42828;
  font-size: 15px;
  font-weight: 720;
}

.account-modal__head span {
  color: var(--text-2);
  font-size: 12px;
  line-height: 1.6;
}

.account-modal__close {
  flex: 0 0 auto;
}

.account-modal .delete-code-row {
  grid-template-columns: minmax(0, 1fr) auto;
  align-items: end;
}

.account-modal .delete-code-button {
  height: 38px;
  min-width: 108px;
  white-space: nowrap;
}

.account-modal .delete-form__actions {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 10px;
  margin-top: 2px;
}

.account-modal .delete-form__actions .profile-action-btn {
  width: 100%;
  min-width: 0;
}

@media (max-width: 520px) {
  .account-modal-backdrop {
    padding: 14px;
  }

  .account-modal .delete-code-row {
    grid-template-columns: 1fr;
    align-items: stretch;
  }

  .account-modal .delete-code-button {
    width: 100%;
  }
}
</style>