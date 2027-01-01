<script setup lang="ts">
import { onBeforeUnmount, ref, watch } from 'vue'
import type { SkinInfo } from '../composables/useAclClient'
import { loadSkinImage } from '../utils/skin'

const props = defineProps<{
  skin: SkinInfo
}>()

const canvas = ref<HTMLCanvasElement | null>(null)
let generation = 0
let disposed = false
const imageFailed = ref(false)

function isOfficialFace(skin: SkinInfo): boolean {
  return Boolean(skin.face) && skin.face !== skin.texture && !skin.face.startsWith('data:')
}

async function paint(): Promise<void> {
  if (isOfficialFace(props.skin)) {
    return
  }
  const current = ++generation
  try {
    const image = await loadSkinImage(props.skin.texture)
    if (disposed || current !== generation || !canvas.value) {
      return
    }
    const context = canvas.value.getContext('2d')
    if (!context) {
      return
    }
    context.imageSmoothingEnabled = false
    context.clearRect(0, 0, 64, 64)
    context.drawImage(image, 8, 8, 8, 8, 0, 0, 64, 64)
  } catch {
    if (current === generation) {
      imageFailed.value = true
    }
  }
}

watch(() => [props.skin.id, props.skin.texture, props.skin.face, props.skin.source], () => {
  imageFailed.value = false
  void paint()
}, { immediate: true })

onBeforeUnmount(() => {
  disposed = true
  generation += 1
})
</script>

<template>
  <span class="skin-face">
    <img
      v-if="isOfficialFace(skin) && !imageFailed"
      :src="skin.face"
      :alt="`${skin.name} 头像`"
      draggable="false"
      @error="imageFailed = true"
    />
    <canvas
      v-else-if="!isOfficialFace(skin) && !imageFailed"
      ref="canvas"
      width="64"
      height="64"
      :aria-label="`${skin.name} 头像`"
    />
    <span v-else class="skin-face__fallback" :aria-label="`${skin.name} 头像`">{{ skin.name.slice(0, 1).toUpperCase() }}</span>
  </span>
</template>

<style scoped>
.skin-face {
  display: block;
  width: 100%;
  height: 100%;
  overflow: hidden;
  line-height: 0;
}

.skin-face img,
.skin-face canvas,
.skin-face__fallback {
  display: block;
  width: 100%;
  height: 100%;
  object-fit: cover;
  image-rendering: pixelated;
}

.skin-face__fallback {
  display: grid;
  place-items: center;
  background: color-mix(in srgb, var(--accent) 24%, var(--surface-2));
  color: var(--text);
  font-family: var(--font-display);
  font-size: 1.5rem;
  font-weight: 760;
  line-height: 1;
}
</style>
