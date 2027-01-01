<script setup lang="ts">
import { computed } from 'vue'
import { navigationItems, type NavId } from '../navigation'
import { useAclClient } from '../composables/useAclClient'
import AclIcon from './AclIcon.vue'

const client = useAclClient()

const props = defineProps<{
  active: NavId
}>()

const emit = defineEmits<{
  change: [id: NavId]
  prefetch: [id: NavId]
}>()

const activeIndex = computed(() => {
  const index = navigationItems.findIndex((item) => item.id === props.active)
  return index < 0 ? 0 : index
})

const pillStyle = computed(() => ({
  transform: `translate3d(calc(var(--nav-step) * ${activeIndex.value}), 0, 0)`,
}))

const friendAttention = computed(
  () =>
    client.friendsOverview.value.incomingRequests.length +
    client.friendsOverview.value.incomingInvites.length +
    client.friendsOverview.value.incomingJoinRequests.length,
)
</script>

<template>
  <nav class="bottom-nav" aria-label="主导航">
    <span class="bottom-nav__pill" :style="pillStyle" aria-hidden="true" />
    <button
      v-for="item in navigationItems"
      :key="item.id"
      class="bottom-nav__item"
      :class="{ 'is-active': item.id === active }"
      type="button"
      :aria-current="item.id === active ? 'page' : undefined"
      @pointerenter="emit('prefetch', item.id)"
      @focus="emit('prefetch', item.id)"
      @click="emit('change', item.id)"
    >
      <AclIcon :name="item.icon" :size="20" />
      <span>{{ item.label }}</span>
      <span v-if="item.id === 'online' && friendAttention > 0" class="bottom-nav__badge">{{ friendAttention }}</span>
    </button>
  </nav>
</template>

<style scoped>
.bottom-nav {
  --nav-step: 76px;
  --nav-pad: 5px;
  --nav-item-height: 50px;
  position: absolute;
  bottom: 16px;
  left: 50%;
  z-index: 80;
  display: flex;
  padding: var(--nav-pad);
  border: 1px solid color-mix(in srgb, var(--border) 78%, transparent);
  border-radius: 16px;
  background: var(--surface);
  backdrop-filter: none;
  -webkit-backdrop-filter: none;
  box-shadow:
    0 16px 34px -24px var(--shadow),
    0 2px 8px -6px var(--shadow-soft);
  transform: translateX(-50%);
  contain: layout style;
}

@media (max-width: 700px) {
  .bottom-nav {
    --nav-step: 64px;
    --nav-pad: 4px;
    --nav-item-height: 48px;
    bottom: 12px;
  }

  .bottom-nav__item {
    gap: 2px;
    font-size: 10.5px;
    line-height: 1.1;
  }
}

.bottom-nav__pill {
  position: absolute;
  top: var(--nav-pad);
  left: var(--nav-pad);
  width: var(--nav-step);
  height: var(--nav-item-height);
  border-radius: 11px;
  background: var(--accent-soft);
  box-shadow: inset 0 0 0 1px color-mix(in srgb, var(--accent) 11%, transparent);
  transition: transform 340ms cubic-bezier(0.32, 1.3, 0.52, 1);
  will-change: transform;
}

.bottom-nav__item {
  position: relative;
  z-index: 1;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 3px;
  width: var(--nav-step);
  height: var(--nav-item-height);
  border-radius: 11px;
  color: var(--text-2);
  font-size: 11.5px;
  font-weight: 600;
  line-height: 1.12;
  letter-spacing: 0.01em;
  white-space: nowrap;
  transition:
    color 140ms ease,
    transform 140ms var(--ease-out);
}

.bottom-nav__item .acl-icon {
  transition: transform 180ms var(--ease-out);
}

@media (hover: hover) and (pointer: fine) {
  .bottom-nav__item:not(.is-active):hover {
    color: var(--text);
  }

  .bottom-nav__item:not(.is-active):hover .acl-icon {
    transform: translateY(-1px);
  }
}

.bottom-nav__item:active {
  transform: scale(0.96);
}

.bottom-nav__item.is-active {
  color: var(--accent-strong);
  font-weight: 700;
}

.bottom-nav__badge {
  position: absolute;
  top: 5px;
  right: 17px;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  min-width: 16px;
  height: 16px;
  padding: 0 4px;
  border: 2px solid var(--surface);
  border-radius: 999px;
  background: #d14332;
  color: #fff;
  font-size: 9px;
  font-weight: 700;
  line-height: 1;
}

</style>