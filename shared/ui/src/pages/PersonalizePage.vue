<script setup lang="ts">
import SkinFace from '../components/SkinFace.vue'
import { computed, nextTick, onMounted, ref, watch } from 'vue'
import AclIcon from '../components/AclIcon.vue'
import HoverTip from '../components/HoverTip.vue'
import { useAclClient } from '../composables/useAclClient'
import { appearanceThemes, type AppearanceTheme, type IconThemeId, type ThemeId } from '../themes'
import { playStaggerReveal } from '../utils/reveal'
import { resetUiEffects, setUiEffect, uiEffects } from '../utils/uiEffects'

const client = useAclClient()
const themes = appearanceThemes
const fileInput = ref<HTMLInputElement | null>(null)
const themeGrid = ref<HTMLElement | null>(null)
const busy = ref<'' | 'theme' | 'background' | 'icons' | 'reset'>('')
const feedback = ref('')
const feedbackError = ref(false)

const themeId = computed(() => client.config.value.theme)
const activeTheme = computed(() => themes.find((theme) => theme.id === themeId.value) ?? themes[0])
const backgroundImage = computed(() => client.customWallpaper.value)
const iconTheme = computed(() => client.config.value.iconTheme)
const hasCustomBackground = computed(() => backgroundImage.value.length > 0)
const animationsEnabled = computed(() => client.config.value.animationsEnabled !== false)
const transparencyEnabled = computed(() => client.config.value.transparencyEnabled !== false)
const previewName = computed(() => client.microsoftAccount.value?.name || client.config.value.offlineUsername || 'Player')
const previewAccountType = computed(() => (client.accounts.value.microsoft.linked ? '微软账号' : '离线模式'))
const previewVersion = computed(() => client.config.value.selectedJavaVersion || '未选择版本')
const isDefaultAppearance = computed(
  () =>
    themeId.value === 'white' &&
    !hasCustomBackground.value &&
    iconTheme.value === 'fluent' &&
    animationsEnabled.value &&
    transparencyEnabled.value &&
    !uiEffects.compact &&
    !uiEffects.calmBackground &&
    !uiEffects.highContrast &&
    !uiEffects.customBackgroundBlur,
)
const backgroundSizeLabel = computed(() => {
  const bytes = Math.round(backgroundImage.value.length * 0.75)
  if (bytes >= 1024 * 1024) {
    return `${(bytes / 1024 / 1024).toFixed(2)} MB`
  }
  return `${Math.max(1, Math.round(bytes / 1024))} KB`
})
const frameStyle = computed(() =>
  hasCustomBackground.value
    ? {
        backgroundImage: `url("${backgroundImage.value}")`,
      }
    : {},
)

function errorMessage(cause: unknown): string {
  return cause instanceof Error ? cause.message : String(cause)
}

function showFeedback(message: string, isError = false): void {
  feedback.value = message
  feedbackError.value = isError
}

interface ViewTransitionHandle {
  updateCallbackDone: Promise<void>
  finished: Promise<void>
}

type ViewTransitionDocument = Document & {
  startViewTransition?: (callback: () => void | Promise<void>) => ViewTransitionHandle
}

async function runAppearanceTransition(apply: () => Promise<void>): Promise<void> {
  const startViewTransition = (document as ViewTransitionDocument).startViewTransition
  if (!animationsEnabled.value || typeof startViewTransition !== 'function') {
    await apply()
    return
  }
  let failure: unknown = null
  let failed = false
  const transition = startViewTransition.call(document, async () => {
    try {
      await apply()
    } catch (cause) {
      failed = true
      failure = cause
    }
  })
  await transition.updateCallbackDone.catch(() => undefined)
  transition.finished.catch(() => undefined)
  if (failed) {
    throw failure
  }
}

async function chooseTheme(id: ThemeId): Promise<void> {
  if (id === themeId.value || busy.value) {
    return
  }
  busy.value = 'theme'
  showFeedback('')
  try {
    await runAppearanceTransition(() => client.updateConfig({ theme: id }))
  } catch (cause) {
    showFeedback(errorMessage(cause), true)
  } finally {
    busy.value = ''
  }
}

async function chooseAnimations(event: Event): Promise<void> {
  const enabled = (event.target as HTMLInputElement).checked
  if (busy.value) {
    return
  }
  try {
    await client.updateConfig({ animationsEnabled: enabled })
  } catch (cause) {
    showFeedback(errorMessage(cause), true)
  }
}

async function chooseTransparency(event: Event): Promise<void> {
  const enabled = (event.target as HTMLInputElement).checked
  if (busy.value) {
    return
  }
  try {
    await client.updateConfig({ transparencyEnabled: enabled })
  } catch (cause) {
    showFeedback(errorMessage(cause), true)
  }
}

type LocalEffectKey = 'compact' | 'calmBackground' | 'highContrast' | 'customBackgroundBlur'
const backgroundBlurHint = ref(false)

function chooseLocalEffect(key: LocalEffectKey, event: Event): void {
  setUiEffect(key, (event.target as HTMLInputElement).checked)
  if (key === 'customBackgroundBlur') {
    backgroundBlurHint.value = false
  }
}

function handleBackgroundBlurRow(event: MouseEvent): void {
  if (hasCustomBackground.value) {
    return
  }
  event.preventDefault()
  backgroundBlurHint.value = true
}

const calmBackgroundHint = ref(false)

function handleCalmBackgroundRow(event: MouseEvent): void {
  if (!hasCustomBackground.value) {
    return
  }
  event.preventDefault()
  calmBackgroundHint.value = true
}

watch(hasCustomBackground, (available) => {
  if (available) {
    backgroundBlurHint.value = false
    calmBackgroundHint.value = false
    if (uiEffects.calmBackground) {
      setUiEffect('calmBackground', false)
    }
  } else if (uiEffects.customBackgroundBlur) {
    setUiEffect('customBackgroundBlur', false)
  }
})

async function chooseIconTheme(id: IconThemeId): Promise<void> {
  if (id === iconTheme.value || busy.value) {
    return
  }
  busy.value = 'icons'
  showFeedback('')
  try {
    await runAppearanceTransition(() => client.updateConfig({ iconTheme: id }))
  } catch (cause) {
    showFeedback(errorMessage(cause), true)
  } finally {
    busy.value = ''
  }
}

