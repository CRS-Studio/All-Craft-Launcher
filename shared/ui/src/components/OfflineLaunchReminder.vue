<script setup lang="ts">
import { computed, watch } from 'vue'
import AclDialog from './AclDialog.vue'
import { useAclClient } from '../composables/useAclClient'

const client = useAclClient()
const reminder = client.offlineLaunchReminder

const message = computed(() => {
  const count = reminder.value?.count ?? 0
  if (count === 20) {
    return '您已经启动Minecraft20次啦，有正版游玩更开心！这是最后一次提醒哦！'
  }
  if (count === 10) {
    return '您已经离线启动Minecraft10次了呢，正版非常不错哦！'
  }
  return '您已经离线启动Minecraft5次啦，去试试正版吧！'
})

watch(
  () => client.accounts.value.microsoft.linked,
  (linked) => {
    if (linked) {
      client.dismissOfflineLaunchReminder()
    }
  },
)

async function viewStore(): Promise<void> {
  client.dismissOfflineLaunchReminder()
  await client.openExternalUrl(client.MINECRAFT_STORE_URL)
}

function close(): void {
  client.dismissOfflineLaunchReminder()
}
</script>

<template>
  <AclDialog :open="reminder !== null" title="离线启动" width="440px" @close="close">
    <div v-if="reminder" class="offline-reminder">
      <p class="offline-reminder__text">{{ message }}</p>
    </div>
    <template #footer>
      <button class="offline-reminder__ignore" type="button" data-autofocus @click="close">关闭</button>
      <button class="offline-reminder__store" type="button" @click="viewStore">购买正版</button>
    </template>
  </AclDialog>
</template>

<style scoped>
.offline-reminder {
  display: grid;
  gap: 14px;
}

.offline-reminder__text {
  color: var(--text);
  font-size: 13px;
  line-height: 1.7;
}

.offline-reminder__ignore,
.offline-reminder__store {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  height: 36px;
  padding: 0 18px;
  border-radius: 10px;
  font-size: 12.5px;
  font-weight: 650;
  cursor: pointer;
}

.offline-reminder__ignore {
  border: 1px solid var(--border);
  color: var(--text-2);
  background: var(--surface);
}

.offline-reminder__ignore,
.offline-reminder__store {
  transition: transform 140ms var(--ease-out), background 140ms ease, border-color 140ms ease, color 140ms ease;
}

.offline-reminder__ignore:hover {
  color: var(--text);
  border-color: var(--border-strong);
}

.offline-reminder__ignore:active,
.offline-reminder__store:active {
  transform: scale(0.96);
}

.offline-reminder__store {
  min-width: 92px;
  border: 1px solid transparent;
  color: #fff;
  background: var(--accent);
  box-shadow: 0 8px 18px -12px var(--accent-strong);
}

.offline-reminder__store:hover {
  background: var(--accent-strong);
}
</style>