import { invoke } from '@tauri-apps/api/core'
import { listen, type UnlistenFn } from '@tauri-apps/api/event'
import { onBeforeUnmount, onMounted, ref } from 'vue'

export interface CoreError {
  code: string
  message: string
}

export interface CoreEnvelope<T> {
  apiVersion: number
  ok: boolean
  data: T | null
  error: CoreError | null
}

export interface SystemInfo {
  name: string
  core: string
  version: string
  abiVersion: number
  platform: string
  arch: string
  root: string
}

export interface Pong {
  reply: string
  echo: string
  abiVersion: number
}

export interface CoreEvent {
  seq: number
  type: string
  payload: Record<string, unknown>
}

export type BridgeMode = 'tauri' | 'browser'

export function isTauriRuntime(): boolean {
  return typeof window !== 'undefined' && '__TAURI_INTERNALS__' in window
}

export function useCoreBridge() {
  const info = ref<SystemInfo | null>(null)
  const connected = ref(false)
  const bridgeMode = ref<BridgeMode>('browser')
  const lastPong = ref<Pong | null>(null)
  const lastEvent = ref<CoreEvent | null>(null)
  const error = ref<string | null>(null)
  const busy = ref(false)
  let unlisten: UnlistenFn | null = null

  async function call<T>(command: string, request: Record<string, unknown> = {}): Promise<T> {
    if (!isTauriRuntime()) {
      throw new Error('未连接到启动器服务')
    }
    const envelope = await invoke<CoreEnvelope<T>>(command, { request })
    if (!envelope.ok || envelope.data === null) {
      throw new Error(envelope.error?.message ?? '服务调用失败')
    }
    return envelope.data
  }

  async function refresh(): Promise<void> {
    if (busy.value) {
      return
    }
    error.value = null
    if (!isTauriRuntime()) {
      bridgeMode.value = 'browser'
      connected.value = false
      info.value = null
      lastPong.value = null
      lastEvent.value = null
      return
    }
    bridgeMode.value = 'tauri'
    busy.value = true
    try {
      info.value = await call<SystemInfo>('system_info')
      lastPong.value = await call<Pong>('system_ping', { message: 'acl-ui-boot' })
      connected.value = true
    } catch (cause) {
      connected.value = false
      error.value = cause instanceof Error ? cause.message : String(cause)
    } finally {
      busy.value = false
    }
  }

  onMounted(async () => {
    if (!isTauriRuntime()) {
      return
    }
    try {
      unlisten = await listen<CoreEvent | string>('acl://event', (event) => {
        let parsed: CoreEvent | null = null
        if (typeof event.payload === 'string') {
          try {
            parsed = JSON.parse(event.payload) as CoreEvent
          } catch {
            parsed = null
          }
        } else {
          parsed = event.payload
        }
        if (parsed && typeof parsed.type === 'string') {
          lastEvent.value = parsed
        }
      })
    } catch {
      unlisten = null
    }
    await refresh()
  })

  onBeforeUnmount(() => {
    if (unlisten) {
      unlisten()
      unlisten = null
    }
  })

  return {
    info,
    connected,
    bridgeMode,
    lastPong,
    lastEvent,
    error,
    busy,
    refresh,
  }
}