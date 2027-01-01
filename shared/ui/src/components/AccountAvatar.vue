<script setup lang="ts">
import { computed, nextTick, onBeforeUnmount, ref, watch } from 'vue'
import AclIcon from './AclIcon.vue'
import { useAclClient } from '../composables/useAclClient'
import { loadSkinImage, skinFaceDataUrl } from '../utils/skin'
import { BUILTIN_AVATARS } from '../utils/avatars'

const props = withDefaults(
  defineProps<{
    accountId?: string
    editable?: boolean
    size?: number
  }>(),
  {
    accountId: '',
    editable: false,
    size: 64,
  },
)

const client = useAclClient()
const account = computed(() => client.friendsOverview.value.account)
const avatarSrc = computed(() => account.value?.avatar || '/skins/steve-face.png')
const fileInput = ref<HTMLInputElement | null>(null)
const cropOpen = ref(false)
const cropCanvas = ref<HTMLCanvasElement | null>(null)
const cropImage = ref<HTMLImageElement | null>(null)
const zoom = ref(1)
const offsetX = ref(0)
const offsetY = ref(0)
const cropError = ref('')
const saving = ref(false)
const resetting = ref(false)
const pickerOpen = ref(false)
const pickerSaving = ref(false)
const pickerError = ref('')
const builtinData = ref<Record<string, string>>({})
let builtinRequest = 0
let dragState: { id: number; x: number; y: number; ox: number; oy: number } | null = null
let objectUrl = ''

const previewStyle = computed(() => ({
  width: `${props.size}px`,
  height: `${props.size}px`,
}))
const activeBuiltin = computed(
  () => BUILTIN_AVATARS.find((item) => builtinData.value[item.id] && builtinData.value[item.id] === account.value?.avatar)?.id ?? '',
)
const isBusy = computed(() => saving.value || resetting.value || pickerSaving.value)

function imageUrlToDataUrl(url: string): Promise<string> {
  return fetch(url).then((response) => {
    if (!response.ok) throw new Error('无法读取头像')
    return response.blob()
  }).then((blob) => new Promise<string>((resolve, reject) => {
    const reader = new FileReader()
    reader.onload = () => resolve(String(reader.result ?? ''))
    reader.onerror = () => reject(new Error('无法读取头像'))
    reader.readAsDataURL(blob)
  }))
}

async function hydrateBuiltins(): Promise<void> {
  const request = ++builtinRequest
  const pairs = await Promise.all(
    BUILTIN_AVATARS.map(async (item) => [item.id, await imageUrlToDataUrl(item.src)] as const),
  )
  if (request !== builtinRequest) {
    return
  }
  const map: Record<string, string> = {}
  for (const [id, dataUrl] of pairs) {
    map[id] = dataUrl
  }
  builtinData.value = map
}

watch(
  () => account.value?.avatar,
  (avatar) => {
    if (props.editable && avatar && !activeBuiltin.value && Object.keys(builtinData.value).length === 0) {
      void hydrateBuiltins().catch(() => {})
    }
  },
  { immediate: true },
)

function openPicker(): void {
  if (!props.editable || isBusy.value) {
    return
  }
  pickerError.value = ''
  pickerOpen.value = true
  if (Object.keys(builtinData.value).length === 0) {
    void hydrateBuiltins().catch(() => {})
  }
}

function closePicker(): void {
  if (pickerSaving.value) {
    return
  }
  pickerOpen.value = false
  pickerError.value = ''
}

function pickFile(): void {
  if (!props.editable || saving.value || resetting.value || pickerSaving.value) {
    return
  }
  cropError.value = ''
  fileInput.value?.click()
}

function chooseCustom(): void {
  if (pickerSaving.value) {
    return
  }
  pickerOpen.value = false
  pickerError.value = ''
  pickFile()
}