function pickBackground(): void {
  if (busy.value) {
    return
  }
  fileInput.value?.click()
}

function readFileAsDataUrl(file: File): Promise<string> {
  return new Promise((resolve, reject) => {
    const reader = new FileReader()
    reader.onload = () => resolve(String(reader.result))
    reader.onerror = () => reject(new Error('图片读取失败'))
    reader.readAsDataURL(file)
  })
}

function loadImageElement(source: string): Promise<HTMLImageElement> {
  return new Promise((resolve, reject) => {
    const image = new Image()
    image.onload = () => resolve(image)
    image.onerror = () => reject(new Error('无法读取图片'))
    image.src = source
  })
}

async function compressBackground(file: File): Promise<string> {
  if (!['image/png', 'image/jpeg', 'image/webp'].includes(file.type)) {
    throw new Error('支持 PNG、JPG 和 WebP 图片')
  }
  if (file.size > 12 * 1024 * 1024) {
    throw new Error('图片不能超过 12 MB')
  }
  const raw = await readFileAsDataUrl(file)
  const image = await loadImageElement(raw)
  const maxWidth = 1600
  const maxHeight = 1000
  const scale = Math.min(1, maxWidth / image.naturalWidth, maxHeight / image.naturalHeight)
  const width = Math.max(1, Math.round(image.naturalWidth * scale))
  const height = Math.max(1, Math.round(image.naturalHeight * scale))
  const canvas = document.createElement('canvas')
  canvas.width = width
  canvas.height = height
  const context = canvas.getContext('2d')
  if (!context) {
    throw new Error('当前环境无法处理图片')
  }
  context.fillStyle = '#f2f5f0'
  context.fillRect(0, 0, width, height)
  context.imageSmoothingEnabled = true
  context.imageSmoothingQuality = 'high'
  context.drawImage(image, 0, 0, width, height)
  for (const quality of [0.82, 0.7, 0.58]) {
    const output = canvas.toDataURL('image/jpeg', quality)
    if (output.length <= 2 * 1024 * 1024) {
      return output
    }
  }
  throw new Error('压缩后图片仍超过 2 MB')
}

async function onFileChange(event: Event): Promise<void> {
  const input = event.target as HTMLInputElement
  const file = input.files?.[0]
  input.value = ''
  if (!file || busy.value) {
    return
  }
  busy.value = 'background'
  showFeedback('')
  try {
    const dataUrl = await compressBackground(file)
    await client.saveCustomWallpaper(dataUrl)
    if (uiEffects.calmBackground) {
      setUiEffect('calmBackground', false)
    }
  } catch (cause) {
    showFeedback(errorMessage(cause), true)
  } finally {
    busy.value = ''
  }
}

async function removeBackground(): Promise<void> {
  if (busy.value || !hasCustomBackground.value) {
    return
  }
  busy.value = 'background'
  showFeedback('')
  try {
    await client.clearCustomWallpaper()
  } catch (cause) {
    showFeedback(errorMessage(cause), true)
  } finally {
    busy.value = ''
  }
}

async function resetAppearance(): Promise<void> {
  if (isDefaultAppearance.value || busy.value) {
    return
  }
  busy.value = 'reset'
  showFeedback('')
  try {
    await runAppearanceTransition(async () => {
      await client.clearCustomWallpaper()
      await client.updateConfig({ theme: 'white', iconTheme: 'fluent', animationsEnabled: true, transparencyEnabled: true })
      resetUiEffects()
    })
  } catch (cause) {
    showFeedback(errorMessage(cause), true)
  } finally {
    busy.value = ''
  }
}

function revealThemeCards(): void {
  void nextTick(() => {
    if (typeof window === 'undefined') {
      return
    }
    window.requestAnimationFrame(() => {
      if (client.activeNav.value !== 'personalize' || !themeGrid.value) {
        return
      }
      playStaggerReveal(Array.from(themeGrid.value.children), {
        fromAbove: true,
        offsetY: -14,
        durationMs: 300,
        staggerMs: 26,
        maxStaggerIndex: 12,
        startScale: 0.985,
      })
    })
  })
}

watch(
  () => client.activeNav.value,
  (next, previous) => {
    if (next === 'personalize' && previous !== 'personalize') {
      revealThemeCards()
    }
  },
  { flush: 'post' },
)

onMounted(() => {
  if (client.activeNav.value === 'personalize') {
    revealThemeCards()
  }
})

function swatch(theme: AppearanceTheme): Record<string, string> {
  return {
    background: theme.bg,
  }
}
</script>

