<script setup lang="ts">
import { computed, ref, watch } from 'vue'

const props = withDefaults(
  defineProps<{
    iconKind?: string
    type?: string
    image?: string
    alt?: string
    size?: number
  }>(),
  {
    iconKind: '',
    type: '',
    image: '',
    alt: '',
    size: 44,
  },
)

const failed = ref(false)

watch(
  () => [props.iconKind, props.type],
  () => {
    failed.value = false
  },
)

const source = computed(() => {
  const kind = props.iconKind || props.type
  if (kind === 'april_fools') {
    return '/logos/version-april-fools.png'
  }
  if (kind === 'snapshot') {
    return '/logos/version-snapshot.png'
  }
  if (kind === 'old_beta' || kind === 'old_alpha' || kind === 'legacy') {
    return '/logos/version-legacy.png'
  }
  if (kind === 'bedrock') {
    return '/logos/bedrock-edition-app.png'
  }
  return '/logos/version-release.png'
})
</script>

<template>
  <span class="version-logo" :class="{ 'is-bedrock': (iconKind || type) === 'bedrock' }" :style="{ width: `${size}px`, height: `${size}px` }">
    <img :src="source" :alt="alt" draggable="false" loading="lazy" @error="failed = true" />
  </span>
</template>

<style scoped>
.version-logo {
  display: grid;
  place-items: center;
  flex: 0 0 auto;
  overflow: hidden;
  border: 1px solid var(--border);
  border-radius: 10px;
  background: var(--surface-2);
}

.version-logo img {
  display: block;
  width: 100%;
  height: 100%;
  object-fit: cover;
  image-rendering: auto;
}

.version-logo.is-bedrock {
  border-radius: 9px;
}

.version-logo.is-bedrock img {
  transform: scale(1.12);
}
</style>