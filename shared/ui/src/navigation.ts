export type NavId = 'launch' | 'download' | 'online' | 'personalize' | 'skins' | 'news' | 'account' | 'settings'

export interface NavItem {
  id: NavId
  label: string
  icon: string
}

export const navigationItems: NavItem[] = [
  {
    id: 'launch',
    label: '启动',
    icon: 'play_24_regular'
  },
  {
    id: 'download',
    label: '下载',
    icon: 'arrow_download_24_regular'
  },
  {
    id: 'online',
    label: '联机',
    icon: 'globe_20_regular'
  },
  {
    id: 'personalize',
    label: '个性化',
    icon: 'color_24_regular'
  },
  {
    id: 'skins',
    label: '皮肤库',
    icon: 'person_24_regular'
  },
  {
    id: 'news',
    label: '资讯',
    icon: 'news_24_regular'
  },
  {
    id: 'account',
    label: '账户',
    icon: 'contact_card_24_regular'
  },
  {
    id: 'settings',
    label: '设置',
    icon: 'settings_24_regular'
  },
]