async function chooseBuiltin(id: string): Promise<void> {
  if (pickerSaving.value || saving.value || resetting.value) {
    return
  }
  const item = BUILTIN_AVATARS.find((entry) => entry.id === id)
  if (!item) {
    return
  }
  pickerSaving.value = true
  pickerError.value = ''
  try {
    const dataUrl = builtinData.value[id] || await imageUrlToDataUrl(item.src)
    await client.setFriendAccountAvatar(dataUrl)
    pickerOpen.value = false
  } catch (cause) {
    pickerError.value = cause instanceof Error ? cause.message : '保存头像失败'
  } finally {
    pickerSaving.value = false
  }
}

function onFileChange(event: Event): void {
  const input = event.target as HTMLInputElement
  const file = input.files?.[0]
  input.value = ''
  if (!file || !file.type.startsWith('image/')) {
    return
  }
  if (file.size > 12 * 1024 * 1024) {
    cropError.value = '图片不能超过 12 MB'
    return
  }
  if (objectUrl) {
    URL.revokeObjectURL(objectUrl)
  }
  objectUrl = URL.createObjectURL(file)
  const image = new Image()
  image.onload = () => {
    cropImage.value = image
    zoom.value = 1
    offsetX.value = 0
    offsetY.value = 0
    cropError.value = ''
    cropOpen.value = true
    void nextTick(drawCrop)
  }
  image.onerror = () => {
    cropError.value = '无法读取这张图片'
  }
  image.src = objectUrl
}

function clampOffsets(): void {
  const image = cropImage.value
  const canvas = cropCanvas.value
  if (!image || !canvas) {
    return
  }
  const base = Math.max(canvas.width / image.naturalWidth, canvas.height / image.naturalHeight)
  const scale = base * zoom.value
  const drawWidth = image.naturalWidth * scale
  const drawHeight = image.naturalHeight * scale
  const maxX = Math.max(0, (drawWidth - canvas.width) / 2)
  const maxY = Math.max(0, (drawHeight - canvas.height) / 2)
  offsetX.value = Math.min(maxX, Math.max(-maxX, offsetX.value))
  offsetY.value = Math.min(maxY, Math.max(-maxY, offsetY.value))
}

function drawCrop(target?: HTMLCanvasElement | null, outputSize?: number): void {
  const canvas = target ?? cropCanvas.value
  const image = cropImage.value
  if (!canvas || !image) {
    return
  }
  if (!target) {
    clampOffsets()
  }
  const size = outputSize ?? canvas.width
  const ratio = size / (canvas.width || size)
  const context = canvas.getContext('2d')
  if (!context) {
    return
  }
  context.setTransform(1, 0, 0, 1, 0, 0)
  context.clearRect(0, 0, size, size)
  context.fillStyle = '#ffffff'
  context.fillRect(0, 0, size, size)
  const base = Math.max(size / image.naturalWidth, size / image.naturalHeight)
  const scale = base * zoom.value
  const drawWidth = image.naturalWidth * scale
  const drawHeight = image.naturalHeight * scale
  const x = (size - drawWidth) / 2 + offsetX.value * ratio
  const y = (size - drawHeight) / 2 + offsetY.value * ratio
  context.imageSmoothingEnabled = true
  context.imageSmoothingQuality = 'high'
  context.drawImage(image, x, y, drawWidth, drawHeight)
}

function onZoomInput(event: Event): void {
  zoom.value = Number((event.target as HTMLInputElement).value)
  drawCrop()
}

function onWheel(event: WheelEvent): void {
  zoom.value = Math.min(3, Math.max(1, zoom.value + (event.deltaY < 0 ? 0.08 : -0.08)))
  drawCrop()
}

function startDrag(event: PointerEvent): void {
  if (!cropCanvas.value) {
    return
  }
  dragState = { id: event.pointerId, x: event.clientX, y: event.clientY, ox: offsetX.value, oy: offsetY.value }
  cropCanvas.value.setPointerCapture(event.pointerId)
}