<template>
  <section class="personalize-page" aria-label="个性化">
    <aside class="appearance-preview">
      <div v-if="hasCustomBackground" class="appearance-preview__head">
        <span class="appearance-preview__chip">自定义背景</span>
      </div>

      <div class="appearance-preview__frame" :class="{ 'has-wallpaper': hasCustomBackground }" :style="frameStyle">
        <div class="preview-window" :class="{ 'is-wallpaper': hasCustomBackground, 'is-translucent': hasCustomBackground && transparencyEnabled, 'is-blurred': hasCustomBackground && transparencyEnabled && uiEffects.customBackgroundBlur }">
          <div class="preview-window__bar">
            <img src="/logo/acl-logo-128.png" alt="" draggable="false" />
            <span>All craft launcher</span>
            <i aria-hidden="true" />
          </div>
          <div class="preview-window__body">
            <div class="preview-window__top">
              <div class="preview-window__user">
                <SkinFace :skin="client.currentSkin.value" />
                <div>
                  <strong>{{ previewName }}</strong>
                  <small>{{ previewAccountType }}</small>
                </div>
              </div>
              <div class="preview-window__tabs">
                <span class="is-active">Java 启动</span>
                <span>基岩启动</span>
              </div>
            </div>
            <div class="preview-window__stage">
              <img src="/logos/java-edition-app.png" alt="" draggable="false" />
              <div class="preview-window__edition">
                <strong>Minecraft</strong>
                <small>Java Edition</small>
              </div>
            </div>
            <div class="preview-window__panel">
              <div class="preview-window__version">
                <small>游戏版本</small>
                <strong>{{ previewVersion }}</strong>
              </div>
              <span class="preview-window__launch">启动游戏</span>
            </div>
          </div>
        </div>
      </div>

      <div class="appearance-preview__copy">
        <h1>{{ hasCustomBackground ? '自定义背景' : activeTheme.name }}</h1>
        <p v-if="hasCustomBackground">当前主题 · {{ activeTheme.name }}</p>
      </div>

      <div class="appearance-preview__foot">
        <span class="appearance-preview__saved">
          <i aria-hidden="true" />
          <span>自动保存</span>
        </span>
        <button
          class="reset-button"
          type="button"
          :disabled="isDefaultAppearance || busy === 'reset'"
          @click="resetAppearance"
        >
          <AclIcon name="arrow_clockwise_20_regular" :size="12" />
          <span>{{ busy === 'reset' ? '正在恢复' : '恢复默认' }}</span>
        </button>
      </div>
    </aside>

    <div class="personalize-panels">
      <section class="personalize-panel personalize-panel--themes">
        <div class="panel-head">
          <div>
            <h2>主题</h2>
          </div>
        </div>

        <div ref="themeGrid" class="theme-grid" role="radiogroup" aria-label="主题配色">
          <button
            v-for="theme in themes"
            :key="theme.id"
            class="theme-card"
            :class="{ 'is-selected': theme.id === themeId }"
            type="button"
            role="radio"
            :aria-checked="theme.id === themeId"
            :aria-label="`选择${theme.name}主题`"
            :disabled="busy !== ''"
            @click="chooseTheme(theme.id)"
          >
            <span class="theme-card__canvas" :style="swatch(theme)">
              <span class="theme-card__glow" :style="{ background: theme.lime }" aria-hidden="true" />
              <span class="theme-card__surface" :style="{ background: theme.surface }">
                <span class="theme-card__avatar" :style="{ background: theme.accent }" />
                <span class="theme-card__text">
                  <i :style="{ background: theme.text }" />
                  <i :style="{ background: theme.textMuted }" />
                </span>
                <span class="theme-card__cta" :style="{ background: theme.accent }" />
              </span>
            </span>
            <span class="theme-card__foot">
              <span class="theme-card__name">{{ theme.name }}</span>
              <span v-if="theme.id === themeId" class="theme-card__check" aria-hidden="true">
                <AclIcon name="checkmark_16_regular" :size="10" />
              </span>
            </span>
          </button>
        </div>
      </section>

      <div class="personalize-lower">
        <section class="personalize-panel personalize-panel--background">
          <div class="panel-head">
            <div>
              <h2>自定义背景</h2>
            </div>
            <span v-if="hasCustomBackground" class="panel-head__badge">已启用</span>
          </div>

          <div class="background-body">
            <div v-if="hasCustomBackground" class="background-current">
              <span class="background-current__thumb" :style="{ backgroundImage: `url(&quot;${backgroundImage}&quot;)` }" />
              <div class="background-current__copy">
                <strong>本地背景图</strong>
                <span>已保存 {{ backgroundSizeLabel }}</span>
              </div>
              <div class="background-current__actions">
                <button
                  class="ghost-button"
                  type="button"
                  :disabled="busy === 'background'"
                  @click="pickBackground"
                >
                  {{ busy === 'background' ? '处理中' : '更换' }}
                </button>
                <button
                  class="ghost-button ghost-button--danger"
                  type="button"
                  :disabled="busy === 'background'"
                  @click="removeBackground"
                >
                  移除
                </button>
              </div>
            </div>

            <button
              v-else
              class="background-empty"
              type="button"
              :disabled="busy === 'background'"
              @click="pickBackground"
            >
              <span class="background-empty__icon">
                <AclIcon name="folder_open_20_regular" :size="18" />
              </span>
              <span class="background-empty__copy">
                <strong>{{ busy === 'background' ? '正在压缩并保存图片' : '选择一张本地图片' }}</strong>
                <small>PNG JPG WebP 最大 12 MB</small>
              </span>
              <span class="background-empty__action">浏览</span>
            </button>

            <input
              ref="fileInput"
              class="background-input"
              type="file"
              accept="image/png,image/jpeg,image/webp"
              @change="onFileChange"
            />
          </div>
        </section>

        <section class="personalize-panel personalize-panel--icons">
          <div class="panel-head">
            <div>
              <h2>导航图标</h2>
            </div>
          </div>

          <div class="icon-options" role="radiogroup" aria-label="导航图标风格">
            <button
              class="icon-option"
              :class="{ 'is-selected': iconTheme === 'fluent' }"
              type="button"
              role="radio"
              :aria-checked="iconTheme === 'fluent'"
              :disabled="busy !== ''"
              @click="chooseIconTheme('fluent')"
            >
              <span class="icon-option__demo">
                <AclIcon name="play_24_regular" :size="15" />
                <AclIcon name="arrow_download_24_regular" :size="15" />
                <AclIcon name="color_24_regular" :size="15" />
              </span>
              <span class="icon-option__copy">
                <strong>简洁线条</strong>
              </span>
              <span class="icon-option__radio" aria-hidden="true" />
            </button>

            <button
              class="icon-option"
              :class="{ 'is-selected': iconTheme === 'color' }"
              type="button"
              role="radio"
              :aria-checked="iconTheme === 'color'"
              :disabled="busy !== ''"
              @click="chooseIconTheme('color')"
            >
              <span class="icon-option__demo icon-option__demo--color">
                <span><AclIcon name="play_24_regular" :size="13" /></span>
                <span><AclIcon name="arrow_download_24_regular" :size="13" /></span>
                <span><AclIcon name="color_24_regular" :size="13" /></span>
              </span>
              <span class="icon-option__copy">
                <strong>柔彩卡片</strong>
              </span>
              <span class="icon-option__radio" aria-hidden="true" />
            </button>
          </div>
        </section>
      </div>

      <section class="personalize-panel personalize-effects">
        <div class="panel-head">
          <div>
            <h2>界面效果</h2>
          </div>
        </div>
        <div class="effects-list">
          <label class="effect-row">
            <span class="effect-row__copy">
              <strong>界面动效</strong>
            </span>
            <HoverTip text="启用页面切换与交互过渡动画">
              <input
                data-personalize-animations
                type="checkbox"
                :checked="animationsEnabled"
                :disabled="busy !== ''"
                @change="chooseAnimations"
              />
              <span class="effect-switch" aria-hidden="true"><i /></span>
            </HoverTip>
          </label>
          <label class="effect-row">
            <span class="effect-row__copy">
              <strong>透明材质</strong>
            </span>
            <HoverTip text="导航与浮层使用半透明磨砂背景">
              <input
                type="checkbox"
                :checked="transparencyEnabled"
                :disabled="busy !== ''"
                @change="chooseTransparency"
              />
              <span class="effect-switch" aria-hidden="true"><i /></span>
            </HoverTip>
          </label>
          <label class="effect-row">
            <span class="effect-row__copy">
              <strong>紧凑排版</strong>
            </span>
            <HoverTip text="缩小全局字号与控件间距，同屏显示更多内容">
              <input type="checkbox" :checked="uiEffects.compact" @change="chooseLocalEffect('compact', $event)" />
              <span class="effect-switch" aria-hidden="true"><i /></span>
            </HoverTip>
          </label>
          <label class="effect-row" :class="{ 'is-disabled': hasCustomBackground }" @click="handleCalmBackgroundRow">
            <span class="effect-row__copy">
              <strong>简洁背景</strong>
              <em v-if="calmBackgroundHint && hasCustomBackground" class="effect-row__warn">使用自定义背景时不可用</em>
            </span>
            <HoverTip :text="hasCustomBackground ? '已启用自定义背景，简洁背景不可用' : '隐藏背景点阵与光晕，只保留纯色主题背景'">
              <input
                type="checkbox"
                :checked="uiEffects.calmBackground && !hasCustomBackground"
                :disabled="hasCustomBackground"
                @change="chooseLocalEffect('calmBackground', $event)"
              />
              <span class="effect-switch" aria-hidden="true"><i /></span>
            </HoverTip>
          </label>
          <label class="effect-row">
            <span class="effect-row__copy">
              <strong>增强对比度</strong>
            </span>
            <HoverTip text="加深次要文字与边框，提升可读性">
              <input type="checkbox" :checked="uiEffects.highContrast" @change="chooseLocalEffect('highContrast', $event)" />
              <span class="effect-switch" aria-hidden="true"><i /></span>
            </HoverTip>
          </label>
          <label class="effect-row" :class="{ 'is-disabled': !hasCustomBackground }" @click="handleBackgroundBlurRow">
            <span class="effect-row__copy">
              <strong>自定义背景虚化</strong>
              <em v-if="backgroundBlurHint && !hasCustomBackground" class="effect-row__warn">请使用自定义背景</em>
            </span>
            <HoverTip text="虚化背景图并降低色彩，突出主题色">
              <input
                type="checkbox"
                :checked="uiEffects.customBackgroundBlur && hasCustomBackground"
                :disabled="!hasCustomBackground"
                @change="chooseLocalEffect('customBackgroundBlur', $event)"
              />
              <span class="effect-switch" aria-hidden="true"><i /></span>
            </HoverTip>
          </label>
        </div>
      </section>

      <p v-if="feedback" class="personalize-feedback" :class="{ 'is-error': feedbackError }" role="status">
        {{ feedback }}
      </p>
    </div>
  </section>
