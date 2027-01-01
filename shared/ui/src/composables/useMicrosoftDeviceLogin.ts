import { onBeforeUnmount, ref } from 'vue'
import {
  beginMicrosoftLogin,
  isOnline,
  openExternalUrl,
  pollMicrosoftLogin,
  refreshAccounts,
  type DeviceCodeInfo,
} from './useAclClient'

export const MICROSOFT_DEVICE_VERIFICATION_URL = 'https://www.microsoft.com/link'

async function copyToClipboard(text: string): Promise<boolean> {
  if (!text) return false
  try {
    if (typeof navigator !== 'undefined' && navigator.clipboard?.writeText) {
      await navigator.clipboard.writeText(text)
      return true
    }
  } catch {
    // fall through to legacy copy
  }
  if (typeof document === 'undefined') return false
  try {
    const area = document.createElement('textarea')
    area.value = text
    area.setAttribute('readonly', '')
    area.style.position = 'fixed'
    area.style.opacity = '0'
    document.body.appendChild(area)
    area.select()
    const ok = document.execCommand('copy')
    document.body.removeChild(area)
    return ok
  } catch {
    return false
  }
}

export function useMicrosoftDeviceLogin() {
  const open = ref(false)
  const device = ref<DeviceCodeInfo | null>(null)
  const starting = ref(false)
  const waiting = ref(false)
  const error = ref('')
  const copied = ref(false)
  const openingBrowser = ref(false)

  let pollTimer: number | undefined
  let pollSession = 0
  let intervalMs = 5000
  let failureCount = 0
  let linkedHandler: (() => Promise<void> | void) | undefined
  let copyTimer: number | undefined
  let skinRefreshTimer: number | undefined
  let pollInFlight = false
  let lastPollAt = 0
  let pollAgainAfterFlight = false
  let wakeupsAttached = false

  function clearSkinRefreshTimer(): void {
    if (skinRefreshTimer !== undefined) {
      window.clearTimeout(skinRefreshTimer)
      skinRefreshTimer = undefined
    }
  }

  function onWindowFocusOrVisible(): void {
    if (typeof document !== 'undefined' && document.visibilityState === 'hidden') return
    requestImmediatePoll()
  }

  function attachWakeups(): void {
    if (wakeupsAttached || typeof window === 'undefined') return
    wakeupsAttached = true
    window.addEventListener('focus', onWindowFocusOrVisible)
    document.addEventListener('visibilitychange', onWindowFocusOrVisible)
    window.addEventListener('pageshow', onWindowFocusOrVisible)
  }

  function detachWakeups(): void {
    if (!wakeupsAttached || typeof window === 'undefined') return
    wakeupsAttached = false
    window.removeEventListener('focus', onWindowFocusOrVisible)
    document.removeEventListener('visibilitychange', onWindowFocusOrVisible)
    window.removeEventListener('pageshow', onWindowFocusOrVisible)
  }

  function clearCopyTimer(): void {
    if (copyTimer !== undefined) {
      window.clearTimeout(copyTimer)
      copyTimer = undefined
    }
  }

  function stopPolling(): void {
    pollSession += 1
    pollAgainAfterFlight = false
    pollInFlight = false
    if (pollTimer !== undefined) {
      window.clearTimeout(pollTimer)
      pollTimer = undefined
    }
    detachWakeups()
  }

  function close(): void {
    stopPolling()
    clearCopyTimer()
    clearSkinRefreshTimer()
    open.value = false
    device.value = null
    waiting.value = false
    error.value = ''
    copied.value = false
    starting.value = false
    openingBrowser.value = false
    linkedHandler = undefined
  }

  function schedulePoll(session: number, delay: number): void {
    if (pollTimer !== undefined) {
      window.clearTimeout(pollTimer)
    }
    pollTimer = window.setTimeout(() => {
      pollTimer = undefined
      void poll(session)
    }, Math.max(60, delay))
  }

  function requestImmediatePoll(): void {
    if (!open.value || !device.value || !waiting.value) return
    if (pollTimer !== undefined) {
      window.clearTimeout(pollTimer)
      pollTimer = undefined
    }
    if (pollInFlight) {
      pollAgainAfterFlight = true
      return
    }
    const elapsed = Date.now() - lastPollAt
    // Returning to the launcher window right after the browser says "done" should
    // pick up the token immediately instead of waiting for the next 5s interval.
    if (elapsed < 600) {
      schedulePoll(pollSession, 600 - elapsed)
      return
    }
    void poll(pollSession)
  }

  async function poll(session: number): Promise<void> {
    if (session !== pollSession || !device.value || !open.value || pollInFlight) return
    let result
    pollInFlight = true
    lastPollAt = Date.now()
    try {
      result = await pollMicrosoftLogin(device.value.deviceCode)
    } catch (cause) {
      result = { status: 'failed' as const, message: cause instanceof Error ? cause.message : String(cause) }
    } finally {
      pollInFlight = false
    }
    const pollAgain = pollAgainAfterFlight
    pollAgainAfterFlight = false
    if (session !== pollSession || !device.value || !open.value) return
    if (result.status === 'pending') {
      failureCount = 0
      schedulePoll(session, pollAgain ? 80 : intervalMs)
      return
    }
    if (result.status === 'slow_down') {
      failureCount = 0
      const suggested = typeof result.interval === 'number' && result.interval > 0 ? result.interval * 1000 : intervalMs + 5000
      intervalMs = Math.min(20000, Math.max(intervalMs + 2000, suggested))
      schedulePoll(session, intervalMs)
      return
    }
    if (result.status === 'failed') {
      failureCount += 1
      if (failureCount <= 2) {
        schedulePoll(session, Math.min(15000, intervalMs + 2000))
        return
      }
      waiting.value = false
      error.value = result.message || '微软登录失败，请重试'
      return
    }
    if (result.status === 'linked') {
      const handler = linkedHandler
      stopPolling()
      open.value = false
      device.value = null
      waiting.value = false
      error.value = ''
      linkedHandler = undefined
      try {
        await refreshAccounts()
      } catch {
        // pollMicrosoftLogin already refreshed accounts when the core returned them
      }
      if (handler) {
        await handler()
      }
      clearSkinRefreshTimer()
      // The avatar PNG is cached in the background after linking; refresh once it lands.
      skinRefreshTimer = window.setTimeout(() => {
        skinRefreshTimer = undefined
        void refreshAccounts().catch(() => undefined)
      }, 1500)
      return
    }
    waiting.value = false
    if (result.status === 'expired') {
      error.value = '登录代码已过期，请重新获取代码'
    } else if (result.status === 'denied') {
      error.value = '登录已在浏览器中取消，请重新获取代码'
    } else {
      error.value = result.message || '微软登录失败，请重试'
    }
  }

  async function reopen(): Promise<void> {
    if (!device.value) return
    openingBrowser.value = true
    try {
      const opened = await openExternalUrl(MICROSOFT_DEVICE_VERIFICATION_URL)
      if (!opened) {
        error.value = '无法自动打开浏览器，请手动打开 https://www.microsoft.com/link 并输入代码'
      }
    } catch {
      error.value = '无法自动打开浏览器，请手动打开 https://www.microsoft.com/link 并输入代码'
    } finally {
      openingBrowser.value = false
    }
  }

  async function copyCode(): Promise<void> {
    const code = device.value?.userCode || ''
    if (!code) return
    copied.value = await copyToClipboard(code)
    clearCopyTimer()
    if (copied.value) {
      copyTimer = window.setTimeout(() => {
        copied.value = false
        copyTimer = undefined
      }, 2400)
    }
  }

  async function start(onLinked?: () => Promise<void> | void): Promise<void> {
    if (starting.value || open.value) return
    if (!isOnline.value) {
      error.value = '当前无网络'
      open.value = true
      return
    }
    starting.value = true
    error.value = ''
    linkedHandler = onLinked
    try {
      const result = await beginMicrosoftLogin()
      if (!result.ok || !result.device) {
        error.value = result.message || '无法获取微软登录代码，请稍后重试'
        open.value = true
        return
      }
      device.value = result.device
      open.value = true
      waiting.value = true
      failureCount = 0
      const seconds = Math.max(3, Math.min(15, result.device.interval || 5))
      intervalMs = seconds * 1000
      copied.value = await copyToClipboard(result.device.userCode)
      if (copied.value) {
        clearCopyTimer()
        copyTimer = window.setTimeout(() => {
          copied.value = false
          copyTimer = undefined
        }, 2400)
      }
      await reopen()
      attachWakeups()
      const session = ++pollSession
      // One early check catches fast approvals; afterwards respect the OAuth interval.
      schedulePoll(session, Math.min(intervalMs, 1200))
    } catch (cause) {
      error.value = cause instanceof Error ? cause.message : '无法获取微软登录代码，请稍后重试'
      open.value = true
    } finally {
      starting.value = false
    }
  }

  async function retry(): Promise<void> {
    const handler = linkedHandler
    close()
    await start(handler)
  }

  function cancel(): void {
    close()
  }

  onBeforeUnmount(() => {
    close()
  })

  return {
    open,
    device,
    starting,
    waiting,
    error,
    copied,
    openingBrowser,
    start,
    retry,
    cancel,
    reopen,
    copyCode,
  }
}
