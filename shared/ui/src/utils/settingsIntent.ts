import { ref } from 'vue'

export type SettingsCategory = 'launch' | 'download' | 'java' | 'bedrock' | 'language' | 'update' | 'data' | 'tools' | 'about'

export interface SettingsIntent {
  category: SettingsCategory
  autoCheck?: boolean
  versionId?: string
  mods?: boolean
  nonce: number
}

export const pendingSettingsIntent = ref<SettingsIntent | null>(null)

export function requestSettingsIntent(category: SettingsCategory, payload: Omit<SettingsIntent, 'category' | 'nonce'> = {}): void {
  pendingSettingsIntent.value = {
    category,
    ...payload,
    nonce: Date.now() + Math.random(),
  }
}

export function openSettingsEvent(): void {
  window.dispatchEvent(new CustomEvent('acl:settings-open'))
}