</template>

<style scoped>
.personalize-page {
  display: grid;
  grid-template-columns: 270px minmax(0, 1fr);
  gap: clamp(18px, 2.4vw, 30px);
  width: 100%;
  height: 100%;
  padding: 20px clamp(26px, 3.4vw, 48px) 10px;
  overflow-y: auto;
}

.appearance-preview {
  display: flex;
  flex-direction: column;
  align-self: start;
  padding: 18px 18px 15px;
  border: 1px solid var(--border);
  border-radius: 21px;
  background: var(--surface);
  box-shadow:
    0 26px 55px -36px var(--shadow),
    0 6px 16px -12px var(--shadow-soft);
}

.appearance-preview__head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
}

.appearance-preview__eyebrow {
  color: var(--text-3);
  font-size: 11px;
  font-weight: 650;
  letter-spacing: 0.04em;
}

.appearance-preview__chip {
  display: inline-flex;
  align-items: center;
  height: 21px;
  padding: 0 8px;
  border-radius: 999px;
  background: var(--accent-soft);
  color: var(--accent-strong);
  font-size: 10px;
  font-weight: 650;
}

.appearance-preview__frame {
  position: relative;
  display: flex;
  align-items: center;
  justify-content: center;
  height: 186px;
  margin-top: 13px;
  padding: 8px;
  overflow: hidden;
  border: 1px solid var(--border);
  border-radius: 15px;
  background-color: var(--surface-2);
  background-position: center;
  background-size: cover;
}

.appearance-preview__frame.has-wallpaper::before {
  position: absolute;
  inset: 0;
  background: linear-gradient(
    180deg,
    color-mix(in srgb, var(--bg) 26%, transparent),
    color-mix(in srgb, var(--bg) 58%, transparent)
  );
  content: "";
}

.preview-window {
  position: relative;
  width: 100%;
  overflow: hidden;
  border: 1px solid var(--border-strong);
  border-radius: 10px;
  background: var(--bg);
  box-shadow:
    0 18px 30px -18px var(--shadow),
    0 4px 10px -6px var(--shadow-soft);
}

.preview-window__bar {
  display: flex;
  align-items: center;
  gap: 5px;
  height: 23px;
  padding: 0 8px;
  background: var(--surface);
  border-bottom: 1px solid var(--border);
}

.preview-window__bar img {
  width: 10px;
  height: 10px;
}

.preview-window__bar span {
  color: var(--text);
  font-family: var(--font-display);
  font-size: 7.5px;
  font-weight: 750;
  letter-spacing: -0.01em;
}

.preview-window__bar i {
  width: 14px;
  height: 4px;
  margin-left: auto;
  border-radius: 999px;
  background: var(--accent-soft);
}