function moveDrag(event: PointerEvent): void {
  if (!dragState || dragState.id !== event.pointerId) {
    return
  }
  offsetX.value = dragState.ox + (event.clientX - dragState.x)
  offsetY.value = dragState.oy + (event.clientY - dragState.y)
  drawCrop()
}

function endDrag(): void {
  dragState = null
}

function closeCrop(): void {
  if (saving.value) {
    return
  }
  cropOpen.value = false
  cropImage.value = null
  dragState = null
  cropError.value = ''
}

async function saveCrop(): Promise<void> {
  const image = cropImage.value
  if (!image || saving.value) {
    return
  }
  saving.value = true
  cropError.value = ''
  try {
    const holder = document.createElement('canvas')
    holder.width = 280
    holder.height = 280
    const previous = cropCanvas.value
    cropCanvas.value = holder
    drawCrop(holder, 280)
    cropCanvas.value = previous
    const finalCanvas = document.createElement('canvas')
    finalCanvas.width = 256
    finalCanvas.height = 256
    const finalContext = finalCanvas.getContext('2d')
    if (!finalContext) {
      throw new Error('裁剪失败')
    }
    finalContext.drawImage(holder, 0, 0, 256, 256)
    const dataUrl = finalCanvas.toDataURL('image/jpeg', 0.9)
    await client.setFriendAccountAvatar(dataUrl)
    saving.value = false
    closeCrop()
  } catch (cause) {
    cropError.value = cause instanceof Error ? cause.message : '保存头像失败'
  } finally {
    saving.value = false
  }
}

async function resetAvatar(): Promise<void> {
  if (saving.value || resetting.value || pickerSaving.value) {
    return
  }
  resetting.value = true
  cropError.value = ''
  pickerError.value = ''
  try {
    const dataUrl = await skinFaceDataUrl(client.offlineSkin.value)
    await client.setFriendAccountAvatar(dataUrl)
    closeCrop()
    pickerOpen.value = false
  } catch (cause) {
    const message = cause instanceof Error ? cause.message : '恢复默认头像失败'
    if (pickerOpen.value) {
      pickerError.value = message
    } else {
      cropError.value = message
    }
  } finally {
    resetting.value = false
  }
}

onBeforeUnmount(() => {
  if (objectUrl) {
    URL.revokeObjectURL(objectUrl)
    objectUrl = ''
  }
})
</script>

