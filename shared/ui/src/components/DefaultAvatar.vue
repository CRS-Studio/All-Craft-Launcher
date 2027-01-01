<script setup lang="ts">
withDefaults(
  defineProps<{
    size?: number
  }>(),
  {
    size: 40,
  },
)
</script>

<template>
  <svg
    class="pixel-avatar"
    :width="size"
    :height="size"
    viewBox="0 0 8 8"
    shape-rendering="crispEdges"
    role="img"
    aria-label="默认像素头像"
  >
    <rect width="8" height="8" fill="#dce6d8" />
    <rect x="1" y="1" width="6" height="2" fill="#5a3e2c" />
    <rect x="1" y="3" width="1" height="3" fill="#5a3e2c" />
    <rect x="6" y="3" width="1" height="2" fill="#5a3e2c" />
    <rect x="2" y="2" width="4" height="5" fill="#c9926d" />
    <rect x="2" y="2" width="4" height="1" fill="#5a3e2c" />
    <rect x="2" y="4" width="1" height="1" fill="#f8f4ec" />
    <rect x="5" y="4" width="1" height="1" fill="#f8f4ec" />
    <rect x="3" y="4" width="1" height="1" fill="#3f5a72" />
    <rect x="5" y="4" width="1" height="1" fill="#3f5a72" />
    <rect x="3" y="5" width="2" height="1" fill="#b67f5e" />
    <rect x="3" y="6" width="2" height="1" fill="#7c4d3b" />
  </svg>
</template>

<style scoped>
.pixel-avatar {
  display: block;
  border-radius: 10px;
}
</style>