.preview-window__body {
  display: flex;
  flex-direction: column;
  gap: 7px;
  padding: 9px 9px 10px;
  background: linear-gradient(
    140deg,
    color-mix(in srgb, var(--glow-a) 55%, transparent),
    transparent 68%
  );
}

.preview-window__top {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 6px;
}

.preview-window__user {
  display: flex;
  align-items: center;
  gap: 5px;
  padding: 4px 6px 4px 4px;
  border: 1px solid var(--border);
  border-radius: 7px;
  background: var(--surface);
}

.preview-window__user .skin-face,
.preview-window__user img {
  width: 16px;
  height: 16px;
  border-radius: 4px;
}

.preview-window__user div {
  display: flex;
  flex-direction: column;
  gap: 1px;
}

.preview-window__user strong {
  color: var(--text);
  font-size: 6.5px;
  font-weight: 700;
  line-height: 1.15;
}

.preview-window__user small {
  color: var(--text-3);
  font-size: 5.5px;
  line-height: 1.15;
}

.preview-window__tabs {
  display: flex;
  padding: 2px;
  border-radius: 6px;
  background: var(--segmented-bg);
}

.preview-window__tabs span {
  padding: 3px 5px;
  border-radius: 4px;
  color: var(--text-3);
  font-size: 5.5px;
  font-weight: 650;
}

.preview-window__tabs span.is-active {
  background: var(--surface);
  color: var(--text);
  box-shadow: 0 1px 3px -1px var(--shadow-soft);
}

.preview-window__stage {
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 7px;
  padding: 7px 0 5px;
}

.preview-window__stage img {
  width: 34px;
  height: 34px;
  filter: drop-shadow(0 6px 8px var(--shadow-soft));
}

.preview-window__edition {
  display: flex;
  flex-direction: column;
  gap: 2px;
}

.preview-window__edition strong {
  color: var(--text);
  font-family: var(--font-display);
  font-size: 9px;
  font-weight: 800;
  letter-spacing: -0.02em;
  line-height: 1.1;
}

.preview-window__edition small {
  color: var(--text-3);
  font-size: 6px;
  line-height: 1.1;
}

.preview-window__panel {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 6px;
  padding: 6px 7px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface);
  box-shadow: 0 12px 20px -14px var(--shadow);
}

.preview-window__version {
  display: flex;
  flex-direction: column;
  gap: 1px;
}

.preview-window__version small {
  color: var(--text-3);
  font-size: 5px;
  line-height: 1.1;
}

.preview-window__version strong {
  color: var(--text);
  font-family: var(--font-display);
  font-size: 7px;
  font-weight: 750;
  line-height: 1.1;
}

.preview-window__launch {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  height: 17px;
  padding: 0 8px;
  border-radius: 5px;
  background: var(--accent);
  color: var(--accent-contrast);
  font-size: 6px;
  font-weight: 750;
}

.appearance-preview__copy {
  margin-top: 14px;
}

.appearance-preview__copy h1 {
  color: var(--text);
  font-family: var(--font-display);
  font-size: 25px;
  font-weight: 800;
  line-height: 1.15;
  letter-spacing: -0.03em;
}

.appearance-preview__copy p {
  margin-top: 6px;
  color: var(--text-2);
  font-size: 11.5px;
  line-height: 1.65;
}

.appearance-preview__foot {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  margin-top: 15px;
  padding-top: 12px;
  border-top: 1px solid var(--border);
}

.appearance-preview__saved {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  color: var(--text-3);
  font-size: 10px;
  line-height: 1.35;
}

.appearance-preview__saved i {
  width: 6px;
  height: 6px;
  border-radius: 50%;
  background: var(--accent);
  box-shadow: 0 0 0 3px var(--accent-soft);
}

.reset-button {
  display: inline-flex;
  align-items: center;
  gap: 4px;
  flex: 0 0 auto;
  height: 27px;
  padding: 0 8px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background: var(--surface-2);
  color: var(--text-2);
  font-size: 10px;
  font-weight: 600;
  transition:
    border-color 140ms ease,
    color 140ms ease,
    transform 120ms ease;
}

.reset-button:hover:not(:disabled) {
  border-color: var(--border-strong);
  color: var(--text);
}

.reset-button:active:not(:disabled) {
  transform: scale(0.97);
}

.reset-button:disabled {
  opacity: 0.45;
}

.personalize-panels {
  display: flex;
  flex-direction: column;
  gap: 11px;
  min-width: 0;
}

.personalize-panel {
  padding: 14px 16px 15px;
  border: 1px solid var(--border);
  border-radius: 18px;
  background: var(--surface);
  box-shadow:
    0 22px 48px -38px var(--shadow),
    0 4px 12px -10px var(--shadow-soft);
}

.panel-head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 12px;
}

.panel-head h2 {
  color: var(--text);
  font-family: var(--font-display);
  font-size: 14.5px;
  font-weight: 750;
  line-height: 1.25;
  letter-spacing: -0.015em;
}

.panel-head p {
  margin-top: 3px;
  color: var(--text-3);
  font-size: 10.8px;
  line-height: 1.5;
}

.panel-head__badge {
  display: inline-flex;
  align-items: center;
  flex: 0 0 auto;
  height: 22px;
  padding: 0 8px;
  border-radius: 999px;
  background: var(--surface-2);
  color: var(--text-3);
  font-size: 10px;
  font-weight: 600;
}

.panel-head__badge {
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.theme-grid {
  display: grid;
  grid-template-columns: repeat(4, minmax(0, 1fr));
  gap: 9px;
  margin-top: 12px;
}

.theme-card {
  display: flex;
  flex-direction: column;
  gap: 6px;
  min-width: 0;
  padding: 6px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface-2);
  text-align: left;
  transition:
    border-color 150ms ease,
    transform 150ms cubic-bezier(0.22, 0.8, 0.24, 1),
    box-shadow 150ms ease;
}

.theme-card:hover:not(:disabled) {
  border-color: var(--border-strong);
  transform: translateY(-1px);
}

.theme-card:active:not(:disabled) {
  transform: scale(0.985);
}

.theme-card:disabled {
  cursor: default;
}

.theme-card.is-selected {
  border-color: color-mix(in srgb, var(--accent) 45%, var(--border));
  background: var(--surface);
  box-shadow: 0 10px 20px -14px var(--shadow);
}