<template>
  <span
    class="account-avatar"
    :style="previewStyle"
    :class="{ 'is-editable': editable, 'is-default': !account?.avatar, 'is-builtin': !!activeBuiltin, 'is-busy': isBusy }"
  >
    <button
      class="account-avatar__button"
      type="button"
      :aria-label="editable ? '更换头像' : '账户头像'"
      :disabled="!editable || isBusy"
      @click="openPicker"
    >
      <img class="account-avatar__image" :src="avatarSrc" alt="账户头像" draggable="false" />
      <span v-if="editable" class="account-avatar__edit" aria-hidden="true">
        <AclIcon name="image_multiple_24_regular" :size="14" />
      </span>
    </button>
    <input ref="fileInput" class="account-avatar__file" type="file" accept="image/png,image/jpeg,image/webp,image/gif" @change="onFileChange" />
    <p v-if="cropError && !cropOpen && !pickerOpen" class="account-avatar__error" role="alert">{{ cropError }}</p>

    <Teleport to="body">
      <Transition name="avatar-crop">
        <div v-if="pickerOpen" class="avatar-crop-mask" role="dialog" aria-modal="true" aria-label="更换头像" data-avatar-picker>
          <section class="avatar-crop-dialog avatar-picker">
            <header class="avatar-crop-dialog__head">
              <div>
                <h2>更换头像</h2>
                <p>选一个内置皮肤头像，或上传自定义图片</p>
              </div>
              <button class="avatar-crop-dialog__close" type="button" aria-label="关闭" :disabled="pickerSaving" @click="closePicker">
                <AclIcon name="dismiss_16_regular" :size="14" />
              </button>
            </header>
            <div class="avatar-picker__current">
              <img :src="avatarSrc" alt="" draggable="false" />
              <div>
                <strong>{{ account?.username || '账户头像' }}</strong>
              </div>
            </div>
            <p class="avatar-picker__label">官方默认皮肤</p>
            <div class="avatar-picker__grid" role="group" aria-label="官方默认皮肤头像">
              <button
                v-for="item in BUILTIN_AVATARS"
                :key="item.id"
                class="avatar-picker__option"
                :class="{ 'is-active': activeBuiltin === item.id }"
                type="button"
                :aria-pressed="activeBuiltin === item.id"
                :disabled="pickerSaving || saving || resetting"
                @click="chooseBuiltin(item.id)"
              >
                <span class="avatar-picker__face"><img :src="item.src" :alt="item.name" draggable="false" /></span>
                <span class="avatar-picker__name">{{ item.name }}</span>
              </button>
            </div>
            <button class="avatar-picker__upload" type="button" :disabled="pickerSaving" @click="chooseCustom">
              <AclIcon name="image_multiple_24_regular" :size="14" />
              上传自定义图片
            </button>
            <p v-if="pickerError" class="avatar-crop-dialog__error" role="alert">{{ pickerError }}</p>
            <footer class="avatar-crop-dialog__actions">
              <button class="avatar-crop-dialog__reset" type="button" :disabled="saving || resetting || pickerSaving" @click="resetAvatar">
                {{ resetting ? '恢复中' : '使用当前皮肤' }}
              </button>
              <span />
              <button class="avatar-crop-dialog__cancel" type="button" :disabled="pickerSaving" @click="closePicker">取消</button>
            </footer>
          </section>
        </div>
      </Transition>
    </Teleport>

    <Teleport to="body">
      <Transition name="avatar-crop">
        <div v-if="cropOpen" class="avatar-crop-mask" role="dialog" aria-modal="true" aria-label="裁剪头像" data-avatar-crop>
          <section class="avatar-crop-dialog">
            <header class="avatar-crop-dialog__head">
              <div>
                <h2>裁剪头像</h2>
                <p>拖动图片调整位置，滚轮或滑块缩放</p>
              </div>
              <button class="avatar-crop-dialog__close" type="button" aria-label="关闭" :disabled="saving" @click="closeCrop">
                <AclIcon name="dismiss_16_regular" :size="14" />
              </button>
            </header>
            <div class="avatar-crop-stage">
              <canvas
                ref="cropCanvas"
                class="avatar-crop-canvas"
                width="280"
                height="280"
                @wheel.prevent="onWheel"
                @pointerdown="startDrag"
                @pointermove="moveDrag"
                @pointerup="endDrag"
                @pointercancel="endDrag"
              />
              <span class="avatar-crop-ring" aria-hidden="true" />
            </div>
            <label class="avatar-crop-zoom">
              <span>缩放</span>
              <input type="range" min="1" max="3" step="0.01" :value="zoom" aria-label="缩放头像" @input="onZoomInput" />
            </label>
            <p v-if="cropError" class="avatar-crop-dialog__error" role="alert">{{ cropError }}</p>
            <footer class="avatar-crop-dialog__actions">
              <button class="avatar-crop-dialog__reset" type="button" :disabled="saving || resetting" @click="resetAvatar">
                {{ resetting ? '恢复中' : '恢复默认' }}
              </button>
              <span />
              <button class="avatar-crop-dialog__cancel" type="button" :disabled="saving" @click="closeCrop">取消</button>
              <button class="avatar-crop-dialog__save" type="button" data-avatar-crop-save :disabled="saving" @click="saveCrop">
                {{ saving ? '保存中' : '保存头像' }}
              </button>
            </footer>
          </section>
        </div>
      </Transition>
    </Teleport>
  </span>
