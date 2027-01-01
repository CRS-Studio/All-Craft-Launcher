import type { TerracottaStatus } from './composables/useAclClient'

export const terracottaActivePhases = [
  'waiting',
  'host-scanning',
  'host-ok',
  'guest-connecting',
  'guest-starting',
  'guest-ok',
]

export const terracottaDifficultyLabels: Record<string, string> = {
  EASIEST: '直连',
  SIMPLE: '简单',
  MEDIUM: '中等',
  TOUGH: '较难',
  UNKNOWN: '检测中',
}

export class TerracottaAbortError extends Error {
  constructor() {
    super('已取消')
    this.name = 'AbortError'
  }
}

/** Terracotta gave up finding the host within its own P2P discovery window. */
export class TerracottaGuestTimeoutError extends Error {
  constructor() {
    super('连接房主超时')
    this.name = 'TerracottaGuestTimeoutError'
  }
}

const TERRACOTTA_ROOM_ALPHABET = '0123456789ABCDEFGHJKLMNPQRSTUVWXYZ'

/**
 * Normalizes a Terracotta room code the same way Terracotta itself parses it:
 * the canonical form is `U/XXXX-XXXX-XXXX-XXXX` where the 16 characters are
 * base-34 and the decoded value must be divisible by 7. Accepts the 19-char
 * body without the `U/` prefix, uppercase/lowercase, and stray spaces.
 */
export function normalizeTerracottaRoomCode(input: string): { code: string; valid: boolean } {
  const compact = input.replace(/\s+/g, '').toUpperCase()
  const parseBody = (start: number): string | null => {
    if (start + 19 > compact.length) return null
    let body = ''
    let remainder = 0
    for (let i = 0; i < 19; i += 1) {
      if (i === 4 || i === 9 || i === 14) {
        if (compact[start + i] !== '-') return null
        body += '-'
        continue
      }
      let ch = compact[start + i]
      if (ch === 'I') ch = '1'
      if (ch === 'O') ch = '0'
      const digit = TERRACOTTA_ROOM_ALPHABET.indexOf(ch)
      if (digit < 0) return null
      remainder = (remainder * 34 + digit) % 7
      body += ch
    }
    return remainder === 0 ? `U/${body}` : null
  }
  for (let pos = 0; pos + 21 <= compact.length; pos += 1) {
    if (compact[pos] === 'U' && compact[pos + 1] === '/') {
      const canonical = parseBody(pos + 2)
      if (canonical) return { code: canonical, valid: true }
    }
  }
  if (compact.length === 19) {
    const canonical = parseBody(0)
    if (canonical) return { code: canonical, valid: true }
  }
  return { code: compact, valid: false }
}

export function terracottaPhase(status: TerracottaStatus | null | undefined): string {
  return status?.phase || status?.state?.state || 'idle'
}

export function terracottaRoomCode(status: TerracottaStatus | null | undefined): string {
  if (!status) {
    return ''
  }
  if (status.room) {
    return status.room
  }
  const nested = status.state?.room
  if (typeof nested === 'string') {
    return nested
  }
  return nested?.id ?? ''
}

export function terracottaGuestUrl(status: TerracottaStatus | null | undefined): string {
  if (!status) {
    return ''
  }
  return status.url || status.state?.url || ''
}

export function terracottaIsActive(status: TerracottaStatus | null | undefined): boolean {
  if (!status) {
    return false
  }
  return Boolean(status.running) || terracottaActivePhases.includes(terracottaPhase(status))
}

export function terracottaExceptionText(status: TerracottaStatus, guest: boolean): string {
  const type = status.type ?? status.state?.type
  if (type === 0) return guest ? '连接房主超时' : '创建房间超时 请先开放局域网'
  if (type === 1) return '房主拒绝了连接'
  if (type === 2) return '本机联机组件异常'
  if (type === 3) return '房主联机组件异常'
  if (type === 4) return '房主游戏连接已断开'
  if (type === 5) return '房间数据异常'
  return guest ? '加入联机房间失败' : '联机房间创建失败'
}

function waitWithSignal(ms: number, signal?: AbortSignal): Promise<void> {
  return new Promise((resolve, reject) => {
    if (signal?.aborted) {
      reject(new TerracottaAbortError())
      return
    }
    const onAbort = (): void => {
      window.clearTimeout(timer)
      reject(new TerracottaAbortError())
    }
    const timer = window.setTimeout(() => {
      signal?.removeEventListener('abort', onAbort)
      resolve()
    }, ms)
    signal?.addEventListener('abort', onAbort, { once: true })
  })
}

