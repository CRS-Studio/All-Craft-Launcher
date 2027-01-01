import { reactive } from 'vue'

export interface UiEffects {
  compact: boolean
  calmBackground: boolean
  highContrast: boolean
  customBackgroundBlur: boolean
}

const STORAGE_KEY = 'acl.uiEffects.v1'

function loadUiEffects(): UiEffects {
  const fallback: UiEffects = { compact: false, calmBackground: false, highContrast: false, customBackgroundBlur: false }
  if (typeof window === 'undefined' || typeof window.localStorage === 'undefined') {
    return fallback
  }
  try {
    const raw = window.localStorage.getItem(STORAGE_KEY)
    if (!raw) {
      return fallback
    }
    const parsed = JSON.parse(raw) as Partial<UiEffects>
    return {
      compact: parsed.compact === true,
      calmBackground: parsed.calmBackground === true,
      highContrast: parsed.highContrast === true,
      customBackgroundBlur: parsed.customBackgroundBlur === true,
    }
  } catch {
    return fallback
  }
}

export const uiEffects = reactive<UiEffects>(loadUiEffects())

function persistUiEffects(): void {
  if (typeof window === 'undefined' || typeof window.localStorage === 'undefined') {
    return
  }
  try {
    window.localStorage.setItem(STORAGE_KEY, JSON.stringify(uiEffects))
  } catch {
    void 0
  }
}

export function setUiEffect(key: keyof UiEffects, value: boolean): void {
  uiEffects[key] = value
  persistUiEffects()
}

export function resetUiEffects(): void {
  uiEffects.compact = false
  uiEffects.calmBackground = false
  uiEffects.highContrast = false
  uiEffects.customBackgroundBlur = false
  persistUiEffects()
}