</template>

<style scoped>
.account-avatar {
  position: relative;
  display: block;
  flex-shrink: 0;
}

.account-avatar__button {
  position: relative;
  display: block;
  width: 100%;
  height: 100%;
  padding: 0;
  overflow: hidden;
  border: 1px solid var(--border);
  border-radius: 18px;
  background: var(--surface-2, var(--surface));
  cursor: default;
}

.account-avatar.is-editable .account-avatar__button {
  cursor: pointer;
}

.account-avatar__image {
  display: block;
  width: 100%;
  height: 100%;
  object-fit: cover;
  image-rendering: auto;
}

.account-avatar.is-default .account-avatar__image,
.account-avatar.is-builtin .account-avatar__image {
  image-rendering: pixelated;
}

.account-avatar__error {
  position: absolute;
  top: calc(100% + 4px);
  left: 0;
  z-index: 2;
  margin: 0;
  white-space: nowrap;
  color: #b42318;
  font-size: 11px;
}

.account-avatar__edit {
  position: absolute;
  right: 3px;
  bottom: 3px;
  display: grid;
  place-items: center;
  width: 23px;
  height: 23px;
  border: 2px solid var(--surface);
  border-radius: 50%;
  background: #111827;
  color: #fff;
  opacity: 0;
  transition: opacity 140ms ease, transform 140ms ease;
}

.account-avatar.is-editable .account-avatar__button:hover .account-avatar__edit,
.account-avatar.is-editable .account-avatar__button:focus-visible .account-avatar__edit {
  opacity: 1;
}

.account-avatar__file {
  display: none;
}

.account-avatar__error {
  position: absolute;
  top: calc(100% + 4px);
  left: 0;
  width: 160px;
  margin: 0;
  color: #dc2626;
  font-size: 11px;
}

.avatar-crop-mask {
  position: fixed;
  inset: 0;
  z-index: 1050;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 24px;
  background: rgba(15, 23, 42, 0.42);
  backdrop-filter: blur(4px);
}

.avatar-crop-dialog {
  width: min(368px, calc(100vw - 40px));
  padding: 20px;
  border: 1px solid var(--border);
  border-radius: 18px;
  background: var(--surface);
  color: var(--text);
  box-shadow: 0 24px 60px -24px rgba(15, 23, 42, 0.45);
}

.avatar-crop-dialog__head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 12px;
}

.avatar-crop-dialog__head h2 {
  margin: 0;
  font-size: 16px;
  font-weight: 760;
}

.avatar-crop-dialog__head p {
  margin: 4px 0 0;
  color: var(--text-3);
  font-size: 11.5px;
}

.avatar-crop-dialog__close {
  display: grid;
  place-items: center;
  width: 28px;
  height: 28px;
  border: none;
  border-radius: 8px;
  background: transparent;
  color: var(--text-2);
  cursor: pointer;
}

.avatar-crop-dialog__close:hover {
  background: var(--surface-2, rgba(15, 23, 42, 0.05));
}

.avatar-crop-stage {
  position: relative;
  width: 280px;
  height: 280px;
  margin: 16px auto 0;
  overflow: hidden;
  border-radius: 14px;
  background: #f3f4f6;
}

.avatar-crop-canvas {
  display: block;
  width: 280px;
  height: 280px;
  cursor: grab;
  touch-action: none;
}

.avatar-crop-canvas:active {
  cursor: grabbing;
}

.avatar-crop-ring {
  position: absolute;
  inset: 0;
  border: 1.5px solid rgba(255, 255, 255, 0.85);
  border-radius: 14px;
  box-shadow: inset 0 0 0 999px rgba(15, 23, 42, 0.02);
  pointer-events: none;
}

.avatar-crop-zoom {
  display: flex;
  align-items: center;
  gap: 10px;
  margin-top: 14px;
  color: var(--text-2);
  font-size: 12px;
}