export interface TerracottaWaitOptions {
  guest: boolean
  timeoutMs: number
  timeoutMessage: string
  refresh: () => Promise<TerracottaStatus>
  onStatus?: (status: TerracottaStatus, phase: string) => void
  initial?: TerracottaStatus | null
  signal?: AbortSignal
}

export interface TerracottaReadyResult {
  status: TerracottaStatus
  roomCode: string
  url: string
}

export async function waitForTerracottaReady(options: TerracottaWaitOptions): Promise<TerracottaReadyResult> {
  const startedAt = Date.now()
  let idleCount = 0
  let status = options.initial ?? (await options.refresh())
  for (;;) {
    if (options.signal?.aborted) {
      throw new TerracottaAbortError()
    }
    const phase = terracottaPhase(status)
    options.onStatus?.(status, phase)
    if (options.guest) {
      if (phase === 'guest-ok') {
        const url = terracottaGuestUrl(status)
        if (!url) {
          throw new Error('联机组件未返回房间地址')
        }
        return { status, roomCode: terracottaRoomCode(status), url }
      }
      if (phase === 'exception') {
        const exceptionType = status.type ?? status.state?.type
        if (exceptionType === 0) {
          throw new TerracottaGuestTimeoutError()
        }
        throw new Error(terracottaExceptionText(status, true))
      }
      if (!status.running && !['guest-connecting', 'guest-starting'].includes(phase)) {
        idleCount += 1
        if (idleCount >= 4) {
          throw new Error('联机组件已停止')
        }
      } else {
        idleCount = 0
      }
    } else {
      if (phase === 'host-ok') {
        const roomCode = terracottaRoomCode(status)
        if (roomCode) {
          return { status, roomCode, url: '' }
        }
      }
      if (phase === 'exception') {
        throw new Error(terracottaExceptionText(status, false))
      }
      if (!status.running && !['host-scanning', 'waiting'].includes(phase)) {
        idleCount += 1
        if (idleCount >= 4) {
          throw new Error('联机组件已停止')
        }
      } else {
        idleCount = 0
      }
    }
    const elapsed = Date.now() - startedAt
    if (elapsed >= options.timeoutMs) {
      throw new Error(options.timeoutMessage)
    }
    const delay = elapsed < 8000 ? 300 : elapsed < 30000 ? 500 : 800
    await waitWithSignal(delay, options.signal)
    status = await options.refresh()
  }
}

export interface TerracottaGuestWaitOptions extends TerracottaWaitOptions {
  /** Resets Terracotta back to the waiting state before retrying. */
  reset: () => Promise<unknown>
  /** Starts guesting again and returns the fresh status. */
  rejoin: () => Promise<TerracottaStatus>
  /** Total time budget across all retries. */
  totalTimeoutMs?: number
  maxAttempts?: number
  onRetry?: (attempt: number) => void
}

/**
 * Terracotta's EasyTier P2P handshake can take longer than its internal
 * 15-second discovery window, especially on slow NAT traversal paths.  HMCL
 * lets users retry; we retry automatically so a slow host connection does not
 * fail with "连接房主超时" on the first miss.
 */
export async function waitForTerracottaGuestReady(options: TerracottaGuestWaitOptions): Promise<TerracottaReadyResult> {
  const startedAt = Date.now()
  const totalTimeoutMs = options.totalTimeoutMs ?? options.timeoutMs ?? 120000
  const maxAttempts = options.maxAttempts ?? 3
  let attempt = 1
  let initial = options.initial ?? null
  for (;;) {
    const remaining = Math.max(10000, totalTimeoutMs - (Date.now() - startedAt))
    try {
      return await waitForTerracottaReady({
        guest: true,
        timeoutMs: remaining,
        timeoutMessage: options.timeoutMessage || '多次连接房主超时，请确认房主已开放局域网并保持房间开启',
        initial,
        refresh: options.refresh,
        signal: options.signal,
        onStatus: options.onStatus,
      })
    } catch (cause) {
      if (options.signal?.aborted || cause instanceof TerracottaAbortError) {
        throw cause
      }
      const retryable = cause instanceof TerracottaGuestTimeoutError
      const outOfBudget = Date.now() - startedAt >= totalTimeoutMs || attempt >= maxAttempts
      if (!retryable || outOfBudget) {
        if (retryable) {
          throw new Error('连接房主超时，请确认房主已开放局域网并保持房间开启，然后重试')
        }
        throw cause
      }
      attempt += 1
      options.onRetry?.(attempt)
      try {
        await options.reset()
      } catch {
        // Best-effort reset; the next join call re-validates the state.
      }
      await waitWithSignal(1200, options.signal)
      initial = await options.rejoin()
    }
  }
}