.theme-card__canvas {
  position: relative;
  display: block;
  height: 47px;
  overflow: hidden;
  border-radius: 8px;
  border: 1px solid rgba(25, 45, 28, 0.06);
}

.theme-card__glow {
  position: absolute;
  top: -15px;
  right: -8px;
  width: 45px;
  height: 45px;
  border-radius: 50%;
  filter: blur(10px);
  opacity: 0.46;
}

.theme-card__surface {
  position: absolute;
  top: 8px;
  right: 7px;
  bottom: 0;
  left: 7px;
  display: flex;
  align-items: center;
  gap: 4px;
  padding: 0 5px;
  border-radius: 6px 6px 0 0;
  box-shadow: 0 5px 11px -8px rgba(18, 32, 20, 0.36);
}

.theme-card__avatar {
  flex: 0 0 auto;
  width: 12px;
  height: 12px;
  border-radius: 4px;
}

.theme-card__text {
  display: flex;
  flex: 1;
  flex-direction: column;
  gap: 3px;
  min-width: 0;
}

.theme-card__text i {
  display: block;
  width: 82%;
  height: 3px;
  border-radius: 999px;
  opacity: 0.78;
}

.theme-card__text i + i {
  width: 58%;
  opacity: 0.42;
}

.theme-card__cta {
  flex: 0 0 auto;
  width: 16px;
  height: 8px;
  border-radius: 3px;
}

.theme-card__foot {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 4px;
  padding: 0 2px 1px;
}

.theme-card__name {
  color: var(--text);
  font-size: 11px;
  font-weight: 650;
  line-height: 1.2;
}

.theme-card__check {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 15px;
  height: 15px;
  border-radius: 50%;
  background: var(--accent);
  color: var(--accent-contrast);
}

.personalize-lower {
  display: grid;
  grid-template-columns: minmax(0, 1.42fr) minmax(0, 1fr);
  gap: 11px;
}

.personalize-panel--background,
.personalize-panel--icons {
  display: flex;
  flex-direction: column;
}

.background-body {
  flex: 1;
  margin-top: 10px;
}

.background-current,
.background-empty {
  display: flex;
  align-items: center;
  gap: 10px;
  width: 100%;
  min-height: 65px;
  padding: 8px 10px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface-inset);
  text-align: left;
}

.background-empty {
  border-style: dashed;
  border-color: var(--border-strong);
  transition:
    border-color 150ms ease,
    background 150ms ease,
    transform 140ms ease;
}

.background-empty:hover:not(:disabled) {
  border-color: var(--accent);
  background: var(--accent-soft);
}

.background-empty:active:not(:disabled) {
  transform: scale(0.99);
}

.background-empty:disabled {
  opacity: 0.65;
}

.background-empty__icon {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  flex: 0 0 36px;
  width: 36px;
  height: 36px;
  border-radius: 10px;
  background: var(--surface);
  color: var(--accent-strong);
  box-shadow: 0 6px 12px -9px var(--shadow);
}

.background-empty__copy {
  display: flex;
  flex: 1;
  flex-direction: column;
  gap: 2px;
  min-width: 0;
}

.background-empty__copy strong,
.background-current__copy strong {
  color: var(--text);
  font-size: 11.5px;
  font-weight: 650;
  line-height: 1.3;
}

.background-empty__copy small,
.background-current__copy span {
  color: var(--text-3);
  font-size: 10px;
  line-height: 1.45;
}

.background-empty__action {
  display: inline-flex;
  align-items: center;
  flex: 0 0 auto;
  height: 26px;
  padding: 0 10px;
  border-radius: 8px;
  background: var(--accent);
  color: var(--accent-contrast);
  font-size: 10.5px;
  font-weight: 650;
}

.background-current__thumb {
  flex: 0 0 49px;
  width: 49px;
  height: 45px;
  border: 1px solid var(--border);
  border-radius: 8px;
  background-position: center;
  background-size: cover;
}

.background-current__copy {
  display: flex;
  flex: 1;
  flex-direction: column;
  gap: 2px;
  min-width: 0;
}

.background-current__actions {
  display: flex;
  flex: 0 0 auto;
  align-items: center;
  gap: 5px;
}

.ghost-button {
  height: 26px;
  padding: 0 8px;
  border: 1px solid var(--border);
  border-radius: 7px;
  background: var(--surface);
  color: var(--text-2);
  font-size: 10px;
  font-weight: 600;
  transition:
    border-color 140ms ease,
    color 140ms ease;
}

.ghost-button:hover:not(:disabled) {
  border-color: var(--border-strong);
  color: var(--text);
}

.ghost-button--danger:hover:not(:disabled) {
  border-color: color-mix(in srgb, var(--danger) 42%, var(--border));
  color: var(--danger);
}

.ghost-button:disabled {
  opacity: 0.55;
}

.background-input {
  display: none;
}

.icon-options {
  display: grid;
  gap: 9px;
  margin-top: 10px;
}

.icon-option {
  display: flex;
  align-items: center;
  gap: 10px;
  width: 100%;
  min-height: 47px;
  padding: 6px 16px 6px 8px;
  border: 1px solid var(--border);
  border-radius: 11px;
  background: var(--surface-inset);
  text-align: left;
  transition:
    border-color 150ms ease,
    background 150ms ease,
    transform 140ms ease;
}

.icon-option:hover:not(:disabled) {
  border-color: var(--border-strong);
}

.icon-option:active:not(:disabled) {
  transform: scale(0.985);
}

.icon-option.is-selected {
  border-color: color-mix(in srgb, var(--accent) 42%, var(--border));
  background: var(--surface);
}

.icon-option__demo {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  flex: 0 0 65px;
  gap: 6px;
  height: 31px;
  border-radius: 8px;
  background: var(--surface-2);
  color: var(--text-2);
}

.icon-option__demo--color {
  gap: 5px;
}

.icon-option__demo--color span {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 22px;
  height: 22px;
  border-radius: 7px;
  background: var(--accent-soft);
  color: var(--accent-strong);
}

.icon-option__copy {
  display: flex;
  flex: 1;
  flex-direction: column;
  gap: 1px;
  min-width: 0;
}

