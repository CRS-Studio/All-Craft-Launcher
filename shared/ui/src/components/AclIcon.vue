<script setup lang="ts">
import { computed } from 'vue'

const icons = import.meta.glob('../../../assets/icons/fluent/*.svg', {
  eager: true,
  query: '?raw',
  import: 'default',
}) as Record<string, string>

const props = withDefaults(
  defineProps<{
    name: string
    size?: number
  }>(),
  {
    size: 20,
  },
)

const markup = computed(() => icons[`../../../assets/icons/fluent/${props.name}.svg`] ?? '')
const boxStyle = computed(() => ({
  width: `${props.size}px`,
  height: `${props.size}px`,
}))
</script>

<template>
  <span class="acl-icon" :style="boxStyle" :data-icon="name" aria-hidden="true">
    <span v-if="markup" class="acl-icon__glyph" v-html="markup" />
    <span v-else class="acl-icon__fallback" />
  </span>
</template>

<style scoped>
.acl-icon {
  display: inline-flex;
  flex: 0 0 auto;
  align-items: center;
  justify-content: center;
}

.acl-icon__glyph {
  display: block;
  width: 100%;
  height: 100%;
}

.acl-icon :deep(svg) {
  width: 100%;
  height: 100%;
  fill: currentColor;
}

.acl-icon__fallback {
  display: block;
  width: 52%;
  height: 52%;
  border: 1.5px solid currentColor;
  border-radius: 3px;
  opacity: 0.62;
  box-sizing: border-box;
}
</style>