.avatar-crop-zoom input {
  flex: 1;
  accent-color: var(--accent);
}

.avatar-crop-dialog__error {
  margin: 8px 0 0;
  color: #dc2626;
  font-size: 11.5px;
}

.avatar-crop-dialog__actions {
  display: flex;
  align-items: center;
  gap: 8px;
  margin-top: 14px;
}

.avatar-crop-dialog__actions > span {
  flex: 1;
}

.avatar-crop-dialog__reset,
.avatar-crop-dialog__cancel,
.avatar-crop-dialog__save {
  height: 34px;
  padding: 0 14px;
  border-radius: 9px;
  font-size: 12px;
  font-weight: 680;
  cursor: pointer;
}

.avatar-crop-dialog__reset {
  padding: 0 4px;
  border: none;
  background: transparent;
  color: var(--text-3);
}

.avatar-crop-dialog__cancel {
  border: 1px solid var(--border);
  background: transparent;
  color: var(--text-2);
}

.avatar-crop-dialog__save {
  border: 1px solid transparent;
  background: #111827;
  color: #fff;
}

.avatar-crop-enter-active,
.avatar-crop-leave-active {
  transition: opacity 150ms ease;
}

.avatar-crop-enter-from,
.avatar-crop-leave-to {
  opacity: 0;
}

.avatar-picker {
  width: min(392px, calc(100vw - 40px));
  max-height: min(92vh, 640px);
  overflow-y: auto;
}

.avatar-picker__current {
  display: flex;
  align-items: center;
  gap: 10px;
  margin-top: 14px;
  padding: 9px 11px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface-2, rgba(15, 23, 42, 0.04));
}

.avatar-picker__current img {
  width: 38px;
  height: 38px;
  flex: none;
  border-radius: 10px;
  object-fit: cover;
}

.avatar-picker__current strong {
  display: block;
  font-size: 12.5px;
  font-weight: 700;
}


.avatar-picker__label {
  margin: 14px 0 8px;
  color: var(--text-3);
  font-size: 11.5px;
  font-weight: 600;
}

.avatar-picker__grid {
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: 8px;
}

.avatar-picker__option {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 6px;
  min-width: 0;
  padding: 8px 4px 7px;
  border: 1px solid var(--border);
  border-radius: 12px;
  background: var(--surface);
  color: var(--text);
  cursor: pointer;
  transition: border-color 140ms ease, background-color 140ms ease;
}

.avatar-picker__option:hover:not(:disabled) {
  border-color: var(--accent);
  background: var(--surface-2, rgba(15, 23, 42, 0.04));
}

.avatar-picker__option.is-active {
  border-color: var(--accent);
  box-shadow: 0 0 0 1px var(--accent);
}

.avatar-picker__option:disabled {
  opacity: 0.55;
  cursor: default;
}

.avatar-picker__face {
  display: block;
  width: 46px;
  height: 46px;
  overflow: hidden;
  border-radius: 11px;
  background: #f3f4f6;
}

.avatar-picker__face img {
  display: block;
  width: 100%;
  height: 100%;
  object-fit: cover;
  image-rendering: pixelated;
}

.avatar-picker__name {
  max-width: 100%;
  overflow: hidden;
  font-size: 11px;
  font-weight: 600;
  line-height: 1.2;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.avatar-picker__upload {
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 8px;
  width: 100%;
  height: 38px;
  margin-top: 10px;
  border: 1px dashed var(--border);
  border-radius: 11px;
  background: transparent;
  color: var(--text);
  font-size: 12px;
  font-weight: 650;
  cursor: pointer;
  transition: border-color 140ms ease, background-color 140ms ease;
}

.avatar-picker__upload:hover:not(:disabled) {
  border-color: var(--accent);
  background: var(--surface-2, rgba(15, 23, 42, 0.04));
}

.avatar-picker__upload:disabled {
  opacity: 0.55;
  cursor: default;
}
</style>