.icon-option__copy strong {
  color: var(--text);
  font-size: 11px;
  font-weight: 650;
  line-height: 1.3;
}

.icon-option__copy small {
  color: var(--text-3);
  font-size: 9.5px;
  line-height: 1.35;
}

.icon-option__radio {
  flex: 0 0 auto;
  width: 14px;
  height: 14px;
  margin-left: 6px;
  border: 1.5px solid var(--border-strong);
  border-radius: 50%;
  background: var(--surface);
  transition:
    border-color 150ms ease,
    box-shadow 150ms ease;
}

.icon-option.is-selected .icon-option__radio {
  border-color: var(--accent);
  background: var(--accent);
  box-shadow: inset 0 0 0 3px var(--surface);
}

.personalize-feedback {
  min-height: 17px;
  margin-top: -1px;
  padding-left: 3px;
  color: var(--accent-strong);
  font-size: 10.5px;
  font-weight: 600;
  line-height: 1.45;
}

.personalize-feedback.is-error {
  color: var(--danger);
}

@media (max-width: 1020px) {
  .personalize-page {
    grid-template-columns: 244px minmax(0, 1fr);
    gap: 16px;
    padding-inline: 20px;
  }

  .theme-grid {
    gap: 7px;
  }

  .appearance-preview__frame {
    height: 170px;
  }

  .preview-window {
    width: 100%;
  }

  .icon-option__demo {
    flex-basis: 56px;
    gap: 4px;
  }
}

@media (max-height: 700px) {
  .personalize-page {
    padding-top: 13px;
  }

  .appearance-preview {
    padding-top: 14px;
  }

  .appearance-preview__frame {
    height: 160px;
  }

  .personalize-panel {
    padding-top: 11px;
    padding-bottom: 11px;
  }

  .theme-card__canvas {
    height: 41px;
  }
}

.personalize-page {
  grid-template-columns: 264px minmax(0, 1fr);
  gap: 22px;
  padding: 16px clamp(28px, 4vw, 52px) 4px;
}

.appearance-preview {
  padding: 15px 16px 13px;
  border-radius: var(--radius-lg);
}

.appearance-preview__head {
  margin-bottom: 8px;
}

.appearance-preview__chip {
  height: auto;
  padding: 0;
  border-radius: 0;
  background: transparent;
  color: var(--accent-strong);
  font-size: 10.5px;
  font-weight: 650;
}

.appearance-preview__frame {
  height: 184px;
  margin-top: 0;
  border-radius: 10px;
}

.preview-window {
  border-radius: 8px;
  box-shadow: 0 14px 24px -18px var(--shadow);
}

.appearance-preview__copy {
  margin-top: 13px;
}

.appearance-preview__copy h1 {
  font-size: 23px;
  font-weight: 770;
}

.appearance-preview__copy p {
  margin-top: 5px;
  font-size: 11px;
}

.appearance-preview__foot {
  margin-top: 12px;
  padding-top: 10px;
}

.appearance-preview__saved i {
  display: none;
}

.reset-button {
  border-radius: var(--radius-sm);
}

.personalize-panels {
  gap: 10px;
}

.personalize-panel {
  padding: 14px 16px 15px;
  border-radius: var(--radius-lg);
}

.panel-head h2 {
  font-size: 14px;
  font-weight: 710;
}

.panel-head p {
  font-size: 10.5px;
}

.panel-head__badge {
  height: auto;
  padding: 0;
  border-radius: 0;
  background: transparent;
  font-size: 10.5px;
}

.panel-head__badge {
  color: var(--accent-strong);
}

.theme-grid {
  gap: 8px;
  margin-top: 10px;
}

.theme-card {
  gap: 5px;
  padding: 6px;
  border-radius: 9px;
  background: var(--surface);
  transition:
    border-color 140ms ease,
    background 140ms ease;
}

.theme-card:hover:not(:disabled) {
  transform: none;
  background: var(--surface-2);
}

.theme-card.is-selected {
  border-color: color-mix(in srgb, var(--accent) 55%, var(--border));
  background: var(--accent-soft);
  box-shadow: none;
}

.personalize-page {
  align-content: start;
}

.appearance-preview {
  align-self: stretch;
}

.appearance-preview__frame {
  flex: 1;
  height: auto;
  min-height: 184px;
}

.theme-card__canvas {
  height: 46px;
  border-radius: 6px;
}

.theme-card__glow {
  display: none;
}

.theme-card__surface {
  top: 7px;
  right: 6px;
  bottom: 7px;
  left: 6px;
  gap: 5px;
  padding: 0 6px;
  border-radius: 5px;
  box-shadow:
    inset 0 1px 0 rgba(255, 255, 255, 0.22),
    0 3px 7px -4px rgba(18, 32, 20, 0.32);
}

.theme-card__avatar {
  width: 12px;
  height: 12px;
  border-radius: 2px;
}

.theme-card__text i {
  height: 2.5px;
}

.theme-card__cta {
  width: 18px;
  height: 9px;
  border-radius: 2px;
}

.theme-card__foot {
  min-height: 18px;
}

.theme-card__name {
  font-size: 11px;
}

.theme-card__check {
  width: 15px;
  height: 15px;
  border-radius: var(--radius-xs);
}

.personalize-lower {
  display: grid;
  grid-template-columns: minmax(0, 1.15fr) minmax(0, 0.85fr);
  gap: 10px;
}

.personalize-panel--background,
.personalize-panel--icons {
  padding: 13px 15px 14px;
}

.background-body {
  margin-top: 10px;
}

.background-empty,
.background-current {
  border-radius: 8px;
  min-height: 62px;
}

.background-empty {
  padding: 10px 11px;
}

.background-empty__icon {
  width: 32px;
  height: 32px;
  border-radius: var(--radius-sm);
}

.background-empty__action {
  border-radius: var(--radius-sm);
}

.background-current__thumb {
  width: 38px;
  height: 38px;
  border-radius: var(--radius-sm);
}

.ghost-button {
  border-radius: var(--radius-sm);
}

.icon-options {
  margin-top: 10px;
  gap: 7px;
}

.icon-option {
  padding: 8px 9px;
  border-radius: 8px;
}

.icon-option.is-selected {
  border-color: color-mix(in srgb, var(--accent) 55%, var(--border));
  background: var(--accent-soft);
}

.icon-option__demo {
  width: 80px;
  height: 34px;
  border-radius: var(--radius-sm);
}

.icon-option__radio {
  width: 14px;
  height: 14px;
}

.icon-option__copy strong {
  font-size: 11.5px;
}

.icon-option__copy small {
  font-size: 10px;
}

.personalize-feedback {
  margin-top: 1px;
}


.personalize-effects {
  grid-column: 1 / -1;
}

.effects-list {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 10px 12px;
  margin-top: 10px;
}

.effect-row.is-disabled {
  cursor: not-allowed;
}

.effect-row.is-disabled .effect-switch {
  opacity: 0.48;
}

.effect-row__warn {
  color: #d14332;
  font-size: 10.5px;
  font-style: normal;
  line-height: 1.35;
}

.effect-row {
  position: relative;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  padding: 10px 12px;
  border: 1px solid var(--border);
  border-radius: 11px;
  background: var(--surface);
  cursor: pointer;
}

.effect-row input {
  position: absolute;
  opacity: 0;
  pointer-events: none;
}

.effect-row__copy {
  display: flex;
  flex-direction: column;
  gap: 2px;
  min-width: 0;
}

.effect-row__copy strong {
  color: var(--text);
  font-size: 12.5px;
  font-weight: 650;
}

.effect-row__copy small {
  color: var(--text-3);
  font-size: 10.5px;
}

.effect-switch {
  position: relative;
  flex-shrink: 0;
  width: 34px;
  height: 20px;
  border-radius: 999px;
  background: var(--border-strong, var(--border));
  transition: background 160ms ease;
}

.effect-switch i {
  position: absolute;
  top: 2px;
  left: 2px;
  width: 16px;
  height: 16px;
  border-radius: 50%;
  background: #fff;
  box-shadow: 0 1px 3px rgb(0 0 0 / 18%);
  transition: transform 160ms var(--ease-out);
}

.effect-row input:checked + .effect-switch {
  background: var(--accent);
}

.effect-row input:checked + .effect-switch i {
  transform: translateX(14px);
}

.effect-row input:focus-visible + .effect-switch {
  box-shadow: 0 0 0 3px var(--accent-soft);
}


.personalize-page {
  align-content: start;
  padding: 12px clamp(28px, 4vw, 52px) 12px;
  overflow-y: auto;
  overscroll-behavior: contain;
  scrollbar-width: thin;
}

.appearance-preview {
  align-self: start;
  padding: 13px 15px 12px;
}

.appearance-preview__head {
  margin-bottom: 7px;
}

.appearance-preview__frame {
  flex: none;
  height: 160px;
  min-height: 0;
}

.appearance-preview__copy {
  margin-top: 10px;
}

.appearance-preview__copy h1 {
  font-size: 22px;
}

.appearance-preview__foot {
  margin-top: 9px;
  padding-top: 9px;
}

.personalize-panels {
  gap: 8px;
}

.personalize-panel {
  padding: 11px 14px 12px;
}

.theme-grid {
  gap: 7px;
  margin-top: 8px;
}

.theme-card {
  gap: 4px;
  padding: 5px;
}

.theme-card__canvas {
  height: 38px;
}

.personalize-lower {
  gap: 8px;
}

.background-body {
  margin-top: 8px;
}

.background-current,
.background-empty {
  min-height: 56px;
}

.icon-options {
  gap: 6px;
  margin-top: 8px;
}

.icon-option {
  min-height: 42px;
  padding: 5px 8px;
}

.effects-list {
  margin-top: 8px;
}

.effect-row {
  padding: 8px 12px;
}

.personalize-feedback {
  margin-top: 0;
}


@media (max-width: 820px) {
  .personalize-page {
    grid-template-columns: minmax(0, 1fr);
    align-content: start;
    gap: 14px;
    padding: 12px 16px 18px;
    overflow-y: auto;
  }

  .appearance-preview {
    width: 100%;
  }

  .appearance-preview__frame {
    height: 150px;
  }

  .personalize-lower {
    grid-template-columns: minmax(0, 1fr);
  }

  .theme-grid {
    grid-template-columns: repeat(4, minmax(0, 1fr));
  }
}

/* Custom background preview: shrink the sample window so the chosen wallpaper is clearly visible around it. */
.appearance-preview__frame.has-wallpaper {
  padding: 8px;
}

.appearance-preview__frame.has-wallpaper::before {
  background: linear-gradient(
    180deg,
    color-mix(in srgb, var(--bg) 8%, transparent),
    color-mix(in srgb, var(--bg) 24%, transparent)
  );
}

.preview-window.is-wallpaper {
  transform: scale(0.86);
  transform-origin: center;
  border-color: color-mix(in srgb, var(--border-strong) 72%, transparent);
  background: color-mix(in srgb, var(--bg) 82%, transparent);
  box-shadow:
    0 18px 32px -14px color-mix(in srgb, var(--shadow) 85%, transparent),
    0 4px 12px -6px var(--shadow-soft);
}

.preview-window.is-wallpaper.is-translucent {
  background: color-mix(in srgb, var(--bg) 58%, transparent);
}

.preview-window.is-wallpaper.is-translucent .preview-window__bar {
  background: color-mix(in srgb, var(--surface) 66%, transparent);
}

.preview-window.is-wallpaper.is-translucent .preview-window__body {
  background: linear-gradient(
    140deg,
    color-mix(in srgb, var(--glow-a) 44%, transparent),
    color-mix(in srgb, var(--bg) 12%, transparent) 68%
  );
}

.preview-window.is-wallpaper.is-translucent .preview-window__user,
.preview-window.is-wallpaper.is-translucent .preview-window__panel {
  background: color-mix(in srgb, var(--surface) 72%, transparent);
}

.preview-window.is-wallpaper.is-blurred {
  backdrop-filter: blur(10px);
  -webkit-backdrop-filter: blur(10px);
}

.appearance-preview__copy p {
  color: var(--text-3);
  font-size: 11px;
  line-height: 1.4;
}
</style>
